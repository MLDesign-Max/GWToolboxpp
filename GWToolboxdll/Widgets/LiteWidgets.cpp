#include "stdafx.h"

#include <GWCA/Managers/AgentMgr.h>
#include <GWCA/Managers/GameThreadMgr.h>
#include <GWCA/Managers/ItemMgr.h>
#include <GWCA/Constants/Constants.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/UIMgr.h>
#include <GWCA/Managers/ChatMgr.h>
#include <GWCA/Managers/MemoryMgr.h>

#include <Modules/InventoryManager.h>
#include <Modules/QuestModule.h>
#include <Modules/Resources.h>
#include <Modules/ToolboxSettings.h>
#include <Timer.h>
#include <Utils/FontLoader.h>
#include <Utils/TextUtils.h>
#include <Utils/ToolboxUtils.h>
#include <Defines.h>
#include <GWToolbox.h>
#include <Widgets/LiteWidgets.h>
#include <Widgets/LiteHeroes.h>
#include <Widgets/LitePcons.h>
#include <Windows/PconsWindow.h>
#include <Windows/ArmoryWindow.h>
#include <Windows/BuildsWindow.h>
#include <Windows/CompletionWindow.h>
#include <Windows/DailyQuestsWindow.h>
#include <Windows/MainWindow.h>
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
        const auto clear = IM_COL32(233, 205, 132, 0);
        const auto bright = IM_COL32(233, 205, 132, 255);
        draw_list->AddRectFilledMultiColor({left, pos.y}, {middle, pos.y + 1.f}, clear, bright, bright, clear);
        draw_list->AddRectFilledMultiColor({middle, pos.y}, {right, pos.y + 1.f}, bright, clear, clear, bright);
        ImGui::Dummy({0.f, 1.f});
    }

    void GradientRect(ImDrawList* draw_list, const ImVec2& min, const ImVec2& max, const std::initializer_list<std::pair<float, int>> alpha_stops, const ImU32 color, const bool horizontal)
    {
        const auto with_alpha = [color](const int alpha) {
            return (color & ~IM_COL32_A_MASK) | (static_cast<ImU32>(std::clamp(alpha, 0, 255)) << IM_COL32_A_SHIFT);
        };
        const std::pair<float, int>* previous = nullptr;
        for (const auto& stop : alpha_stops) {
            if (previous) {
                const auto from = with_alpha(previous->second);
                const auto to = with_alpha(stop.second);
                if (horizontal) {
                    const ImVec2 start = {min.x + (max.x - min.x) * previous->first, min.y};
                    const ImVec2 end = {min.x + (max.x - min.x) * stop.first, max.y};
                    draw_list->AddRectFilledMultiColor(start, end, from, to, to, from);
                }
                else {
                    const ImVec2 start = {min.x, min.y + (max.y - min.y) * previous->first};
                    const ImVec2 end = {max.x, min.y + (max.y - min.y) * stop.first};
                    draw_list->AddRectFilledMultiColor(start, end, from, from, to, to);
                }
            }
            previous = &stop;
        }
    }

    float StopAlpha(const std::initializer_list<std::pair<float, int>> alpha_stops, const float t)
    {
        const std::pair<float, int>* previous = nullptr;
        for (const auto& stop : alpha_stops) {
            if (t <= stop.first) {
                if (!previous || stop.first <= previous->first) {
                    return static_cast<float>(stop.second);
                }
                const auto mix = (t - previous->first) / (stop.first - previous->first);
                return static_cast<float>(previous->second) + (static_cast<float>(stop.second - previous->second)) * mix;
            }
            previous = &stop;
        }
        return previous ? static_cast<float>(previous->second) : 0.f;
    }

    void RoundedVeil(ImDrawList* draw_list, const ImVec2& min, const ImVec2& max, const std::initializer_list<std::pair<float, int>> alpha_stops, const ImU32 color, const bool horizontal, const float rounding, const ImDrawFlags corners)
    {
        const auto length = horizontal ? max.x - min.x : max.y - min.y;
        if (length <= 0.f) {
            return;
        }
        const auto cap = std::min(rounding, length / 2.f);
        const auto opaque = color | IM_COL32_A_MASK;
        const auto draw_cap = [&](const ImVec2& cap_min, const ImVec2& cap_max, const ImDrawFlags cap_corners) {
            const auto first_vertex = draw_list->VtxBuffer.Size;
            draw_list->AddRectFilled(cap_min, cap_max, opaque, cap, cap_corners ? cap_corners : ImDrawFlags_RoundCornersNone);
            for (auto i = first_vertex; i < draw_list->VtxBuffer.Size; i++) {
                auto& vertex = draw_list->VtxBuffer[i];
                const auto t = std::clamp(((horizontal ? vertex.pos.x - min.x : vertex.pos.y - min.y)) / length, 0.f, 1.f);
                const auto alpha = static_cast<float>((vertex.col >> IM_COL32_A_SHIFT) & 0xFF) * StopAlpha(alpha_stops, t) / 255.f;
                vertex.col = (vertex.col & ~IM_COL32_A_MASK) | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
            }
        };
        const auto with_alpha = [color](const float alpha) {
            return (color & ~IM_COL32_A_MASK) | (static_cast<ImU32>(std::clamp(alpha, 0.f, 255.f)) << IM_COL32_A_SHIFT);
        };
        if (horizontal) {
            draw_cap(min, {min.x + cap, max.y}, corners & ImDrawFlags_RoundCornersLeft);
            draw_cap({max.x - cap, min.y}, max, corners & ImDrawFlags_RoundCornersRight);
        }
        else {
            draw_cap(min, {max.x, min.y + cap}, corners & ImDrawFlags_RoundCornersTop);
            draw_cap({min.x, max.y - cap}, max, corners & ImDrawFlags_RoundCornersBottom);
        }
        const auto start = cap / length;
        const auto end = 1.f - cap / length;
        std::vector<float> cuts = {start};
        for (const auto& stop : alpha_stops) {
            if (stop.first > start && stop.first < end) {
                cuts.push_back(stop.first);
            }
        }
        cuts.push_back(end);
        for (size_t i = 1; i < cuts.size(); i++) {
            const auto from = with_alpha(StopAlpha(alpha_stops, cuts[i - 1]));
            const auto to = with_alpha(StopAlpha(alpha_stops, cuts[i]));
            if (horizontal) {
                draw_list->AddRectFilledMultiColor({min.x + length * cuts[i - 1], min.y}, {min.x + length * cuts[i], max.y}, from, to, to, from);
            }
            else {
                draw_list->AddRectFilledMultiColor({min.x, min.y + length * cuts[i - 1]}, {max.x, min.y + length * cuts[i]}, from, from, to, to);
            }
        }
    }

    void EndVeilFrame(const std::initializer_list<std::pair<float, int>> alpha_stops)
    {
        const auto draw_list = ImGui::GetWindowDrawList();
        draw_list->ChannelsSetCurrent(0);
        draw_list->PushClipRectFullScreen();
        const auto min = ImGui::GetWindowPos();
        const auto max = ImVec2(min.x + ImGui::GetWindowWidth(), min.y + ImGui::GetWindowHeight());
        RoundedVeil(draw_list, min, max, alpha_stops, IM_COL32(10, 8, 6, 0), true, veil_rounding, ImDrawFlags_RoundCornersAll);
        draw_list->PopClipRect();
        draw_list->ChannelsMerge();
    }

    bool GameSquareButton(const char* id, const char* icon, const bool red, const float size)
    {
        const auto pos = ImGui::GetCursorScreenPos();
        const auto end = ImVec2(pos.x + size, pos.y + size);
        const auto clicked = ImGui::InvisibleButton(id, {size, size});
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto top = red ? IM_COL32(184, 64, 42, 255) : IM_COL32(90, 74, 51, 255);
        const auto bottom = red ? IM_COL32(122, 32, 20, 255) : IM_COL32(44, 35, 24, 255);
        draw_list->AddRectFilled({pos.x + 1.f, pos.y + 2.f}, {end.x + 1.f, end.y + 2.f}, IM_COL32(0, 0, 0, 120), 3.f);
        draw_list->AddRectFilledMultiColor(pos, end, top, top, bottom, bottom);
        if (ImGui::IsItemActive()) {
            draw_list->AddRectFilled(pos, end, IM_COL32(0, 0, 0, 60));
        }
        else if (ImGui::IsItemHovered()) {
            draw_list->AddRectFilled(pos, end, IM_COL32(255, 232, 180, 30));
        }
        draw_list->AddLine({pos.x + 1.f, pos.y + 1.f}, {end.x - 1.f, pos.y + 1.f}, IM_COL32(255, 220, 180, 64));
        draw_list->AddRect(pos, end, red ? IM_COL32(217, 179, 106, 255) : IM_COL32(140, 110, 60, 255), 3.f);
        const auto icon_size = ImGui::CalcTextSize(icon);
        draw_list->AddText({pos.x + (size - icon_size.x) / 2.f, pos.y + (size - icon_size.y) / 2.f}, red ? IM_COL32(255, 244, 220, 255) : IM_COL32(241, 226, 189, 255), icon);
        return clicked;
    }

    bool GhostSquareButton(const char* id, const char* icon, const float size)
    {
        const auto pos = ImGui::GetCursorScreenPos();
        const auto end = ImVec2(pos.x + size, pos.y + size);
        const auto clicked = ImGui::InvisibleButton(id, {size, size});
        const auto hovered = ImGui::IsItemHovered();
        const auto draw_list = ImGui::GetWindowDrawList();
        draw_list->AddRectFilled(pos, end, hovered ? IM_COL32(40, 33, 25, 200) : IM_COL32(0, 0, 0, 128), 2.f);
        draw_list->AddRect(pos, end, hovered ? IM_COL32(233, 205, 132, 200) : IM_COL32(203, 191, 166, 115), 2.f);
        const auto icon_size = ImGui::CalcTextSize(icon);
        draw_list->AddText({pos.x + (size - icon_size.x) / 2.f, pos.y + (size - icon_size.y) / 2.f}, IM_COL32(232, 220, 194, 255), icon);
        return clicked;
    }

    bool PinButton(const char* id, const bool pinned, const float size)
    {
        const auto pos = ImGui::GetCursorScreenPos();
        const auto end = ImVec2(pos.x + size, pos.y + size);
        const auto clicked = ImGui::InvisibleButton(id, {size, size});
        const auto hovered = ImGui::IsItemHovered();
        const auto draw_list = ImGui::GetWindowDrawList();
        draw_list->AddRectFilled(pos, end, pinned ? IM_COL32(233, 205, 132, 46) : hovered ? IM_COL32(40, 33, 25, 200) : IM_COL32(0, 0, 0, 128), 2.f);
        draw_list->AddRect(pos, end, pinned || hovered ? IM_COL32(233, 205, 132, 200) : IM_COL32(203, 191, 166, 115), 2.f);
        const auto icon_size = ImGui::CalcTextSize(ICON_FA_THUMBTACK);
        draw_list->AddText({pos.x + (size - icon_size.x) / 2.f, pos.y + (size - icon_size.y) / 2.f}, pinned ? IM_COL32(233, 205, 132, 255) : IM_COL32(203, 191, 166, hovered ? 230 : 120), ICON_FA_THUMBTACK);
        return clicked;
    }

    void FadedImage(ImDrawList* draw_list, IDirect3DTexture9* texture, const ImVec2& min, const ImVec2& max, const int alpha, const float rounding)
    {
        D3DSURFACE_DESC desc{};
        if (!texture || FAILED(texture->GetLevelDesc(0, &desc)) || !desc.Height || max.x <= min.x || max.y <= min.y) {
            return;
        }
        const auto size = ImVec2(max.x - min.x, max.y - min.y);
        const auto target_ratio = size.x / size.y;
        const auto texture_ratio = static_cast<float>(desc.Width) / static_cast<float>(desc.Height);
        ImVec2 uv0 = {0.f, 0.f};
        ImVec2 uv1 = {1.f, 1.f};
        if (texture_ratio > target_ratio) {
            uv0.x = (1.f - target_ratio / texture_ratio) / 2.f;
            uv1.x = 1.f - uv0.x;
        }
        else {
            uv0.y = (1.f - texture_ratio / target_ratio) / 2.f;
            uv1.y = 1.f - uv0.y;
        }
        constexpr auto fade_end = 0.7f;
        const auto split_x = min.x + size.x * fade_end;
        const auto split_u = uv0.x + (uv1.x - uv0.x) * fade_end;
        const auto first_vertex = draw_list->VtxBuffer.Size;
        draw_list->AddImage(texture, min, {split_x, max.y}, uv0, {split_u, uv1.y});
        const auto list_flags = draw_list->Flags;
        draw_list->Flags &= ~ImDrawListFlags_AntiAliasedFill;
        draw_list->AddImageRounded(texture, {split_x, min.y}, max, {split_u, uv0.y}, uv1, IM_COL32_WHITE, rounding, ImDrawFlags_RoundCornersRight);
        draw_list->Flags = list_flags;
        for (auto i = first_vertex; i < draw_list->VtxBuffer.Size; i++) {
            auto& vertex = draw_list->VtxBuffer[i];
            const auto t = std::clamp((vertex.pos.x - min.x) / (split_x - min.x), 0.f, 1.f);
            const auto source_alpha = static_cast<float>((vertex.col & IM_COL32_A_MASK) >> IM_COL32_A_SHIFT) / 255.f;
            vertex.col = (vertex.col & ~IM_COL32_A_MASK) | (static_cast<ImU32>(static_cast<float>(alpha) * t * source_alpha) << IM_COL32_A_SHIFT);
        }
    }

    void SectionLabel(const char* text)
    {
        ImGui::Dummy({0.f, 4.f * ImGui::FontScale()});
        ImGui::TextColored(muted, "%s", text);
    }

    ImVec2 SwitchSize()
    {
        const auto scale = ImGui::FontScale();
        return {28.f * scale, 15.f * scale};
    }

    void DrawSwitch(ImDrawList* draw_list, const ImVec2& min, const bool on)
    {
        const auto scale = ImGui::FontScale();
        const auto track = SwitchSize();
        const auto max = ImVec2(min.x + track.x, min.y + track.y);
        const auto rounding = track.y / 2.f;
        draw_list->AddRectFilled(min, max, on ? IM_COL32(214, 176, 104, 255) : IM_COL32(0, 0, 0, 128), rounding);
        draw_list->AddRect(min, max, on ? IM_COL32(233, 205, 132, 255) : IM_COL32(168, 128, 63, 153), rounding, 0, 1.f);
        const auto knob_radius = 5.f * scale;
        const auto knob_x = on ? max.x - 2.f * scale - knob_radius : min.x + 2.f * scale + knob_radius;
        draw_list->AddCircleFilled({knob_x, min.y + track.y / 2.f}, knob_radius, on ? IM_COL32(26, 18, 8, 255) : IM_COL32(140, 126, 102, 255));
    }

    bool SwitchRow(const char* label, bool* value, const char* help, const float row_width)
    {
        const auto scale = ImGui::FontScale();
        const auto width = row_width > 0.f ? row_width : ImGui::GetContentRegionAvail().x;
        const auto line = ImGui::GetTextLineHeight();
        const auto text_height = help ? line * 2.f + 2.f * scale : line;
        const auto height = std::max(28.f * scale, text_height + 6.f * scale);
        const auto pos = ImGui::GetCursorScreenPos();
        ImGui::PushID(label);
        const auto clicked = ImGui::InvisibleButton("##switch", {width, height});
        const auto hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        if (clicked) {
            *value = !*value;
        }
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto track = SwitchSize();
        const auto track_min = ImVec2(pos.x + width - track.x - 2.f * scale, pos.y + (height - track.y) / 2.f);
        const auto text_top = pos.y + (height - text_height) / 2.f;
        const ImVec4 clip = {pos.x, pos.y, track_min.x - 8.f * scale, pos.y + height};
        draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize(), {pos.x, text_top}, hovered ? IM_COL32(255, 244, 220, 255) : IM_COL32(241, 233, 216, 255), label, nullptr, 0.f, &clip);
        if (help) {
            draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.88f, {pos.x, text_top + line + 2.f * scale}, ImGui::GetColorU32(muted), help, nullptr, 0.f, &clip);
        }
        DrawSwitch(draw_list, track_min, *value);
        return clicked;
    }

    bool Chip(const char* label, const bool on)
    {
        const auto scale = ImGui::FontScale();
        const auto text_size = ImGui::CalcTextSize(label, nullptr, true);
        const auto size = ImVec2(text_size.x + 20.f * scale, 22.f * scale);
        const auto pos = ImGui::GetCursorScreenPos();
        const auto clicked = ImGui::InvisibleButton(label, size);
        const auto hovered = ImGui::IsItemHovered();
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto end = ImVec2(pos.x + size.x, pos.y + size.y);
        const auto rounding = size.y / 2.f;
        if (on) {
            draw_list->AddRectFilled(pos, end, IM_COL32(214, 176, 104, 255), rounding);
        }
        draw_list->AddRect(pos, end, on || hovered ? IM_COL32(233, 205, 132, 255) : IM_COL32(168, 128, 63, 200), rounding, 0, 1.f);
        draw_list->AddText({pos.x + 10.f * scale, pos.y + (size.y - text_size.y) / 2.f}, on ? IM_COL32(26, 18, 8, 255) : IM_COL32(241, 233, 216, 255), label, ImGui::FindRenderedTextEnd(label));
        return clicked;
    }

    void ShadowText(ImDrawList* draw_list, const ImVec2& pos, const ImU32 color, const char* text, const char* text_end)
    {
        draw_list->AddText({pos.x + 1.f, pos.y + 1.f}, IM_COL32(0, 0, 0, 220), text, text_end);
        draw_list->AddText(pos, color, text, text_end);
    }

    void Countdown(ImDrawList* draw_list, const ImVec2& icon_min, const ImVec2& icon_max, const ImU32 color, const char* text, const float bottom_margin)
    {
        const auto font = ImGui::GetFont();
        const auto icon_width = icon_max.x - icon_min.x;
        const auto edge = std::min(icon_width, icon_max.y - icon_min.y);
        const auto pad = std::max(2.f, edge / 20.f);
        const auto centered = ToolboxSettings::center_countdowns;
        const auto max_text_width = centered ? icon_width - 2.f * pad : icon_width - 4.f * pad;
        auto font_size = std::max(11.f, edge * (centered ? 0.52f : 0.3f));
        auto text_size = font->CalcTextSizeA(font_size, FLT_MAX, 0.f, text);
        if (text_size.x > max_text_width) {
            font_size *= max_text_width / text_size.x;
            text_size = font->CalcTextSizeA(font_size, FLT_MAX, 0.f, text);
        }
        if (centered) {
            const auto pos = ImVec2(std::round((icon_min.x + icon_max.x - text_size.x) / 2.f), std::round((icon_min.y + icon_max.y - bottom_margin - text_size.y) / 2.f));
            for (const auto x : {-1.f, 0.f, 1.f}) {
                for (const auto y : {-1.f, 0.f, 1.f}) {
                    draw_list->AddText(font, font_size, {pos.x + x, pos.y + y}, IM_COL32_BLACK, text);
                }
            }
            draw_list->AddText(font, font_size, pos, color, text);
            return;
        }
        const auto badge_max = ImVec2(icon_max.x - pad, icon_max.y - pad - bottom_margin);
        const auto badge_min = ImVec2(badge_max.x - text_size.x - 2.f * pad, badge_max.y - text_size.y);
        draw_list->AddRectFilled(badge_min, badge_max, IM_COL32(8, 6, 4, 218), 2.f);
        draw_list->AddText(font, font_size, {badge_min.x + pad, badge_min.y}, color, text);
    }

    std::string FitText(const char* text, const float max_width)
    {
        std::string fitted = text;
        if (ImGui::CalcTextSize(text).x <= max_width) {
            return fitted;
        }
        constexpr auto ellipsis = "…";
        while (!fitted.empty() && ImGui::CalcTextSize((fitted + ellipsis).c_str()).x > max_width) {
            unsigned char removed;
            do {
                removed = static_cast<unsigned char>(fitted.back());
                fitted.pop_back();
            } while (!fitted.empty() && (removed & 0xC0) == 0x80);
        }
        return fitted + ellipsis;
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

    constexpr auto gifts_per_week = DailyQuests::NICHOLAS_TRADES_PER_ROTATION;

    size_t GiftsCovered(const DailyQuests::NicholasCycleData* item, const size_t stock)
    {
        return item && item->quantity ? std::min<size_t>(stock / item->quantity, gifts_per_week) : 0;
    }

    void GiftPips(const size_t gifts, const float scale)
    {
        const auto pip = 7.f * scale;
        const auto gap = 3.f * scale;
        const auto pos = ImGui::GetCursorScreenPos();
        const auto line = ImGui::GetTextLineHeight();
        const auto draw_list = ImGui::GetWindowDrawList();
        for (size_t i = 0; i < gifts_per_week; i++) {
            const auto center = ImVec2(pos.x + pip / 2.f + static_cast<float>(i) * (pip + gap), pos.y + line / 2.f);
            draw_list->AddCircleFilled(center, pip / 2.f, i < gifts ? IM_COL32(233, 205, 132, 255) : IM_COL32(0, 0, 0, 128));
            draw_list->AddCircle(center, pip / 2.f - 0.5f, IM_COL32(233, 205, 132, 140), 0, 1.f);
        }
        ImGui::Dummy({pip * static_cast<float>(gifts_per_week) + gap * static_cast<float>(gifts_per_week - 1), line});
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

namespace {
    void ToggleChest()
    {
        GW::GameThread::Enqueue([] {
            if (const auto frame = GW::UI::GetFrameByLabel(L"InvAccount")) {
                GW::UI::DestroyUIComponent(frame);
            }
            else {
                GW::Items::OpenXunlaiWindow();
            }
        });
    }
}

namespace Lite {
    namespace {
        Shortcut* capturing_shortcut = nullptr;
        struct ShortcutClash {
            Shortcut* target = nullptr;
            Shortcut combination;
            Shortcut* holder = nullptr;
            std::string holder_label;
        };
        ShortcutClash clash;

        bool IsModifierKey(const WPARAM key)
        {
            return key == VK_CONTROL || key == VK_SHIFT || key == VK_MENU || key == VK_LCONTROL || key == VK_RCONTROL || key == VK_LSHIFT || key == VK_RSHIFT || key == VK_LMENU || key == VK_RMENU || key == VK_LWIN || key == VK_RWIN;
        }

        std::vector<ShortcutEntry> AllShortcuts()
        {
            auto entries = QuickBarWidget::Instance().ShortcutEntries();
            for (auto& entry : LiteHeroes::Instance().ShortcutEntries()) {
                entries.push_back(std::move(entry));
            }
            return entries;
        }
    }

    std::string ShortcutName(const Shortcut& shortcut)
    {
        if (!shortcut.key) {
            return "aucun";
        }
        std::string name;
        if (shortcut.ctrl) {
            name += "Ctrl + ";
        }
        if (shortcut.shift) {
            name += "Maj + ";
        }
        if (shortcut.alt) {
            name += "Alt + ";
        }
        if ((shortcut.key >= 'A' && shortcut.key <= 'Z') || (shortcut.key >= '0' && shortcut.key <= '9')) {
            name.push_back(static_cast<char>(shortcut.key));
        }
        else if (shortcut.key >= VK_F1 && shortcut.key <= VK_F24) {
            name += std::format("F{}", shortcut.key - VK_F1 + 1);
        }
        else {
            char key_name[32] = {};
            const auto scan_code = MapVirtualKeyA(static_cast<UINT>(shortcut.key), MAPVK_VK_TO_VSC);
            if (GetKeyNameTextA(static_cast<LONG>(scan_code << 16), key_name, sizeof(key_name)) > 0) {
                name += key_name;
            }
            else {
                name += std::format("touche {}", shortcut.key);
            }
        }
        return name;
    }

    Shortcut PressedShortcut(const WPARAM key)
    {
        return {static_cast<int>(key), (GetKeyState(VK_CONTROL) & 0x8000) != 0, (GetKeyState(VK_SHIFT) & 0x8000) != 0, (GetKeyState(VK_MENU) & 0x8000) != 0};
    }

    bool CaptureShortcutKey(const WPARAM key)
    {
        if (!capturing_shortcut) {
            return false;
        }
        if (IsModifierKey(key)) {
            return true;
        }
        if (key == VK_ESCAPE) {
            capturing_shortcut = nullptr;
            return true;
        }
        if (key == VK_BACK || key == VK_DELETE) {
            *capturing_shortcut = {};
            capturing_shortcut = nullptr;
            return true;
        }
        const auto combination = PressedShortcut(key);
        for (const auto& entry : AllShortcuts()) {
            if (entry.shortcut != capturing_shortcut && entry.shortcut->key && *entry.shortcut == combination) {
                clash = {capturing_shortcut, combination, entry.shortcut, entry.label};
                capturing_shortcut = nullptr;
                return true;
            }
        }
        *capturing_shortcut = combination;
        capturing_shortcut = nullptr;
        return true;
    }

    void CancelShortcutCapture()
    {
        capturing_shortcut = nullptr;
        clash = {};
    }

    bool ShortcutTypingBlocked(const WPARAM key)
    {
        if (GW::MemoryMgr::GetGWWindowHandle() != GetActiveWindow() || GW::Chat::GetIsTyping()) {
            return true;
        }
        const auto pressed = PressedShortcut(key);
        const auto is_text_editing_chord = pressed.ctrl && !pressed.alt && std::string_view("ACVXYZ").contains(static_cast<char>(key));
        return ImGui::GetIO().WantTextInput && (!(pressed.ctrl || pressed.alt) || is_text_editing_chord);
    }

    float ShortcutKeyWidth(const Shortcut* shortcut)
    {
        const auto label = capturing_shortcut == shortcut ? std::string("Appuie sur une touche…") : ShortcutName(*shortcut);
        return ImGui::CalcTextSize(label.c_str()).x + 16.f * ImGui::FontScale();
    }

    void ShortcutKey(Shortcut* shortcut, const ImVec2& min, const float height)
    {
        const auto scale = ImGui::FontScale();
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto is_capturing = capturing_shortcut == shortcut;
        const auto clashing = clash.target == shortcut;
        const auto label = is_capturing ? std::string("Appuie sur une touche…") : ShortcutName(clashing ? clash.combination : *shortcut);
        const auto size = ImVec2(ShortcutKeyWidth(shortcut), height);
        ImGui::SetCursorScreenPos(min);
        ImGui::PushID(shortcut);
        if (ImGui::InvisibleButton("##key", size)) {
            capturing_shortcut = is_capturing ? nullptr : shortcut;
            clash = {};
        }
        ImGui::PopID();
        const auto hovered = ImGui::IsItemHovered();
        const auto max = ImVec2(min.x + size.x, min.y + size.y);
        draw_list->AddRectFilledMultiColor(min, max, IM_COL32(58, 47, 34, 255), IM_COL32(58, 47, 34, 255), IM_COL32(29, 23, 17, 255), IM_COL32(29, 23, 17, 255));
        const auto border = clashing ? IM_COL32(222, 98, 76, 255) : is_capturing || hovered ? IM_COL32(233, 205, 132, 255) : IM_COL32(110, 83, 40, 255);
        draw_list->AddRect(min, max, border, 3.f * scale, 0, clashing ? 1.5f : 1.f);
        const auto text_color = clashing ? IM_COL32(240, 150, 130, 255) : shortcut->key || is_capturing ? IM_COL32(241, 226, 189, 255) : ImGui::GetColorU32(muted);
        draw_list->AddText({min.x + 8.f * scale, min.y + (height - ImGui::GetTextLineHeight()) / 2.f}, text_color, label.c_str());
        Tooltip("Retour arrière : enlever · Échap : annuler");
    }

    void ShortcutConflict(Shortcut* shortcut)
    {
        if (clash.target != shortcut) {
            return;
        }
        const auto scale = ImGui::FontScale();
        ImGui::PushID(shortcut);
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextColored(ImVec4(0.94f, 0.59f, 0.51f, 1.f), "%s sert déjà à « %s ».", ShortcutName(clash.combination).c_str(), clash.holder_label.c_str());
        ImGui::PopTextWrapPos();
        PushActionButtonStyle();
        if (ImGui::Button("Remplacer") || ImGui::IsItemClicked()) {
            *clash.holder = {};
            *clash.target = clash.combination;
            clash = {};
        }
        PopActionButtonStyle();
        ImGui::SameLine();
        if (Chip("Annuler", false)) {
            clash = {};
        }
        ImGui::Dummy({0.f, 2.f * scale});
        ImGui::PopID();
    }

    void ShortcutRow(const char* label, Shortcut* shortcut, const float width, const char* tag)
    {
        const auto scale = ImGui::FontScale();
        const auto row_width = width > 0.f ? width : ImGui::GetContentRegionAvail().x;
        const auto row_height = 34.f * scale;
        const auto key_height = 22.f * scale;
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto line = ImGui::GetTextLineHeight();
        ImGui::BeginGroup();
        const auto pos = ImGui::GetCursorScreenPos();
        const auto text_y = pos.y + (row_height - line) / 2.f;
        draw_list->AddText({pos.x, text_y}, IM_COL32(241, 233, 216, 255), label);
        if (tag) {
            const auto tag_x = pos.x + ImGui::CalcTextSize(label).x + 8.f * scale;
            const auto tag_size = ImGui::CalcTextSize(tag);
            const auto tag_min = ImVec2(tag_x, text_y - 1.f * scale);
            const auto tag_max = ImVec2(tag_x + tag_size.x + 10.f * scale, text_y + line + 1.f * scale);
            draw_list->AddRectFilled(tag_min, tag_max, IM_COL32(184, 135, 62, 60), 8.f * scale);
            draw_list->AddRect(tag_min, tag_max, IM_COL32(233, 205, 132, 160), 8.f * scale);
            draw_list->AddText({tag_x + 5.f * scale, text_y}, ImGui::GetColorU32(gold), tag);
        }
        ShortcutKey(shortcut, {pos.x + row_width - ShortcutKeyWidth(shortcut), pos.y + (row_height - key_height) / 2.f}, key_height);
        ImGui::SetCursorScreenPos({pos.x, pos.y + row_height});
        ImGui::Dummy({row_width, 0.f});
        ShortcutConflict(shortcut);
        ImGui::EndGroup();
    }
}

static IDirect3DTexture9** CurrentProfessionIcon()
{
    const auto current_name = GW::AccountMgr::GetCurrentPlayerName();
    const auto current_char = current_name ? GW::AccountMgr::GetAvailableCharacter(current_name) : nullptr;
    return current_char ? Resources::GetProfessionIcon(current_char->primary()) : nullptr;
}

void QuickBarWidget::Draw(IDirect3DDevice9*)
{
    if (!visible) {
        return;
    }
    const auto scale = ImGui::FontScale();
    PushPanelStyle();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12.f * scale, 5.f * scale});
    ImGui::SetNextWindowPos({60.f, 8.f}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin(Name(), nullptr, GetWinFlags(ImGuiWindowFlags_AlwaysAutoResize) & ~ImGuiWindowFlags_NoMove)) {
        BeginPanelFrame();
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto slot = 28.f * scale;
        const auto icon_size = 24.f * scale;
        const auto gap = 8.f * scale;
        const auto separator = [&] {
            ImGui::SameLine(0.f, gap);
            const auto pos = ImGui::GetCursorScreenPos();
            const auto top = pos.y + (slot - 20.f * scale) / 2.f;
            GradientRect(draw_list, {pos.x, top}, {pos.x + 1.f, top + 20.f * scale}, {{0.f, 0}, {0.5f, 180}, {1.f, 0}}, IM_COL32(217, 179, 106, 0), false);
            ImGui::Dummy({1.f, slot});
        };
        const auto icon_button = [&](const char* id, IDirect3DTexture9** texture, const float size, const bool is_open, const char* tooltip) {
            const auto pos = ImGui::GetCursorScreenPos();
            const auto clicked = ImGui::InvisibleButton(id, {slot, slot});
            const auto lit = is_open || ImGui::IsItemHovered();
            const auto inset = (slot - size) / 2.f;
            if (texture && *texture) {
                const auto tint = lit ? IM_COL32_WHITE : IM_COL32(213, 213, 213, 255);
                draw_list->AddImage(*texture, {pos.x + inset, pos.y + inset}, {pos.x + inset + size, pos.y + inset + size}, {0.f, 0.f}, {1.f, 1.f}, tint);
            }
            if (is_open) {
                GradientRect(draw_list, {pos.x + 3.f * scale, pos.y + slot}, {pos.x + slot - 3.f * scale, pos.y + slot + 2.f}, {{0.f, 0}, {0.25f, 255}, {0.75f, 255}, {1.f, 0}}, IM_COL32(233, 205, 132, 0), true);
            }
            Tooltip(tooltip);
            return clicked;
        };
        const auto image_button = [&](const char* id, const char* file, const bool is_open, const char* tooltip) {
            return icon_button(id, Image("quickbar", file), icon_size, is_open, tooltip);
        };
        const auto pcons_dot = [&] {
            if (!PconsWindow::Instance().GetEnabled()) {
                return;
            }
            const auto corner = ImVec2(ImGui::GetItemRectMax().x - 4.f * scale, ImGui::GetItemRectMin().y + 4.f * scale);
            const auto dot_color = LitePconsWidget::Instance().LowStock() ? IM_COL32(240, 160, 60, 255) : IM_COL32(233, 205, 132, 255);
            draw_list->AddCircleFilled(corner, 3.5f * scale, IM_COL32(10, 8, 6, 200));
            draw_list->AddCircleFilled(corner, 2.5f * scale, dot_color);
        };

        const auto folded = bar.bar_folded;
        const auto arrow_width = 16.f * scale;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 4.f * scale);
        const auto arrow_pos = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##fold", {arrow_width, slot})) {
            bar.bar_folded = !folded;
        }
        const auto arrow = folded ? ICON_FA_CHEVRON_RIGHT : ICON_FA_CHEVRON_LEFT;
        const auto arrow_font_size = ImGui::GetFontSize() * 0.75f;
        const auto arrow_size = ImGui::GetFont()->CalcTextSizeA(arrow_font_size, FLT_MAX, 0.f, arrow);
        const auto arrow_color = ImGui::IsItemHovered() ? IM_COL32(255, 250, 240, 255) : IM_COL32(203, 191, 166, 255);
        draw_list->AddText(ImGui::GetFont(), arrow_font_size, {arrow_pos.x + (arrow_width - arrow_size.x) / 2.f, arrow_pos.y + (slot - arrow_size.y) / 2.f}, arrow_color, arrow);
        Tooltip(folded ? "Déplier" : "Replier");

        const auto show_character = bar.show_character && !folded;
        const auto show_pcons = bar.show_pcons && !folded;
        const auto show_tools = !folded && (bar.show_chest || bar.show_travel || bar.show_today || bar.show_armory || bar.show_pcons || bar.show_completion || bar.show_builds);

        if (bar.show_chest && !folded) {
            ImGui::SameLine(0.f, gap);
            if (image_button("##chest", "chest.png", false, "Ouvrir / fermer le coffre Xunlai")) {
                ToggleChest();
            }
        }
        const std::tuple<bool, ToolboxUIElement*, const char*, const char*> windows[] = {
            {bar.show_travel, &TravelWindow::Instance(), "portal.png", "Voyager"},
            {bar.show_today, &TodayWidget::Instance(), "coin.png", "Afficher / masquer Aujourd'hui"},
            {bar.show_armory, &ArmoryWindow::Instance(), "armory.png", "Armurerie"},
        };
        for (const auto& [shown, window, file, tooltip] : windows) {
            if (!shown || folded) {
                continue;
            }
            ImGui::SameLine(0.f, gap);
            if (image_button(file, file, window->visible, tooltip)) {
                window->ToggleVisible();
            }
        }
        if (show_pcons) {
            ImGui::SameLine(0.f, gap);
            auto& pcons_bar = LitePconsWidget::Instance();
            if (image_button("##pcons", "pcons_pie.png", pcons_bar.visible, "Barre de pcons\nClic : afficher / masquer · Clic droit : allumer / couper")) {
                pcons_bar.ToggleVisible();
            }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                PconsWindow::Instance().ToggleEnable();
            }
            pcons_dot();
        }
        if (bar.show_completion && !folded) {
            ImGui::SameLine(0.f, gap);
            if (image_button("##completion", "completion.png", CompletionWindow::Instance().visible, "Complétion")) {
                CompletionWindow::Instance().ToggleVisible();
            }
        }
        if (bar.show_builds && !folded) {
            ImGui::SameLine(0.f, gap);
            const auto elite_size = 20.f * scale;
            if (icon_button("##builds", BuildsWindow::ProfessionEliteIcon(), elite_size, BuildsWindow::Instance().visible, "Builds")) {
                BuildsWindow::Instance().ToggleVisible();
            }
            const auto frame_inset = (slot - elite_size) / 2.f - 1.f;
            const auto frame_min = ImGui::GetItemRectMin();
            const auto frame_max = ImGui::GetItemRectMax();
            draw_list->AddRect({frame_min.x + frame_inset, frame_min.y + frame_inset}, {frame_max.x - frame_inset, frame_max.y - frame_inset}, IM_COL32(233, 205, 132, 204), 2.f * scale);
        }
        if (show_character) {
            if (show_tools) {
                separator();
            }
            ImGui::SameLine(0.f, gap);
            auto& reroll = RerollWindow::Instance();
            const auto current_name = GW::AccountMgr::GetCurrentPlayerName();
            const auto chip_name = current_name ? TextUtils::WStringToString(current_name) : std::string("Personnages");
            const auto profession_icon = CurrentProfessionIcon();
            const auto profession_size = 18.f * scale;
            const auto inner_gap = 5.f * scale;
            const auto caret = reroll.visible ? ICON_FA_CARET_UP : ICON_FA_CARET_DOWN;
            const auto name_size = ImGui::CalcTextSize(chip_name.c_str());
            const auto caret_size = ImGui::CalcTextSize(caret);
            const auto chip_width = (profession_icon ? profession_size + inner_gap : 0.f) + name_size.x + inner_gap + caret_size.x;
            const auto chip_pos = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("##character", {chip_width, slot})) {
                reroll.ToggleVisible();
            }
            const auto chip_lit = reroll.visible || ImGui::IsItemHovered();
            auto x = chip_pos.x;
            if (profession_icon) {
                const auto icon_y = chip_pos.y + (slot - profession_size) / 2.f;
                if (*profession_icon) {
                    draw_list->AddImage(*profession_icon, {x, icon_y}, {x + profession_size, icon_y + profession_size});
                }
                x += profession_size + inner_gap;
            }
            ShadowText(draw_list, {x, chip_pos.y + (slot - name_size.y) / 2.f}, chip_lit ? IM_COL32(255, 250, 240, 255) : IM_COL32(232, 220, 194, 255), chip_name.c_str());
            x += name_size.x + inner_gap;
            ShadowText(draw_list, {x, chip_pos.y + (slot - caret_size.y) / 2.f}, reroll.visible ? ImGui::GetColorU32(gold) : IM_COL32(203, 191, 166, 255), caret);
            Tooltip("Changer de personnage");
            character_menu_anchor = {chip_pos.x, chip_pos.y + slot + ImGui::GetStyle().WindowPadding.y + 6.f * scale};
        }
        else {
            const auto window_pos = ImGui::GetWindowPos();
            character_menu_anchor = {window_pos.x, window_pos.y + slot + 2.f * ImGui::GetStyle().WindowPadding.y + 6.f * scale};
        }
        if (show_tools || show_character) {
            separator();
        }

        if (bar.show_settings && !folded) {
            ImGui::SameLine(0.f, gap);
            if (image_button("##settings", "settings.png", SettingsWindow::Instance().visible, "Réglages")) {
                SettingsWindow::Instance().ToggleVisible();
            }
        }
        ImGui::SameLine(0.f, gap);
        if (image_button("##toolbox", "toolbox_logo.png", MainWindow::Instance().visible, "Toolbox : tous les outils")) {
            MainWindow::Instance().ToggleVisible();
        }
        if (!show_pcons) {
            pcons_dot();
        }

        draw_list->ChannelsSetCurrent(0);
        draw_list->PushClipRectFullScreen();
        const auto min = ImGui::GetWindowPos();
        RoundedVeil(draw_list, min, {min.x + ImGui::GetWindowWidth(), min.y + ImGui::GetWindowHeight()}, {{0.f, 102}, {1.f, 102}}, IM_COL32(10, 8, 6, 0), true, veil_rounding, ImDrawFlags_RoundCornersAll);
        draw_list->PopClipRect();
        draw_list->ChannelsMerge();
    }
    ImGui::End();
    ImGui::PopStyleVar();
    PopPanelStyle();
}

