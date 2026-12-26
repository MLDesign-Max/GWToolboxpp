#include "stdafx.h"

#include "QuestModule.h"

#include <GWCA/Constants/Constants.h>
#include <GWCA/GameEntities/Agent.h>
#include <GWCA/GameEntities/Item.h>
#include <GWCA/GameEntities/Quest.h>

#include <GWCA/Managers/AgentMgr.h>
#include <GWCA/Managers/GameThreadMgr.h>
#include <GWCA/Managers/ItemMgr.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/QuestMgr.h>
#include <GWCA/Managers/UIMgr.h>

#include <GWCA/Utilities/Hook.h>
#include <GWCA/Utilities/Hooker.h>
#include <GWCA/Utilities/Scanner.h>

#include <Modules/Resources.h>
#include <Widgets/Minimap/CustomRenderer.h>
#include <Widgets/Minimap/GameWorldRenderer.h>
#include <Widgets/Minimap/Minimap.h>
#include <Windows/Pathfinding/PathfindingWindow.h>
#include <Windows/DailyQuestsWindow.h>
#include <Windows/TravelWindow.h>

#include <GWCA/Context/WorldContext.h>
#include <GWCA/Managers/MemoryMgr.h>
#include <GWCA/Utilities/MemoryPatcher.h>

#include <Color.h>
#include <Defines.h>
#include <Utils/GuiUtils.h>
#include <Utils/ToolboxUtils.h>
#include <Widgets/WorldMapWidget.h>
#include "AudioSettings.h"

namespace {
    QuestModule::Settings settings;

    // Quest pathing depends on the (now optional) Pathfinding module; without it there's no route API to call.
    // Lock-free flag (not GWToolbox::IsModuleEnabled) so this stays cheap on the per-frame Update path.
    bool QuestPathingAvailable() { return PathfindingWindow::IsPathingEnabled(); }

    bool fetch_missing_quest_info_queued = false;
    // Quest messages and map loads only flag a refresh; QuestModule::Update() consumes it behind the loading-screen and
    // pathing guards, so we never kick a route calc off against transitional map data mid-load.
    bool refresh_all_quest_paths_queued = false;
    bool was_loading = true;
    bool map_load_in_progress = false;
    uint64_t next_quest_path_calculation_id = 0;

    std::vector<QuestModule::CustomMarkerChangedCallback> custom_marker_callbacks;
    GW::Constants::QuestID quest_trail_owner = GW::Constants::QuestID::None;
    constexpr auto guide_quest_id = static_cast<GW::Constants::QuestID>(0x0000fde);
    auto guide_target_map = GW::Constants::MapID::None;
    bool guide_arrived = false;
    bool guide_hunts_nicholas = false;
    QuestModule::GuideHunt hunt{};
    GW::GamePos hunt_goal{};
    GW::GamePos hunt_routed_goal{};
    clock_t hunt_last_scan = 0;
    std::unordered_set<uint32_t> hunt_checked_items;
    std::vector<std::string> hunt_droppers;
    const DailyQuests::QuestData* hunt_droppers_item = nullptr;
    std::unordered_map<uint16_t, std::unique_ptr<GuiUtils::EncString>> english_names_by_model;

    bool IsGuideActive() { return guide_target_map != GW::Constants::MapID::None; }

    std::string NicholasItemKey(DailyQuests::QuestData* nicholas)
    {
        const auto enc = nicholas ? nicholas->GetQuestNameEnc() : nullptr;
        if (!enc) return {};
        std::string key;
        for (auto c = enc; *c; c++) key += std::format("{:04x}", static_cast<uint32_t>(*c));
        return key;
    }

    ImU32 GuideColor()
    {
        constexpr auto lite_gold = Colors::RGB(233, 205, 132);
        const auto quest_color = QuestModule::GetQuestLineColor(GW::QuestMgr::GetActiveQuestId());
        return (quest_color & 0x00FFFFFF) == (lite_gold & 0x00FFFFFF) ? Colors::RGB(240, 240, 240) : lite_gold;
    }

    GameWorldRenderer::QuestTrailStyle TrailStyle(const ImU32 color)
    {
        return {color, settings.quest_trail_density, settings.quest_trail_life, settings.quest_trail_size, settings.quest_trail_height};
    }

    std::vector<GW::GamePos> SmoothRoute(const std::vector<GW::GamePos>& points)
    {
        if (points.size() < 3) return points;
        std::vector<GW::GamePos> smoothed;
        smoothed.reserve(points.size() * 4);
        for (size_t i = 0; i + 1 < points.size(); i++) {
            const auto& p0 = points[i ? i - 1 : 0];
            const auto& p1 = points[i];
            const auto& p2 = points[i + 1];
            const auto& p3 = points[std::min(i + 2, points.size() - 1)];
            const auto dx = p2.x - p1.x, dy = p2.y - p1.y;
            const auto steps = std::clamp(static_cast<int>(std::sqrt(dx * dx + dy * dy) / 150.f), 1, 8);
            for (auto step = 0; step < steps; step++) {
                const auto t = static_cast<float>(step) / static_cast<float>(steps);
                const auto t2 = t * t, t3 = t2 * t;
                const auto catmull_rom = [t, t2, t3](const float a, const float b, const float c, const float d) {
                    return 0.5f * (2.f * b + (c - a) * t + (2.f * a - 5.f * b + 4.f * c - d) * t2 + (3.f * b - a - 3.f * c + d) * t3);
                };
                smoothed.emplace_back(catmull_rom(p0.x, p1.x, p2.x, p3.x), catmull_rom(p0.y, p1.y, p2.y, p3.y), p1.zplane);
            }
        }
        smoothed.push_back(points.back());
        return smoothed;
    }

    GW::HookEntry pre_ui_message_entry;
    GW::HookEntry post_ui_message_entry;
    bool initialised = false;

    clock_t last_fetched_missing_quest_info = 0;

    GW::Constants::QuestID custom_quest_id = static_cast<GW::Constants::QuestID>(0x0000fdd);
    GW::Quest custom_quest_marker;
    GW::Vec2f custom_quest_marker_world_pos;
    GW::Constants::QuestID player_chosen_quest_id = GW::Constants::QuestID::None;
    bool setting_custom_quest_marker = false;

    clock_t last_quest_clicked = 0;

    GW::UI::UIInteractionCallback QuestLogRow_UICallback_Func = nullptr, QuestLogRow_UICallback_Ret = nullptr;

    // If double clicked on a quest entry, teleport to nearest outpost
    void OnQuestLogRow_UICallback(GW::UI::InteractionMessage* message, void* wParam, void* lParam)
    {
        GW::Hook::EnterHook();
        QuestLogRow_UICallback_Ret(message, wParam, lParam);
        if (!(settings.double_click_to_travel_to_quest && message->message_id == GW::UI::UIMessage::kMouseClick2 && GW::Map::GetInstanceType() == GW::Constants::InstanceType::Outpost &&
              GW::UI::BelongsToFrame(GW::UI::GetFrameByLabel(L"Quest"), GW::UI::GetFrameById(message->frame_id))))
            return GW::Hook::LeaveHook();
        const auto packet = (GW::UI::UIPacket::kMouseAction*)wParam;
        if (!(packet->current_state == GW::UI::UIPacket::ActionState::MouseClick && (packet->child_offset_id & 0xffff0000) == 0x80000000)) return GW::Hook::LeaveHook(); // Not a double click on a quest entry
        if (last_quest_clicked && TIMER_DIFF(last_quest_clicked) < 250) {
            const auto quest_id = static_cast<GW::Constants::QuestID>(packet->child_offset_id & 0xffff);
            const auto quest = GW::QuestMgr::GetQuest(quest_id);
            if (quest && quest->map_to != GW::Constants::MapID::Count) {
                TravelWindow::Instance().TravelNearest(quest->map_to);
            }
        }
        last_quest_clicked = TIMER_INIT();
        GW::Hook::LeaveHook();
    }

