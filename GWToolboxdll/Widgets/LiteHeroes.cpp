#include "stdafx.h"

#include <GWCA/Context/GameContext.h>
#include <GWCA/Context/PartyContext.h>
#include <GWCA/Context/WorldContext.h>
#include <GWCA/GameEntities/Agent.h>
#include <GWCA/GameEntities/Hero.h>
#include <GWCA/GameEntities/Party.h>
#include <GWCA/Managers/AgentMgr.h>
#include <GWCA/Managers/PartyMgr.h>

#include <ImGuiAddons.h>
#include <Modules/Resources.h>
#include <Utils/ToolboxUtils.h>
#include <Widgets/LiteHeroes.h>
#include <Widgets/Minimap/Minimap.h>
#include <Windows/SettingsWindow.h>

#include <numbers>

namespace {
    constexpr auto radar_range = 600.f;

    float ToRadians(const float degrees)
    {
        return degrees * std::numbers::pi_v<float> / 180.f;
    }

    const GW::HeroFlag* FindFlag(const GW::AgentID agent_id)
    {
        const auto world = GW::GetWorldContext();
        if (!(world && world->hero_flags.valid())) {
            return nullptr;
        }
        for (const auto& flag : world->hero_flags) {
            if (flag.agent_id == agent_id) {
                return &flag;
            }
        }
        return nullptr;
    }

    bool HeroFlagged(const GW::AgentID agent_id)
    {
        const auto flag = FindFlag(agent_id);
        return flag && (!std::isinf(flag->flag.x) || !std::isinf(flag->flag.y));
    }

    bool AllFlagged()
    {
        const auto world = GW::GetWorldContext();
        if (!world) {
            return false;
        }
        const auto& flag = world->all_flag;
        return flag.x != 0 && flag.y != 0 && (!std::isinf(flag.x) || !std::isinf(flag.y));
    }

    std::vector<GW::AgentID> PlayerHeroes()
    {
        std::vector<GW::AgentID> heroes;
        const auto game = GW::GetGameContext();
        Minimap::GetPlayerHeroes(game && game->party ? game->party->player_party : nullptr, heroes);
        return heroes;
    }

    void ClearFlags(const size_t hero_count)
    {
        for (uint32_t i = 1; i <= hero_count; i++) {
            GW::PartyMgr::UnflagHero(i);
        }
        GW::PartyMgr::UnflagAll();
    }

    float ReferenceAngle(const GW::AgentLiving* player, const bool face_target)
    {
        const auto target = face_target ? GW::Agents::GetTargetAsAgentLiving() : nullptr;
        if (target && target != player) {
            return std::atan2(target->y - player->y, target->x - player->x);
        }
        return player->rotation_angle;
    }

    void SmallText(ImDrawList* draw_list, const ImVec2& center, const ImU32 color, const char* text)
    {
        const auto font_size = ImGui::GetFontSize() * 0.85f;
        const auto size = ImGui::GetFont()->CalcTextSizeA(font_size, FLT_MAX, 0.f, text);
        const ImVec2 pos = {center.x - size.x / 2.f, center.y - size.y / 2.f};
        draw_list->AddText(ImGui::GetFont(), font_size, {pos.x + 1.f, pos.y + 1.f}, IM_COL32(0, 0, 0, 220), text);
        draw_list->AddText(ImGui::GetFont(), font_size, pos, color, text);
    }
}

void LiteHeroes::EnsureDefaults()
{
    for (auto i = settings.flag_hero.size(); i < 7; i++) {
        settings.flag_hero.push_back({static_cast<int>('1' + i), false, false, true});
    }
    if (settings.formations.empty()) {
        settings.formations = {
            {"Éventail", {VK_F1, false, false, true}, {{-35.f, 400.f}, {35.f, 400.f}, {180.f, 300.f}, {-150.f, 450.f}, {150.f, 450.f}, {-100.f, 250.f}, {100.f, 250.f}}},
            {"En ligne", {VK_F2, false, false, true}, {}},
            {"Derrière moi", {VK_F3, false, false, true}, {{180.f, 450.f}, {170.f, 450.f}, {190.f, 450.f}, {160.f, 450.f}, {200.f, 450.f}, {150.f, 450.f}, {210.f, 450.f}}},
        };
        for (const auto lateral : {0.f, -120.f, 120.f, -240.f, 240.f, -360.f, 360.f}) {
            const auto degree = 180.f - std::atan(lateral / 350.f) * 180.f / std::numbers::pi_v<float>;
            settings.formations[1].spots.push_back({degree, std::hypot(lateral, 350.f)});
        }
    }
    for (auto& formation : settings.formations) {
        formation.spots.resize(7, {180.f, 400.f});
    }
}

