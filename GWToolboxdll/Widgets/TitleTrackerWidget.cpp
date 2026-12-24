#include "stdafx.h"

#include <GWCA/Constants/Constants.h>
#include <GWCA/Context/WorldContext.h>
#include <GWCA/GameEntities/Title.h>
#include <GWCA/GameEntities/Frame.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/PlayerMgr.h>
#include <GWCA/Managers/GameThreadMgr.h>
#include <GWCA/Managers/UIMgr.h>

#include <Widgets/TitleTrackerWidget.h>

#include "Utils/GuiUtils.h"
#include <Color.h>
#include <Defines.h>
#include <Utils/ToolboxUtils.h>
#include <Constants/EncStrings.h>
#include <Widgets/LiteWidgets.h>
#include <Timer.h>

namespace {

    TitleTrackerWidget::Settings settings;
    bool pending_title_sort_order = false;

    std::vector<GW::Constants::TitleID> title_for_bounty;
    std::unordered_map<GW::Constants::TitleID, std::pair<uint32_t, clock_t>> rank_ups;
    auto hidden_in_map = static_cast<GW::Constants::MapID>(0);
    constexpr std::array cartographer_thresholds = {600u, 700u, 800u, 900u, 950u, 1000u};

    struct TitleProgress {
        GW::Constants::TitleID title_id;
        GuiUtils::EncString title_label;
        GuiUtils::EncString tier_label;
        GuiUtils::EncString next_tier_label;
        std::unique_ptr<GuiUtils::EncString> overlay_label;
        float percent = 0.f;
        float secondary_percent = 0.f;
        uint32_t current_rank = 0;
        std::unique_ptr<GuiUtils::EncString> secondary_label;
        bool show = false;
        TitleProgress(GW::Constants::TitleID _title_id) : title_id(_title_id) {
            overlay_label = std::make_unique<GuiUtils::EncString>();
            secondary_label = std::make_unique<GuiUtils::EncString>();
            RefreshLabels();
        };
        ~TitleProgress() = default;
        void RefreshProgress();
        void RefreshLabels();
        bool IsValid() { return overlay_label && !overlay_label->encoded().empty();}
    };

    std::vector<TitleProgress*> title_progress_by_id;
    std::vector<TitleProgress*> title_progress_by_title;

    const uint32_t GetTitleMax(GW::Constants::TitleID title_id)
    {
        using namespace GW::Constants;
        switch (title_id) {
            case TitleID::Drunkard:
            case TitleID::Party:
            case TitleID::Sweets:
            case TitleID::Champion:
            case TitleID::TreasureHunter:
            case TitleID::Wisdom:
                return 10000;
            case TitleID::Survivor:
                return 1337500;
            case TitleID::KoaBD:
                return 30;
            case TitleID::Lightbringer:
            case TitleID::Sunspear:
                return 50000;
            case TitleID::Asuran:
            case TitleID::Deldrimor:
            case TitleID::Vanguard:
            case TitleID::Norn:
                return 160000;
            case TitleID::MasterOfTheNorth:
                return 1000;
            case TitleID::Codex:
            case TitleID::Gladiator:
                return 200000;
            case TitleID::Gamer:
                return 135000;
            case TitleID::Zaishen:
            case TitleID::Hero:
                return 100000;
            case TitleID::Lucky:
                return 2500000;
            case TitleID::Unlucky:
                return 500000;
            case TitleID::Kurzick:
            case TitleID::Luxon:
                return 10000000;
        }
        return 0;
    }
    float GetTitleProgressRatio(GW::Constants::TitleID title_id, GW::Title* title, bool current_tier = false)
    {
        if (!title) return 0.f;
        if (title->is_percentage_based()) {
            uint32_t capped_points = std::min(title->current_points, 1000u);
            return (float)capped_points / 1000.0f;
        }
        if (title->points_needed_next_rank == 0xFFFFFFFF) {
            return 1.f;
        }
        if (title->current_points == 0) {
            return 0.f;
        }
        uint32_t title_max_points_needed = GetTitleMax(title_id);
        if (!title_max_points_needed || current_tier) {
            title_max_points_needed = title->points_needed_next_rank;
        }
        const auto result = (float)title->current_points / (float)title_max_points_needed;
        return result < 1.f ? result : 1.f;
    }
    