    void ClearCalculatedPath(GW::Constants::QuestID quest_id);
    struct CalculatedQuestPath;
    CalculatedQuestPath* GetCalculatedQuestPath(GW::Constants::QuestID quest_id, bool create_if_not_found);

    bool IsActiveQuestPath(const GW::Constants::QuestID quest_id)
    {
        if (quest_id == guide_quest_id) return IsGuideActive() && (!guide_arrived || hunt.target_agent);
        const auto questlog = GW::QuestMgr::GetQuestLog();
        const auto active_quest = GW::QuestMgr::GetActiveQuest();
        if (!questlog || !active_quest) return false;
        if (quest_id == active_quest->quest_id) return true;
        if (!settings.show_paths_to_all_quests) return false;
        // De-duplicate other quests that are pointing to the same place!
        const auto quest = GW::QuestMgr::GetQuest(quest_id);
        if (!quest) return false; // Quest has just been removed?
        for (const auto q : *questlog) {
            if (quest->marker == q.marker) {
                return q.quest_id == quest_id;
            }
        }
        return false;
    }

    // World-map positions are ambiguous underground: dungeon levels overlap each other and the surface above them.
    enum class GoalScope { AnyMap, CurrentMapOnly, OtherMapOnly };

    // The game gives these quests no marker on the upper levels, although their goal is at the bottom of the dungeon.
    constexpr auto dreamer_and_zealot_first_time = static_cast<GW::Constants::QuestID>(1460);
    constexpr auto dreamer_and_zealot_repeated = static_cast<GW::Constants::QuestID>(1461);
    constexpr std::array dungeon_descent_quests = {dreamer_and_zealot_first_time, dreamer_and_zealot_repeated};

    struct CalculatedQuestPath {
        CalculatedQuestPath(const GW::Constants::QuestID _quest_id) : quest_id(_quest_id) {}

        ~CalculatedQuestPath() { ClearMinimapLines(); }

        CalculatedQuestPath(const CalculatedQuestPath&) = delete;
        CalculatedQuestPath& operator=(const CalculatedQuestPath&) = delete;
        CalculatedQuestPath(CalculatedQuestPath&&) = delete;
        CalculatedQuestPath& operator=(CalculatedQuestPath&&) = delete;

        std::vector<CustomRenderer::CustomLine*> minimap_lines{};
        GW::Vec2f calculated_from{}; // game-coord anchor of last recalc (move detection)
        GW::Vec2f calculated_to{};   // world-map goal
        clock_t calculated_at = 0;
        clock_t route_failed_at = 0; // backs off retries of an unroutable marker
        clock_t last_check = 0;      // per-path Update() throttle (a shared static here starves every other path)
        GW::Constants::QuestID quest_id{};
        clock_t calculating = 0;
        uint64_t calculation_id = 0;
        GW::Vec2f goal_world{};
        GoalScope goal_scope = GoalScope::AnyMap;
        bool goal_cross_map = false;
        std::vector<GW::Vec2f> route_world{}; // world-map coords (PATH_BREAK between maps)
        std::vector<GW::GamePos> route_map{};
        bool IsCalculating() { return calculating && TIMER_DIFF(calculating) < 5000; }

        uint64_t BeginCalculation()
        {
            calculating = TIMER_INIT();
            calculation_id = ++next_quest_path_calculation_id;
            return calculation_id;
        }

        void CancelCalculation()
        {
            calculating = 0;
            calculation_id = ++next_quest_path_calculation_id;
        }

        void ClearMinimapLines()
        {
            if (quest_trail_owner == quest_id) {
                GameWorldRenderer::ClearQuestTrail();
                quest_trail_owner = GW::Constants::QuestID::None;
            }
            if (minimap_lines.empty()) return;
            Minimap::Instance().custom_renderer.RemoveCustomLines(minimap_lines);
            minimap_lines.clear();
            GameWorldRenderer::TriggerSyncAllMarkers();
        }

        // Current-map segments draw on in-game surfaces; off-map segments stay world coords (world & mission map) to avoid overflow.
        void DrawLines()
        {
            ClearMinimapLines();
            const auto is_guide = quest_id == guide_quest_id;
            const auto color = is_guide ? GuideColor() : QuestModule::GetQuestLineColor(quest_id);
            const auto smoothed = SmoothRoute(route_map);
            const auto owns_trail = is_guide || (!IsGuideActive() && GW::QuestMgr::GetActiveQuestId() == quest_id);
            const auto trail_enabled = is_guide ? settings.draw_guide_trail : settings.draw_quest_trail_on_terrain;
            if (trail_enabled && owns_trail && smoothed.size() >= 2) {
                GameWorldRenderer::SetQuestTrail(smoothed, TrailStyle(color));
                quest_trail_owner = quest_id;
            }
            if (is_guide) return;
            if (!(settings.draw_quest_path_on_terrain || settings.draw_quest_path_on_minimap || settings.draw_quest_path_on_mission_map)) return;

            CustomRenderer::CustomLine* l = nullptr;
            bool first_ingame = true;
            for (size_t i = 0; i + 1 < smoothed.size(); i++) {
                const auto label = std::format("{} - {}", static_cast<uint32_t>(quest_id), i);
                l = Minimap::Instance().custom_renderer.AddCustomLine(smoothed[i], smoothed[i + 1], label.c_str(), true);
                l->from_player_pos = first_ingame;
                l->draw_on_terrain = settings.draw_quest_path_on_terrain;
                l->draw_on_minimap = settings.draw_quest_path_on_minimap;
                l->draw_on_mission_map = settings.draw_quest_path_on_mission_map;
                first_ingame = false;
                l->created_by_toolbox = true;
                l->color = color;
                minimap_lines.push_back(l);
            }
            for (size_t i = 0; i + 1 < route_world.size(); i++) {
                if (PathfindingWindow::IsRouteBreak(route_world[i]) || PathfindingWindow::IsRouteBreak(route_world[i + 1])) continue;
                const auto label = std::format("{} - {}", static_cast<uint32_t>(quest_id), i);
                l = Minimap::Instance().custom_renderer.AddCustomLine({route_world[i].x, route_world[i].y, 0}, {route_world[i + 1].x, route_world[i + 1].y, 0}, label.c_str(), true);
                l->world_coords = true;
                l->draw_on_terrain = false;
                const auto shares_surface_with_route = goal_scope != GoalScope::OtherMapOnly;
                l->draw_on_minimap = shares_surface_with_route && settings.draw_quest_path_on_minimap;
                l->draw_on_mission_map = shares_surface_with_route && settings.draw_quest_path_on_mission_map;
                l->created_by_toolbox = true;
                l->color = color;
                minimap_lines.push_back(l);
            }

            GameWorldRenderer::TriggerSyncAllMarkers();
        }

