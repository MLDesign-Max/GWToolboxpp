#include "stdafx.h"

#include <ImGuiAddons.h>
#include <Timer.h>
#include <Widgets/LitePcons.h>
#include <Widgets/LiteWidgets.h>
#include <Windows/PconsWindow.h>
#include <Windows/SettingsWindow.h>

using namespace Lite;

namespace {
    struct PconGroup {
        const char* label;
        std::vector<std::string_view> inis;
    };

    const std::vector<PconGroup>& PconGroups()
    {
        static const std::vector<PconGroup> groups = {
            {"Conset", {"essence", "grail", "armor"}},
            {"Bonbons", {"redrock", "bluerock", "greenrock", "apple", "corn"}},
            {"Nourriture", {"kabob", "soup", "salad", "warsupply"}},
            {"Fêtes", {"cupcake", "pie", "egg", "lunars", "scroll"}},
            {"Ville / alcool", {"city", "alcohol"}},
        };
        return groups;
    }

    void SmallCornerText(ImDrawList* draw_list, const ImVec2& corner, const ImU32 color, const std::string& text)
    {
        const auto font_size = ImGui::GetFontSize() * 0.8f;
        const auto size = ImGui::GetFont()->CalcTextSizeA(font_size, FLT_MAX, 0.f, text.c_str());
        const ImVec2 pos = {corner.x - size.x, corner.y - size.y};
        draw_list->AddText(ImGui::GetFont(), font_size, {pos.x + 1.f, pos.y + 1.f}, IM_COL32(0, 0, 0, 255), text.c_str());
        draw_list->AddText(ImGui::GetFont(), font_size, pos, color, text.c_str());
    }

    void DrawPconIcon(ImDrawList* draw_list, Pcon* pcon, const ImVec2& min, const float size, const int alpha)
    {
        const auto texture = pcon->GetTexture();
        if (texture && *texture) {
            draw_list->AddImage(*texture, min, {min.x + size, min.y + size}, {0.f, 0.f}, {1.f, 1.f}, IM_COL32(255, 255, 255, alpha));
        }
    }
}

void LitePconsWidget::DrawPconGroups(const float icon_size, const std::function<bool(const Pcon*)>& is_on, const std::function<void(Pcon*)>& toggle)
{
    const auto scale = ImGui::FontScale();
    const auto& pcons = PconsWindow::Instance().pcons;
    const auto draw_list = ImGui::GetWindowDrawList();
    std::vector<Pcon*> others;
    for (const auto pcon : pcons) {
        const auto grouped = std::ranges::any_of(PconGroups(), [pcon](const PconGroup& group) {
            return std::ranges::find(group.inis, std::string_view(pcon->ini)) != group.inis.end();
        });
        if (!pcon->chat.empty() && !grouped) {
            others.push_back(pcon);
        }
    }
    const auto draw_row = [&](const char* label, const std::vector<Pcon*>& members) {
        if (members.empty()) {
            return;
        }
        ImGui::TextColored(muted, "%s", label);
        for (size_t i = 0; i < members.size(); i++) {
            const auto pcon = members[i];
            if (i) {
                ImGui::SameLine(0.f, 6.f * scale);
            }
            const auto min = ImGui::GetCursorScreenPos();
            ImGui::PushID(pcon);
            const auto clicked = ImGui::InvisibleButton("##pick", {icon_size, icon_size});
            const auto hovered = ImGui::IsItemHovered();
            ImGui::PopID();
            const auto on = is_on(pcon);
            const ImVec2 max = {min.x + icon_size, min.y + icon_size};
            draw_list->AddRectFilled(min, max, IM_COL32(0, 0, 0, 110), 3.f * scale);
            DrawPconIcon(draw_list, pcon, min, icon_size, on || hovered ? 255 : 110);
            draw_list->AddRect(min, max, on ? IM_COL32(233, 205, 132, 230) : hovered ? IM_COL32(203, 191, 166, 160) : IM_COL32(110, 83, 40, 160), 3.f * scale, 0, on ? 1.5f : 1.f);
            if (on) {
                const auto badge = 6.f * scale;
                const ImVec2 badge_center = {max.x - badge * 0.6f, min.y + badge * 0.6f};
                draw_list->AddCircleFilled(badge_center, badge, IM_COL32(214, 176, 104, 255));
                const auto font_size = ImGui::GetFontSize() * 0.6f;
                const auto check_size = ImGui::GetFont()->CalcTextSizeA(font_size, FLT_MAX, 0.f, ICON_FA_CHECK);
                draw_list->AddText(ImGui::GetFont(), font_size, {badge_center.x - check_size.x / 2.f, badge_center.y - check_size.y / 2.f}, IM_COL32(26, 18, 8, 255), ICON_FA_CHECK);
            }
            Tooltip(pcon->chat.c_str());
            if (clicked) {
                toggle(pcon);
            }
        }
    };
    for (const auto& group : PconGroups()) {
        std::vector<Pcon*> members;
        for (const auto& ini : group.inis) {
            for (const auto pcon : pcons) {
                if (pcon->ini == ini && !pcon->chat.empty()) {
                    members.push_back(pcon);
                }
            }
        }
        draw_row(group.label, members);
    }
    draw_row("Autres", others);
}

