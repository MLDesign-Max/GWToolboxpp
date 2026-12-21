#pragma once

#include <ToolboxWidget.h>

class VanquishWidget : public ToolboxWidget {
    VanquishWidget() = default;
    ~VanquishWidget() override = default;

public:
    static VanquishWidget& Instance()
    {
        static VanquishWidget instance;
        return instance;
    }

    [[nodiscard]] const char* Name() const override { return "Vanquish"; }

    [[nodiscard]] const char* Icon() const override { return ICON_FA_SKULL; }

    void Initialize() override;
    void SignalTerminate() override;
    void Draw(IDirect3DDevice9* pDevice) override;
    static void DrawLiteBeamSettings();

    void DrawSettingsInternal() override;
};
