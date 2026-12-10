#include "stdafx.h"

#include <GWCA/Managers/GameThreadMgr.h>
#include <GWCA/Managers/ItemMgr.h>
#include <GWCA/Constants/Constants.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/UIMgr.h>

#include <Modules/InventoryManager.h>
#include <Modules/Resources.h>
#include <Timer.h>
#include <Utils/FontLoader.h>
#include <Utils/TextUtils.h>
#include <Utils/ToolboxUtils.h>
#include <Widgets/LiteWidgets.h>
#include <Windows/ArmoryWindow.h>
#include <Windows/DailyQuestsWindow.h>
#include <Windows/RerollWindow.h>
#include <Windows/SettingsWindow.h>
#include <Windows/TravelWindow.h>

namespace Lite {

    void PushPanelStyle()
    {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 3.f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {9.f, 7.f});
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.f, 0.f, 0.f, 0.f));
    }

    void PopPanelStyle()
    {
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(3);
    }

    void BeginPanelFrame()
    {
        const auto draw_list = ImGui::GetWindowDrawList();
        draw_list->ChannelsSplit(2);
        draw_list->ChannelsSetCurrent(1);
    }

    void EndPanelFrame(const float header_bottom)
    {
        const auto draw_list = ImGui::GetWindowDrawList();
        draw_list->ChannelsSetCurrent(0);
        draw_list->PushClipRectFullScreen();
        const auto min = ImGui::GetWindowPos();
        const auto max = ImVec2(min.x + ImGui::GetWindowWidth(), min.y + ImGui::GetWindowHeight());
        for (int i = 1; i <= 6; i++) {
            const auto spread = static_cast<float>(i);
            draw_list->AddRect({min.x - spread, min.y - spread + 4.f}, {max.x + spread, max.y + spread + 4.f}, IM_COL32(0, 0, 0, 70 - i * 10), 3.f + spread, 0, 1.f);
        }
        draw_list->AddRectFilledMultiColor(min, max, IM_COL32(48, 41, 32, 242), IM_COL32(48, 41, 32, 242), IM_COL32(15, 13, 10, 242), IM_COL32(15, 13, 10, 242));
        if (header_bottom > min.y) {
            draw_list->AddRectFilled(min, {max.x, header_bottom}, IM_COL32(0, 0, 0, 72));
            draw_list->AddLine({min.x, header_bottom}, {max.x, header_bottom}, IM_COL32(110, 83, 40, 255));
        }
        draw_list->AddLine({min.x + 2.f, min.y + 2.5f}, {max.x - 2.f, min.y + 2.5f}, IM_COL32(255, 232, 180, 56));
        draw_list->AddRect({min.x + 2.f, min.y + 2.f}, {max.x - 2.f, max.y - 2.f}, IM_COL32(0, 0, 0, 140), 2.f);
        draw_list->AddRect({min.x + 1.f, min.y + 1.f}, {max.x - 1.f, max.y - 1.f}, IM_COL32(168, 128, 63, 255), 3.f, 0, 2.f);
        draw_list->PopClipRect();
        draw_list->ChannelsMerge();
    }

    void GoldDivider()
    {
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto pos = ImGui::GetCursorScreenPos();
        const auto left = ImGui::GetWindowPos().x + 12.f;
        const auto right = ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - 12.f;
        const auto middle = (left + right) / 2.f;
        const auto clear = IM_COL32(168, 128, 63, 0);
        const auto bronze = IM_COL32(168, 128, 63, 255);
        draw_list->AddRectFilledMultiColor({left, pos.y}, {middle, pos.y + 1.f}, clear, bronze, bronze, clear);
        draw_list->AddRectFilledMultiColor({middle, pos.y}, {right, pos.y + 1.f}, bronze, clear, clear, bronze);
        ImGui::Dummy({0.f, 1.f});
    }

    ImFont* TitleFont()
    {
        static ImFont* font = nullptr;
        static bool requested = false;
        if (!requested && FontLoader::FontsLoaded()) {
            requested = true;
            const auto path = Resources::GetPath(L"Cinzel-Bold.ttf");
            Resources::EnsureFileExists(path, "https://raw.githubusercontent.com/MLDesign-Max/GWToolboxpp/master/resources/lite/fonts/Cinzel-Bold.ttf", [path](const bool success, const std::wstring&) {
                if (!success) {
                    return;
                }
                Resources::EnqueueDxTask([path](IDirect3DDevice9*) {
                    ImFontConfig cfg;
                    cfg.PixelSnapH = true;
                    font = ImGui::GetIO().Fonts->AddFontFromFileTTF(TextUtils::WStringToString(path.wstring()).c_str(), 16.f, &cfg);
                });
            });
        }
        return font;
    }

    void GoldTitle(const char* text)
    {
        const auto font = TitleFont();
        if (font) {
            ImGui::PushFont(font, 0.f);
        }
        ImGui::TextColored(gold, "%s", text);
        if (font) {
            ImGui::PopFont();
        }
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

    IDirect3DTexture9** Image(const std::string& folder, const std::string& file)
    {
        static std::unordered_map<std::string, IDirect3DTexture9**> textures;
        if (file.empty()) {
            return nullptr;
        }
        const auto id = folder + "/" + file;
        if (const auto found = textures.find(id); found != textures.end()) {
            return found->second;
        }
        const auto texture = new IDirect3DTexture9*(nullptr);
        textures[id] = texture;
        const auto local_folder = Resources::GetPath(L"img\\lite") / TextUtils::StringToWString(folder);
        Resources::EnsureFolderExists(local_folder);
        Resources::LoadTexture(texture, local_folder / TextUtils::StringToWString(file),
                               "https://raw.githubusercontent.com/MLDesign-Max/GWToolboxpp/master/resources/lite/" + id);
        return texture;
    }

    std::string LettersKey(const std::wstring& english_name)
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
        return key;
    }

    IDirect3DTexture9** ItemImage(const std::wstring& english_name)
    {
        auto key = LettersKey(english_name);
        if (key.ends_with('s')) {
            key.pop_back();
        }
        return Image("items", key.empty() ? key : key + ".png");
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

    std::string FormatMonday(const time_t timestamp)
    {
        tm local{};
        localtime_s(&local, &timestamp);
        char buffer[16];
        strftime(buffer, sizeof(buffer), "lun. %d/%m", &local);
        return buffer;
    }
}