void LitePconsWidget::ShowToast(std::string text)
{
    toast_text = std::move(text);
    toast_started = TIMER_INIT();
}

void LitePconsWidget::DrawToast() const
{
    if (toast_text.empty() || TIMER_DIFF(toast_started) > 4000) {
        return;
    }
    const auto scale = ImGui::FontScale();
    const auto& io = ImGui::GetIO();
    PushPanelStyle();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {14.f * scale, 10.f * scale});
    ImGui::SetNextWindowPos({io.DisplaySize.x / 2.f, io.DisplaySize.y - 160.f * scale}, ImGuiCond_Always, {0.5f, 1.f});
    constexpr auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize;
    if (ImGui::Begin("##lite_pcons_toast", nullptr, flags)) {
        BeginPanelFrame();
        ImGui::TextColored(gold, ICON_FA_CHECK);
        ImGui::SameLine();
        ImGui::TextUnformatted(toast_text.c_str());
        EndVeilFrame({{0.f, 204}, {1.f, 204}});
    }
    ImGui::End();
    ImGui::PopStyleVar();
    PopPanelStyle();
}

void LitePconsWidget::Draw(IDirect3DDevice9*)
{
    DrawToast();
    if (!visible) {
        return;
    }
    auto& window = PconsWindow::Instance();
    std::vector<Pcon*> shown;
    for (const auto pcon : window.pcons) {
        if (!pcon->chat.empty() && pcon->visible) {
            shown.push_back(pcon);
        }
    }
    const auto scale = ImGui::FontScale();
    const auto icon = 26.f * scale;
    const auto gap = 8.f * scale;
    const auto row_pitch = icon + 8.f * scale;
    const auto per_row = static_cast<size_t>(std::max(1, settings.icons_per_row));
    const auto rows = settings.collapsed || shown.empty() ? size_t{1} : (shown.size() + per_row - 1) / per_row;
    if (rows != last_rows) {
        last_rows = rows;
        regrow_frames = 2;
    }
    ImGui::SetNextWindowPos({60.f * scale, 260.f * scale}, ImGuiCond_FirstUseEver);
    if (regrow_frames > 0 && last_bottom_left.x >= 0.f) {
        ImGui::SetNextWindowPos(last_bottom_left, ImGuiCond_Always, {0.f, 1.f});
        regrow_frames--;
    }
    PushPanelStyle();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {8.f * scale, 6.f * scale});
    if (ImGui::Begin(Name(), nullptr, GetWinFlags(ImGuiWindowFlags_AlwaysAutoResize) & ~ImGuiWindowFlags_NoMove)) {
        BeginPanelFrame();
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto origin = ImGui::GetCursorScreenPos();
        const auto dot_column = 14.f * scale;
        const auto bottom_top = origin.y + static_cast<float>(rows - 1) * row_pitch;
        const auto enabled = window.GetEnabled();

        ImGui::SetCursorScreenPos({origin.x, bottom_top});
        if (ImGui::InvisibleButton("##global", {dot_column, icon})) {
            window.ToggleEnable();
        }
        const auto dot_hovered = ImGui::IsItemHovered();
        const ImVec2 dot_center = {origin.x + dot_column / 2.f, bottom_top + icon / 2.f};
        const auto dot_radius = 5.5f * scale;
        if (enabled) {
            draw_list->AddCircleFilled(dot_center, dot_radius + 3.f * scale, IM_COL32(233, 205, 132, dot_hovered ? 90 : 55));
            draw_list->AddCircleFilled(dot_center, dot_radius, ImGui::GetColorU32(gold));
        }
        else {
            draw_list->AddCircleFilled(dot_center, dot_radius, IM_COL32(20, 16, 12, 230));
            draw_list->AddCircle(dot_center, dot_radius, dot_hovered ? IM_COL32(233, 205, 132, 255) : IM_COL32(168, 128, 63, 200), 0, 1.5f);
        }
        Tooltip(enabled ? "Pcons allumés : clic pour tout couper" : "Pcons coupés : clic pour tout relancer");

        auto right = origin.x + dot_column;
        if (settings.collapsed) {
            const auto square = 16.f * scale;
            ImGui::SetCursorScreenPos({right + gap, bottom_top + (icon - square) / 2.f});
            if (GhostSquareButton("##expand", ICON_FA_CHEVRON_RIGHT, square)) {
                settings.collapsed = false;
            }
            Tooltip("Déplier la barre de pcons");
            right += gap + square;
        }
        else {
            const auto grid_left = origin.x + dot_column + gap;
            const auto alert = settings.alert_threshold;
            for (size_t i = 0; i < shown.size(); i++) {
                const auto pcon = shown[i];
                const auto column = i % per_row;
                const auto row = i / per_row;
                const ImVec2 min = {grid_left + static_cast<float>(column) * (icon + gap), origin.y + static_cast<float>(row) * row_pitch};
                const ImVec2 max = {min.x + icon, min.y + icon};
                ImGui::SetCursorScreenPos(min);
                ImGui::PushID(pcon);
                const auto clicked = ImGui::InvisibleButton("##pcon", {icon, icon});
                const auto hovered = ImGui::IsItemHovered();
                ImGui::PopID();
                const auto maintained = pcon->IsEnabled();
                DrawPconIcon(draw_list, pcon, min, icon, maintained ? (enabled ? 255 : 170) : 85);
                if (maintained && enabled) {
                    draw_list->AddRect({min.x - 1.f, min.y - 1.f}, {max.x + 1.f, max.y + 1.f}, IM_COL32(233, 205, 132, 210), 3.f * scale, 0, 1.f);
                }
                else if (hovered) {
                    draw_list->AddRect(min, max, IM_COL32(203, 191, 166, 160), 3.f * scale, 0, 1.f);
                }
                const auto stock_color = pcon->quantity <= 0 ? IM_COL32(230, 86, 66, 255) : pcon->quantity < alert ? IM_COL32(240, 160, 60, 255) : IM_COL32(241, 233, 216, 255);
                SmallCornerText(draw_list, {max.x + 2.f * scale, max.y + 2.f * scale}, stock_color, std::to_string(pcon->quantity));
                if (maintained) {
                    if (const auto fraction = pcon->EffectFraction(); fraction > 0.f) {
                        const auto bar_top = max.y + 3.f * scale;
                        draw_list->AddRectFilled({min.x, bar_top}, {max.x, bar_top + 2.f * scale}, IM_COL32(0, 0, 0, 140));
                        draw_list->AddRectFilled({min.x, bar_top}, {min.x + icon * fraction, bar_top + 2.f * scale}, ImGui::GetColorU32(gold));
                    }
                }
                const auto tooltip = std::format("{}\n{} en stock · clic : {}", pcon->chat, pcon->quantity, maintained ? "arrêter" : "maintenir");
                Tooltip(tooltip.c_str());
                if (clicked) {
                    pcon->Toggle();
                }
            }
            const auto columns = std::min(per_row, shown.size());
            right = grid_left + (columns ? static_cast<float>(columns) * (icon + gap) - gap : -gap);
            const auto add = 22.f * scale;
            ImGui::SetCursorScreenPos({right + gap, bottom_top + (icon - add) / 2.f});
            if (GhostSquareButton("##add", ICON_FA_PLUS, add)) {
                ImGui::OpenPopup("##lite_pcons_picker");
            }
            Tooltip("Choisir les pcons de la barre");
            right += gap + add;
            const auto square = 16.f * scale;
            ImGui::SetCursorScreenPos({right + gap, bottom_top + (icon - square) / 2.f});
            if (GhostSquareButton("##collapse", ICON_FA_MINUS, square)) {
                settings.collapsed = true;
            }
            Tooltip("Replier : garder seulement le point");
            ImGui::SameLine(0.f, 4.f * scale);
            if (GhostSquareButton("##close", ICON_FA_TIMES, square)) {
                visible = false;
            }
            Tooltip("Fermer la barre (Réglages › Pcons pour la rouvrir)");
            right += gap + square * 2.f + 4.f * scale;
        }

        ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.04f, 0.03f, 0.02f, 0.96f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.91f, 0.8f, 0.52f, 0.45f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10.f * scale, 8.f * scale});
        if (ImGui::BeginPopup("##lite_pcons_picker")) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(gold, "Pcons de la barre");
            ImGui::SameLine(0.f, 40.f * scale);
            if (GhostSquareButton("##close_picker", ICON_FA_TIMES, ImGui::GetFrameHeight() - 4.f * scale)) {
                ImGui::CloseCurrentPopup();
            }
            DrawPconGroups(26.f * scale, [](const Pcon* pcon) { return pcon->visible; }, [](Pcon* pcon) { pcon->visible = !pcon->visible; });
            GoldDivider();
            if (Chip("Ouvrir les Réglages ›", false)) {
                SettingsWindow::Instance().OpenLiteTab(4);
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);

        ImGui::SetCursorScreenPos(origin);
        ImGui::Dummy({right - origin.x, static_cast<float>(rows - 1) * row_pitch + icon + 4.f * scale});

        const auto window_pos = ImGui::GetWindowPos();
        last_bottom_left = {window_pos.x, window_pos.y + ImGui::GetWindowHeight()};
        draw_list->ChannelsSetCurrent(0);
        draw_list->PushClipRectFullScreen();
        RoundedVeil(draw_list, window_pos, {window_pos.x + ImGui::GetWindowWidth(), window_pos.y + ImGui::GetWindowHeight()}, {{0.f, 102}, {1.f, 102}}, IM_COL32(10, 8, 6, 0), true, veil_rounding, ImDrawFlags_RoundCornersAll);
        draw_list->PopClipRect();
        draw_list->ChannelsMerge();
    }
    ImGui::End();
    ImGui::PopStyleVar();
    PopPanelStyle();
}