    bool CompareTitleProgress(const TitleProgress* t1, const TitleProgress* t2)
    {
        const auto title_1 = GW::PlayerMgr::GetTitleTrack(t1->title_id);
        const auto title_2 = GW::PlayerMgr::GetTitleTrack(t2->title_id);

        if (!title_1 || !title_2) return false;

        bool unavailable_1 = (title_1->points_needed_next_rank == 0xFFFFFFFF);
        bool unavailable_2 = (title_2->points_needed_next_rank == 0xFFFFFFFF);

        if (unavailable_1 != unavailable_2) {
            return !unavailable_1;
        }

        float ratio_1 = GetTitleProgressRatio(t1->title_id, title_1, settings.show_overall_title_progress);
        float ratio_2 = GetTitleProgressRatio(t2->title_id, title_2, settings.show_overall_title_progress);

        if (ratio_1 != ratio_2) return ratio_1 > ratio_2;
        return t1->title_id < t2->title_id;
    }
    int TitleSortHandler(uint32_t frame_id_1, uint32_t frame_id_2)
    {
        auto GetTitleInfo = [](uint32_t frame_id, GW::Constants::TitleID* title_id_out) -> GW::Title* {
            const auto frame = GW::UI::GetFrameById(frame_id);
            if (!frame) return nullptr;
            const auto title_id = frame->child_offset_id;
            const auto w = GW::GetWorldContext();
            if (!w) return nullptr;
            if (w->titles.size() <= title_id) return nullptr;
            if (title_id_out) *title_id_out = (GW::Constants::TitleID)title_id;
            return &w->titles[title_id];
        };

        auto title_id_1 = (GW::Constants::TitleID)0;
        auto title_id_2 = (GW::Constants::TitleID)0;
        const auto title_1 = GetTitleInfo(frame_id_1, &title_id_1);
        const auto title_2 = GetTitleInfo(frame_id_2, &title_id_2);

        if (!title_1 || !title_2) return 0;

        auto update_progress = [](uint32_t frame_id, float ratio) {
            const auto progress = (GW::ProgressBar*)GW::UI::GetChildFrame(GW::UI::GetFrameById(frame_id), 2);
            if (progress) {
                progress->SetMax(1000);
                progress->SetValue(static_cast<uint32_t>(std::floor(ratio * 1000.0f)));
            }
        };
        update_progress(frame_id_1, GetTitleProgressRatio(title_id_1, title_1, settings.show_overall_title_progress));
        update_progress(frame_id_2, GetTitleProgressRatio(title_id_2, title_2, settings.show_overall_title_progress));

        TitleProgress p1(title_id_1), p2(title_id_2);
        return CompareTitleProgress(&p1, &p2) ? 1 : 0;
    }
    GW::SortHandler_pt OriginalSortHandler = 0;
    bool OverrideTitleSortOrder(bool _override = true)
    {
        const auto frame = (GW::ScrollableFrame*)GW::UI::GetChildFrame(GW::UI::GetFrameByLabel(L"Attributes"), 5, 2, 0);
        if (!frame) return false;
        if (!OriginalSortHandler) {
            OriginalSortHandler = frame->GetSortHandler();
        }
        if (_override) frame->SetSortHandler(0);
        return frame->SetSortHandler(_override ? TitleSortHandler : OriginalSortHandler);
    }

    void RefreshTitleProgress()
    {
        OverrideTitleSortOrder(settings.override_title_sort_order);
        for (auto& t : title_progress_by_id) {
            t->RefreshLabels();
            t->RefreshProgress();
        }
        std::ranges::sort(title_progress_by_id, CompareTitleProgress);
        std::ranges::sort(title_progress_by_title, [](TitleProgress* t1, TitleProgress* t2) {
            return t1->title_label.string() < t2->title_label.string();
        });
        title_for_bounty = settings.automatically_show_title_progress_for_current_map ? GW::Map::GetTitlesForMap(GW::Map::GetMapID()) : std::vector<GW::Constants::TitleID>();
    }

