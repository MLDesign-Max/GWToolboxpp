#pragma once

#include <ToolboxWidget.h>

class Pcon;

class LitePconsWidget : public ToolboxWidget {
    LitePconsWidget() { visible = true; }
    ~LitePconsWidget() override = default;

public:
    static LitePconsWidget& Instance()
    {
        static LitePconsWidget instance;
        return instance;
    }

    [[nodiscard]] const char* Name() const override { return "Lite Pcons"; }
    [[nodiscard]] const char* Icon() const override { return ICON_FA_BIRTHDAY_CAKE; }

    struct Settings {
        bool collapsed = false;
        int columns = 5;
        int alert_threshold = 5;
    };

    void Draw(IDirect3DDevice9* pDevice) override;
    void LoadSettings(SettingsDoc& doc, ToolboxIni* legacy) override;
    void SaveSettings(SettingsDoc& doc) override;
    void DrawLiteSettings();
    void ShowToast(std::string text);
    [[nodiscard]] bool LowStock() const;

    static IDirect3DTexture9** PconIcon(Pcon* pcon);
    static void DrawPconGroups(float icon_size, bool labels, const std::function<bool(const Pcon*)>& is_on, const std::function<void(Pcon*)>& toggle);

private:
    Settings settings;
    std::string toast_text;
    clock_t toast_started = 0;
    size_t last_rows = 0;
    int regrow_frames = 0;
    ImVec2 last_bottom_left = {-1.f, -1.f};

    void DrawToast() const;
};