using namespace Lite;

namespace {
    DailyQuests::NicholasCycleData* tracked_item = nullptr;
    size_t tracked_quantity = 0;
    uint32_t tracked_map = 0;
    clock_t last_check = 0;
    DailyQuests::NicholasCycleData* toast_item = nullptr;
    size_t toast_gain = 0;
    size_t toast_quantity = 0;
    clock_t toast_started = 0;
}

void TodayWidget::Update(float)
{
    if (TIMER_DIFF(last_check) < 500) {
        return;
    }
    last_check = TIMER_INIT();
    const auto instance_type = GW::Map::GetInstanceType();
    if (instance_type == GW::Constants::InstanceType::Loading || GW::Map::GetInstanceTime() < 3000) {
        return;
    }
    const auto item = static_cast<DailyQuests::NicholasCycleData*>(DailyQuests::GetNicholasTheTraveller().quest);
    if (!item) {
        return;
    }
    const size_t quantity = InventoryManager::CountItemsByName(item->enc_name.c_str());
    const auto map_id = static_cast<uint32_t>(GW::Map::GetMapID());
    const auto picked_up = item == tracked_item && map_id == tracked_map && quantity > tracked_quantity && instance_type == GW::Constants::InstanceType::Explorable;
    if (picked_up) {
        const auto toast_running = toast_item == item && TIMER_DIFF(toast_started) < 6000;
        toast_gain = (toast_running ? toast_gain : 0) + quantity - tracked_quantity;
        toast_item = item;
        toast_quantity = quantity;
        toast_started = TIMER_INIT();
    }
    tracked_item = item;
    tracked_quantity = quantity;
    tracked_map = map_id;
}