    void TitleProgress::RefreshProgress()
    {
        percent = GetTitleProgressRatio(title_id, GW::PlayerMgr::GetTitleTrack(title_id), settings.show_overall_title_progress);
        std::wstring str_placeholder;
        uint32_t faction_gained = 0;
        uint32_t faction_max = 0;
        const wchar_t* faction_name = nullptr;
        const auto w = GW::GetWorldContext();
        switch (title_id) {
            case GW::Constants::TitleID::Kurzick: {
                faction_gained = w->current_kurzick;
                faction_max = w->max_kurzick;
                faction_name = GW::EncStrings::Faction::Kurzick;
            } break;
            case GW::Constants::TitleID::Luxon: {
                faction_gained = w->current_luxon;
                faction_max = w->max_luxon;
                faction_name = GW::EncStrings::Faction::Luxon;
            } break;
        }
        if (faction_name) {
            secondary_percent = (float)faction_gained / (float)faction_max;
            wchar_t current_points_buf[3];
            GW::UI::UInt32ToEncStr(faction_gained, current_points_buf, _countof(current_points_buf));
            wchar_t points_needed_buf[3];
            GW::UI::UInt32ToEncStr(faction_max, points_needed_buf, _countof(points_needed_buf));
            str_placeholder = std::format(L"{}\x2\x108\x107: \x1\x2\x8101\x29C\x101{}\x102{}", faction_name, current_points_buf, points_needed_buf);
            secondary_label = std::make_unique<GuiUtils::EncString>(str_placeholder.c_str(), false);
        }

        const auto title_info = GW::PlayerMgr::GetTitleTrack(title_id);
        if (!title_info) {
            overlay_label = std::make_unique<GuiUtils::EncString>(L"\x101", false);
        }
        if (title_info && title_info->points_desc && *title_info->points_desc) {

            if (title_info->has_tiers()) {
                const auto points_needed = title_info->points_needed_next_rank == -1 ? title_info->points_needed_current_rank : title_info->points_needed_next_rank;
                wchar_t current_points_buf[3];
                GW::UI::UInt32ToEncStr(title_info->current_points, current_points_buf, _countof(current_points_buf));
                wchar_t points_needed_buf[3];
                GW::UI::UInt32ToEncStr(points_needed, points_needed_buf, _countof(points_needed_buf));
                str_placeholder = std::format(L"{}\x10a\x8101\x29C\x101{}\x102{}\x1", title_info->points_desc, current_points_buf, points_needed_buf);
            }
            else if (title_info->is_percentage_based()) {
                const auto rounded_percent = std::round(percent * 1000) / 10;
                const auto integer_part = (uint32_t)rounded_percent;
                const auto fractional_part = (uint32_t)std::round((rounded_percent - integer_part) * 10);

                wchar_t percent_buf[3];
                GW::UI::UInt32ToEncStr(integer_part, percent_buf, _countof(percent_buf));
                wchar_t decimal_buf[3];
                GW::UI::UInt32ToEncStr(fractional_part, decimal_buf, _countof(decimal_buf));

                str_placeholder = std::format(L"{}\x10a\x8101\x379\x101{}\x102{}\x1", title_info->points_desc, percent_buf, decimal_buf);
            }
            else {
                wchar_t current_points_buf[3];
                GW::UI::UInt32ToEncStr(title_info->current_points, current_points_buf, _countof(current_points_buf));
                str_placeholder = std::format(L"{}\x10a\x104\x101{}\x1", title_info->points_desc, current_points_buf);
            }
            if (!str_placeholder.empty()) {
                overlay_label = std::make_unique<GuiUtils::EncString>(str_placeholder.c_str(), false);
            }
        }

    }
    void TitleProgress::RefreshLabels()
    {
        const auto w = GW::GetWorldContext();
        if (!w) return;
        const auto title_data = GW::PlayerMgr::GetTitleData(title_id);
        if (title_data) {
            title_label.reset(title_data->name_id);

        }
        const auto title_info = GW::PlayerMgr::GetTitleTrack(title_id);
        if (!(title_info && w->title_tiers.size() > title_info->current_title_tier_index)) {
            return;
        }
        const auto& current_tier = w->title_tiers[title_info->current_title_tier_index];
        tier_label.reset(current_tier.tier_name_enc);
        current_rank = current_tier.tier_number;
        if (title_info->points_needed_next_rank != 0xFFFFFFFF &&
            w->title_tiers.size() > title_info->next_title_tier_index) {
            next_tier_label.reset(w->title_tiers[title_info->next_title_tier_index].tier_name_enc);
        } else {
            next_tier_label.reset(nullptr);
        }
    }