bool QuickBarWidget::WndProc(const UINT Message, const WPARAM wParam, LPARAM)
{
    if (Message != WM_KEYDOWN && Message != WM_SYSKEYDOWN) {
        return false;
    }
    if (CaptureShortcutKey(wParam)) {
        return true;
    }
    if (ShortcutTypingBlocked(wParam)) {
        return false;
    }
    const auto pressed = PressedShortcut(wParam);
    const auto matches = [&](const Shortcut& shortcut) {
        return shortcut.key && shortcut == pressed;
    };
    if (matches(shortcuts.travel)) {
        TravelWindow::Instance().ToggleVisible();
    }
    else if (matches(shortcuts.today)) {
        TodayWidget::Instance().ToggleVisible();
    }
    else if (matches(shortcuts.chest)) {
        ToggleChest();
    }
    else if (matches(shortcuts.character)) {
        RerollWindow::Instance().ToggleVisible();
    }
    else if (matches(shortcuts.armory)) {
        ArmoryWindow::Instance().ToggleVisible();
    }
    else if (matches(shortcuts.builds)) {
        BuildsWindow::Instance().ToggleVisible();
    }
    else if (matches(shortcuts.settings_window)) {
        SettingsWindow::Instance().ToggleVisible();
    }
    else if (matches(shortcuts.pcons)) {
        PconsWindow::Instance().ToggleEnable();
    }
    else if (matches(shortcuts.completion)) {
        CompletionWindow::Instance().ToggleVisible();
    }
    else {
        return LiteHeroes::Instance().OnShortcut(pressed);
    }
    return true;
}

