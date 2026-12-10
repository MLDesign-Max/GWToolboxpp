#include "stdafx.h"

#include <GWCA/Constants/Constants.h>

#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/ChatMgr.h>
#include <GWCA/Managers/PartyMgr.h>

#include <Widgets/VanquishWidget.h>
#include <Widgets/VanquishMapOverlayWidget.h>

#include <ImGuiAddons.h>
#include <Modules/Resources.h>
#include <Utils/GuiUtils.h>
#include <Utils/FontLoader.h>
#include <Widgets/LiteWidgets.h>

namespace {
    std::map<uint32_t, uint32_t> best_times;
    bool best_times_loaded = false;
    uint32_t completed_map = 0;
    uint32_t completed_ms = 0;
    uint32_t previous_best_ms = 0;

    std::string FormatDuration(const uint32_t ms)
    {
        const auto seconds = ms / 1000;
        if (seconds >= 3600) {
            return std::format("{}:{:02}:{:02}", seconds / 3600, seconds / 60 % 60, seconds % 60);
        }
        return std::format("{}:{:02}", seconds / 60, seconds % 60);
    }

    void ShadowText(ImDrawList* draw_list, ImFont* font, const float size, const ImVec2& pos, const ImU32 color, const char* text)
    {
        draw_list->AddText(font, size, {pos.x + 1.f, pos.y + 1.f}, IM_COL32(0, 0, 0, 220), text);
        draw_list->AddText(font, size, pos, color, text);
    }

    void Diamond(ImDrawList* draw_list, const ImVec2& center, const float radius)
    {
        const ImVec2 points[] = {{center.x, center.y - radius}, {center.x + radius, center.y}, {center.x, center.y + radius}, {center.x - radius, center.y}};
        draw_list->AddConvexPolyFilled(points, 4, IM_COL32(214, 178, 110, 255));
        draw_list->AddPolyline(points, 4, IM_COL32(58, 44, 23, 255), ImDrawFlags_Closed, 1.f);
        draw_list->AddLine(points[3], points[0], IM_COL32(250, 230, 170, 255));
    }
}