    GW::HookEntry OnPostUIMessage_HookEntry;

    void OnPostUIMessage(GW::HookStatus* status, GW::UI::UIMessage message_id, void* wparam, void*)
    {
        if (status->blocked) return;
        switch (message_id) {
            case GW::UI::UIMessage::kExperienceGained: {
                const auto faction_id = (uint32_t)wparam;
                if (faction_id == 1 || faction_id == 3) RefreshTitleProgress();
            } break;
            case GW::UI::UIMessage::kTitleProgressUpdated: {
                RefreshTitleProgress();
            } break;
            case GW::UI::UIMessage::kUIPositionChanged: {
                OverrideTitleSortOrder(settings.override_title_sort_order);
            } break;
        }
    }


}

float TitleTrackerWidget::GetTitleProgressRatio(GW::Constants::TitleID title_id, GW::Title* title, bool current_tier)
{
    return ::GetTitleProgressRatio(title_id, title, current_tier);
}

void TitleTrackerWidget::Initialize()
{
    ToolboxWidget::Initialize();
    SettingsRegistry::Register(this, settings);
    pending_title_sort_order = true;
    GW::GameThread::Enqueue([] {
        OverrideTitleSortOrder(settings.override_title_sort_order);
        pending_title_sort_order = false;
    });
    static constexpr GW::UI::UIMessage ui_messages[] = {GW::UI::UIMessage::kTitleProgressUpdated, GW::UI::UIMessage::kExperienceGained, GW::UI::UIMessage::kUIPositionChanged};
    for (const auto& msg : ui_messages) {
        RegisterUIMessageCallback(&OnPostUIMessage_HookEntry, msg, OnPostUIMessage, 0x8000);
    }
    for (size_t i = 0; i != (size_t)GW::Constants::TitleID::Codex; i++) {
        const auto title_id = static_cast<GW::Constants::TitleID>(i);
        if (GW::PlayerMgr::IsDeprecatedTitle(title_id)) continue;
        title_progress_by_id.push_back(new TitleProgress(title_id));
        title_progress_by_title.push_back(title_progress_by_id.back());
    }
    GW::GameThread::Enqueue(RefreshTitleProgress, true);
}
void TitleTrackerWidget::SignalTerminate()
{
    ToolboxWidget::SignalTerminate();

    for (auto t : title_progress_by_id) {
        delete t;
    }
    title_progress_by_id.clear();

    GW::UI::RemoveUIMessageCallback(&OnPostUIMessage_HookEntry);
    pending_title_sort_order = true;
    GW::GameThread::Enqueue([]() {
        OverrideTitleSortOrder(false);
        pending_title_sort_order = false;
    });
}
bool TitleTrackerWidget::CanTerminate()
{
    return !pending_title_sort_order;
}

