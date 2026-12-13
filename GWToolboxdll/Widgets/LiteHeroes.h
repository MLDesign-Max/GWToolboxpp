#pragma once

#include <ToolboxModule.h>
#include <Widgets/LiteWidgets.h>

class LiteHeroes : public ToolboxModule {
    LiteHeroes() = default;
    ~LiteHeroes() override = default;

public:
    static LiteHeroes& Instance()
    {
        static LiteHeroes instance;
        return instance;
    }

    [[nodiscard]] const char* Name() const override { return "Lite Heroes"; }
    [[nodiscard]] const char* Icon() const override { return ICON_FA_FLAG; }

    struct Spot {
        float degree = 0.f;
        float distance = 0.f;
    };
    struct Formation {
        std::string name;
        Lite::Shortcut key;
        std::vector<Spot> spots;
    };
    struct Settings {
        bool show_ring = true;
        bool face_target = false;
        Lite::Shortcut flag_all = {'0', false, false, true};
        std::vector<Lite::Shortcut> flag_hero;
        std::vector<Formation> formations;
    };

    void LoadSettings(SettingsDoc& doc, ToolboxIni* legacy) override;
    void SaveSettings(SettingsDoc& doc) override;

    void DrawRing(const ImVec2& center, float radius);
    void DrawSettings();
    bool OnShortcut(const Lite::Shortcut& pressed);
    std::vector<Lite::ShortcutEntry> ShortcutEntries();

private:
    Settings settings;
    int applied_formation = -1;
    int selected_formation = 0;
    int renaming_formation = -1;
    char rename_buffer[64] = "";

    void EnsureDefaults();
    void ApplyFormation(int index);
    void CopyFlags(Formation& formation);
    void DrawFormationMenu();
    void DrawRadar(Formation& formation, float size);
};