std::vector<ShortcutEntry> QuickBarWidget::ShortcutEntries()
{
    return {
        {"Ouvrir Voyager", &shortcuts.travel},
        {"Afficher / masquer Aujourd'hui", &shortcuts.today},
        {"Ouvrir le coffre", &shortcuts.chest},
        {"Changer de personnage", &shortcuts.character},
        {"Ouvrir l'Armurerie", &shortcuts.armory},
        {"Ouvrir les Builds", &shortcuts.builds},
        {"Ouvrir les Réglages", &shortcuts.settings_window},
        {"Allumer / couper les pcons", &shortcuts.pcons},
        {"Ouvrir Complétion", &shortcuts.completion},
    };
}

void QuickBarWidget::LoadSettings(SettingsDoc& doc, ToolboxIni* legacy)
{
    ToolboxWidget::LoadSettings(doc, legacy);
    doc.GetStruct(Name(), shortcuts);
    doc.GetStruct(Name(), bar);
}

void QuickBarWidget::SaveSettings(SettingsDoc& doc)
{
    ToolboxWidget::SaveSettings(doc);
    doc.SetStruct(Name(), shortcuts);
    doc.SetStruct(Name(), bar);
}

void QuickBarWidget::DrawToolboxMenu(bool* open)
{
    const auto scale = ImGui::FontScale();
    const auto& style = ImGui::GetStyle();
    const auto content_width = ImGui::GetContentRegionAvail().x;
    const auto square = ImGui::GetFrameHeight();
    const auto ghost = square - 4.f * scale;
    if (const auto logo = Image("quickbar", "toolbox_logo.png"); logo && *logo) {
        DrawImage(logo, square);
        ImGui::SameLine(0.f, 6.f * scale);
    }
    ImGui::AlignTextToFramePadding();
    GoldTitle("GWToolbox");
    ImGui::SameLine(0.f, 8.f * scale);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(muted, "%s", GWTOOLBOXDLL_VERSION);
    ImGui::SameLine(style.WindowPadding.x + content_width - ghost);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (square - ghost) / 2.f);
    if (GhostSquareButton("##close", ICON_FA_TIMES, ghost)) {
        *open = false;
    }
    Tooltip("Fermer");
    GoldDivider();

    const auto profession_icon = CurrentProfessionIcon();
    struct Entry {
        const char* label;
        IDirect3DTexture9** icon;
        const Shortcut* shortcut;
        bool is_open;
        void (*action)();
        const char* state = nullptr;
    };
    const auto pcons_on = PconsWindow::Instance().GetEnabled();
    const Entry entries[] = {
        {"Voyager", Image("quickbar", "portal.png"), &shortcuts.travel, TravelWindow::Instance().visible, [] { TravelWindow::Instance().ToggleVisible(); }},
        {"Aujourd'hui", Image("quickbar", "coin.png"), &shortcuts.today, TodayWidget::Instance().visible, [] { TodayWidget::Instance().ToggleVisible(); }},
        {"Coffre", Image("quickbar", "chest.png"), &shortcuts.chest, false, [] { ToggleChest(); }},
        {"Changer de personnage", profession_icon, &shortcuts.character, RerollWindow::Instance().visible, [] { RerollWindow::Instance().ToggleVisible(); }},
        {"Armurerie", Image("quickbar", "armory.png"), &shortcuts.armory, ArmoryWindow::Instance().visible, [] { ArmoryWindow::Instance().ToggleVisible(); }},
        {"Pcons", Image("quickbar", "pcons_pie.png"), &shortcuts.pcons, LitePconsWidget::Instance().visible, [] { LitePconsWidget::Instance().ToggleVisible(); }, pcons_on ? "allumés" : "coupés"},
        {"Complétion", Image("quickbar", "completion.png"), &shortcuts.completion, CompletionWindow::Instance().visible, [] { CompletionWindow::Instance().ToggleVisible(); }},
        {"Builds", BuildsWindow::ProfessionEliteIcon(), &shortcuts.builds, BuildsWindow::Instance().visible, [] { BuildsWindow::Instance().ToggleVisible(); }},
        {"Réglages", Image("quickbar", "settings.png"), &shortcuts.settings_window, SettingsWindow::Instance().visible, [] { SettingsWindow::Instance().ToggleVisible(); }},
    };
    const auto row_height = 36.f * scale;
    const auto icon_size = 24.f * scale;
    const auto line = ImGui::GetTextLineHeight();
    const auto draw_list = ImGui::GetWindowDrawList();
    const auto left = ImGui::GetWindowPos().x;
    const auto right = left + ImGui::GetWindowWidth();
    for (size_t i = 0; i < std::size(entries); i++) {
        const auto& entry = entries[i];
        if (i + 1 == std::size(entries)) {
            GoldDivider();
        }
        ImGui::PushID(static_cast<int>(i));
        const auto pos = ImGui::GetCursorScreenPos();
        const auto clicked = ImGui::InvisibleButton("##entry", {content_width, row_height});
        const auto hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        if (entry.is_open || hovered) {
            GradientRect(draw_list, {left, pos.y}, {right, pos.y + row_height}, {{0.f, entry.is_open ? 64 : 36}, {1.f, 10}}, IM_COL32(184, 135, 62, 0), true);
        }
        if (entry.is_open) {
            draw_list->AddRectFilled({left, pos.y}, {left + 2.f * scale, pos.y + row_height}, IM_COL32(233, 205, 132, 255));
        }
        if (entry.icon && *entry.icon) {
            draw_list->AddImage(*entry.icon, {pos.x, pos.y + (row_height - icon_size) / 2.f}, {pos.x + icon_size, pos.y + (row_height + icon_size) / 2.f});
        }
        ShadowText(draw_list, {pos.x + icon_size + 10.f * scale, pos.y + (row_height - line) / 2.f}, hovered || entry.is_open ? IM_COL32(255, 250, 240, 255) : IM_COL32(241, 233, 216, 255), entry.label);
        if (entry.shortcut->key) {
            const auto key_label = ShortcutName(*entry.shortcut);
            const auto key_text = ImGui::CalcTextSize(key_label.c_str());
            const auto key_min = ImVec2(pos.x + content_width - key_text.x - 12.f * scale, pos.y + (row_height - line - 4.f * scale) / 2.f);
            const auto key_max = ImVec2(pos.x + content_width, key_min.y + line + 4.f * scale);
            draw_list->AddRect(key_min, key_max, IM_COL32(168, 128, 63, 200), 3.f * scale, 0, 1.f);
            draw_list->AddText({key_min.x + 6.f * scale, key_min.y + 2.f * scale}, IM_COL32(241, 226, 189, 255), key_label.c_str());
            if (entry.state) {
                const auto state_text = ImGui::CalcTextSize(entry.state);
                const auto state_max = ImVec2(key_min.x - 8.f * scale, key_max.y);
                const auto state_min = ImVec2(state_max.x - state_text.x - 16.f * scale, key_min.y);
                const auto state_color = pcons_on ? IM_COL32(233, 205, 132, 255) : IM_COL32(168, 158, 138, 255);
                draw_list->AddRect(state_min, state_max, state_color, (state_max.y - state_min.y) / 2.f, 0, 1.f);
                draw_list->AddText({state_min.x + 8.f * scale, state_min.y + 2.f * scale}, state_color, entry.state);
            }
        }
        if (clicked) {
            entry.action();
        }
    }
    DrawQuitRow(content_width);
    ImGui::Dummy({0.f, 2.f * scale});
}

