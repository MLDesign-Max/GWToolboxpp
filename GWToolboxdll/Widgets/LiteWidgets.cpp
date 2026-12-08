#include "stdafx.h"

#include <GWCA/Managers/GameThreadMgr.h>
#include <GWCA/Managers/ItemMgr.h>
#include <GWCA/Managers/UIMgr.h>

#include <Modules/Resources.h>
#include <Widgets/LiteWidgets.h>
#include <Windows/ArmoryWindow.h>
#include <Windows/DailyQuestsWindow.h>
#include <Windows/RerollWindow.h>
#include <Windows/SettingsWindow.h>
#include <Windows/TravelWindow.h>

namespace {
    const ImVec4 gold = {0.914f, 0.804f, 0.518f, 1.f};
    const ImVec4 muted = {0.80f, 0.75f, 0.65f, 1.f};

    void PushPanelStyle()
    {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 4.f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {8.f, 6.f});
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.09f, 0.08f, 0.06f, 0.92f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.55f, 0.43f, 0.235f, 1.f));
    }

    void PopPanelStyle()
    {
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);
    }

    void PushActionButtonStyle()
    {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.56f, 0.20f, 0.14f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.68f, 0.25f, 0.17f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.36f, 0.10f, 0.07f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.72f, 0.53f, 0.24f, 1.f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
    }

    void PopActionButtonStyle()
    {
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(4);
    }

    void Tooltip(const char* text)
    {
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", text);
        }
    }
}

void QuickBarWidget::Draw(IDirect3DDevice9*)
{
    if (!visible) {
        return;
    }
    PushPanelStyle();
    ImGui::SetNextWindowPos({60.f, 8.f}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin(Name(), nullptr, GetWinFlags(ImGuiWindowFlags_AlwaysAutoResize) & ~ImGuiWindowFlags_NoMove)) {
        const auto button_size = 34.f * ImGui::FontScale();
        if (ImGui::Button(ICON_FA_BOX "##chest", {button_size, button_size})) {
            GW::GameThread::Enqueue([] {
                if (const auto frame = GW::UI::GetFrameByLabel(L"InvAccount")) {
                    GW::UI::DestroyUIComponent(frame);
                }
                else {
                    GW::Items::OpenXunlaiWindow();
                }
            });
        }
        Tooltip("Ouvrir / fermer le coffre Xunlai");

        ToolboxUIElement* windows[] = {&TravelWindow::Instance(), &TodayWidget::Instance(), &ArmoryWindow::Instance(), &RerollWindow::Instance(), &SettingsWindow::Instance()};
        const char* labels[] = {"Voyager", "Afficher / masquer Aujourd'hui", "Armurerie", "Changer de personnage", "Réglages"};
        for (size_t i = 0; i < _countof(windows); i++) {
            ImGui::SameLine(0.f, 3.f);
            ImGui::PushID(static_cast<int>(i));
            const auto is_open = windows[i]->visible;
            if (is_open) {
                PushActionButtonStyle();
            }
            if (ImGui::Button(windows[i]->Icon(), {button_size, button_size})) {
                windows[i]->ToggleVisible();
            }
            if (is_open) {
                PopActionButtonStyle();
            }
            Tooltip(labels[i]);
            ImGui::PopID();
        }
    }
    ImGui::End();
    PopPanelStyle();
}