void LiteHeroes::LoadSettings(SettingsDoc& doc, ToolboxIni* legacy)
{
    ToolboxModule::LoadSettings(doc, legacy);
    doc.GetStruct(Name(), settings);
    EnsureDefaults();
}

void LiteHeroes::SaveSettings(SettingsDoc& doc)
{
    ToolboxModule::SaveSettings(doc);
    doc.SetStruct(Name(), settings);
}

std::vector<Lite::ShortcutEntry> LiteHeroes::ShortcutEntries()
{
    EnsureDefaults();
    std::vector<Lite::ShortcutEntry> entries = {{"Placer tout le groupe", &settings.flag_all}};
    for (size_t i = 0; i < settings.flag_hero.size(); i++) {
        entries.push_back({std::format("Placer le héros {}", i + 1), &settings.flag_hero[i]});
    }
    for (auto& formation : settings.formations) {
        entries.push_back({std::format("Formation {}", formation.name), &formation.key});
    }
    return entries;
}

bool LiteHeroes::OnShortcut(const Lite::Shortcut& pressed)
{
    if (!pressed.key || !ToolboxUtils::IsExplorable()) {
        return false;
    }
    EnsureDefaults();
    for (size_t i = 0; i < settings.formations.size(); i++) {
        if (settings.formations[i].key == pressed) {
            ApplyFormation(static_cast<int>(i));
            return true;
        }
    }
    if (settings.flag_all == pressed) {
        if (AllFlagged()) {
            GW::PartyMgr::UnflagAll();
        }
        else {
            Minimap::FlagHero(0);
        }
        return true;
    }
    const auto heroes = PlayerHeroes();
    for (size_t i = 0; i < heroes.size() && i < settings.flag_hero.size(); i++) {
        if (settings.flag_hero[i] != pressed) {
            continue;
        }
        if (HeroFlagged(heroes[i])) {
            GW::PartyMgr::UnflagHero(i + 1);
        }
        else {
            Minimap::FlagHero(i + 1);
        }
        return true;
    }
    return false;
}

void LiteHeroes::ApplyFormation(const int index)
{
    if (!ToolboxUtils::IsExplorable() || index < 0 || index >= static_cast<int>(settings.formations.size())) {
        return;
    }
    const auto heroes = PlayerHeroes();
    const auto player = GW::Agents::GetControlledCharacter();
    if (!player || heroes.empty()) {
        return;
    }
    if (applied_formation == index && std::ranges::any_of(heroes, HeroFlagged)) {
        ClearFlags(heroes.size());
        applied_formation = -1;
        return;
    }
    const auto reference = ReferenceAngle(player, settings.face_target);
    const auto& spots = settings.formations[index].spots;
    for (size_t i = 0; i < heroes.size() && i < spots.size(); i++) {
        const auto angle = reference - ToRadians(spots[i].degree);
        GW::PartyMgr::FlagHero(i + 1, GW::GamePos(player->x + spots[i].distance * std::cos(angle), player->y + spots[i].distance * std::sin(angle), 0));
    }
    applied_formation = index;
}

void LiteHeroes::CopyFlags(Formation& formation)
{
    const auto player = GW::Agents::GetControlledCharacter();
    if (!player) {
        return;
    }
    const auto reference = ReferenceAngle(player, settings.face_target);
    const auto heroes = PlayerHeroes();
    for (size_t i = 0; i < heroes.size() && i < formation.spots.size(); i++) {
        if (!HeroFlagged(heroes[i])) {
            continue;
        }
        const auto flag = FindFlag(heroes[i]);
        const auto dx = flag->flag.x - player->x;
        const auto dy = flag->flag.y - player->y;
        auto degree = (reference - std::atan2(dy, dx)) * 180.f / std::numbers::pi_v<float>;
        degree = std::remainder(degree, 360.f);
        formation.spots[i] = {degree, std::clamp(std::hypot(dx, dy), 60.f, radar_range)};
    }
}