void QuickBarWidget::DrawQuitRow(const float content_width)
{
    const auto scale = ImGui::FontScale();
    const auto draw_list = ImGui::GetWindowDrawList();
    const auto left = ImGui::GetWindowPos().x;
    const auto right = left + ImGui::GetWindowWidth();
    const auto line = ImGui::GetTextLineHeight();
    const auto brick = IM_COL32(222, 140, 112, 255);
    const auto pos = ImGui::GetCursorScreenPos();
    if (!confirming_quit) {
        const auto row_height = 36.f * scale;
        const auto clicked = ImGui::InvisibleButton("##quit", {content_width, row_height});
        const auto hovered = ImGui::IsItemHovered();
        if (hovered) {
            GradientRect(draw_list, {left, pos.y}, {right, pos.y + row_height}, {{0.f, 46}, {1.f, 8}}, IM_COL32(150, 52, 36, 0), true);
        }
        const auto icon_box = 24.f * scale;
        const auto icon_size = ImGui::CalcTextSize(ICON_FA_POWER_OFF);
        draw_list->AddText({pos.x + (icon_box - icon_size.x) / 2.f, pos.y + (row_height - icon_size.y) / 2.f}, brick, ICON_FA_POWER_OFF);
        ShadowText(draw_list, {pos.x + icon_box + 10.f * scale, pos.y + (row_height - line) / 2.f}, hovered ? IM_COL32(240, 170, 145, 255) : brick, "Quitter la Toolbox");
        if (clicked) {
            confirming_quit = true;
        }
        return;
    }
    const auto box_top = pos.y + 4.f * scale;
    ImGui::SetCursorScreenPos({pos.x + 10.f * scale, box_top + 8.f * scale});
    ImGui::BeginGroup();
    ImGui::TextColored(ImVec4(0.95f, 0.91f, 0.82f, 1.f), "Quitter la Toolbox ?");
    ImGui::Dummy({0.f, 2.f * scale});
    PushActionButtonStyle();
    if (ImGui::Button("Quitter") || ImGui::IsItemClicked()) {
        confirming_quit = false;
        GW::GameThread::Enqueue([] { GWToolbox::SignalTerminate(); });
    }
    PopActionButtonStyle();
    ImGui::SameLine();
    if (Chip("Annuler", false)) {
        confirming_quit = false;
    }
    ImGui::EndGroup();
    const auto box_max = ImVec2(pos.x + content_width, ImGui::GetItemRectMax().y + 8.f * scale);
    draw_list->AddRectFilled({pos.x, box_top}, box_max, IM_COL32(150, 52, 36, 40), 4.f * scale);
    draw_list->AddRect({pos.x, box_top}, box_max, IM_COL32(222, 140, 112, 140), 4.f * scale);
    ImGui::SetCursorScreenPos({pos.x, box_max.y + 2.f * scale});
    ImGui::Dummy({0.f, 0.f});
    const auto clicked_elsewhere = ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows);
    if (ImGui::IsKeyPressed(ImGuiKey_Escape) || clicked_elsewhere) {
        confirming_quit = false;
    }
}