        [[nodiscard]] const GW::Quest* GetQuest() const { return GW::QuestMgr::GetQuest(quest_id); }

        [[nodiscard]] bool IsActive() const
        {
            const auto a = GW::QuestMgr::GetActiveQuestId() == quest_id;
            return a || (GetQuest() && Minimap::ShouldDrawAllQuests());
        }

        void RecalculateWorld(const GW::Vec2f& from_world)
        {
            calculated_to = goal_world;
            const auto request_id = BeginCalculation();
            Resources::EnqueueWorkerTask([qid = quest_id, from_world, gw = calculated_to, request_id, leaves_enclosed_map = goal_scope == GoalScope::OtherMapOnly] {
                auto pts = new std::vector<GW::Vec2f>(); // world-map coords
                const bool ok = PathfindingWindow::CalculateRoute(from_world, gw, pts, !leaves_enclosed_map);
                auto route_map = new std::vector<GW::GamePos>(); // game coords
                if (ok) {
                    size_t route_map_end_idx;
                    GW::GamePos gp;
                    bool passed_route_break = false;
                    const auto data = pts->data();
                    for (route_map_end_idx = 0; route_map_end_idx < pts->size(); route_map_end_idx++) {
                        if (PathfindingWindow::IsRouteBreak(data[route_map_end_idx])) {
                            if (leaves_enclosed_map) break;
                            // route break (e.g. portal): still plot the next point so the player traverses through.
                            passed_route_break = true;
                            continue;
                        }
                        // @cleanup: is this bit safe to run on a worker thread?!
                        if (!(PathfindingWindow::IsWorldPosOnMap(data[route_map_end_idx]) && WorldMapWidget::WorldMapToGamePos(data[route_map_end_idx], gp))) break;
                        route_map->push_back(gp);
                        if (passed_route_break) break;
                    }
                    if (route_map_end_idx) pts->erase(pts->begin(), pts->begin() + route_map_end_idx);
                }
                Resources::EnqueueMainTask([qid, route_map, pts, ok, gw, request_id] {
                    const auto cqp = GetCalculatedQuestPath(qid, false);
                    if (!(cqp && cqp->calculation_id == request_id)) {
                        delete pts;
                        delete route_map;
                        return;
                    }
                    if (cqp->goal_world != gw) {
                        // Marker moved mid-calculation — this route is for the old goal. Drop it and force a re-plot for
                        // the current goal (calculated_at=0 makes Update recalc next tick regardless of player movement).
                        cqp->CancelCalculation();
                        cqp->calculated_at = 0;
                    }
                    else if (ok) {
                        cqp->route_world = std::move(*pts);
                        cqp->route_map = std::move(*route_map);
                        if (const auto self = GW::Agents::GetControlledCharacter()) cqp->TrimLeadingWaypoints(self->pos);
                        cqp->calculated_at = TIMER_INIT();
                        cqp->route_failed_at = 0;
                        cqp->calculating = 0;
                        cqp->UpdateUI();
                    }
                    else {
                        cqp->calculating = 0;
                        cqp->calculated_at = TIMER_INIT();
                        cqp->route_failed_at = TIMER_INIT();
                    }
                    delete pts;
                    delete route_map;
                });
            });
        }

        void RecalculateMap(const GW::GamePos& from)
        {
            GW::GamePos target{};
            if (!WorldMapWidget::WorldMapToGamePos(goal_world, target)) {
                calculating = 0;
                calculated_at = 0;
                return;
            }
            const auto request_id = BeginCalculation();
            Resources::EnqueueWorkerTask([qid = quest_id, from, target, gw = goal_world, request_id] {
                auto pts = new std::vector<GW::Vec2f>();         // required out-param; unused here
                auto route_map = new std::vector<GW::GamePos>(); // current-map game coords with carried zplane
                const bool ok = PathfindingWindow::RecalculateSegment(static_cast<GW::Constants::MapID>(0), from, target, pts, route_map);
                Resources::EnqueueMainTask([qid, from, route_map, pts, ok, gw, request_id] {
                    const auto cqp = GetCalculatedQuestPath(qid, false);
                    if (!(cqp && cqp->calculation_id == request_id)) {
                        delete pts;
                        delete route_map;
                        return;
                    }
                    if (cqp->goal_world != gw) {
                        cqp->CancelCalculation();
                        cqp->calculated_at = 0;
                        delete pts;
                        delete route_map;
                        return;
                    }
                    if (ok) {
                        cqp->route_map = std::move(*route_map);
                        cqp->route_world.clear();
                        if (const auto self = GW::Agents::GetControlledCharacter()) cqp->TrimLeadingWaypoints(self->pos);
                        cqp->calculated_at = TIMER_INIT();
                        cqp->route_failed_at = 0;
                        cqp->calculating = 0;
                        cqp->UpdateUI();
                    }
                    else if (cqp->goal_scope == GoalScope::CurrentMapOnly) {
                        cqp->calculating = 0;
                        cqp->calculated_at = TIMER_INIT();
                        cqp->route_failed_at = TIMER_INIT();
                    }
                    else {
                        cqp->goal_cross_map = true;
                        GW::Vec2f from_world{};
                        WorldMapWidget::GamePosToWorldMap(from, from_world);
                        cqp->RecalculateWorld(from_world);
                    }
                    delete pts;
                    delete route_map;
                });
            });
        }

        void Recalculate(const GW::GamePos& from)
        {
            if (IsCalculating()) return;
            if (!QuestPathingAvailable() || !PathfindingWindow::ReadyForPathing()) {
                calculating = 0;
                calculated_at = 0;
                return;
            }
            GW::Vec2f from_world{};
            WorldMapWidget::GamePosToWorldMap(from, from_world);
            const GW::Vec2f from_game{from.x, from.y};

            if (calculated_from == from_game && calculated_to == goal_world) return;

            const bool goal_changed = calculated_to != goal_world;
            if (goal_changed) goal_cross_map = false;
            calculated_from = from_game; // anchor for Update's move threshold
            calculated_to = goal_world;
            const bool same_map = goal_scope == GoalScope::CurrentMapOnly || (goal_scope == GoalScope::AnyMap && PathfindingWindow::IsWorldPosOnMap(goal_world) && !goal_cross_map);
            if (!same_map) {
                RecalculateWorld(from_world);
            }
            else {
                RecalculateMap(from);
            }
        }

        // Drop points we've walked past; the drawn head starts at the live player pos, so anything behind us draws backwards.
        bool TrimLeadingWaypoints(const GW::GamePos& from)
        {
            bool dropped = false;
            while (route_map.size() > 2) {
                const GW::GamePos a = route_map[0], b = route_map[1];
                const float segx = b.x - a.x, segy = b.y - a.y;
                const float len2 = segx * segx + segy * segy;
                const float t = len2 > 0.f ? ((from.x - a.x) * segx + (from.y - a.y) * segy) / len2 : 1.f;
                // Also drop when standing on b: walking off the line keeps the projection short of 1 and pins the head to a reached waypoint.
                constexpr float waypoint_reached_sqr = 166.f * 166.f; // adjacent range
                const float bx = from.x - b.x, by = from.y - b.y;
                const bool reached = bx * bx + by * by < waypoint_reached_sqr;
                if (t < 1.f && !reached) break; // route_map[1] still ahead
                route_map.erase(route_map.begin());
                dropped = true;
            }
            return dropped;
        }