void TitleTrackerWidget::Draw(IDirect3DDevice9*)
{
    if (!visible) {
        return;
    }
    const auto w = GW::GetWorldContext();
    if (!w) {
        return;
    }
    const auto map_id = GW::Map::GetMapID();
    if (hidden_in_map == map_id) {
        return;
    }
    hidden_in_map = static_cast<GW::Constants::MapID>(0);
    std::vector<TitleProgress*> rows;
    for (const auto p : title_progress_by_id) {
        if (p->overlay_label->encoded().empty()) continue;
        const auto title_info = GW::PlayerMgr::GetTitleTrack(p->title_id);
        if (!title_info || title_info->points_needed_next_rank == 0xFFFFFFFF || p->percent >= 1.f) continue;
        const auto in_zone = std::ranges::find(title_for_bounty, p->title_id) != title_for_bounty.end();
        if (!p->show && !in_zone) continue;
        rows.push_back(p);
    }
    if (rows.empty()) {
        return;
    }

    const auto scale = ImGui::FontScale();
    const auto& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x / 2.f, 200.f * scale}, ImGuiCond_FirstUseEver, {0.5f, 0.f});
    ImGui::SetNextWindowSize({280.f * scale, 0.f}, ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
    if (ImGui::Begin(Name(), nullptr, GetWinFlags(ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar))) {
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto font = ImGui::GetFont();
        const auto font_size = ImGui::GetFontSize();
        const auto title_font = Lite::TitleFont() ? Lite::TitleFont() : font;
        const auto line = ImGui::GetTextLineHeight();
        const auto inner_width = ImGui::GetContentRegionAvail().x;
        const auto edge = 6.f * scale;
        constexpr auto gold = IM_COL32(233, 205, 132, 255);
        constexpr auto light = IM_COL32(232, 220, 194, 255);
        constexpr auto cream = IM_COL32(255, 243, 214, 255);
        constexpr auto muted = IM_COL32(203, 191, 166, 255);
        const auto now = TIMER_INIT();
        const auto hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
        if (hovered) {
            const auto window_min = ImGui::GetWindowPos();
            const auto window_max = ImVec2(window_min.x + ImGui::GetWindowWidth(), window_min.y + ImGui::GetWindowHeight());
            draw_list->AddRectFilled(window_min, window_max, IM_COL32(10, 8, 6, 115), 6.f * scale);
            draw_list->AddRect(window_min, window_max, IM_COL32(233, 205, 132, 150), 6.f * scale);
        }

        for (size_t row_index = 0; row_index < rows.size(); row_index++) {
            const auto p = rows[row_index];
            const auto title_info = GW::PlayerMgr::GetTitleTrack(p->title_id);
            auto& [last_rank, ranked_up_at] = rank_ups[p->title_id];
            if (last_rank && p->current_rank > last_rank) {
                ranked_up_at = now;
            }
            last_rank = p->current_rank;
            const auto flashing = ranked_up_at && TIMER_DIFF(ranked_up_at) < 4000;

            auto rank = p->current_rank;
            auto max_rank = title_info->max_title_rank;
            auto floor_points = title_info->points_needed_current_rank;
            auto next_points = title_info->points_needed_next_rank;
            if (title_info->is_percentage_based()) {
                rank = static_cast<uint32_t>(std::ranges::count_if(cartographer_thresholds, [title_info](const uint32_t threshold) { return title_info->current_points >= threshold; }));
                max_rank = static_cast<uint32_t>(cartographer_thresholds.size());
                if (rank >= max_rank) continue;
                floor_points = rank > 0 ? cartographer_thresholds[rank - 1] : 0;
                next_points = cartographer_thresholds[rank];
            }
            max_rank = std::min(std::max({max_rank, rank + 1, 2u}), 20u);
            const auto gained = title_info->current_points > floor_points ? title_info->current_points - floor_points : 0u;
            const auto fraction = next_points > floor_points ? std::clamp(static_cast<float>(gained) / static_cast<float>(next_points - floor_points), 0.f, 1.f) : 0.f;
            const auto points_left = next_points > title_info->current_points ? next_points - title_info->current_points : 0u;

            if (row_index) {
                ImGui::Dummy({0.f, 8.f * scale});
            }
            const auto origin = ImGui::GetCursorScreenPos();
            const auto left_x = origin.x + edge;
            const auto right_x = origin.x + inner_width - edge;
            auto y = origin.y;

            Lite::ShadowText(draw_list, {left_x, y}, gold, ICON_FA_MEDAL);
            auto x = left_x + ImGui::CalcTextSize(ICON_FA_MEDAL).x + 5.f * scale;
            constexpr auto label = "Titre";
            draw_list->AddText(title_font, font_size, {x + 1.f, y + 1.f}, IM_COL32(0, 0, 0, 220), label);
            draw_list->AddText(title_font, font_size, {x, y}, gold, label);
            x += title_font->CalcTextSizeA(font_size, FLT_MAX, 0.f, label).x;
            const auto rank_text = std::format("rang {} / {}", rank, max_rank);
            const auto show_controls = hovered && row_index == 0;
            const auto button = line;
            const auto rank_width = show_controls ? button * 2.f + 4.f * scale : ImGui::CalcTextSize(rank_text.c_str()).x;
            if (show_controls) {
                ImGui::SetCursorScreenPos({right_x - rank_width, y});
                if (Lite::GhostSquareButton("##lock", lock_move ? ICON_FA_LOCK : ICON_FA_LOCK_OPEN, button)) {
                    lock_move = !lock_move;
                }
                Lite::Tooltip(lock_move ? "Déverrouiller pour pouvoir la déplacer" : "Verrouiller à cet endroit");
                ImGui::SetCursorScreenPos({right_x - button, y});
                if (Lite::GhostSquareButton("##hide", ICON_FA_TIMES, button)) {
                    hidden_in_map = map_id;
                }
                Lite::Tooltip("Masquer dans cette zone");
                ImGui::SetCursorScreenPos(origin);
            }
            else {
                Lite::ShadowText(draw_list, {right_x - rank_width, y}, muted, rank_text.c_str());
            }
            const auto tier_name = p->tier_label.encoded().empty() ? p->title_label.string() : p->tier_label.string();
            const auto subtitle = Lite::FitText(std::format(" · {}", tier_name).c_str(), right_x - rank_width - 8.f * scale - x);
            Lite::ShadowText(draw_list, {x, y}, light, subtitle.c_str());

            y += line + 7.f * scale;
            const auto track_left = left_x + 4.f * scale;
            const auto track_right = right_x - 4.f * scale;
            const auto step = (track_right - track_left) / static_cast<float>(max_rank - 1);
            const auto center_y = y + 4.f * scale;
            const auto thickness = std::max(2.f, 2.f * scale);
            if (flashing) {
                const auto glow = static_cast<int>(70.f * (1.f - static_cast<float>(TIMER_DIFF(ranked_up_at)) / 4000.f));
                draw_list->AddRectFilled({track_left - 10.f * scale, center_y - 9.f * scale}, {track_right + 10.f * scale, center_y + 9.f * scale}, IM_COL32(246, 221, 152, glow), 8.f * scale);
            }
            draw_list->AddLine({track_left, center_y + 1.f}, {track_right, center_y + 1.f}, IM_COL32(0, 0, 0, 150), thickness + 2.f);
            if (rank > 0) {
                const auto lit_end = track_left + step * (static_cast<float>(rank - 1) + fraction);
                draw_list->AddLine({track_left, center_y}, {track_left + step * static_cast<float>(rank - 1), center_y}, IM_COL32(201, 154, 74, 255), thickness);
                draw_list->AddLine({track_left + step * static_cast<float>(rank - 1), center_y}, {lit_end, center_y}, IM_COL32(255, 240, 191, 255), thickness);
            }
            for (uint32_t pip = 0; pip < max_rank; pip++) {
                const auto center = ImVec2(std::floor(track_left + step * static_cast<float>(pip)), center_y);
                const auto earned = pip < rank;
                const auto radius = (earned ? 5.f : 4.f) * scale;
                const ImVec2 points[] = {{center.x, center.y - radius}, {center.x + radius, center.y}, {center.x, center.y + radius}, {center.x - radius, center.y}};
                draw_list->AddConvexPolyFilled(points, 4, earned ? IM_COL32(214, 178, 110, 255) : IM_COL32(12, 10, 8, 230));
                draw_list->AddPolyline(points, 4, earned ? IM_COL32(58, 44, 23, 255) : IM_COL32(168, 128, 63, 220), ImDrawFlags_Closed, 1.f);
                if (earned) {
                    draw_list->AddLine(points[3], points[0], IM_COL32(255, 240, 191, 255));
                }
            }
            if (p->secondary_percent > 0.f) {
                const auto faction_color = p->secondary_percent >= 1.f ? IM_COL32(224, 122, 95, 255) : p->secondary_percent >= 0.7f ? IM_COL32(240, 200, 90, 255) : IM_COL32(120, 200, 110, 255);
                const auto faction_y = center_y + 7.f * scale;
                draw_list->AddRectFilled({track_left, faction_y}, {track_left + (track_right - track_left) * std::min(p->secondary_percent, 1.f), faction_y + 2.f * scale}, faction_color);
            }

            y += 14.f * scale;
            if (flashing) {
                const auto announce = Lite::FitText(std::format("Rang {} atteint · {}", rank, tier_name).c_str(), right_x - left_x);
                Lite::ShadowText(draw_list, {left_x, y}, gold, announce.c_str());
            }
            else {
                std::string left_number;
                if (title_info->is_percentage_based()) {
                    left_number = std::format("{:.1f} %", static_cast<float>(points_left) / 10.f);
                    std::ranges::replace(left_number, '.', ',');
                }
                else {
                    left_number = std::to_string(points_left);
                    for (auto i = static_cast<int>(left_number.size()) - 3; i > 0; i -= 3) {
                        left_number.insert(static_cast<size_t>(i), " ");
                    }
                }
                constexpr auto prefix = "encore ";
                const auto number_width = ImGui::CalcTextSize(left_number.c_str()).x;
                const auto prefix_width = ImGui::CalcTextSize(prefix).x;
                const auto number_x = right_x - number_width;
                Lite::ShadowText(draw_list, {number_x - prefix_width, y}, muted, prefix);
                Lite::ShadowText(draw_list, {number_x, y}, cream, left_number.c_str());
                if (!p->next_tier_label.encoded().empty()) {
                    const auto next = Lite::FitText(std::format("vers {}", p->next_tier_label.string()).c_str(), number_x - prefix_width - 8.f * scale - left_x);
                    Lite::ShadowText(draw_list, {left_x, y}, muted, next.c_str());
                }
            }
            ImGui::Dummy({inner_width, y + line - origin.y});
            if (ImGui::IsItemHovered()) {
                auto tooltip = std::format("{}\n{}", p->title_label.string(), p->overlay_label->string());
                if (!p->secondary_label->encoded().empty()) {
                    tooltip += "\n\n";
                    tooltip += p->secondary_label->string();
                }
                Lite::Tooltip(tooltip.c_str());
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
}

void TitleTrackerWidget::DrawSettingsInternal()
{
    if (ImGui::Checkbox("Override title sort order in Hero Panel", &settings.override_title_sort_order)) RefreshTitleProgress();
    if (ImGui::Checkbox("Show progress by overall title, or by current tier", &settings.show_overall_title_progress)) RefreshTitleProgress();
    ImGui::Separator();
    ImGui::TextUnformatted("Widget settings");
    ImGui::Checkbox("Hide completed titles", &settings.hide_completed_titles);
    if (ImGui::Checkbox("Automatically show title progress for current map", &settings.automatically_show_title_progress_for_current_map)) {
        RefreshTitleProgress();
    }
    ImGui::ShowHelp("e.g. when in an Asuran area, display title progress for the Asuran title track");
    ImGui::Text("Show/Hide Titles:");
    ImGui::Indent();
    ImGui::StartSpacedElements(240.f);
    for (auto p : title_progress_by_title) {
        if (!p->IsValid()) continue;
        const auto& str = p->title_label.string();
        if (str.empty()) continue;
        ImGui::NextSpacedElement();
        ImGui::Checkbox(str.c_str(), &p->show);
    }
    ImGui::Unindent();
}

void TitleTrackerWidget::SaveSettings(SettingsDoc& doc)
{
    std::vector<uint32_t> show_title_progress_widgets;
    for (auto p : title_progress_by_id) {
        if (p->show) {
            show_title_progress_widgets.push_back(std::to_underlying(p->title_id));
        }
    }
    GuiUtils::ArrayToIni(show_title_progress_widgets.data(), show_title_progress_widgets.size(), &settings.show_title_progress_widgets_str);
    ToolboxWidget::SaveSettings(doc);
    doc.SetStruct(Name(), settings);
}

void TitleTrackerWidget::LoadSettings(SettingsDoc& doc, ToolboxIni* legacy)
{
    ToolboxWidget::LoadSettings(doc, legacy);
    doc.GetStruct(Name(), settings);
    std::vector<uint32_t> show_title_progress_widgets;
    GuiUtils::IniToArray(settings.show_title_progress_widgets_str, show_title_progress_widgets);
    for (auto p : title_progress_by_id) {
        p->show = std::ranges::find(show_title_progress_widgets, std::to_underlying(p->title_id)) != show_title_progress_widgets.end();
    }
}