void VanquishWidget::Draw(IDirect3DDevice9*)
{
    if (!visible) {
        return;
    }

    const DWORD tokill = GW::Map::GetFoesToKill();
    const DWORD killed = GW::Map::GetFoesKilled();
    if (GW::Map::GetInstanceType() != GW::Constants::InstanceType::Explorable || !GW::PartyMgr::GetIsPartyInHardMode() || tokill + killed == 0) {
        return;
    }

    const auto map_id = static_cast<uint32_t>(GW::Map::GetMapID());
    const auto finished = tokill == 0;
    if (!finished) {
        completed_map = 0;
    }
    else if (completed_map != map_id) {
        completed_map = map_id;
        completed_ms = GW::Map::GetInstanceTime();
        const auto best_times_path = Resources::GetPath(L"vanquish_best_times.txt");
        if (!best_times_loaded) {
            best_times_loaded = true;
            std::ifstream file(best_times_path);
            uint32_t saved_map = 0;
            uint32_t saved_ms = 0;
            while (file >> saved_map >> saved_ms) {
                best_times[saved_map] = saved_ms;
            }
        }
        const auto found = best_times.find(map_id);
        previous_best_ms = found != best_times.end() ? found->second : 0;
        if (!previous_best_ms || completed_ms < previous_best_ms) {
            best_times[map_id] = completed_ms;
            std::ofstream file(best_times_path, std::ios::trunc);
            for (const auto& [saved_map, saved_ms] : best_times) {
                file << saved_map << ' ' << saved_ms << '\n';
            }
        }
    }

    const auto scale = ImGui::FontScale();
    const auto width = 280.f * scale;
    const auto& io = ImGui::GetIO();
    const auto ctrl_pressed = ImGui::IsKeyDown(ImGuiMod_Ctrl);
    ImGui::SetNextWindowPos({io.DisplaySize.x / 2.f, 110.f * scale}, ImGuiCond_FirstUseEver, {0.5f, 0.f});
    ImGui::SetNextWindowSize({width, 0.f}, ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
    if (ImGui::Begin(Name(), nullptr, GetWinFlags(ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar, !ctrl_pressed))) {
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto origin = ImGui::GetCursorScreenPos();
        const auto inner_width = ImGui::GetContentRegionAvail().x;
        const auto edge = 6.f * scale;
        const auto font = ImGui::GetFont();
        const auto font_size = ImGui::GetFontSize();
        const auto title_font = Lite::TitleFont() ? Lite::TitleFont() : font;
        const auto gold = IM_COL32(233, 205, 132, 255);
        const auto light = IM_COL32(232, 220, 194, 255);
        const auto muted = IM_COL32(203, 191, 166, 255);
        const auto total = killed + tokill;

        const auto left_x = origin.x + edge;
        const auto right_x = origin.x + inner_width - edge;
        auto y = origin.y;
        const auto title = "Vanquish";
        ShadowText(draw_list, title_font, font_size, {left_x, y}, gold, title);
        const auto title_width = title_font->CalcTextSizeA(font_size, FLT_MAX, 0.f, title).x;
        const auto subtitle = std::format(" · {}", finished ? std::string("Zone vaincue") : Resources::GetMapName(GW::Map::GetMapID())->string());
        const auto count_total = std::format(" / {}", total);
        const auto count_killed = std::to_string(killed);
        const auto total_width = ImGui::CalcTextSize(count_total.c_str()).x;
        const auto killed_width = ImGui::CalcTextSize(count_killed.c_str()).x;
        const auto count_x = right_x - total_width - killed_width;
        draw_list->PushClipRect({left_x, y}, {count_x - 6.f * scale, y + font_size * 2.f}, true);
        ShadowText(draw_list, font, font_size, {left_x + title_width, y}, light, subtitle.c_str());
        draw_list->PopClipRect();
        ShadowText(draw_list, font, font_size, {count_x, y}, finished ? gold : IM_COL32(241, 233, 216, 255), count_killed.c_str());
        ShadowText(draw_list, font, font_size, {count_x + killed_width, y}, finished ? gold : muted, count_total.c_str());

        y += ImGui::GetTextLineHeight() + 6.f * scale;
        const auto bar_min = ImVec2(left_x, y);
        const auto bar_max = ImVec2(right_x, y + 14.f * scale + 4.f);
        draw_list->AddRectFilled({bar_min.x, bar_min.y + 2.f}, {bar_max.x, bar_max.y + 2.f}, IM_COL32(0, 0, 0, 110), 3.f);
        draw_list->AddRectFilledMultiColor(bar_min, bar_max, IM_COL32(168, 128, 63, 255), IM_COL32(168, 128, 63, 255), IM_COL32(90, 66, 32, 255), IM_COL32(90, 66, 32, 255));
        const auto track_min = ImVec2(bar_min.x + 2.f, bar_min.y + 2.f);
        const auto track_max = ImVec2(bar_max.x - 2.f, bar_max.y - 2.f);
        draw_list->AddRectFilled(track_min, track_max, IM_COL32(12, 10, 8, 255));
        const auto ratio = total ? static_cast<float>(killed) / static_cast<float>(total) : 0.f;
        const auto fill_max = ImVec2(track_min.x + (track_max.x - track_min.x) * ratio, track_max.y);
        if (finished) {
            draw_list->AddRectFilledMultiColor(track_min, fill_max, IM_COL32(241, 213, 142, 255), IM_COL32(241, 213, 142, 255), IM_COL32(110, 83, 40, 255), IM_COL32(110, 83, 40, 255));
        }
        else {
            draw_list->AddRectFilledMultiColor(track_min, fill_max, IM_COL32(201, 87, 60, 255), IM_COL32(201, 87, 60, 255), IM_COL32(92, 26, 18, 255), IM_COL32(92, 26, 18, 255));
        }
        draw_list->AddLine(track_min, {fill_max.x, track_min.y}, IM_COL32(255, 220, 180, 90));
        for (int tick = 1; tick < 10; tick++) {
            const auto tick_x = std::floor(track_min.x + (track_max.x - track_min.x) * static_cast<float>(tick) / 10.f);
            draw_list->AddLine({tick_x - 1.f, track_min.y}, {tick_x - 1.f, track_max.y}, IM_COL32(0, 0, 0, 140));
            draw_list->AddLine({tick_x, track_min.y}, {tick_x, track_max.y}, IM_COL32(255, 232, 180, 70));
        }
        draw_list->AddRect(track_min, track_max, IM_COL32(58, 44, 23, 255));
        const auto bar_center_y = (bar_min.y + bar_max.y) / 2.f;
        Diamond(draw_list, {bar_min.x, bar_center_y}, 5.f * scale);
        Diamond(draw_list, {bar_max.x, bar_center_y}, 5.f * scale);

        y = bar_max.y + 6.f * scale;
        const auto elapsed = FormatDuration(finished ? completed_ms : GW::Map::GetInstanceTime());
        ShadowText(draw_list, font, font_size, {left_x, y}, gold, ICON_FA_CLOCK);
        ShadowText(draw_list, font, font_size, {left_x + ImGui::CalcTextSize(ICON_FA_CLOCK).x + 5.f * scale, y}, light, elapsed.c_str());
        const auto is_record = finished && (!previous_best_ms || completed_ms < previous_best_ms);
        const auto right_text = !finished ? std::format("{} %", total ? killed * 100 / total : 0)
                                : is_record ? std::string("nouveau record")
                                : std::format("meilleur {}", FormatDuration(previous_best_ms));
        ShadowText(draw_list, font, font_size, {right_x - ImGui::CalcTextSize(right_text.c_str()).x, y}, finished && !is_record ? muted : gold, right_text.c_str());

        ImGui::Dummy({inner_width, y + ImGui::GetTextLineHeight() - origin.y});

        const auto size = ImGui::GetWindowSize();
        const auto min = ImGui::GetWindowPos();
        const ImVec2 max(min.x + size.x, min.y + size.y);
        if (ctrl_pressed && ImGui::IsMouseReleased(0) && ImGui::IsMouseHoveringRect(min, max)) {
            int alive = 0, stale = 0;
            VanquishMapOverlayWidget::GetTrackedEnemyCounts(alive, stale);
            const int located = alive + stale;
            char buffer[256];
            if (located > 0) {
                snprintf(buffer, sizeof(buffer),
                         "We have vanquished %lu %s! %lu %s remaining, %d located.",
                         killed, killed == 1 ? "foe" : "foes",
                         tokill, tokill == 1 ? "foe" : "foes",
                         located);
            } else {
                snprintf(buffer, sizeof(buffer),
                         "We have vanquished %lu %s! %lu %s remaining.",
                         killed, killed == 1 ? "foe" : "foes",
                         tokill, tokill == 1 ? "foe" : "foes");
            }
            GW::Chat::SendChat('#', buffer);
        }
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
}

void VanquishWidget::DrawSettingsInternal()
{
    ImGui::Text("Visible uniquement en zone explorable, en mode difficile.");
}