void LitePconsWidget::LoadSettings(SettingsDoc& doc, ToolboxIni* legacy)
{
    ToolboxWidget::LoadSettings(doc, legacy);
    doc.GetStruct(Name(), settings);
}

void LitePconsWidget::SaveSettings(SettingsDoc& doc)
{
    ToolboxWidget::SaveSettings(doc);
    doc.SetStruct(Name(), settings);
}

void LitePconsWidget::DrawLiteSettings()
{
    const auto scale = ImGui::FontScale();
    auto& window = PconsWindow::Instance();
    SwitchRow("Afficher la barre de pcons", &visible, "Le point doré allume ou coupe tout, un clic sur une icône la maintient ou l'arrête");

    SectionLabel("MA BARRE DE PCONS");
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(muted, "Coche les pcons à afficher dans ta barre en jeu. Tu peux aussi le faire directement depuis la barre, avec le bouton +.");
    ImGui::PopTextWrapPos();
    DrawPconGroups(30.f * scale, [](const Pcon* pcon) { return pcon->visible; }, [](Pcon* pcon) { pcon->visible = !pcon->visible; });

    SectionLabel("FONCTIONNEMENT");
    SwitchRow("Compléter depuis le coffre", &Pcon::refill_if_below_threshold, "En avant-poste, reprend des pcons dans le coffre quand il en manque");
    SwitchRow("Couper un pcon introuvable", &Pcon::disable_when_not_found, "Arrête un pcon quand il n'y en a plus dans ton inventaire");
    auto& pcon_settings = window.settings;
    auto stop_at_end = pcon_settings.disable_cons_on_mission_completion;
    if (SwitchRow("Couper en fin de mission", &stop_at_end, "Mission, donjon ou vanquish terminé")) {
        pcon_settings.disable_cons_on_mission_completion = stop_at_end;
        pcon_settings.disable_cons_on_dungeon_completion = stop_at_end;
        pcon_settings.disable_cons_on_vanquish_completion = stop_at_end;
    }
    SwitchRow("Couper en quittant la zone", &pcon_settings.disable_pcons_on_map_change, "Tout s'arrête quand tu quittes une zone de combat");
    SwitchRow("Un réglage par personnage", &Pcon::pcons_by_character, "Chaque personnage garde ses propres pcons allumés");
    auto hide_effects = Pcon::suppress_drunk_effect && Pcon::suppress_lunar_skills;
    if (SwitchRow("Cacher l'ivresse et les lunars", &hide_effects, "Pas d'écran flou ni de messages d'ivresse, pas de compétences lunaires")) {
        Pcon::suppress_drunk_effect = hide_effects;
        Pcon::suppress_drunk_text = hide_effects;
        Pcon::suppress_drunk_emotes = hide_effects;
        Pcon::suppress_lunar_skills = hide_effects;
    }

    SectionLabel("AFFICHAGE");
    const auto slider_width = 200.f * scale;
    const auto slider_row = [&](const char* label, const char* id, int* value, const int min, const int max, const char* format) {
        const auto row_start = ImGui::GetCursorScreenPos().x;
        const auto row_width = ImGui::GetContentRegionAvail().x;
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine();
        ImGui::SetCursorScreenPos({row_start + row_width - slider_width, ImGui::GetCursorScreenPos().y});
        ImGui::SetNextItemWidth(slider_width);
        ImGui::SliderInt(id, value, min, max, format, ImGuiSliderFlags_AlwaysClamp);
    };
    slider_row("Seuil d'alerte", "##alert_threshold", &settings.alert_threshold, 1, 50, "%d restants");
    slider_row("Icônes par ligne", "##icons_per_row", &settings.icons_per_row, 3, 18, "%d");
}
