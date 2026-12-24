#include "stdafx.h"

#include <GWCA/GameEntities/Frame.h>
#include <GWCA/GameEntities/Skill.h>
#include <GWCA/Managers/EffectMgr.h>
#include <GWCA/Managers/UIMgr.h>

#include <Modules/LiteEffectTimers.h>
#include <Modules/ToolboxSettings.h>
#include <Utils/FontLoader.h>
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
    const auto font = FontLoader::GetFont();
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
        const auto color = seconds < 10 ? IM_COL32(255, 90, 74, 255) : seconds < 30 ? IM_COL32(240, 160, 60, 255) : IM_COL32(255, 243, 214, 255);
        const auto size = frame->position.GetSizeOnScreen();
        auto bottom_right = frame->position.GetBottomRightOnScreen();
        bottom_right.x += viewport->Pos.x;
        bottom_right.y += viewport->Pos.y;
        auto font_size = std::clamp(size.y * 0.42f, 12.f, 28.f);
        ImGui::PushFont(font, draw_list, font_size);
        auto text_size = ImGui::CalcTextSize(text.c_str());
        if (text_size.x > size.x - 2.f) {
            ImGui::PopFont(draw_list);
            font_size *= (size.x - 2.f) / text_size.x;
            ImGui::PushFont(font, draw_list, font_size);
            text_size = ImGui::CalcTextSize(text.c_str());
        }
        const ImVec2 pos = {bottom_right.x - size.x + (size.x - text_size.x) / 2.f, bottom_right.y - text_size.y - size.y * 0.12f};
        constexpr ImVec2 outline[] = {{-1.f, -1.f}, {1.f, -1.f}, {-1.f, 1.f}, {1.f, 1.f}};
        for (const auto& offset : outline) {
            draw_list->AddText({pos.x + offset.x, pos.y + offset.y}, IM_COL32(0, 0, 0, 230), text.c_str());
        }
        draw_list->AddText(pos, color, text.c_str());
        ImGui::PopFont(draw_list);
    }
}

void LiteEffectTimers::DrawLiteSettings()
{
    Lite::SectionLabel("EFFETS");
    ToolboxSettings::LiteModuleSwitch(Instance(), "Secondes sur les effets", "Le temps exact qui reste sur chaque effet au-dessus de ta barre : pcons, enchantements, sorts reçus. Orange sous 30 s, rouge sous 10 s");
}