        bool Update(const GW::GamePos& from)
        {
            // Per-path throttle (member, not a shared static — a static here would starve every other path's recalc).
            if (TIMER_DIFF(last_check) < 33) return false;
            last_check = TIMER_INIT();

            if (IsCalculating()) return false;
            if (quest_id != guide_quest_id && !GetQuest()) {
                ClearCalculatedPath(quest_id);
                return true;
            }

            if (!calculated_at) {
                Recalculate(from);
                return false;
            }
            if (TrimLeadingWaypoints(from)) UpdateUI();
            // Unroutable marker: back off instead of recomputing (and re-logging) every tick; a goal/map change re-plots via RefreshQuestPath.
            constexpr clock_t failed_route_backoff = 10000;
            if (route_failed_at && TIMER_DIFF(route_failed_at) < failed_route_backoff) return false;
            // Recalc once the player has moved the configured "Path recalc distance" from the last anchor.
            const GW::Vec2f from_game{from.x, from.y};
            const float d = PathfindingWindow::GetPathRecalcDistance();
            if (GetSquareDistance(from_game, calculated_from) > d * d) Recalculate(from);
            return false;
        }

        void UpdateUI() { DrawLines(); }
    };

    void BlockQuestSound()
    {
        AudioSettings::BlockSoundForMs(L"\xe14d\x0101", 1000);
        AudioSettings::BlockSoundForMs(L"\xe14c\x0101", 1000);
    }


    // Custom quests have ids greater than the count in-game - there are some assertions that don't like this!
    GW::MemoryPatcher bypass_custom_quest_assertion_patch;

    std::unordered_map<GW::Constants::QuestID, CalculatedQuestPath*> calculated_quest_paths;

    void ClearCalculatedPaths()
    {
        for (const auto cqp : calculated_quest_paths | std::views::values) {
            delete cqp;
        }
        calculated_quest_paths.clear();
    }

    void ClearCalculatedPath(GW::Constants::QuestID quest_id)
    {
        const auto found = calculated_quest_paths.find(quest_id);
        if (found == calculated_quest_paths.end()) return;
        auto cqp = found->second;
        calculated_quest_paths.erase(found);
        delete cqp;
    }

    CalculatedQuestPath* GetCalculatedQuestPath(GW::Constants::QuestID quest_id, bool create_if_not_found = true)
    {
        const auto found = calculated_quest_paths.find(quest_id);
        if (found != calculated_quest_paths.end()) return found->second;
        if (!create_if_not_found) return nullptr;
        const auto cqp = new CalculatedQuestPath(quest_id);
        calculated_quest_paths[quest_id] = cqp;
        return cqp;
    }

    bool is_spoofing_quest_update = false;

    GW::GamePos* GetPlayerPos()
    {
        const auto p = GW::Agents::GetControlledCharacter();
        return p ? &p->pos : nullptr;
    }

    float GetSquareDistance(const GW::GamePos& a, const GW::GamePos& b)
    {
        return GetSquareDistance(static_cast<GW::Vec2f>(a), static_cast<GW::Vec2f>(b));
    }

    void RefreshQuestPath(GW::Constants::QuestID quest_id)
    {
        GW::GameThread::Enqueue([quest_id] {
            if (!QuestPathingAvailable() || !IsActiveQuestPath(quest_id)) {
                ClearCalculatedPath(quest_id);
                return;
            }
            const auto is_guide = quest_id == guide_quest_id;
            const auto quest = is_guide ? nullptr : GW::QuestMgr::GetQuest(quest_id);
            const auto pos = quest || is_guide ? GetPlayerPos() : nullptr;
            if (!pos) return;
            const auto cqp = GetCalculatedQuestPath(quest_id);
            if (!cqp) return;

            // Resolve world-map goal: custom marker owns its world pos; regular quests use the in-map marker, but fall back to the destination map's world marker when cross-map and the in-map marker is invalid or far off (>5000 gwinches).
            GW::Vec2f goal{};
            bool have_goal = false;
            auto goal_scope = GoalScope::AnyMap;
            const bool in_mission = GW::Map::IsInMissionInstance();
            const bool enclosed = in_mission || GW::Map::IsEnclosedMap();
            const auto resolve_other_map = [&](const GW::Constants::MapID map_id) {
                if (enclosed) goal_scope = GoalScope::OtherMapOnly;
                const bool walkable_from_here = !in_mission && !(enclosed && GW::Map::IsEnclosedMap(map_id));
                return walkable_from_here && WorldMapWidget::GetMapMarkerWorldPos(map_id, goal);
            };
            const auto resolve_deeper_level = [&] {
                if (in_mission || quest->IsCompleted()) return false;
                auto goal_is_deeper = std::ranges::contains(dungeon_descent_quests, quest_id);
                for (auto level = GW::Map::GetNextDungeonLevel(); level != GW::Constants::MapID::None; level = GW::Map::GetNextDungeonLevel(level)) {
                    goal_is_deeper |= level == quest->map_to;
                }
                GW::GamePos exit{};
                if (!goal_is_deeper || !PathfindingWindow::GetNextDungeonLevelExit(exit)) return false;
                goal_scope = GoalScope::CurrentMapOnly;
                return WorldMapWidget::GamePosToWorldMap(exit, goal);
            };
            if (is_guide && guide_arrived) {
                if (enclosed) goal_scope = GoalScope::CurrentMapOnly;
                have_goal = hunt.target_agent && WorldMapWidget::GamePosToWorldMap(hunt_goal, goal);
            }
            else if (is_guide) {
                have_goal = resolve_other_map(guide_target_map);
            }
            else if (quest_id == custom_quest_id) {
                goal = custom_quest_marker_world_pos;
                have_goal = goal.x != 0 || goal.y != 0;
            }
            else {
                const bool marker_valid = quest->marker.x != INFINITY;
                const bool cross_map = quest->map_to != GW::Map::GetMapID() && quest->map_to != GW::Constants::MapID::None;
                const bool marker_far = marker_valid && GetSquareDistance(*pos, quest->marker) > 5000.f * 5000.f;
                if (enclosed && marker_valid) {
                    goal_scope = GoalScope::CurrentMapOnly;
                    have_goal = WorldMapWidget::GamePosToWorldMap(quest->marker, goal);
                }
                else if (enclosed && resolve_deeper_level())
                    have_goal = true;
                else if (cross_map && (!marker_valid || marker_far))
                    have_goal = resolve_other_map(quest->map_to);
                else if (marker_valid)
                    have_goal = WorldMapWidget::GamePosToWorldMap(quest->marker, goal);
            }
            if (!have_goal) {
                ClearCalculatedPath(quest_id);
                return;
            }
            if (GetSquareDistance(goal, cqp->goal_world) > 10.f * 10.f) {
                cqp->CancelCalculation();
                cqp->route_failed_at = 0;
            }
            cqp->goal_world = goal;
            cqp->goal_scope = goal_scope;
            cqp->Recalculate(*pos);
        });
    }

    GW::Constants::QuestID quest_id_before_map_load = GW::Constants::QuestID::None;