void LiteHeroes::DrawFormationMenu()
{
    const auto scale = ImGui::FontScale();
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.04f, 0.03f, 0.02f, 0.96f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.91f, 0.8f, 0.52f, 0.45f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10.f * scale, 8.f * scale});
    if (ImGui::BeginPopup("##lite_formations")) {
        ImGui::TextColored(Lite::gold, "Poser la formation");
        const auto row_width = 230.f * scale;
        const auto row_height = 26.f * scale;
        const auto line = ImGui::GetTextLineHeight();
        const auto draw_list = ImGui::GetWindowDrawList();
        for (size_t i = 0; i < settings.formations.size(); i++) {
            const auto& formation = settings.formations[i];
            ImGui::PushID(static_cast<int>(i));
            const auto pos = ImGui::GetCursorScreenPos();
            const auto clicked = ImGui::InvisibleButton("##formation", {row_width, row_height});
            const auto hovered = ImGui::IsItemHovered();
            ImGui::PopID();
            if (hovered) {
                draw_list->AddRectFilled(pos, {pos.x + row_width, pos.y + row_height}, IM_COL32(184, 135, 62, 50), 3.f * scale);
            }
            const auto text_y = pos.y + (row_height - line) / 2.f;
            draw_list->AddText({pos.x + 6.f * scale, text_y}, hovered ? IM_COL32(255, 244, 220, 255) : IM_COL32(241, 233, 216, 255), formation.name.c_str());
            if (formation.key.key) {
                const auto key = Lite::ShortcutName(formation.key);
                draw_list->AddText({pos.x + row_width - ImGui::CalcTextSize(key.c_str()).x - 6.f * scale, text_y}, ImGui::GetColorU32(Lite::muted), key.c_str());
            }
            if (clicked) {
                ApplyFormation(static_cast<int>(i));
                ImGui::CloseCurrentPopup();
            }
        }
        Lite::GoldDivider();
        if (Lite::Chip("Modifier dans les Réglages ›", false)) {
            SettingsWindow::Instance().OpenLiteTab(1);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
}

void LiteHeroes::DrawRing(const ImVec2& center, const float radius)
{
    if (!settings.show_ring || !ToolboxUtils::IsExplorable()) {
        return;
    }
    const auto heroes = PlayerHeroes();
    if (heroes.empty()) {
        return;
    }
    EnsureDefaults();
    const auto scale = ImGui::FontScale();
    const auto bubble = 22.f * scale;
    const auto ring_radius = radius + 8.f * scale + bubble / 2.f;
    const auto count = heroes.size() + 3;
    const auto step = std::max(ToRadians(12.67f), (bubble + 5.f * scale) / ring_radius);
    const auto bottom_left = ToRadians(135.f);
    const auto first_angle = bottom_left + step * static_cast<float>(count - 1) / 2.f;
    const auto flagging = Minimap::FlaggingIndex();
    constexpr auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove;
    for (size_t i = 0; i < count; i++) {
        const auto is_formations = i == 0;
        const auto is_all = i == 1;
        const auto is_clear = i == count - 1;
        const auto hero = is_formations || is_all || is_clear ? -1 : static_cast<int>(i) - 2;
        const auto angle = first_angle - step * static_cast<float>(i);
        const ImVec2 direction = {std::cos(angle), std::sin(angle)};
        const ImVec2 middle = {center.x + direction.x * ring_radius, center.y + direction.y * ring_radius};
        const ImVec2 min = {middle.x - bubble / 2.f, middle.y - bubble / 2.f};
        ImGui::SetNextWindowPos(min);
        ImGui::SetNextWindowSize({bubble, bubble});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 0.f});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, {1.f, 1.f});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
        const auto open = ImGui::Begin(std::format("##lite_ring_{}", i).c_str(), nullptr, flags);
        ImGui::PopStyleVar(3);
        if (open) {
            ImGui::SetCursorScreenPos(min);
            const auto clicked = ImGui::InvisibleButton("##bubble", {bubble, bubble});
            const auto right_clicked = ImGui::IsItemClicked(ImGuiMouseButton_Right);
            const auto hovered = ImGui::IsItemHovered();
            const auto active = (is_all && flagging == 0) || (hero >= 0 && flagging == static_cast<uint32_t>(hero + 1));
            const auto draw_list = ImGui::GetWindowDrawList();
            draw_list->PushClipRectFullScreen();
            draw_list->AddCircleFilled(middle, bubble / 2.f, active ? IM_COL32(184, 135, 62, 220) : IM_COL32(14, 11, 8, 225));
            draw_list->AddCircle(middle, bubble / 2.f - 0.5f, active || hovered ? IM_COL32(241, 213, 142, 255) : IM_COL32(184, 135, 62, 220), 0, active ? 2.f : 1.f);
            const auto glyph_color = active ? IM_COL32(26, 18, 8, 255) : ImGui::GetColorU32(Lite::gold);
            if (is_formations) {
                constexpr std::array<ImVec2, 5> formation_dots = {{{0.f, -5.2f}, {-5.4f, -0.6f}, {5.4f, -0.6f}, {-3.f, 4.8f}, {3.f, 4.8f}}};
                for (const auto& dot : formation_dots) {
                    draw_list->AddCircleFilled({middle.x + dot.x * scale, middle.y + dot.y * scale}, 1.75f * scale, glyph_color);
                }
                Lite::Tooltip("Formations : poser tous les drapeaux d'un coup");
                if (clicked) {
                    ImGui::OpenPopup("##lite_formations");
                }
                DrawFormationMenu();
            }
            else if (is_all) {
                SmallText(draw_list, middle, glyph_color, ICON_FA_FLAG);
                Lite::Tooltip("Tout le groupe : clic, puis clique sur la minicarte\nClic droit : enlever le drapeau");
                if (clicked) {
                    Minimap::FlagHero(active ? 8 : 0);
                }
                if (right_clicked) {
                    GW::PartyMgr::UnflagAll();
                }
            }
            else if (is_clear) {
                SmallText(draw_list, middle, hovered ? IM_COL32(240, 170, 145, 255) : IM_COL32(222, 140, 112, 255), ICON_FA_TIMES);
                Lite::Tooltip("Enlever tous les drapeaux");
                if (clicked) {
                    ClearFlags(heroes.size());
                    applied_formation = -1;
                }
            }
            else {
                const auto agent = GW::Agents::GetAgentByID(heroes[hero]);
                const auto living = agent ? agent->GetAsAgentLiving() : nullptr;
                const auto icon = living ? Resources::GetProfessionIcon(static_cast<GW::Constants::Profession>(living->primary)) : nullptr;
                const auto inset = 4.f * scale;
                if (icon && *icon) {
                    draw_list->AddImage(*icon, {min.x + inset, min.y + inset}, {min.x + bubble - inset, min.y + bubble - inset});
                }
                const auto number = std::to_string(hero + 1);
                const auto placed = HeroFlagged(heroes[hero]);
                const auto label_radius = ring_radius + 17.f * scale;
                const ImVec2 label_center = {center.x + direction.x * label_radius, center.y + direction.y * label_radius};
                SmallText(draw_list, label_center, placed ? ImGui::GetColorU32(Lite::gold) : IM_COL32(232, 220, 194, 255), number.c_str());
                if (placed) {
                    SmallText(draw_list, {label_center.x + 9.f * scale, label_center.y - 1.f * scale}, ImGui::GetColorU32(Lite::gold), ICON_FA_FLAG);
                }
                const auto tooltip = std::format("Héros {} : clic, puis clique sur la minicarte\nClic droit : enlever son drapeau", hero + 1);
                Lite::Tooltip(tooltip.c_str());
                if (clicked) {
                    Minimap::FlagHero(active ? 8 : static_cast<uint32_t>(hero + 1));
                }
                if (right_clicked) {
                    GW::PartyMgr::UnflagHero(static_cast<uint32_t>(hero + 1));
                }
            }
            draw_list->PopClipRect();
        }
        ImGui::End();
    }
}