void QuickBarWidget::DrawIconSettings()
{
    const auto scale = ImGui::FontScale();
    struct Choice {
        const char* label;
        IDirect3DTexture9** icon;
        bool* shown;
    };
    const Choice choices[] = {
        {"Coffre", Image("quickbar", "chest.png"), &bar.show_chest},
        {"Voyager", Image("quickbar", "portal.png"), &bar.show_travel},
        {"Aujourd'hui", Image("quickbar", "coin.png"), &bar.show_today},
        {"Armurerie", Image("quickbar", "armory.png"), &bar.show_armory},
        {"Pcons", Image("quickbar", "pcons_pie.png"), &bar.show_pcons},
        {"Complétion", Image("quickbar", "completion.png"), &bar.show_completion},
        {"Builds", BuildsWindow::ProfessionEliteIcon(), &bar.show_builds},
        {"Personnage", CurrentProfessionIcon(), &bar.show_character},
        {"Réglages", Image("quickbar", "settings.png"), &bar.show_settings},
    };
    constexpr auto choice_count = std::size(choices);
    const auto cell = 40.f * scale;
    const auto icon_size = 24.f * scale;
    const auto spacing = (ImGui::GetContentRegionAvail().x - cell * choice_count) / (choice_count - 1);
    const auto draw_list = ImGui::GetWindowDrawList();
    std::string hint = "Clique une icône pour la montrer ou la cacher";
    for (size_t i = 0; i < choice_count; i++) {
        const auto& [label, icon, shown] = choices[i];
        if (i) {
            ImGui::SameLine(0.f, spacing);
        }
        const auto min = ImGui::GetCursorScreenPos();
        const auto max = ImVec2(min.x + cell, min.y + cell);
        ImGui::PushID(label);
        if (ImGui::InvisibleButton("##icon", {cell, cell})) {
            *shown = !*shown;
        }
        ImGui::PopID();
        const auto hovered = ImGui::IsItemHovered();
        if (hovered) {
            hint = std::format("{} · {}", label, *shown ? "affiché" : "masqué");
        }
        const auto rounding = 4.f * scale;
        draw_list->AddRectFilled(min, max, *shown ? IM_COL32(184, 135, 62, 71) : IM_COL32(0, 0, 0, 90), rounding);
        draw_list->AddRect(min, max, *shown || hovered ? IM_COL32(233, 205, 132, *shown ? 255 : 128) : IM_COL32(203, 191, 166, 56), rounding);
        const auto alpha = *shown ? 255 : 82;
        if (icon && *icon) {
            const auto inset = (cell - icon_size) / 2.f;
            draw_list->AddImage(*icon, {min.x + inset, min.y + inset}, {max.x - inset, max.y - inset}, {0.f, 0.f}, {1.f, 1.f}, IM_COL32(255, 255, 255, alpha));
        }
        else {
            const auto text_size = ImGui::CalcTextSize(ICON_FA_USER);
            draw_list->AddText({min.x + (cell - text_size.x) / 2.f, min.y + (cell - text_size.y) / 2.f}, IM_COL32(203, 191, 166, alpha), ICON_FA_USER);
        }
    }
    ImGui::TextColored(muted, "%s", hint.c_str());
}