void TodayWidget::Draw(IDirect3DDevice9*)
{
    if (!visible) {
        return;
    }
    PushPanelStyle();
    const auto scale = ImGui::FontScale();
    const auto width = 340.f * scale;
    ImGui::SetNextWindowPos({20.f, 300.f}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({width, 0.f}, ImGuiCond_Always);
    if (ImGui::Begin(Name(), nullptr, GetWinFlags(ImGuiWindowFlags_NoResize) & ~ImGuiWindowFlags_NoMove)) {
        const auto mission = DailyQuests::GetZaishenMission();
        const auto hours_left = std::max<time_t>(0, mission.next_rollover - time(nullptr)) / 3600;
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(gold, "Aujourd'hui");
        ImGui::SameLine();
        ImGui::TextColored(muted, "rotation dans %d h", static_cast<int>(hours_left));
        const auto header_button = 22.f * scale;
        ImGui::SameLine(width - ImGui::GetStyle().WindowPadding.x - header_button * 2 - 2.f);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
        if (ImGui::Button(collapsed ? ICON_FA_CHEVRON_DOWN "##fold" : ICON_FA_CHEVRON_UP "##fold", {header_button, 0.f})) {
            collapsed = !collapsed;
        }
        Tooltip(collapsed ? "Déplier" : "Replier");
        ImGui::SameLine(0.f, 2.f);
        if (ImGui::Button(ICON_FA_TIMES "##close", {header_button, 0.f})) {
            visible = false;
        }
        Tooltip("Masquer (la barre rapide le réaffiche)");
        ImGui::PopStyleColor();
        if (collapsed) {
            ImGui::End();
            PopPanelStyle();
            return;
        }
        ImGui::Separator();

        const std::pair<const char*, DailyQuests::DailyQuestResult> rows[] = {
            {"Mission", mission},
            {"Prime", DailyQuests::GetZaishenBounty()},
            {"Combat", DailyQuests::GetZaishenCombat()},
            {"Vanquish", DailyQuests::GetZaishenVanquish()},
        };
        const auto label_width = 72.f * scale;
        const auto button_width = 28.f * scale;
        const auto buttons_x = width - ImGui::GetStyle().WindowPadding.x - button_width * 2 - 4.f;
        for (const auto& [label, result] : rows) {
            const auto quest = result.quest;
            if (!quest) {
                continue;
            }
            ImGui::PushID(label);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(muted, "%s", label);
            ImGui::SameLine(label_width);
            ImGui::PushTextWrapPos(buttons_x - 4.f);
            ImGui::TextUnformatted(quest->GetQuestName());
            ImGui::PopTextWrapPos();
            Tooltip(quest->GetMapName());
            ImGui::SameLine(buttons_x);
            if (ImGui::Button(ICON_FA_FLAG "##take", {button_width, 0.f})) {
                TravelWindow::Instance().Travel(quest->GetQuestGiverOutpost());
            }
            Tooltip("Aller prendre la quête");
            ImGui::SameLine(0.f, 4.f);
            PushActionButtonStyle();
            if (ImGui::Button(ICON_FA_ARROW_RIGHT "##go", {button_width, 0.f})) {
                TravelWindow::Instance().TravelNearest(quest->map_id);
            }
            PopActionButtonStyle();
            Tooltip("Y aller (avant-poste le plus proche)");
            ImGui::PopID();
        }

        ImGui::Separator();
        const auto nicholas = static_cast<DailyQuests::NicholasCycleData*>(DailyQuests::GetNicholasTheTraveller().quest);
        if (nicholas) {
            const auto icon_size = 40.f * scale;
            auto item_wiki_name = nicholas->GetWikiName();
            const auto name_start = item_wiki_name.find_first_not_of(L"0123456789 ");
            if (name_start != std::wstring::npos) {
                item_wiki_name = item_wiki_name.substr(name_start);
            }
            const auto texture = Resources::GetItemImage(item_wiki_name);
            if (texture && *texture) {
                ImGui::Image(*texture, {icon_size, icon_size});
            }
            else {
                ImGui::Dummy({icon_size, icon_size});
            }
            ImGui::SameLine();
            ImGui::BeginGroup();
            ImGui::TextColored(gold, "Nicholas, cette semaine");
            ImGui::TextUnformatted(nicholas->GetQuestName());
            ImGui::TextColored(muted, "%s", nicholas->GetMapName());
            if (const auto collected = nicholas->GetCollectedQuantity()) {
                ImGui::TextColored(muted, "%u en stock", static_cast<unsigned>(collected));
            }
            ImGui::EndGroup();
            const auto farm_width = 80.f * scale;
            ImGui::SameLine(width - ImGui::GetStyle().WindowPadding.x - farm_width);
            PushActionButtonStyle();
            if (ImGui::Button("Farmer " ICON_FA_ARROW_RIGHT, {farm_width, 0.f})) {
                TravelWindow::Instance().TravelNearest(nicholas->map_id);
            }
            PopActionButtonStyle();
        }
    }
    ImGui::End();
    PopPanelStyle();
}
