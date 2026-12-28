#include "stdafx.h"

#include <GWCA/GameEntities/Frame.h>
#include <GWCA/GameEntities/Skill.h>
#include <GWCA/Managers/EffectMgr.h>
#include <GWCA/Managers/UIMgr.h>

#include <ImGuiAddons.h>
#include <Modules/LiteEffectTimers.h>
#include <Modules/ToolboxSettings.h>
#include <Widgets/LiteWidgets.h>

namespace {
    struct EffectTimer {
        GW::Constants::SkillID skill_id;
        DWORD remaining;
        float duration;
    };

    ImU32 TimeLeftColor(const DWORD seconds_left, const float duration)
    {
        const auto red_from = std::clamp(std::round(duration * 0.25f), 3.f, 30.f);
        const auto orange_from = std::clamp(std::round(duration * 0.5f), red_from + 2.f, 120.f);
        if (seconds_left <= red_from) {
            return IM_COL32(255, 90, 74, 255);
        }
        if (seconds_left <= orange_from) {
            return IM_COL32(255, 171, 122, 255);
        }
        return IM_COL32(243, 230, 196, 255);
    }
}

void LiteEffectTimers::Draw(IDirect3DDevice9*)
{
    const auto effects_frame = GW::UI::GetFrameByLabel(L"Effects");
    const auto effects = GW::Effects::GetPlayerEffects();
    if (!effects_frame || !effects) {
        return;
    }
    static std::vector<EffectTimer> longest_by_skill;
    longest_by_skill.clear();
    for (const auto& effect : *effects) {
        if (effect.duration <= 0.f) {
            continue;
        }
        const auto remaining = effect.GetTimeRemaining();
        if (!remaining) {
            continue;
        }
        const auto found = std::ranges::find(longest_by_skill, effect.skill_id, &EffectTimer::skill_id);
        if (found == longest_by_skill.end()) {
            longest_by_skill.push_back({effect.skill_id, remaining, effect.duration});
        }
        else if (found->remaining < remaining) {
            found->remaining = remaining;
            found->duration = effect.duration;
        }
    }
    if (longest_by_skill.empty()) {
        return;
    }
    const auto viewport = ImGui::GetMainViewport();
    const auto draw_list = ImGui::GetBackgroundDrawList(viewport);
    for (const auto& [skill_id, remaining, duration] : longest_by_skill) {
        const auto frame = GW::UI::GetChildFrame(effects_frame, static_cast<uint32_t>(skill_id) + 0x4);
        if (!frame) {
            continue;
        }
        const auto seconds = (remaining + 999) / 1000;
        const auto minutes = (seconds + 59) / 60;
        const auto text = minutes > 60    ? std::format("{} h {:02}", minutes / 60, minutes % 60)
                          : seconds > 600 ? std::format("{} min", minutes)
                          : seconds >= 60 ? std::format("{}:{:02}", seconds / 60, seconds % 60)
                                          : std::format("{} s", seconds);
        const auto color = TimeLeftColor(seconds, duration);
        const auto size = frame->position.GetSizeOnScreen();
        const auto screen_max = frame->position.GetBottomRightOnScreen();
        const auto icon_max = ImVec2(screen_max.x + viewport->Pos.x, screen_max.y + viewport->Pos.y);
        const auto icon_min = ImVec2(icon_max.x - size.x, icon_max.y - size.y);
        if (ToolboxSettings::center_countdowns) {
            draw_list->AddRectFilled(icon_min, icon_max, IM_COL32(8, 6, 4, 102));
        }
        Lite::Countdown(draw_list, icon_min, icon_max, color, text.c_str(), size.y * 0.08f);
    }
}

void LiteEffectTimers::DrawLiteSettings()
{
    Lite::SectionLabel("DÉCOMPTE");
    ToolboxSettings::LiteModuleSwitch(Instance(), "Secondes sur les effets");
    ImGui::TextUnformatted("Place du chiffre, effets et compétences");
    if (Lite::Chip("En bas à droite", !ToolboxSettings::center_countdowns)) {
        ToolboxSettings::center_countdowns = false;
    }
    ImGui::SameLine(0.f, 6.f * ImGui::FontScale());
    if (Lite::Chip("Centré", ToolboxSettings::center_countdowns)) {
        ToolboxSettings::center_countdowns = true;
    }
}