void QuickBarWidget::DrawShortcutSettings()
{
    SectionLabel("GÉNÉRAL");
    for (const auto& entry : ShortcutEntries()) {
        ShortcutRow(entry.label.c_str(), entry.shortcut, 0.f, entry.shortcut == &shortcuts.completion ? "nouveau" : nullptr);
    }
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
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {14.f * toast_scale, 10.f * toast_scale});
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
            const auto gifts = GiftsCovered(toast_item, toast_quantity);
            const auto stock_line = std::format("{} / {} · {} cadeau{} sur {}", toast_quantity, toast_item->quantity * gifts_per_week, gifts, gifts > 1 ? "x" : "", gifts_per_week);
            ImGui::TextColored(muted, "%s", stock_line.c_str());
            ImGui::EndGroup();
            const auto draw_list = ImGui::GetWindowDrawList();
            const auto window_pos = ImGui::GetWindowPos();
            const auto window_end = ImVec2(window_pos.x + ImGui::GetWindowWidth(), window_pos.y + ImGui::GetWindowHeight());
            const auto remaining = std::max(0.f, 1.f - toast_age / 6000.f);
            const auto line_end = window_end.x - veil_rounding;
            const auto line_start = line_end - (line_end - window_pos.x - veil_rounding) * remaining;
            EndVeilFrame({{0.f, 51}, {0.12f, 204}, {1.f, 204}});
            GradientRect(draw_list, {line_start, window_end.y - 2.f}, {line_end, window_end.y}, {{0.f, 0}, {0.3f, 230}, {1.f, 255}}, IM_COL32(233, 205, 132, 0), true);
            for (auto& vertex : draw_list->VtxBuffer) {
                const auto alpha = static_cast<float>((vertex.col >> IM_COL32_A_SHIFT) & 0xFF) * visibility;
                vertex.col = (vertex.col & ~IM_COL32_A_MASK) | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
            }
        }
        ImGui::End();
        ImGui::PopStyleVar();
        PopPanelStyle();
    }
    if (!visible) {
        return;
    }
    PushPanelStyle();
    const auto scale = ImGui::FontScale();
    const auto width = 360.f * scale;
    ImGui::SetNextWindowPos({20.f, 300.f}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({width, 0.f}, ImGuiCond_Always);
    if (ImGui::Begin(Name(), nullptr, GetWinFlags(ImGuiWindowFlags_NoResize) & ~ImGuiWindowFlags_NoMove)) {
        BeginPanelFrame();
        const auto& style = ImGui::GetStyle();
        const auto square = ImGui::GetFrameHeight();
        const auto ghost = square - 4.f * scale;
        const auto right_edge = width - style.WindowPadding.x;
        const auto window_x = ImGui::GetWindowPos().x;
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto mission = DailyQuests::GetZaishenMission();
        const auto hours_left = std::max<time_t>(0, mission.next_rollover - time(nullptr)) / 3600;
        DrawImage(Image("items", "goldzaishencoin.png"), square);
        ImGui::SameLine(0.f, 6.f);
        ImGui::AlignTextToFramePadding();
        GoldTitle("Aujourd'hui");
        ImGui::SameLine();
        ImGui::TextColored(muted, "rotation dans %d h", static_cast<int>(hours_left));
        const auto ghost_gap = 6.f * scale;
        ImGui::SameLine(right_edge - ghost * 2.f - ghost_gap);
        const auto ghost_y = ImGui::GetCursorPosY() + (square - ghost) / 2.f;
        ImGui::SetCursorPosY(ghost_y);
        if (GhostSquareButton("##fold", collapsed ? ICON_FA_CHEVRON_DOWN : ICON_FA_CHEVRON_UP, ghost)) {
            collapsed = !collapsed;
        }
        Tooltip(collapsed ? "Déplier" : "Replier");
        ImGui::SameLine(0.f, ghost_gap);
        ImGui::SetCursorPosY(ghost_y);
        if (GhostSquareButton("##close", ICON_FA_TIMES, ghost)) {
            visible = false;
        }
        Tooltip("Fermer");
        if (!collapsed) {
            ImGui::Dummy({0.f, 2.f});
            GoldDivider();
            ImGui::Dummy({0.f, 2.f});
            const std::pair<const char*, DailyQuests::DailyQuestResult> rows[] = {
                {"MISSION", mission},
                {"PRIME", DailyQuests::GetZaishenBounty()},
                {"COMBAT", DailyQuests::GetZaishenCombat()},
                {"VANQUISH", DailyQuests::GetZaishenVanquish()},
            };
            const auto label_width = style.WindowPadding.x + ImGui::CalcTextSize("VANQUISH").x + 12.f * scale;
            const auto button_size = square - 2.f * scale;
            const auto buttons_x = right_edge - button_size * 2.f - 4.f * scale;
            for (const auto& [label, result] : rows) {
                const auto quest = result.quest;
                if (!quest) {
                    continue;
                }
                ImGui::PushID(label);
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(muted, "%s", label);
                ImGui::SameLine(label_width);
                const auto name_pos = ImGui::GetCursorScreenPos();
                ImGui::PushClipRect(name_pos, {window_x + buttons_x - 6.f * scale, name_pos.y + square}, true);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(quest->GetQuestName());
                ImGui::PopClipRect();
                Tooltip(quest->GetMapName());
                ImGui::SameLine(buttons_x);
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (square - button_size) / 2.f);
                if (GameSquareButton("##take", ICON_FA_FLAG, false, button_size)) {
                    TravelWindow::Instance().Travel(quest->GetQuestGiverOutpost());
                }
                Tooltip("Aller prendre la quête");
                ImGui::SameLine(0.f, 4.f * scale);
                if (GameSquareButton("##go", ICON_FA_ARROW_RIGHT, true, button_size)) {
                    TravelWindow::Instance().TravelNearest(quest->map_id);
                    QuestModule::SetGuideDestination(quest->map_id);
                }
                Tooltip(QuestModule::GetSettings().draw_guide_trail ? "Y aller (avant-poste le plus proche), puis suivre le guide lumineux" : "Y aller (avant-poste le plus proche)");
                ImGui::PopID();
            }

            ImGui::Dummy({0.f, 2.f});
            GoldDivider();
            ImGui::Dummy({0.f, 4.f});
            const auto nicholas_now = DailyQuests::GetNicholasTheTraveller();
            const auto nicholas = static_cast<DailyQuests::NicholasCycleData*>(nicholas_now.quest);
            if (nicholas) {
                const auto slot_size = 44.f * scale;
                const auto slot_pos = ImGui::GetCursorScreenPos();
                const auto slot_end = ImVec2(slot_pos.x + slot_size, slot_pos.y + slot_size);
                draw_list->AddRectFilled(slot_pos, slot_end, IM_COL32(0, 0, 0, 115), 3.f);
                draw_list->AddRect(slot_pos, slot_end, IM_COL32(110, 83, 40, 255), 3.f);
                const auto item_texture = ItemImage(nicholas->GetWikiName());
                if (item_texture && *item_texture) {
                    const auto inset = 6.f * scale;
                    draw_list->AddImage(*item_texture, {slot_pos.x + inset, slot_pos.y + inset}, {slot_end.x - inset, slot_end.y - inset});
                }
                ImGui::Dummy({slot_size, slot_size});
                ImGui::SameLine(0.f, 10.f * scale);
                ImGui::BeginGroup();
                ImGui::TextColored(muted, "NICHOLAS, CETTE SEMAINE");
                ImGui::TextUnformatted(nicholas->GetQuestName());
                const auto collected = nicholas->GetCollectedQuantity();
                const auto gifts = GiftsCovered(nicholas, collected);
                ImGui::BeginGroup();
                GiftPips(gifts, scale);
                ImGui::SameLine(0.f, 6.f * scale);
                ImGui::TextColored(muted, "%u / %u · %s", static_cast<unsigned>(collected), nicholas->quantity * gifts_per_week, nicholas->GetMapName());
                ImGui::EndGroup();
                Tooltip(std::format("{} cadeau{} sur {}", gifts, gifts > 1 ? "x" : "", gifts_per_week).c_str());
                ImGui::EndGroup();
                const auto farm_label = "Farmer " ICON_FA_ARROW_RIGHT;
                const auto farm_width = ImGui::CalcTextSize(farm_label).x + 20.f * scale;
                ImGui::SameLine(right_edge - farm_width);
                ImGui::SetCursorScreenPos({ImGui::GetCursorScreenPos().x, slot_pos.y + (slot_size - square) / 2.f});
                PushActionButtonStyle();
                const auto farm = DailyQuests::GetNicholasFarm(nicholas->GetQuestNameEnc());
                const auto farm_map = farm.map != GW::Constants::MapID::None ? farm.map : nicholas->map_id;
                const auto farm_outpost = farm.outpost != GW::Constants::MapID::None ? farm.outpost : farm_map;
                if (ImGui::Button(farm_label, {farm_width, 0.f})) {
                    TravelWindow::Instance().TravelNearest(farm_outpost);
                    QuestModule::SetGuideDestination(farm_map, true);
                }
                PopActionButtonStyle();
                Tooltip(farm_outpost == farm_map ? std::format("Farmer à {}", Resources::GetMapName(farm_map)->string()).c_str()
                                                 : std::format("Farmer à {}, depuis {}", Resources::GetMapName(farm_map)->string(), Resources::GetMapName(farm_outpost)->string()).c_str());
                ImGui::SetCursorScreenPos({slot_pos.x, std::max(slot_end.y, ImGui::GetItemRectMax().y) + style.ItemSpacing.y});
                ImGui::Dummy({0.f, 0.f});

                constexpr time_t week = 7 * 24 * 3600;
                const auto next_week = DailyQuests::GetNicholasTheTraveller(time(nullptr) + week);
                if (const auto next_item = static_cast<DailyQuests::NicholasCycleData*>(next_week.quest)) {
                    ImGui::Dummy({0.f, 4.f * scale});
                    const auto pill_pos = ImGui::GetCursorScreenPos();
                    const auto pill_size = ImVec2(right_edge - ImGui::GetCursorPosX(), square);
                    const auto pill_end = ImVec2(pill_pos.x + pill_size.x, pill_pos.y + pill_size.y);
                    ImGui::InvisibleButton("##next_weeks", pill_size);
                    const auto hovered = ImGui::IsItemHovered();
                    draw_list->AddRectFilled(pill_pos, pill_end, hovered ? IM_COL32(184, 135, 62, 56) : IM_COL32(0, 0, 0, 102), 3.f);
                    draw_list->AddRect(pill_pos, pill_end, hovered ? IM_COL32(233, 205, 132, 255) : IM_COL32(168, 128, 63, 153), 3.f);
                    const auto pad = 8.f * scale;
                    const auto text_y = pill_pos.y + (square - ImGui::GetTextLineHeight()) / 2.f;
                    auto x = pill_pos.x + pad;
                    draw_list->AddText({x, text_y}, IM_COL32(203, 191, 166, 255), "ENSUITE");
                    x += ImGui::CalcTextSize("ENSUITE").x + pad;
                    const auto row_icon = ImGui::GetTextLineHeight() * 1.25f;
                    const auto next_texture = ItemImage(next_item->GetWikiName());
                    if (next_texture && *next_texture) {
                        const auto icon_y = pill_pos.y + (square - row_icon) / 2.f;
                        draw_list->AddImage(*next_texture, {x, icon_y}, {x + row_icon, icon_y + row_icon});
                    }
                    x += row_icon + pad * 0.75f;
                    const auto more = "+3 semaines " ICON_FA_CHEVRON_RIGHT;
                    const auto more_x = pill_end.x - pad - ImGui::CalcTextSize(more).x;
                    draw_list->AddText({more_x, text_y}, IM_COL32(233, 205, 132, 255), more);
                    const ImVec4 name_clip = {x, pill_pos.y, more_x - pad, pill_end.y};
                    draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize(), {x, text_y}, IM_COL32(241, 233, 216, 255), next_item->GetQuestName(), nullptr, 0.f, &name_clip);
                    if (hovered) {
                        ImGui::BeginTooltip();
                        ImGui::TextColored(muted, "NICHOLAS, PROCHAINES SEMAINES · %u CADEAUX PAR SEMAINE", gifts_per_week);
                        const auto tooltip_icon = 24.f * scale;
                        const auto tooltip_width = 340.f * scale;
                        const auto tooltip_left = ImGui::GetCursorPosX();
                        for (int week_offset = 1; week_offset <= 3; week_offset++) {
                            const auto result = DailyQuests::GetNicholasTheTraveller(time(nullptr) + week * week_offset);
                            const auto item = static_cast<DailyQuests::NicholasCycleData*>(result.quest);
                            if (!item) {
                                continue;
                            }
                            const auto stock = item->GetCollectedQuantity();
                            const auto needed = item->quantity * gifts_per_week;
                            const auto covered = GiftsCovered(item, stock);
                            ImGui::PushID(week_offset);
                            const auto row_top = ImGui::GetCursorPosY();
                            ImGui::SetCursorPosY(row_top + (ImGui::GetTextLineHeight() * 2.f + 3.f * scale - tooltip_icon) / 2.f);
                            DrawImage(ItemImage(item->GetWikiName()), tooltip_icon);
                            ImGui::SameLine(0.f, 8.f * scale);
                            ImGui::SetCursorPosY(row_top);
                            ImGui::BeginGroup();
                            ImGui::TextUnformatted(item->GetQuestName());
                            GiftPips(covered, scale);
                            ImGui::SameLine(0.f, 6.f * scale);
                            ImGui::TextColored(muted, "%s · %u / %u", FormatMonday(result.next_rollover - week).c_str(), static_cast<unsigned>(stock), needed);
                            ImGui::EndGroup();
                            const auto status = covered >= gifts_per_week ? std::format("{} {} / {}", ICON_FA_CHECK, gifts_per_week, gifts_per_week)
                                                                          : std::format("manque {}", needed - std::min<size_t>(stock, needed));
                            ImGui::SameLine(tooltip_left + tooltip_width - ImGui::CalcTextSize(status.c_str()).x);
                            ImGui::SetCursorPosY(row_top + (ImGui::GetTextLineHeight() + 3.f * scale) / 2.f);
                            ImGui::TextColored(covered >= gifts_per_week ? gold : muted, "%s", status.c_str());
                            ImGui::SetCursorPosY(row_top + std::max(tooltip_icon, ImGui::GetTextLineHeight() * 2.f + 3.f * scale) + 6.f * scale);
                            ImGui::PopID();
                        }
                        ImGui::TextColored(muted, "Inventaire + coffre");
                        ImGui::EndTooltip();
                    }
                }
            }
            if (const auto guide_map = QuestModule::GetGuideDestination(); guide_map != GW::Constants::MapID::None) {
                ImGui::Dummy({0.f, 4.f * scale});
                const auto strip_pos = ImGui::GetCursorScreenPos();
                const auto strip_size = ImVec2(right_edge - ImGui::GetCursorPosX(), square);
                const auto strip_end = ImVec2(strip_pos.x + strip_size.x, strip_pos.y + strip_size.y);
                if (ImGui::InvisibleButton("##guide", strip_size)) {
                    QuestModule::ClearGuideDestination();
                }
                const auto hovered = ImGui::IsItemHovered();
                Tooltip("Rendre le guide lumineux à la quête");
                draw_list->AddRectFilled(strip_pos, strip_end, hovered ? IM_COL32(184, 135, 62, 56) : IM_COL32(0, 0, 0, 102), 3.f);
                draw_list->AddRect(strip_pos, strip_end, IM_COL32(233, 205, 132, hovered ? 255 : 170), 3.f);
                const auto pad = 8.f * scale;
                const auto text_y = strip_pos.y + (square - ImGui::GetTextLineHeight()) / 2.f;
                const auto dot = ImVec2(strip_pos.x + pad + 4.f * scale, strip_pos.y + square / 2.f);
                draw_list->AddCircleFilled(dot, 7.f * scale, IM_COL32(233, 205, 132, 50));
                draw_list->AddCircleFilled(dot, 3.5f * scale, IM_COL32(255, 240, 200, 255));
                auto x = dot.x + 12.f * scale;
                const auto hunt = QuestModule::GetGuideHunt();
                static GuiUtils::EncString hunt_target_name;
                auto lead = QuestModule::IsGuideArrived() ? "Arrivé · " : "Vers ";
                auto name = Resources::GetMapName(guide_map)->string();
                if (hunt.active && hunt.target_agent) {
                    lead = "Vers ";
                    name = hunt_target_name.reset(GW::Agents::GetAgentEncName(hunt.target_agent))->string();
                }
                else if (hunt.active && hunt.knows_droppers) {
                    lead = "Farm Nicholas · ";
                    name = "aucun monstre qui le lâche en vue";
                }
                else if (hunt.active) {
                    lead = "Farm Nicholas · ";
                    name = "aucun monstre connu pour cet objet";
                }
                draw_list->AddText({x, text_y}, IM_COL32(203, 191, 166, 255), lead);
                x += ImGui::CalcTextSize(lead).x;
                const auto back = "Revenir à la quête " ICON_FA_TIMES;
                const auto back_x = strip_end.x - pad - ImGui::CalcTextSize(back).x;
                draw_list->AddText({back_x, text_y}, hovered ? IM_COL32(233, 205, 132, 255) : IM_COL32(203, 191, 166, 255), back);
                const ImVec4 name_clip = {x, strip_pos.y, back_x - pad, strip_end.y};
                draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize(), {x, text_y}, IM_COL32(241, 233, 216, 255), name.c_str(), nullptr, 0.f, &name_clip);
            }
        }
        EndVeilFrame({{0.f, 102}, {0.12f, 204}, {0.88f, 204}, {1.f, 102}});
    }
    ImGui::End();
    PopPanelStyle();
}
