#include "stdafx.h"

#include <GWCA/GameEntities/Frame.h>
#include <GWCA/GameEntities/Skill.h>
#include <GWCA/Managers/EffectMgr.h>
#include <GWCA/Managers/UIMgr.h>

#include <ImGuiAddons.h>
#include <Modules/LiteEffectTimers.h>
#include <Modules/ToolboxSettings.h>
#include <Widgets/LiteWidgets.h>

void LiteEffectTimers::Draw(IDirect3DDevice9*)
{
    const auto effects_frame = GW::UI::GetFrameByLabel(L"Effects");
    const auto effects = GW::Effects::GetPlayerEffects();
    if (!effects_frame || !effects) {
        return;
    }
    static std::vector<std::pair<GW::Constants::SkillID, DWORD>> longest_by_skill;
    longest_by_skill.clear();
    for (const auto& effect : *effects) {
        if (effect.duration <= 0.f) {
            continue;
        }
        const auto remaining = effect.GetTimeRemaining();
        if (!remaining) {
            continue;
        }
        const auto found = std::ranges::find(longest_by_skill, effect.skill_id, &std::pair<GW::Constants::SkillID, DWORD>::first);
        if (found == longest_by_skill.end()) {
            longest_by_skill.emplace_back(effect.skill_id, remaining);
        }
        else {
            found->second = std::max(found->second, remaining);
        }
    }
    if (longest_by_skill.empty()) {
        return;
    }
    const auto viewport = ImGui::GetMainViewport();
    const auto draw_list = ImGui::GetBackgroundDrawList(viewport);
    for (const auto& [skill_id, remaining] : longest_by_skill) {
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
        const auto color = seconds < 10 ? IM_COL32(255, 90, 74, 255) : seconds < 30 ? IM_COL32(255, 171, 122, 255) : IM_COL32(243, 230, 196, 255);
        const auto size = frame->position.GetSizeOnScreen();
        auto bottom_right = frame->position.GetBottomRightOnScreen();
        bottom_right.x += viewport->Pos.x;
        bottom_right.y += viewport->Pos.y;
        const auto edge = std::min(size.x, size.y);
        const auto pad = std::max(2.f, edge / 20.f);
        auto font_size = std::max(11.f, edge * 0.3f);
        ImGui::PushFont(nullptr, draw_list, font_size);
        auto text_size = ImGui::CalcTextSize(text.c_str());
        const auto max_text_width = size.x - 4.f * pad;
        if (text_size.x > max_text_width) {
            ImGui::PopFont(draw_list);
            font_size *= max_text_width / text_size.x;
            ImGui::PushFont(nullptr, draw_list, font_size);
            text_size = ImGui::CalcTextSize(text.c_str());
        }
        const auto badge_max = ImVec2(bottom_right.x - pad, bottom_right.y - pad - size.y * 0.08f);
        const auto badge_min = ImVec2(badge_max.x - text_size.x - 2.f * pad, badge_max.y - text_size.y);
        draw_list->AddRectFilled(badge_min, badge_max, IM_COL32(8, 6, 4, 218), 2.f);
        draw_list->AddText({badge_min.x + pad, badge_min.y}, color, text.c_str());
        ImGui::PopFont(draw_list);
    }
}

void LiteEffectTimers::DrawLiteSettings()
{
    Lite::SectionLabel("EFFETS");
    ToolboxSettings::LiteModuleSwitch(Instance(), "Secondes sur les effets", "Le temps exact qui reste sur chaque effet au-dessus de ta barre : pcons, enchantements, sorts reçus. Orange sous 30 s, rouge sous 10 s");
}
