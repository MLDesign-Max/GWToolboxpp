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
    bool PinButton(const char* id, bool pinned, float size);
    void FadedImage(ImDrawList* draw_list, IDirect3DTexture9* texture, const ImVec2& min, const ImVec2& max, int alpha, float rounding);
    void SectionLabel(const char* text);
    ImVec2 SwitchSize();
    void DrawSwitch(ImDrawList* draw_list, const ImVec2& min, bool on);
    bool SwitchRow(const char* label, bool* value, const char* help = nullptr, float width = 0.f);
    bool Chip(const char* label, bool on);
    std::string FitText(const char* text, float max_width);
    void ShadowText(ImDrawList* draw_list, const ImVec2& pos, ImU32 color, const char* text, const char* text_end = nullptr);
    void Countdown(ImDrawList* draw_list, const ImVec2& icon_min, const ImVec2& icon_max, ImU32 color, const char* text, float bottom_margin = 0.f);

    struct Shortcut {
        int key = 0;
        bool ctrl = false;
        bool shift = false;
        bool alt = false;
        bool operator==(const Shortcut&) const = default;
    };
    struct ShortcutEntry {
        std::string label;
        Shortcut* shortcut;
    };
    std::string ShortcutName(const Shortcut& shortcut);
    bool CaptureShortcutKey(WPARAM key);
    void CancelShortcutCapture();
    bool ShortcutTypingBlocked(WPARAM key);
    Shortcut PressedShortcut(WPARAM key);
    float ShortcutKeyWidth(const Shortcut* shortcut);
    void ShortcutKey(Shortcut* shortcut, const ImVec2& min, float height);
    void ShortcutConflict(Shortcut* shortcut);
    void ShortcutRow(const char* label, Shortcut* shortcut, float width = 0.f, const char* tag = nullptr);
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

    using Shortcut = Lite::Shortcut;
    struct Shortcuts {
        Shortcut travel = {'T', true, false, false};
        Shortcut today = {'J', true, false, false};
        Shortcut chest = {'B', true, false, false};
        Shortcut character = {'R', true, false, false};
        Shortcut armory = {};
        Shortcut builds = {'K', true, false, false};
        Shortcut settings_window = {};
        Shortcut pcons = {'P', false, false, true};
        Shortcut completion = {};
    };
    struct Bar {
        bool bar_folded = false;
        bool show_chest = true;
        bool show_travel = true;
        bool show_today = true;
        bool show_armory = true;
        bool show_pcons = true;
        bool show_completion = true;
        bool show_builds = false;
        bool show_character = true;
        bool show_settings = true;
    };

    void Draw(IDirect3DDevice9* pDevice) override;
    bool WndProc(UINT Message, WPARAM wParam, LPARAM lParam) override;
    void LoadSettings(SettingsDoc& doc, ToolboxIni* legacy) override;
    void SaveSettings(SettingsDoc& doc) override;
    void DrawShortcutSettings();
    void DrawIconSettings();
    void DrawToolboxMenu(bool* open);
    std::vector<Lite::ShortcutEntry> ShortcutEntries();

private:
    Shortcuts shortcuts;
    Bar bar;
    bool confirming_quit = false;
    void DrawQuitRow(float content_width);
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
