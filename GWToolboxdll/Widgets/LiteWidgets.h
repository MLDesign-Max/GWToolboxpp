#pragma once

#include <ToolboxWidget.h>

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

private:
    bool collapsed = false;
};