    void RefreshAllQuestPaths()
    {
        const auto q = GW::QuestMgr::GetQuestLog();
        if (!q) return;
        for (auto& quest : *q) {
            RefreshQuestPath(quest.quest_id);
        }
        if (IsGuideActive()) RefreshQuestPath(guide_quest_id);
    }

    std::string AsciiLower(std::string text)
    {
        std::ranges::transform(text, text.begin(), [](const unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return text;
    }

    const std::string& EnglishName(const GW::AgentLiving* living)
    {
        auto& name = english_names_by_model[living->player_number];
        if (!name) {
            name = std::make_unique<GuiUtils::EncString>();
            name->language(GW::Constants::Language::English);
            name->reset(GW::Agents::GetAgentEncName(living));
        }
        return name->string();
    }

    bool IsKnownDropper(const GW::AgentLiving* living, const std::vector<uint16_t>& learned)
    {
        if (std::ranges::find(learned, living->player_number) != learned.end()) return true;
        const auto padded = " " + AsciiLower(EnglishName(living)) + " ";
        for (const auto& dropper : hunt_droppers) {
            if (padded.contains(" " + dropper + " ")) return true;
            if (dropper.ends_with('s') && padded.contains(" " + dropper.substr(0, dropper.size() - 1) + " ")) return true;
        }
        return false;
    }

    void UpdateGuideHunt()
    {
        if (TIMER_DIFF(hunt_last_scan) < 500) return;
        hunt_last_scan = TIMER_INIT();
        const auto* agents = GW::Agents::GetAgentArray();
        const auto* player = GW::Agents::GetControlledCharacter();
        if (!(agents && player)) return;
        auto* nicholas = DailyQuests::GetNicholasTheTraveller().quest;
        if (!nicholas) return;
        auto& learned = settings.nicholas_drop_models[NicholasItemKey(nicholas)];
        if (hunt_droppers_item != nicholas) {
            hunt_droppers_item = nicholas;
            hunt_droppers.clear();
            const std::string list = DailyQuests::GetNicholasFarm(nicholas->GetQuestNameEnc()).creatures;
            for (const auto part : std::views::split(list, '|')) {
                if (!part.empty()) hunt_droppers.push_back(AsciiLower(std::string(part.begin(), part.end())));
            }
        }

        for (const auto* agent : *agents) {
            const auto* agent_item = agent ? agent->GetAsAgentItem() : nullptr;
            if (!agent_item || hunt_checked_items.contains(agent_item->agent_id)) continue;
            const auto* item = GW::Items::GetItemById(agent_item->item_id);
            if (!(item && item->name_enc)) continue;
            hunt_checked_items.insert(agent_item->agent_id);
            const auto* ingredient = DailyQuests::GetNicholasIngredientInfo(item->name_enc);
            if (DailyQuests::GetNicholasItemInfo(ingredient ? ingredient->nicholas_item : item->name_enc) != nicholas) continue;
            const GW::AgentLiving* dropper = nullptr;
            auto dropper_distance = 400.f * 400.f;
            for (const auto* other : *agents) {
                const auto* living = other ? other->GetAsAgentLiving() : nullptr;
                if (!living || living->allegiance != GW::Constants::Allegiance::Enemy || living->GetIsAlive()) continue;
                const auto distance = GetSquareDistance(living->pos, agent_item->pos);
                if (distance < dropper_distance) {
                    dropper = living;
                    dropper_distance = distance;
                }
            }
            if (dropper && !IsKnownDropper(dropper, learned)) {
                learned.push_back(dropper->player_number);
            }
        }

        hunt.knows_droppers = !hunt_droppers.empty() || !learned.empty();
        std::vector<const GW::AgentLiving*> targets;
        for (const auto* agent : *agents) {
            const auto* living = agent ? agent->GetAsAgentLiving() : nullptr;
            if (!living || living->allegiance != GW::Constants::Allegiance::Enemy || !living->GetIsAlive()) continue;
            if (IsKnownDropper(living, learned)) targets.push_back(living);
        }

        const GW::AgentLiving* anchor = nullptr;
        auto anchor_distance = std::numeric_limits<float>::max();
        if (hunt.target_agent) {
            anchor_distance = GW::Constants::SqrRange::Earshot * 2.25f;
            for (const auto* foe : targets) {
                const auto distance = GetSquareDistance(foe->pos, hunt_goal);
                if (distance < anchor_distance) {
                    anchor = foe;
                    anchor_distance = distance;
                }
            }
        }
        if (!anchor) {
            anchor_distance = std::numeric_limits<float>::max();
            for (const auto* foe : targets) {
                const auto distance = GetSquareDistance(foe->pos, player->pos);
                if (distance < anchor_distance) {
                    anchor = foe;
                    anchor_distance = distance;
                }
            }
        }
        if (!anchor) {
            if (hunt.target_agent) {
                hunt.target_agent = 0;
                ClearCalculatedPath(guide_quest_id);
            }
            return;
        }
        GW::GamePos centroid{0.f, 0.f, anchor->pos.zplane};
        auto members = 0;
        for (const auto* foe : targets) {
            if (GetSquareDistance(foe->pos, anchor->pos) > GW::Constants::SqrRange::Earshot) continue;
            centroid.x += foe->pos.x;
            centroid.y += foe->pos.y;
            members++;
        }
        centroid.x /= static_cast<float>(members);
        centroid.y /= static_cast<float>(members);
        const auto newly_targeted = !hunt.target_agent;
        hunt.target_agent = anchor->agent_id;
        hunt_goal = centroid;
        if (newly_targeted || GetSquareDistance(hunt_goal, hunt_routed_goal) > 600.f * 600.f) {
            hunt_routed_goal = hunt_goal;
            RefreshQuestPath(guide_quest_id);
        }
    }

    void OnPreUIMessage(GW::HookStatus* status, GW::UI::UIMessage message_id, void* wparam, void*)
    {
        switch (message_id) {
            case GW::UI::UIMessage::kQuestAdded: {
                const auto quest = GW::QuestMgr::GetQuest(*(GW::Constants::QuestID*)wparam);
                if (!quest) break;
                if (quest->quest_id == custom_quest_id) {
                    quest->log_state |= 1; // Avoid asking for description about this quest
                }
            } break;
            case GW::UI::UIMessage::kStartMapLoad: {
                map_load_in_progress = true;
                was_loading = true;
                const auto q = GW::QuestMgr::GetActiveQuestId();
                if (q != GW::Constants::QuestID::None) quest_id_before_map_load = q;
            } break;
            case GW::UI::UIMessage::kSendSetActiveQuest: {
                const auto quest_id = static_cast<GW::Constants::QuestID>((uint32_t)wparam);
                if (setting_custom_quest_marker) {
                    // This triggers if the player has no quests, or the map has just loaded; we want to "undo" this by spoofing the previous quest selection if there is one
                    status->blocked = true;
                    QuestModule::SetActiveQuestId(GW::QuestMgr::GetActiveQuestId(), false);
                    return;
                }
                player_chosen_quest_id = quest_id;
                if (quest_id == custom_quest_id) {
                    // If the player has chosen the custom quest, spoof the response without asking the server
                    status->blocked = true;
                    QuestModule::SetActiveQuestId(quest_id, false);
                }
            } break;
            case GW::UI::UIMessage::kSendAbandonQuest: {
                const auto quest_id = static_cast<GW::Constants::QuestID>((uint32_t)wparam);
                if (quest_id == custom_quest_id) {
                    status->blocked = true;
                    QuestModule::SetCustomQuestMarker({0, 0});
                }
            } break;
            case GW::UI::UIMessage::kOnScreenMessage: {
                // Block the on-screen message when the custom marker is placed
                if (setting_custom_quest_marker) {
                    status->blocked = true;
                }
            } break;
        }
    }

    // Callback invoked by quest related ui messages. All messages sent should have the quest id as first wparam variable
    void OnPostUIMessage(GW::HookStatus* status, GW::UI::UIMessage message_id, void* packet, void*)
    {
        if (status->blocked) return;
        switch (message_id) {
            case GW::UI::UIMessage::kQuestDetailsChanged:
            case GW::UI::UIMessage::kQuestAdded:
            case GW::UI::UIMessage::kClientActiveQuestChanged: {
                const auto quest = GW::QuestMgr::GetQuest(*(GW::Constants::QuestID*)packet);
                if (quest && settings.keep_current_quest_when_new_quest_added && quest->quest_id != player_chosen_quest_id && GW::QuestMgr::GetQuest(player_chosen_quest_id)) {
                    // Quest assigned without user interaction
                    QuestModule::SetActiveQuestId(player_chosen_quest_id, true);
                }
                refresh_all_quest_paths_queued = true;
            } break;
            case GW::UI::UIMessage::kServerActiveQuestChanged:
                refresh_all_quest_paths_queued = true;
                break;
            case GW::UI::UIMessage::kMapLoaded:
                BlockQuestSound();
                map_load_in_progress = false;
                was_loading = true;
                break;
        }
    }

    void OnMapLoaded()
    {
        if (GW::UI::IsLoadingScreenShown()) return;
        BlockQuestSound();
        QuestModule::FetchMissingQuestInfo();
        ClearCalculatedPaths();
        if (custom_quest_marker_world_pos.y != 0 || custom_quest_marker_world_pos.x != 0) {
            QuestModule::SetCustomQuestMarker(custom_quest_marker_world_pos, quest_id_before_map_load == custom_quest_id);
        }
        refresh_all_quest_paths_queued = true;
    }

    // Dangerously frees gw memory!
    void RemoveQuest(GW::Constants::QuestID quest_id)
    {
        auto* quest = GW::QuestMgr::GetQuest(quest_id);
        if (!quest) return;
        auto w = GW::GetWorldContext();
        auto& quest_log = w->quest_log;
        // Grab the owned buffers before the shift below overwrites this slot; otherwise
        // we'd free the trailing duplicate's pointers, which the last live quest still uses.
        wchar_t* const owned[] = {quest->objectives, quest->description, quest->npc, quest->name, quest->location};

        const auto idx = quest - quest_log.m_buffer;
        const auto remaining = quest_log.m_size - idx - 1;
        if (remaining > 0) memmove(quest, quest + 1, remaining * sizeof(*quest_log.m_buffer));
        if (w->active_quest_id == quest_id) {
            w->active_quest_id = GW::Constants::QuestID::None;
        }
        quest_log.m_size--;
        // Clear the vacated slot so its stale copy can't alias the live quest's buffers.
        memset(&quest_log.m_buffer[quest_log.m_size], 0, sizeof(*quest_log.m_buffer));

        for (auto* buf : owned) {
            GW::MemoryMgr::MemFree(buf);
        }

        GW::UI::SendUIMessage(GW::UI::UIMessage::kMessage_0x10000152, (void*)&quest_id);
    }

    // Dangerously allocated gw memory!
    GW::Quest* AddQuest(
        GW::Constants::QuestID quest_id, GW::Constants::MapID map_from, GW::Constants::MapID map_to, uint32_t log_state, const GW::GamePos& marker, const wchar_t* name = 0, const wchar_t* location = 0, const wchar_t* description = 0,
        const wchar_t* npc = 0, const wchar_t* objectives = 0
    )
    {
        RemoveQuest(quest_id);
        auto& quest_log = GW::GetWorldContext()->quest_log;
        if (quest_log.m_capacity == quest_log.m_size) {
            auto* new_buf = (GW::Quest*)GW::MemoryMgr::MemRealloc(quest_log.m_buffer, (quest_log.m_size + 1) * sizeof(*quest_log.m_buffer));
            ASSERT(new_buf);
            quest_log.m_buffer = new_buf;
            quest_log.m_capacity++;
        }
        auto* quest = &quest_log.m_buffer[quest_log.m_size];
        memset(quest, 0, sizeof(*quest));
        quest->quest_id = quest_id;
        quest->log_state = log_state | 0x1;
        quest->map_from = map_from;
        quest->map_to = map_to;
        quest->marker = marker;
        quest_log.m_size++;

        auto write_wchar_buf = [](wchar_t** dest, const wchar_t* src) {
            if (!(src && *src)) return;
            const auto bytes = (wcslen(src) + 1) * sizeof(*src);
            *dest = (wchar_t*)GW::MemoryMgr::MemAlloc(bytes);
            ASSERT(*dest);
            swprintf(*dest, bytes / sizeof(*src), src);
        };
        write_wchar_buf(&quest->name, name);
        write_wchar_buf(&quest->location, location);
        write_wchar_buf(&quest->description, description);
        write_wchar_buf(&quest->npc, npc);
        write_wchar_buf(&quest->objectives, objectives);

        GW::UI::UIPacket::kServerActiveQuestChanged packet = {.quest_id = quest->quest_id, .marker = quest->marker, .h0024 = quest->h0024, .map_id = quest->map_to, .log_state = quest->log_state};
        GW::UI::SendUIMessage(GW::UI::UIMessage::kQuestAdded, &packet);
        GW::UI::SendUIMessage(GW::UI::UIMessage::kQuestDetailsChanged, &packet);

        return quest;
    }
} // namespace

const GW::Quest* QuestModule::GetCustomQuestMarker()
{
    return GW::QuestMgr::GetQuest(custom_quest_id);
}

bool QuestModule::GetCustomQuestMarkerWorldPos(GW::Constants::QuestID quest_id, GW::Vec2f& out)
{
    if (quest_id != custom_quest_id) return false;
    if (custom_quest_marker_world_pos.x == 0 && custom_quest_marker_world_pos.y == 0) return false;
    out = custom_quest_marker_world_pos;
    return true;
}

void QuestModule::SetCustomQuestMarker(const GW::Vec2f& world_pos, bool set_active)
{
    BlockQuestSound();
    Instance().Initialize();
    if (!GW::Agents::GetControlledCharacter()) return; // Map not ready

    custom_quest_marker_world_pos = world_pos;

    RemoveQuest(custom_quest_id);
    ClearCalculatedPath(custom_quest_id);

    if (custom_quest_marker_world_pos.x == 0 && custom_quest_marker_world_pos.y == 0) {
        for (const auto& cb : custom_marker_callbacks)
            cb();
        return;
    }

    setting_custom_quest_marker = true;

    GW::GamePos marker = {INFINITY, INFINITY};
    const auto map_to = WorldMapWidget::GetMapIdForLocation(custom_quest_marker_world_pos);
    if (map_to == GW::Map::GetMapID()) WorldMapWidget::WorldMapToGamePos(custom_quest_marker_world_pos, marker);

    auto* quest = AddQuest(
        custom_quest_id, GW::Constants::MapID::Count, map_to, 0x20, marker,
        L"\x452", // "Map Travel"
        L"\x564", // "Primary Quests"
        L"\x108\x107You've placed a custom marker on the map.\x1"
    );
    ASSERT(quest);
    if (set_active) {
        QuestModule::SetActiveQuestId(quest->quest_id, false);
    }

    if (auto* cqp = GetCalculatedQuestPath(custom_quest_id)) {
        cqp->goal_world = custom_quest_marker_world_pos;
    }

    setting_custom_quest_marker = false;
    RefreshQuestPath(custom_quest_id);
    for (const auto& cb : custom_marker_callbacks)
        cb();
}

void QuestModule::ClearCustomQuestMarker()
{
    SetCustomQuestMarker({0, 0});
}

void QuestModule::AddCustomMarkerChangedCallback(CustomMarkerChangedCallback cb)
{
    custom_marker_callbacks.push_back(cb);
}

void QuestModule::RemoveCustomMarkerChangedCallback(CustomMarkerChangedCallback cb)
{
    std::erase(custom_marker_callbacks, cb);
}

std::vector<QuestObjective> QuestModule::ParseQuestObjectives(GW::Constants::QuestID quest_id)
{
    const auto quest = GW::QuestMgr::GetQuest(quest_id);
    std::vector<QuestObjective> out;
    if (!quest) return out;
    const wchar_t* next_objective_enc = nullptr;
    const wchar_t* current_objective_enc = quest->objectives;
    if (!quest->objectives) {
        if (quest_id == custom_quest_id) return out;
        BlockQuestSound();
        GW::QuestMgr::RequestQuestInfo(quest);
    }

    while (current_objective_enc) {
        next_objective_enc = wcschr(current_objective_enc, 0x2);
        size_t current_objective_len = next_objective_enc ? next_objective_enc - current_objective_enc : wcslen(current_objective_enc);

        auto enc_str = std::wstring(current_objective_enc, current_objective_len);
        auto content_start = enc_str.find(0x10a);
        if (content_start == std::wstring::npos) break;
        content_start++;

        enc_str = enc_str.substr(content_start, enc_str.size() - content_start - 1);

        const auto is_complete = *current_objective_enc == 0x2af5;

        out.push_back({quest_id, enc_str.c_str(), is_complete});

        current_objective_enc = next_objective_enc ? next_objective_enc + 1 : nullptr;
    }
    return out;
}

ImU32& QuestModule::GetQuestColor(GW::Constants::QuestID quest_id)
{
    if (GW::QuestMgr::GetActiveQuestId() == quest_id) {
        return Minimap::Instance().symbols_renderer.color_quest;
    }
    return Minimap::Instance().symbols_renderer.color_other_quests;
}

ImU32& QuestModule::GetQuestLineColor(GW::Constants::QuestID quest_id)
{
    if (GW::QuestMgr::GetActiveQuestId() == quest_id) {
        return Minimap::Instance().symbols_renderer.color_quest_line;
    }
    return Minimap::Instance().symbols_renderer.color_other_quests;
}

QuestModule::Settings& QuestModule::GetSettings()
{
    return settings;
}

void QuestModule::RedrawQuestPaths()
{
    for (const auto cqp : calculated_quest_paths | std::views::values) {
        cqp->UpdateUI();
    }
}

void QuestModule::UpdateQuestTrailStyle()
{
    const auto color = IsGuideActive() ? GuideColor() : GetQuestLineColor(GW::QuestMgr::GetActiveQuestId());
    GameWorldRenderer::SetQuestTrailStyle(TrailStyle(color));
}

void QuestModule::SetGuideDestination(const GW::Constants::MapID map_id, const bool hunt_nicholas)
{
    if (map_id != GW::Constants::MapID::None && !settings.draw_guide_trail) return;
    GW::GameThread::Enqueue([map_id, hunt_nicholas] {
        ClearCalculatedPath(guide_quest_id);
        guide_target_map = map_id;
        guide_arrived = false;
        guide_hunts_nicholas = hunt_nicholas;
        hunt = {};
        if (IsGuideActive()) RefreshQuestPath(guide_quest_id);
        else RedrawQuestPaths();
    });
}

void QuestModule::ClearGuideDestination()
{
    SetGuideDestination(GW::Constants::MapID::None);
}

GW::Constants::MapID QuestModule::GetGuideDestination()
{
    return guide_target_map;
}

bool QuestModule::IsGuideArrived()
{
    return guide_arrived;
}

QuestModule::GuideHunt QuestModule::GetGuideHunt()
{
    auto status = hunt;
    status.active = guide_arrived && guide_hunts_nicholas;
    return status;
}

void QuestModule::DrawSettingsInternal()
{
    ImGui::CheckboxWithHelp(
        "Keep current quest when accepting a new one", &settings.keep_current_quest_when_new_quest_added,
        "By default, Guild Wars changes your currently selected quest to the one you've just taken from an NPC.\nThis can be annoying if you don't realise your quest marker is now taking you somewhere different!\nTick this to make sure your current quest isn't changed when a new quest is added to your log."
    );
    ImGui::Checkbox("Double click a quest in the quest log window to travel to nearest outpost", &settings.double_click_to_travel_to_quest);
    if (QuestPathingAvailable()) {
        ImGui::Text("Draw path to quest marker on:");
        bool recalc_quest_paths = false;
        recalc_quest_paths |= ImGui::Checkbox("Terrain##terrianquestpath", &settings.draw_quest_path_on_terrain);
        recalc_quest_paths |= ImGui::Checkbox("Fireflies on terrain##questtrail", &settings.draw_quest_trail_on_terrain);
        recalc_quest_paths |= ImGui::Checkbox("Minimap##minimapquestpath", &settings.draw_quest_path_on_minimap);
        recalc_quest_paths |= ImGui::Checkbox("Mission Map##missionmapquestpath", &settings.draw_quest_path_on_mission_map);
        ImGui::Checkbox("World Map##worldmapquestpath", &WorldMapWidget::ShowLinesOnWorldMap());
#ifdef _DEBUG
        recalc_quest_paths |= ImGui::Checkbox("Show paths to all quests##drawallquestpaths", &settings.show_paths_to_all_quests);
#endif
        if (recalc_quest_paths) RefreshAllQuestPaths();
    }
    else {
        ImGui::TextDisabled("Enable the Pathfinding module to draw a path to the quest marker.");
    }
}

void QuestModule::LoadSettings(SettingsDoc& doc, ToolboxIni* legacy)
{
    ToolboxModule::LoadSettings(doc, legacy);
    doc.GetStruct(Name(), settings);
    custom_quest_marker_world_pos = {settings.custom_quest_marker_world_pos_x, settings.custom_quest_marker_world_pos_y};
    GW::GameThread::Enqueue([] {
        SetCustomQuestMarker(custom_quest_marker_world_pos);
    });
}

void QuestModule::SaveSettings(SettingsDoc& doc)
{
    settings.custom_quest_marker_world_pos_x = custom_quest_marker_world_pos.x;
    settings.custom_quest_marker_world_pos_y = custom_quest_marker_world_pos.y;
    ToolboxModule::SaveSettings(doc);
    doc.SetStruct(Name(), settings);
}

void QuestModule::Initialize()
{
    if (initialised) return;
    initialised = true;
    ToolboxModule::Initialize();
    SettingsRegistry::Register(this, settings);

    memset(&custom_quest_marker, 0, sizeof(custom_quest_marker));
    uintptr_t address = GW::Scanner::FindAssertion("UiCtlWebLink.cpp", "challengeId < CHALLENGES", 0, -0x7);
    DEBUG_ASSERT(address);
    if (address) {
        bypass_custom_quest_assertion_patch.SetPatch(address, "\xeb", 1);
        bypass_custom_quest_assertion_patch.TogglePatch(true);
    }

    constexpr GW::UI::UIMessage ui_messages[] = {GW::UI::UIMessage::kQuestDetailsChanged,      GW::UI::UIMessage::kQuestAdded,       GW::UI::UIMessage::kClientActiveQuestChanged,
                                                 GW::UI::UIMessage::kServerActiveQuestChanged, GW::UI::UIMessage::kMapLoaded,        GW::UI::UIMessage::kOnScreenMessage,
                                                 GW::UI::UIMessage::kSendSetActiveQuest,       GW::UI::UIMessage::kSendAbandonQuest, GW::UI::UIMessage::kStartMapLoad};
    for (const auto ui_message : ui_messages) {
        // Post callbacks, non blocking
        RegisterUIMessageCallback(&pre_ui_message_entry, ui_message, OnPreUIMessage, -0x4000);
        RegisterUIMessageCallback(&post_ui_message_entry, ui_message, OnPostUIMessage, 0x4000);
    }
    RefreshQuestPath(GW::QuestMgr::GetActiveQuestId());

    QuestLogRow_UICallback_Func = (GW::UI::UIInteractionCallback)GW::Scanner::ToFunctionStart(GW::Scanner::FindAssertion("CtlFrameList.cpp", "selection", 0, 0), 0xfff);

    if (QuestLogRow_UICallback_Func) {
        GW::Hook::CreateHook((void**)&QuestLogRow_UICallback_Func, OnQuestLogRow_UICallback, (void**)&QuestLogRow_UICallback_Ret);
        GW::Hook::EnableHooks(QuestLogRow_UICallback_Func);
    }

#ifdef _DEBUG
    ASSERT(QuestLogRow_UICallback_Func);
    ASSERT(bypass_custom_quest_assertion_patch.GetAddress());
#endif
}

bool QuestModule::SetActiveQuestId(GW::Constants::QuestID quest_id, bool notify_server)
{
    Instance().Initialize();
    const auto quest = GW::QuestMgr::GetQuest(quest_id);
    if (!quest) {
        return false;
    }
    BlockQuestSound();
    if (quest_id == custom_quest_id) notify_server = false;

    if (notify_server) {
        GW::QuestMgr::SetActiveQuestId(quest_id);
    }
    else {
        GW::UI::UIPacket::kServerActiveQuestChanged packet = {.quest_id = quest->quest_id, .marker = quest->marker, .h0024 = quest->h0024, .map_id = quest->map_to, .log_state = quest->log_state};
        GW::GetWorldContext()->active_quest_id = quest->quest_id;
        GW::UI::SendUIMessage(GW::UI::UIMessage::kServerActiveQuestChanged, &packet);
    }
    return true;
}

void QuestModule::SignalTerminate()
{
    ToolboxModule::SignalTerminate();
    GW::GameThread::Enqueue([] {
        SetCustomQuestMarker({0, 0});
    });
    GW::UI::RemoveUIMessageCallback(&pre_ui_message_entry);
    GW::UI::RemoveUIMessageCallback(&post_ui_message_entry);
    ClearCalculatedPaths();
    if (QuestLogRow_UICallback_Func) {
        GW::Hook::RemoveHook(QuestLogRow_UICallback_Func);
    }
    if (bypass_custom_quest_assertion_patch.IsValid()) bypass_custom_quest_assertion_patch.Reset();
}

void QuestModule::Update(float)
{
    const auto pos = GetPlayerPos();
    if (!pos) {
        was_loading = true;
        return;
    }
    if (map_load_in_progress) return;
    if (was_loading) {
        if (GW::UI::IsLoadingScreenShown()) return;
        OnMapLoaded();
        was_loading = false;
    }
    if (fetch_missing_quest_info_queued) {
        // NB: We only do this once the loading splash screen is gone
        fetch_missing_quest_info_queued = 0;
        GW::GameThread::Enqueue([] {
            const auto quest_log = GW::QuestMgr::GetQuestLog();
            const auto active_quest = GW::QuestMgr::GetActiveQuestId();
            if (!quest_log) return;
            BlockQuestSound();
            for (auto& quest : *quest_log) {
                if ((quest.log_state & 1)) continue;
                GW::QuestMgr::RequestQuestInfoId(quest.quest_id, true);
            }
            SetActiveQuestId(active_quest);
        });
    }


    // Pathfinding can be toggled off at runtime; drop any routes we'd otherwise keep recomputing/drawing.
    if (!QuestPathingAvailable()) {
        if (!calculated_quest_paths.empty()) ClearCalculatedPaths();
        return;
    }

    if (IsGuideActive()) {
        const auto on_target = GW::Map::GetMapID() == guide_target_map;
        if (on_target && !guide_arrived) {
            guide_arrived = true;
            hunt = {};
            hunt_checked_items.clear();
            ClearCalculatedPath(guide_quest_id);
        }
        else if (on_target && guide_hunts_nicholas && settings.draw_guide_trail) {
            UpdateGuideHunt();
        }
        else if (!on_target && guide_arrived) {
            guide_target_map = GW::Constants::MapID::None;
            guide_arrived = false;
            RedrawQuestPaths();
        }
    }

    // Consume any refresh flagged by quest messages / map loads. We're past the loading-screen and pathing guards here,
    // so this is the one place a route calc kicks off — never against transitional map data mid-load.
    if (refresh_all_quest_paths_queued) {
        refresh_all_quest_paths_queued = false;
        RefreshAllQuestPaths();
    }

    const size_t size = calculated_quest_paths.size();
check_paths:
    for (const auto& [quest_id, calculated_quest_path] : calculated_quest_paths) {
        if (!IsActiveQuestPath(quest_id)) {
            ClearCalculatedPath(quest_id);
            ASSERT(size != calculated_quest_paths.size());
            goto check_paths;
        }
        if (calculated_quest_path->Update(*pos)) {
            ASSERT(size != calculated_quest_paths.size());
            goto check_paths;
        }
    }
}

bool QuestModule::CanTerminate()
{
    return !GetCustomQuestMarker();
}

void QuestModule::FetchMissingQuestInfo()
{
    if (fetch_missing_quest_info_queued) return;
    fetch_missing_quest_info_queued = TIMER_INIT();
}

void QuestModule::Terminate()
{
    ToolboxModule::Terminate();
    initialised = false;
}

QuestObjective::QuestObjective(const GW::Constants::QuestID quest_id, const wchar_t* objective_enc, const bool is_completed) : quest_id(quest_id), objective_enc(std::make_unique<GuiUtils::EncString>(objective_enc)), is_completed(is_completed) {}