void QuickBarWidget::Draw(IDirect3DDevice9*)
{
    if (!visible) {
        return;
    }
    PushPanelStyle();
    ImGui::SetNextWindowPos({60.f, 8.f}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin(Name(), nullptr, GetWinFlags(ImGuiWindowFlags_AlwaysAutoResize) & ~ImGuiWindowFlags_NoMove)) {
        BeginPanelFrame();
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

        ToolboxUIElement* windows[] = {&TravelWindow::Instance(), &TodayWidget::Instance(), &ArmoryWindow::Instance(), &SettingsWindow::Instance()};
        const char* labels[] = {"Voyager", "Afficher / masquer Aujourd'hui", "Armurerie", "Réglages"};
        for (size_t i = 0; i < _countof(windows); i++) {
            ImGui::SameLine(0.f, 3.f);
            if (windows[i] == &SettingsWindow::Instance()) {
                auto& reroll = RerollWindow::Instance();
                const auto current_name = GW::AccountMgr::GetCurrentPlayerName();
                const auto current_char = current_name ? GW::AccountMgr::GetAvailableCharacter(current_name) : nullptr;
                const auto chip_name = current_name ? TextUtils::WStringToString(current_name) : std::string("Personnages");
                const auto icon = current_char ? Resources::GetProfessionIcon(current_char->primary()) : nullptr;
                const auto scale = ImGui::FontScale();
                const auto padding = 6.f * scale;
                const auto gap = 6.f * scale;
                const auto icon_size = button_size - 10.f * scale;
                const auto caret = reroll.visible ? ICON_FA_CARET_UP : ICON_FA_CARET_DOWN;
                const auto name_size = ImGui::CalcTextSize(chip_name.c_str());
                const auto caret_size = ImGui::CalcTextSize(caret);
                const auto chip_width = padding + (icon ? icon_size + gap : 0.f) + name_size.x + gap + caret_size.x + padding;
                const auto chip_pos = ImGui::GetCursorScreenPos();
                const auto chip_end = ImVec2(chip_pos.x + chip_width, chip_pos.y + button_size);
                if (ImGui::InvisibleButton("##character", {chip_width, button_size})) {
                    reroll.ToggleVisible();
                }
                const auto draw_list = ImGui::GetWindowDrawList();
                draw_list->AddRectFilledMultiColor(chip_pos, chip_end, IM_COL32(74, 61, 43, 255), IM_COL32(74, 61, 43, 255), IM_COL32(42, 34, 25, 255), IM_COL32(42, 34, 25, 255));
                if (ImGui::IsItemHovered()) {
                    draw_list->AddRectFilled(chip_pos, chip_end, IM_COL32(255, 232, 180, 24));
                }
                draw_list->AddRect(chip_pos, chip_end, reroll.visible ? IM_COL32(217, 179, 106, 255) : IM_COL32(110, 83, 40, 255), 3.f);
                auto x = chip_pos.x + padding;
                if (icon) {
                    const auto icon_y = chip_pos.y + (button_size - icon_size) / 2.f;
                    if (*icon) {
                        draw_list->AddImage(*icon, {x, icon_y}, {x + icon_size, icon_y + icon_size});
                    }
                    x += icon_size + gap;
                }
                draw_list->AddText({x, chip_pos.y + (button_size - name_size.y) / 2.f}, IM_COL32(241, 233, 216, 255), chip_name.c_str());
                x += name_size.x + gap;
                draw_list->AddText({x, chip_pos.y + (button_size - caret_size.y) / 2.f}, reroll.visible ? ImGui::GetColorU32(gold) : IM_COL32(203, 191, 166, 255), caret);
                Tooltip("Changer de personnage");
                character_menu_anchor = {chip_pos.x, chip_end.y + ImGui::GetStyle().WindowPadding.y + 6.f};
                ImGui::SameLine(0.f, 3.f);
            }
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
        EndPanelFrame();
    }
    ImGui::End();
    PopPanelStyle();
}

void TodayWidget::Draw(IDirect3DDevice9*)
{
    if (toast_item && TIMER_DIFF(toast_started) >= 6000) {
        toast_item = nullptr;
    }
    if (toast_item) {
        const auto toast_scale = ImGui::FontScale();
        const auto& io = ImGui::GetIO();
        const auto toast_age = static_cast<float>(TIMER_DIFF(toast_started));
        const auto appear = std::clamp(toast_age / 250.f, 0.f, 1.f);
        const auto disappear = std::clamp((6000.f - toast_age) / 300.f, 0.f, 1.f);
        const auto visibility = std::min(1.f - (1.f - appear) * (1.f - appear) * (1.f - appear), disappear);
        const auto slide = (1.f - visibility) * 40.f * toast_scale;
        PushPanelStyle();
        ImGui::SetNextWindowPos({io.DisplaySize.x - 24.f * toast_scale + slide, io.DisplaySize.y - 230.f * toast_scale}, ImGuiCond_Always, {1.f, 1.f});
        ImGui::SetNextWindowSize({320.f * toast_scale, 0.f}, ImGuiCond_Always);
        constexpr auto toast_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("##nicholas_pickup", nullptr, toast_flags)) {
            BeginPanelFrame();
            DrawImage(ItemImage(toast_item->GetWikiName()), 40.f * toast_scale);
            ImGui::SameLine();
            ImGui::BeginGroup();
            GoldTitle(std::format("Nicholas · +{}", toast_gain).c_str());
            std::string_view item_name = toast_item->GetQuestName();
            if (const auto first_letter = item_name.find_first_not_of("0123456789 "); first_letter != std::string_view::npos) {
                item_name.remove_prefix(first_letter);
            }
            ImGui::TextUnformatted(item_name.data(), item_name.data() + item_name.size());
            const size_t per_trade = toast_item->quantity;
            const auto trades = per_trade ? toast_quantity / per_trade : 0;
            const auto stock_line = trades ? std::format("{} en stock · {} échange{} prêt{} ({} par échange)", toast_quantity, trades, trades > 1 ? "s" : "", trades > 1 ? "s" : "", per_trade)
                                           : std::format("{} en stock · encore {} pour un échange", toast_quantity, per_trade - toast_quantity);
            ImGui::TextColored(muted, "%s", stock_line.c_str());
            ImGui::EndGroup();
            const auto window_pos = ImGui::GetWindowPos();
            const auto window_size = ImGui::GetWindowSize();
            const auto remaining = std::max(0.f, 1.f - toast_age / 6000.f);
            ImGui::GetWindowDrawList()->AddRectFilled({window_pos.x + 2.f, window_pos.y + window_size.y - 5.f}, {window_pos.x + 2.f + (window_size.x - 4.f) * remaining, window_pos.y + window_size.y - 2.f}, IM_COL32(217, 179, 106, 255));
            EndPanelFrame();
            for (auto& vertex : ImGui::GetWindowDrawList()->VtxBuffer) {
                const auto alpha = static_cast<float>((vertex.col >> IM_COL32_A_SHIFT) & 0xFF) * visibility;
                vertex.col = (vertex.col & ~IM_COL32_A_MASK) | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
            }
        }
        ImGui::End();
        PopPanelStyle();
    }
    if (!visible) {
        return;
    }
    PushPanelStyle();
    const auto scale = ImGui::FontScale();
    const auto width = 390.f * scale;
    ImGui::SetNextWindowPos({20.f, 300.f}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({width, 0.f}, ImGuiCond_Always);
    if (ImGui::Begin(Name(), nullptr, GetWinFlags(ImGuiWindowFlags_NoResize) & ~ImGuiWindowFlags_NoMove)) {
        BeginPanelFrame();
        const auto& style = ImGui::GetStyle();
        const auto square = ImGui::GetFrameHeight();
        const auto right_edge = width - style.WindowPadding.x;
        const auto mission = DailyQuests::GetZaishenMission();
        const auto hours_left = std::max<time_t>(0, mission.next_rollover - time(nullptr)) / 3600;
        DrawImage(Image("items", "goldzaishencoin.png"), square);
        ImGui::SameLine(0.f, 6.f);
        ImGui::AlignTextToFramePadding();
        GoldTitle("Aujourd'hui");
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
        const auto header_bottom = collapsed ? 0.f : ImGui::GetCursorScreenPos().y - style.ItemSpacing.y * 0.5f;
        if (!collapsed) {
            ImGui::Dummy({0.f, 2.f});
            const auto row_inset = 6.f * scale;
            ImGui::Indent(row_inset);
            const std::pair<const char*, DailyQuests::DailyQuestResult> rows[] = {
                {"Mission", mission},
                {"Prime", DailyQuests::GetZaishenBounty()},
                {"Combat", DailyQuests::GetZaishenCombat()},
                {"Vanquish", DailyQuests::GetZaishenVanquish()},
            };
            const auto label_width = row_inset + 72.f * scale;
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

            GoldDivider();
            const auto nicholas_now = DailyQuests::GetNicholasTheTraveller();
            const auto nicholas = static_cast<DailyQuests::NicholasCycleData*>(nicholas_now.quest);
            if (nicholas) {
                const auto icon_size = 44.f * scale;
                DrawImage(ItemImage(nicholas->GetWikiName()), icon_size);
                ImGui::SameLine();
                ImGui::BeginGroup();
                GoldTitle("Nicholas, cette semaine");
                ImGui::TextUnformatted(nicholas->GetQuestName());
                if (const auto collected = nicholas->GetCollectedQuantity()) {
                    ImGui::TextColored(muted, "%s · %u en stock", nicholas->GetMapName(), static_cast<unsigned>(collected));
                }
                else {
                    ImGui::TextColored(muted, "%s", nicholas->GetMapName());
                }
                ImGui::EndGroup();
                const auto farm_width = 80.f * scale;
                ImGui::SameLine(right_edge - farm_width);
                PushActionButtonStyle();
                if (ImGui::Button("Farmer " ICON_FA_ARROW_RIGHT, {farm_width, 0.f})) {
                    TravelWindow::Instance().TravelNearest(nicholas->map_id);
                }
                PopActionButtonStyle();

                constexpr time_t week = 7 * 24 * 3600;
                const auto next_week = DailyQuests::GetNicholasTheTraveller(time(nullptr) + week);
                if (const auto next_item = static_cast<DailyQuests::NicholasCycleData*>(next_week.quest)) {
                    const auto line_y = ImGui::GetCursorScreenPos().y + 1.f;
                    const auto window_x = ImGui::GetWindowPos().x;
                    ImGui::GetWindowDrawList()->AddLine({window_x + 2.f, line_y}, {window_x + width - 2.f, line_y}, IM_COL32(140, 110, 60, 90));
                    ImGui::Dummy({0.f, 3.f});
                    const auto row_start = ImGui::GetCursorScreenPos();
                    const auto row_icon = ImGui::GetTextLineHeight() * 1.25f;
                    const auto date = FormatMonday(nicholas_now.next_rollover);
                    const auto date_width = ImGui::CalcTextSize(date.c_str()).x;
                    const auto date_x = right_edge - row_inset - date_width;
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextColored(muted, "ENSUITE");
                    ImGui::SameLine(label_width);
                    DrawImage(ItemImage(next_item->GetWikiName()), row_icon);
                    ImGui::SameLine();
                    const auto with_map = std::format("{} · {}", next_item->GetQuestName(), next_item->GetMapName());
                    const auto text_start = ImGui::GetCursorScreenPos();
                    const auto text_end_x = ImGui::GetWindowPos().x + date_x - 10.f * scale;
                    const auto text = ImGui::CalcTextSize(with_map.c_str()).x <= text_end_x - text_start.x ? with_map.c_str() : next_item->GetQuestName();
                    ImGui::AlignTextToFramePadding();
                    ImGui::PushClipRect(text_start, {text_end_x, text_start.y + square}, true);
                    ImGui::TextUnformatted(text);
                    ImGui::PopClipRect();
                    ImGui::SameLine(date_x);
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextColored(muted, "%s", date.c_str());
                    if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(row_start, {window_x + width, ImGui::GetItemRectMax().y})) {
                        ImGui::BeginTooltip();
                        GoldTitle("Nicholas, prochaines semaines");
                        for (int week_offset = 1; week_offset <= 3; week_offset++) {
                            const auto result = DailyQuests::GetNicholasTheTraveller(time(nullptr) + week * week_offset);
                            const auto item = static_cast<DailyQuests::NicholasCycleData*>(result.quest);
                            if (!item) {
                                continue;
                            }
                            DrawImage(ItemImage(item->GetWikiName()), row_icon);
                            ImGui::SameLine();
                            ImGui::AlignTextToFramePadding();
                            ImGui::Text("%s · %s", item->GetQuestName(), item->GetMapName());
                            if (const auto collected = item->GetCollectedQuantity()) {
                                ImGui::SameLine();
                                ImGui::TextColored(muted, "(%u en stock)", static_cast<unsigned>(collected));
                            }
                            ImGui::SameLine();
                            ImGui::TextColored(muted, "%s", FormatMonday(result.next_rollover - week).c_str());
                        }
                        ImGui::EndTooltip();
                    }
                }
            }
            ImGui::Unindent(row_inset);
        }
        EndPanelFrame(header_bottom);
    }
    ImGui::End();
    PopPanelStyle();
}
