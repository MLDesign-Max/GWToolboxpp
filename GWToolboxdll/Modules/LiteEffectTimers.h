#pragma once

#include <ToolboxModule.h>

class LiteEffectTimers : public ToolboxModule {
    LiteEffectTimers() = default;
    ~LiteEffectTimers() override = default;

public:
    static LiteEffectTimers& Instance()
    {
        static LiteEffectTimers instance;
        return instance;
    }

    [[nodiscard]] const char* Name() const override { return "Lite Effect Timers"; }
    [[nodiscard]] const char* Description() const override { return "Shows the exact time left on each timed effect icon of the game's effects bar."; }
    [[nodiscard]] const char* Icon() const override { return ICON_FA_HISTORY; }
    [[nodiscard]] bool HasSettings() override { return false; }

    void Draw(IDirect3DDevice9* device) override;
    static void DrawLiteSettings();
};