void LiteHeroes::DrawRadar(Formation& formation, const float size)
{
    const auto scale = ImGui::FontScale();
    const auto origin = ImGui::GetCursorScreenPos();
    const ImVec2 center = {origin.x + size / 2.f, origin.y + size / 2.f};
    const auto radius = size / 2.f - 2.f * scale;
    const auto pixels_per_unit = radius / radar_range;
    const auto draw_list = ImGui::GetWindowDrawList();
    draw_list->AddCircleFilled(center, radius, IM_COL32(14, 11, 8, 210));
    draw_list->AddCircle(center, radius * 0.5f, IM_COL32(184, 135, 62, 80));
    draw_list->AddLine({center.x - radius, center.y}, {center.x + radius, center.y}, IM_COL32(184, 135, 62, 45));
    draw_list->AddLine({center.x, center.y - radius}, {center.x, center.y + radius}, IM_COL32(184, 135, 62, 45));
    draw_list->AddCircle(center, radius, IM_COL32(184, 135, 62, 255), 0, 1.5f);
    SmallText(draw_list, {center.x, origin.y + 12.f * scale}, ImGui::GetColorU32(Lite::muted), "devant");
    const auto arrow = 7.f * scale;
    draw_list->AddTriangleFilled({center.x, center.y - arrow}, {center.x - arrow * 0.7f, center.y + arrow * 0.6f}, {center.x + arrow * 0.7f, center.y + arrow * 0.6f}, ImGui::GetColorU32(Lite::gold));
    const auto dot = 18.f * scale;
    for (size_t i = 0; i < formation.spots.size(); i++) {
        auto& spot = formation.spots[i];
        const auto radians = ToRadians(spot.degree);
        const ImVec2 pos = {center.x + std::sin(radians) * spot.distance * pixels_per_unit, center.y - std::cos(radians) * spot.distance * pixels_per_unit};
        ImGui::SetCursorScreenPos({pos.x - dot / 2.f, pos.y - dot / 2.f});
        ImGui::PushID(static_cast<int>(i));
        ImGui::InvisibleButton("##spot", {dot, dot});
        const auto dragging = ImGui::IsItemActive();
        const auto hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        if (dragging) {
            const auto mouse = ImGui::GetIO().MousePos;
            const auto dx = mouse.x - center.x;
            const auto dy = mouse.y - center.y;
            spot.distance = std::clamp(std::hypot(dx, dy) / pixels_per_unit, 60.f, radar_range);
            spot.degree = std::atan2(dx, -dy) * 180.f / std::numbers::pi_v<float>;
        }
        draw_list->AddCircleFilled(pos, dot / 2.f, dragging ? IM_COL32(184, 135, 62, 255) : IM_COL32(58, 47, 34, 255));
        draw_list->AddCircle(pos, dot / 2.f, hovered || dragging ? IM_COL32(241, 213, 142, 255) : IM_COL32(184, 135, 62, 220), 0, 1.f);
        SmallText(draw_list, pos, dragging ? IM_COL32(26, 18, 8, 255) : IM_COL32(241, 233, 216, 255), std::to_string(i + 1).c_str());
        Lite::Tooltip("Glisse pour placer ce héros");
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy({size, size});
}

void LiteHeroes::DrawSettings()
{
    EnsureDefaults();
    const auto scale = ImGui::FontScale();
    Lite::SectionLabel("ANNEAU AUTOUR DE LA MINICARTE");
    Lite::SwitchRow("Anneau de bulles autour de la minicarte", &settings.show_ring, "Seulement en zone de combat, une bulle par héros présent");
    Lite::SectionLabel("UNE TOUCHE PAR HÉROS");
    const auto gap = 16.f * scale;
    const auto column = (ImGui::GetContentRegionAvail().x - gap) / 2.f;
    const auto left = ImGui::GetCursorScreenPos().x;
    Lite::ShortcutRow("Tous", &settings.flag_all, column);
    for (size_t i = 0; i < settings.flag_hero.size(); i++) {
        if (i % 2 == 0) {
            ImGui::SameLine();
            ImGui::SetCursorScreenPos({left + column + gap, ImGui::GetCursorScreenPos().y});
        }
        Lite::ShortcutRow(std::format("Héros {}", i + 1).c_str(), &settings.flag_hero[i], column);
    }
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(Lite::muted, "Touche, puis clic au sol ou sur la minicarte. Rappuie pour enlever.");
    ImGui::PopTextWrapPos();

    Lite::SectionLabel("MES FORMATIONS");
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(Lite::muted, "Rappuie pour enlever les drapeaux.");
    ImGui::PopTextWrapPos();
    selected_formation = std::clamp(selected_formation, 0, static_cast<int>(settings.formations.size()) - 1);
    DrawRadar(settings.formations[selected_formation], 176.f * scale);
    ImGui::SameLine(0.f, gap);
    ImGui::BeginGroup();
    const auto list_width = ImGui::GetContentRegionAvail().x;
    const auto row_height = 30.f * scale;
    const auto key_height = 22.f * scale;
    const auto icon = 22.f * scale;
    const auto small_gap = 4.f * scale;
    const auto line = ImGui::GetTextLineHeight();
    const auto draw_list = ImGui::GetWindowDrawList();
    auto removed = -1;
    for (size_t i = 0; i < settings.formations.size(); i++) {
        auto& formation = settings.formations[i];
        const auto index = static_cast<int>(i);
        ImGui::PushID(index);
        const auto pos = ImGui::GetCursorScreenPos();
        const auto key_width = Lite::ShortcutKeyWidth(&formation.key);
        const auto name_width = list_width - key_width - icon * 2.f - small_gap * 3.f;
        const auto is_selected = selected_formation == index;
        if (is_selected) {
            draw_list->AddRectFilled(pos, {pos.x + list_width, pos.y + row_height}, IM_COL32(184, 135, 62, 45), 3.f * scale);
            draw_list->AddRectFilled(pos, {pos.x + 2.f * scale, pos.y + row_height}, ImGui::GetColorU32(Lite::gold));
        }
        if (renaming_formation == index) {
            ImGui::SetCursorScreenPos({pos.x + 6.f * scale, pos.y + (row_height - ImGui::GetFrameHeight()) / 2.f});
            ImGui::SetNextItemWidth(name_width - 6.f * scale);
            if (!ImGui::IsAnyItemActive()) {
                ImGui::SetKeyboardFocusHere();
            }
            const auto confirmed = ImGui::InputText("##rename", rename_buffer, sizeof(rename_buffer), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
            if (confirmed || ImGui::IsItemDeactivated()) {
                if (rename_buffer[0]) {
                    formation.name = rename_buffer;
                }
                renaming_formation = -1;
            }
        }
        else {
            ImGui::SetCursorScreenPos(pos);
            if (ImGui::InvisibleButton("##select", {name_width, row_height})) {
                selected_formation = index;
            }
            const auto hovered = ImGui::IsItemHovered();
            const ImVec4 clip = {pos.x, pos.y, pos.x + name_width, pos.y + row_height};
            draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize(), {pos.x + 8.f * scale, pos.y + (row_height - line) / 2.f}, is_selected ? ImGui::GetColorU32(Lite::gold) : hovered ? IM_COL32(255, 244, 220, 255) : IM_COL32(241, 233, 216, 255), formation.name.c_str(), nullptr, 0.f, &clip);
        }
        Lite::ShortcutKey(&formation.key, {pos.x + name_width + small_gap, pos.y + (row_height - key_height) / 2.f}, key_height);
        ImGui::SetCursorScreenPos({pos.x + list_width - icon * 2.f - small_gap, pos.y + (row_height - icon) / 2.f});
        if (Lite::GhostSquareButton("##rename_button", ICON_FA_PEN, icon)) {
            renaming_formation = index;
            selected_formation = index;
            snprintf(rename_buffer, sizeof(rename_buffer), "%s", formation.name.c_str());
        }
        Lite::Tooltip("Renommer");
        ImGui::SameLine(0.f, small_gap);
        if (Lite::GhostSquareButton("##delete", ICON_FA_TRASH, icon) && settings.formations.size() > 1) {
            removed = index;
        }
        Lite::Tooltip("Supprimer cette formation");
        ImGui::SetCursorScreenPos({pos.x, pos.y + row_height});
        ImGui::Dummy({list_width, 0.f});
        Lite::ShortcutConflict(&formation.key);
        ImGui::PopID();
    }
    if (removed >= 0) {
        Lite::CancelShortcutCapture();
        settings.formations.erase(settings.formations.begin() + removed);
        renaming_formation = -1;
        applied_formation = -1;
    }
    ImGui::EndGroup();
    if (Lite::Chip(ICON_FA_PLUS "  Nouvelle", false)) {
        Lite::CancelShortcutCapture();
        auto formation = settings.formations[selected_formation];
        formation.name = "Ma formation";
        formation.key = {};
        settings.formations.push_back(std::move(formation));
        selected_formation = static_cast<int>(settings.formations.size()) - 1;
        renaming_formation = selected_formation;
        snprintf(rename_buffer, sizeof(rename_buffer), "%s", "Ma formation");
    }
    Lite::Tooltip("Part de la formation choisie : glisse les héros sur le schéma, puis choisis une touche");
    ImGui::SameLine();
    const auto can_copy = ToolboxUtils::IsExplorable();
    ImGui::BeginDisabled(!can_copy);
    if (Lite::Chip(ICON_FA_COPY "  Copier mes drapeaux", false)) {
        CopyFlags(settings.formations[selected_formation]);
    }
    ImGui::EndDisabled();
    Lite::Tooltip(can_copy ? "Reprend les drapeaux posés en jeu dans la formation choisie" : "Pose tes drapeaux en zone de combat, puis copie-les ici");
    Lite::SwitchRow("Orienter vers la cible", &settings.face_target, "Sinon, la formation suit la direction où tu regardes");
}
