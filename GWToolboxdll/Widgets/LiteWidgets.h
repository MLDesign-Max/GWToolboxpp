#pragma once

#include <ToolboxWidget.h>

namespace Lite {
    inline const ImVec4 gold = {0.914f, 0.804f, 0.518f, 1.f};
    inline const ImVec4 muted = {0.80f, 0.75f, 0.65f, 1.f};
    inline ImVec2 character_menu_anchor = {-1.f, -1.f};
    inline constexpr float veil_rounding = 8.f;

    void PushPanelStyle();
    void PopPanelStyle();
    void BeginPanelFrame();
    void EndPanelFrame(float header_bottom = 0.f);
    void GoldDivider();
    ImFont* TitleFont();
    void GoldTitle(const char* text);
    void PushActionButtonStyle();
    void PopActionButtonStyle();
    void Tooltip(const char* text);
    IDirect3DTexture9** Image(const std::string& folder, const std::string& file);
    std::string LettersKey(const std::wstring& english_name);
    IDirect3DTexture9** ItemImage(const std::wstring& english_name);
    void DrawImage(IDirect3DTexture9** texture, float size);
    void GradientRect(ImDrawList* draw_list, const ImVec2& min, const ImVec2& max, std::initializer_list<std::pair<float, int>> alpha_stops, ImU32 color, bool horizontal);
    void RoundedVeil(ImDrawList* draw_list, const ImVec2& min, const ImVec2& max, std::initializer_list<std::pair<float, int>> alpha_stops, ImU32 color, bool horizontal, float rounding, ImDrawFlags corners);
    void EndVeilFrame(std::initializer_list<std::pair<float, int>> alpha_stops);
    bool GameSquareButton(const char* id, const char* icon, bool red, float size);
    bool GhostSquareButton(const char* id, const char* icon, float size);
    void FadedImage(ImDrawList* draw_list, IDirect3DTexture9* texture, const ImVec2& min, const ImVec2& max, int alpha, float rounding);
    void ShadowText(ImDrawList* draw_list, const ImVec2& pos, ImU32 color, const char* text, const char* text_end = nullptr);
}

class QuickBarWidget : public ToolboxWidget {
    QuickBarWidget() { visible = true; }
    ~QuickBarWidget() override = default;

public:
    static QuickBarWidget& Instance()
    {
        static QuickBarWidget instance;
        return instance;
    }

    [[nodiscard]] const char* Name() const override { return "Quick Bar"; }
    [[nodiscard]] const char* Icon() const override { return ICON_FA_TOOLBOX; }

    void Draw(IDirect3DDevice9* pDevice) override;
};

class TodayWidget : public ToolboxWidget {
    TodayWidget() { visible = true; }
    ~TodayWidget() override = default;

public:
    static TodayWidget& Instance()
    {
        static TodayWidget instance;
        return instance;
    }

    [[nodiscard]] const char* Name() const override { return "Today"; }
    [[nodiscard]] const char* Icon() const override { return ICON_FA_CALENDAR_ALT; }

    void Draw(IDirect3DDevice9* pDevice) override;
    void Update(float delta) override;

private:
    bool collapsed = false;
};
