#include "stdafx.h"

#include <GWCA/Managers/GameThreadMgr.h>
#include <GWCA/Managers/ItemMgr.h>
#include <GWCA/Managers/UIMgr.h>

#include <Modules/Resources.h>
#include <Utils/TextUtils.h>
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

    IDirect3DTexture9** LiteImage(const std::string& key)
    {
        static std::unordered_map<std::string, IDirect3DTexture9**> textures;
        if (key.empty()) {
            return nullptr;
        }
        if (const auto found = textures.find(key); found != textures.end()) {
            return found->second;
        }
        const auto texture = new IDirect3DTexture9*(nullptr);
        textures[key] = texture;
        const auto folder = Resources::GetPath(L"img\\lite");
        Resources::EnsureFolderExists(folder);
        Resources::LoadTexture(texture, folder / (TextUtils::StringToWString(key) + L".png"),
                               "https://raw.githubusercontent.com/MLDesign-Max/GWToolboxpp/master/resources/lite/items/" + key + ".png");
        return texture;
    }

    std::string ItemImageKey(const std::wstring& english_name)
    {
        std::string key;
        for (const auto chr : english_name) {
            if (chr >= L'A' && chr <= L'Z') {
                key.push_back(static_cast<char>(chr - L'A' + 'a'));
            }
            else if (chr >= L'a' && chr <= L'z') {
                key.push_back(static_cast<char>(chr));
            }
        }
        if (key.ends_with('s')) {
            key.pop_back();
        }
        return key;
    }

    void DrawImage(IDirect3DTexture9** texture, const float size)
    {
        if (texture && *texture) {
            ImGui::Image(*texture, {size, size});
        }
        else {
            ImGui::Dummy({size, size});
        }
    }

    std::string FormatDayMonth(const time_t timestamp)
    {
        tm local{};
        localtime_s(&local, &timestamp);
        char buffer[16];
        strftime(buffer, sizeof(buffer), "%d/%m", &local);
        return buffer;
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
        const auto& style = ImGui::GetStyle();
        const auto square = ImGui::GetFrameHeight();
        const auto right_edge = width - style.WindowPadding.x;
        const auto mission = DailyQuests::GetZaishenMission();
        const auto hours_left = std::max<time_t>(0, mission.next_rollover - time(nullptr)) / 3600;
        DrawImage(LiteImage("goldzaishencoin"), square);
        ImGui::SameLine(0.f, 6.f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(gold, "Aujourd'hui");
        ImGui::SameLine();
        ImGui::TextColored(muted, "rotation dans %d h", static_cast<int>(hours_left));
        ImGui::SameLine(right_edge - square * 2 - 2.f);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0.f, style.FramePadding.y});
        if (ImGui::Button(collapsed ? ICON_FA_CHEVRON_DOWN "##fold" : ICON_FA_CHEVRON_UP "##fold", {square, square})) {
            collapsed = !collapsed;
        }
        Tooltip(collapsed ? "Déplier" : "Replier");
        ImGui::SameLine(0.f, 2.f);
        if (ImGui::Button(ICON_FA_TIMES "##close", {square, square})) {
            visible = false;
        }
        Tooltip("Masquer (la barre rapide le réaffiche)");
        ImGui::PopStyleVar();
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
        const auto buttons_x = right_edge - square * 2 - 4.f;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0.f, style.FramePadding.y});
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
            if (ImGui::Button(ICON_FA_FLAG "##take", {square, square})) {
                TravelWindow::Instance().Travel(quest->GetQuestGiverOutpost());
            }
            Tooltip("Aller prendre la quête");
            ImGui::SameLine(0.f, 4.f);
            PushActionButtonStyle();
            if (ImGui::Button(ICON_FA_ARROW_RIGHT "##go", {square, square})) {
                TravelWindow::Instance().TravelNearest(quest->map_id);
            }
            PopActionButtonStyle();
            Tooltip("Y aller (avant-poste le plus proche)");
            ImGui::PopID();
        }
        ImGui::PopStyleVar();

        ImGui::Separator();
        const auto nicholas_now = DailyQuests::GetNicholasTheTraveller();
        const auto nicholas = static_cast<DailyQuests::NicholasCycleData*>(nicholas_now.quest);
        if (nicholas) {
            const auto icon_size = 44.f * scale;
            DrawImage(LiteImage(ItemImageKey(nicholas->GetWikiName())), icon_size);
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
            ImGui::SameLine(right_edge - farm_width);
            ImGui::BeginGroup();
            PushActionButtonStyle();
            if (ImGui::Button("Farmer " ICON_FA_ARROW_RIGHT, {farm_width, 0.f})) {
                TravelWindow::Instance().TravelNearest(nicholas->map_id);
            }
            PopActionButtonStyle();
            if (ImGui::Button("Semaines " ICON_FA_CHEVRON_DOWN, {farm_width, 0.f})) {
                ImGui::OpenPopup("nicholas_weeks");
            }
            Tooltip("Ce que Nicholas demandera les semaines suivantes");
            ImGui::EndGroup();

            if (ImGui::BeginPopup("nicholas_weeks")) {
                ImGui::TextColored(gold, "Nicholas le Voyageur");
                ImGui::Separator();
                constexpr time_t week = 7 * 24 * 3600;
                for (int week_offset = 0; week_offset < 4; week_offset++) {
                    const auto result = DailyQuests::GetNicholasTheTraveller(time(nullptr) + week * week_offset);
                    const auto item = static_cast<DailyQuests::NicholasCycleData*>(result.quest);
                    if (!item) {
                        continue;
                    }
                    ImGui::PushID(week_offset);
                    DrawImage(LiteImage(ItemImageKey(item->GetWikiName())), 36.f * scale);
                    ImGui::SameLine();
                    ImGui::BeginGroup();
                    ImGui::TextUnformatted(item->GetQuestName());
                    const auto when = week_offset == 0
                                          ? "jusqu'au " + FormatDayMonth(result.next_rollover)
                                          : "à partir du " + FormatDayMonth(result.next_rollover - week);
                    ImGui::TextColored(muted, "%s  ·  %s", item->GetMapName(), when.c_str());
                    if (const auto collected = item->GetCollectedQuantity()) {
                        ImGui::TextColored(muted, "%u en stock", static_cast<unsigned>(collected));
                    }
                    ImGui::EndGroup();
                    ImGui::SameLine(300.f * scale);
                    PushActionButtonStyle();
                    if (ImGui::Button("Farmer " ICON_FA_ARROW_RIGHT "##farm", {80.f * scale, 0.f})) {
                        TravelWindow::Instance().TravelNearest(item->map_id);
                        ImGui::CloseCurrentPopup();
                    }
                    PopActionButtonStyle();
                    ImGui::PopID();
                    ImGui::Spacing();
                }
                ImGui::EndPopup();
            }
        }
    }
    ImGui::End();
    PopPanelStyle();
}
