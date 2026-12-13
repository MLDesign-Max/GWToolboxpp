#include "stdafx.h"

#include <GWCA/Constants/Constants.h>

#include <GWCA/Context/GameContext.h>

#include <GWCA/GameContainers/Array.h>
#include <GWCA/GameEntities/Agent.h>
#include <GWCA/GameEntities/Skill.h>

#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/ChatMgr.h>
#include <GWCA/Managers/AgentMgr.h>
#include <GWCA/Managers/SkillbarMgr.h>
#include <GWCA/Managers/UIMgr.h>
#include <GWCA/Managers/GameThreadMgr.h>

#include <Utils/GuiUtils.h>
#include <Logger.h>

#include <Modules/Resources.h>
#include <Windows/BuildsWindow.h>
#include <Windows/PconsWindow.h>
#include <Windows/HeroBuildsWindow.h>
#include <Widgets/LiteWidgets.h>
#include <Widgets/LitePcons.h>

#include <GWToolbox.h>
#include <Utils/TeamBuild.h>
#include <Utils/TextUtils.h>
#include <Utils/ToolboxUtils.h>
#include <Color.h>

namespace {

    std::vector<TeamBuild> teambuilds{};
    std::vector<Build> preferred_skill_order_builds{};

    bool builds_changed = false;

    namespace LiteBuilds {
        int tab = 0;
        int open_folder = 0;
        int open_hero_team = 0;
        int selected_folder = -1;
        int selected_build = -1;
        char search[64] = {};
        char new_name[64] = {};
        char new_code[128] = {};
        GW::Constants::SkillID AnniversaryElite(const GW::Constants::Profession profession)
        {
            using GW::Constants::Profession;
            using GW::Constants::SkillID;
            switch (profession) {
                case Profession::Warrior: return SkillID::Seven_Weapon_Stance;
                case Profession::Ranger: return SkillID::Together_as_one;
                case Profession::Monk: return SkillID::Judgement_Strike;
                case Profession::Necromancer: return SkillID::Soul_Taker;
                case Profession::Mesmer: return SkillID::Time_Ward;
                case Profession::Elementalist: return SkillID::Over_the_Limit;
                case Profession::Ritualist: return SkillID::Weapons_of_Three_Forges;
                case Profession::Paragon: return SkillID::Heroic_Refrain;
                case Profession::Dervish: return SkillID::Vow_of_Revolution;
                default: return SkillID::Shadow_Theft;
            }
        }

        std::string ProfessionPair(const GW::SkillbarMgr::SkillTemplate* decoded)
        {
            if (!decoded) {
                return "Code invalide";
            }
            const auto secondary = decoded->secondary == GW::Constants::Profession::None ? "any" : GW::Constants::GetProfessionAcronym(decoded->secondary);
            return std::format("{}/{}", GW::Constants::GetProfessionAcronym(decoded->primary), secondary);
        }

        std::string ProfessionNames(const GW::SkillbarMgr::SkillTemplate* decoded)
        {
            if (!decoded) {
                return "Code invalide";
            }
            const auto secondary = decoded->secondary == GW::Constants::Profession::None ? std::string("sans 2de profession") : ToolboxUtils::GetProfessionName(decoded->secondary)->string();
            return std::format("{} / {}", ToolboxUtils::GetProfessionName(decoded->primary)->string(), secondary);
        }

        ImVec2 ProfessionStackSize()
        {
            return {22.f * ImGui::FontScale(), 19.f * ImGui::FontScale()};
        }

        void ProfessionStack(ImDrawList* draw_list, const ImVec2& pos, const GW::SkillbarMgr::SkillTemplate* decoded)
        {
            const auto scale = ImGui::FontScale();
            if (decoded && decoded->secondary != GW::Constants::Profession::None) {
                const auto secondary = Resources::GetProfessionIcon(decoded->secondary);
                const auto min = ImVec2(pos.x + 9.f * scale, pos.y + 7.f * scale);
                if (secondary && *secondary) {
                    draw_list->AddImage(*secondary, min, {min.x + 12.f * scale, min.y + 12.f * scale}, {0.f, 0.f}, {1.f, 1.f}, IM_COL32(255, 255, 255, 153));
                }
            }
            const auto primary = Resources::GetProfessionIcon(decoded ? decoded->primary : GW::Constants::Profession::None);
            if (primary && *primary) {
                draw_list->AddImage(*primary, pos, {pos.x + 16.f * scale, pos.y + 16.f * scale});
            }
            if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(pos, {pos.x + ProfessionStackSize().x, pos.y + ProfessionStackSize().y})) {
                ImGui::SetTooltip("%s", ProfessionNames(decoded).c_str());
            }
        }

        void SkillStrip(const GW::Constants::SkillID* skills, const float size, const float gap, const int alpha = 255)
        {
            const auto pos = ImGui::GetCursorScreenPos();
            const auto draw_list = ImGui::GetWindowDrawList();
            for (int i = 0; i < 8; i++) {
                const auto skill_id = skills ? skills[i] : GW::Constants::SkillID::No_Skill;
                const auto min = ImVec2(pos.x + i * (size + gap), pos.y);
                const auto max = ImVec2(min.x + size, min.y + size);
                const auto texture = skill_id != GW::Constants::SkillID::No_Skill ? Resources::GetSkillImage(skill_id) : nullptr;
                if (texture && *texture) {
                    draw_list->AddImage(*texture, min, max, {0.f, 0.f}, {1.f, 1.f}, IM_COL32(255, 255, 255, alpha));
                }
                else {
                    draw_list->AddRectFilled(min, max, IM_COL32(20, 16, 12, 220), 2.f);
                }
                const auto skill = skill_id != GW::Constants::SkillID::No_Skill ? GW::SkillbarMgr::GetSkillConstantData(skill_id) : nullptr;
                draw_list->AddRect(min, max, skill && skill->IsElite() ? IM_COL32(233, 205, 132, 255) : IM_COL32(0, 0, 0, 220), 2.f, 0, 1.f);
                if (skill && ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(min, max)) {
                    ImGui::SetTooltip("%s", Resources::GetSkillName(skill_id)->string().c_str());
                }
            }
            ImGui::Dummy({8.f * size + 7.f * gap, size});
        }

        bool FolderRow(const char* name, const size_t count, const char* unit, const bool open, bool* edit_clicked)
        {
            const auto scale = ImGui::FontScale();
            const auto width = ImGui::GetContentRegionAvail().x;
            const auto height = 30.f * scale;
            const auto pos = ImGui::GetCursorScreenPos();
            ImGui::PushID(name);
            const auto clicked = ImGui::InvisibleButton("##folder", {width, height});
            const auto hovered = ImGui::IsItemHovered();
            const auto draw_list = ImGui::GetWindowDrawList();
            const auto line = ImGui::GetTextLineHeight();
            const auto text_y = pos.y + (height - line) / 2.f;
            const auto gold = ImGui::GetColorU32(Lite::gold);
            draw_list->AddText({pos.x, text_y}, gold, open ? ICON_FA_CARET_DOWN : ICON_FA_CARET_RIGHT);
            draw_list->AddText({pos.x + 14.f * scale, text_y}, gold, open ? ICON_FA_FOLDER_OPEN : ICON_FA_FOLDER);
            const auto name_x = pos.x + 36.f * scale;
            const auto font = Lite::TitleFont();
            if (font) {
                ImGui::PushFont(font, 0.f);
            }
            const auto title_line = ImGui::GetTextLineHeight();
            const auto name_size = ImGui::CalcTextSize(name);
            Lite::ShadowText(draw_list, {name_x, pos.y + (height - title_line) / 2.f}, gold, name);
            if (font) {
                ImGui::PopFont();
            }
            const auto count_text = std::format("· {} {}", count, unit);
            draw_list->AddText({name_x + name_size.x + 6.f * scale, text_y}, ImGui::GetColorU32(Lite::muted), count_text.c_str());
            if (edit_clicked && hovered) {
                const auto pencil_size = ImGui::CalcTextSize(ICON_FA_PEN);
                const auto pencil_min = ImVec2(pos.x + width - pencil_size.x - 4.f * scale, text_y);
                const auto pencil_hovered = ImGui::IsMouseHoveringRect(pencil_min, {pencil_min.x + pencil_size.x, pencil_min.y + pencil_size.y});
                draw_list->AddText(pencil_min, pencil_hovered ? gold : ImGui::GetColorU32(Lite::muted), ICON_FA_PEN);
                if (pencil_hovered) {
                    ImGui::SetTooltip("Modifier le dossier : renommer, supprimer, changer les builds");
                }
                *edit_clicked = clicked && pencil_hovered;
            }
            ImGui::PopID();
            return clicked && !(edit_clicked && *edit_clicked);
        }

        bool NameRow(const char* id, const GW::SkillbarMgr::SkillTemplate* decoded, const char* name, const bool selected, bool* hovered_out)
        {
            const auto scale = ImGui::FontScale();
            const auto window_left = ImGui::GetWindowPos().x;
            const auto window_right = window_left + ImGui::GetWindowWidth();
            const auto width = ImGui::GetContentRegionAvail().x;
            const auto height = 28.f * scale;
            const auto pos = ImGui::GetCursorScreenPos();
            const auto clicked = ImGui::InvisibleButton(id, {width, height});
            const auto hovered = ImGui::IsItemHovered();
            *hovered_out = hovered;
            const auto draw_list = ImGui::GetWindowDrawList();
            if (selected) {
                Lite::GradientRect(draw_list, {window_left, pos.y}, {window_right, pos.y + height}, {{0.f, 64}, {1.f, 10}}, IM_COL32(184, 135, 62, 0), true);
                draw_list->AddRectFilled({window_left, pos.y}, {window_left + 2.f * scale, pos.y + height}, IM_COL32(233, 205, 132, 255));
            }
            else if (hovered) {
                draw_list->AddRectFilled({window_left, pos.y}, {window_right, pos.y + height}, IM_COL32(233, 205, 132, 20));
            }
            const auto stack = ProfessionStackSize();
            ProfessionStack(draw_list, {pos.x + 6.f * scale, pos.y + (height - stack.y) / 2.f}, decoded);
            const auto text_x = pos.x + 6.f * scale + stack.x + 6.f * scale;
            const auto line = ImGui::GetTextLineHeight();
            const auto clip_max = ImVec2(pos.x + width - 4.f * scale, pos.y + height);
            const auto color = selected ? ImGui::GetColorU32(Lite::gold) : hovered ? IM_COL32(255, 250, 240, 255) : IM_COL32(241, 233, 216, 255);
            const auto shown = Lite::FitText(name, clip_max.x - text_x);
            Lite::ShadowText(draw_list, {text_x, pos.y + (height - line) / 2.f}, color, shown.c_str());
            return clicked;
        }
    }

    BuildsWindow::Settings settings;
    bool order_by_index = !settings.order_by_name;

    bool preferred_skill_orders_visible = false;

    GuiUtils::EncString preferred_skill_order_tooltip;
    char preferred_skill_order_code[128] = { 0 };

    bool order_by_changed = false;

    constexpr auto INI_FILENAME = L"builds.ini"; // legacy, read-only fallback
    constexpr auto JSON_FILENAME = L"builds.json";
    GW::HookEntry ChatCmd_HookEntry;
    GW::HookEntry OnUIMessage_HookEntry;

    // Locator for a build within a teambuild
    struct BuildRef {
        TeamBuild* tb = nullptr;
        size_t idx = 0;
        bool valid() const { return tb != nullptr && idx < tb->builds.size(); }
        Build* build() const { return valid() ? &tb->builds[idx] : nullptr; }
    };

    bool PrefillBuildFromAgent(uint32_t agent_id, Build& build)
    {
        const auto current_skill_bar = GW::SkillbarMgr::GetSkillbar(agent_id);
        if (!current_skill_bar || !current_skill_bar->IsValid()) return false;

        GW::SkillbarMgr::SkillTemplate skill_template;
        if (!GW::SkillbarMgr::GetSkillTemplate(agent_id, skill_template)) return false;

        char build_code[128];
        if (GW::SkillbarMgr::EncodeSkillTemplate(skill_template, build_code, sizeof(build_code))) {
            build.code = build_code;
        }

        build.name = std::format("{}/{}", ToolboxUtils::GetProfessionAcronym(skill_template.primary)->string(), ToolboxUtils::GetProfessionAcronym(skill_template.secondary)->string());

        wchar_t encoded_name[8] = {0};

        for (size_t i = 0; i < 8; i++) {
            const auto skill_id = skill_template.skills[i];
            if (skill_id != GW::Constants::SkillID(0)) {
                const auto* skill_data = GW::SkillbarMgr::GetSkillConstantData(skill_id);
                if (skill_data && skill_data->IsElite()) {
                    GW::UI::UInt32ToEncStr(skill_data->name, encoded_name, _countof(encoded_name));
                    GW::UI::AsyncDecodeStr(
                        encoded_name,
                        [](void* param, const wchar_t* s) {
                            if (s && *s)
                                static_cast<Build*>(param)->name += std::format(" - {}", TextUtils::WStringToString(s));
                        },
                        &build
                    );
                    break;
                }
            }
        }
        return true;
    }

    void ClearAllBuilds() {
        teambuilds.clear();
        preferred_skill_order_builds.clear();
    }

    // Pass array of skills for a bar; if a preferred order is found, returns a new array of skills in order, otherwise nullptr.
    const GW::Constants::SkillID* GetPreferredSkillOrder(const GW::Constants::SkillID* skill_ids, Build** build_out = nullptr)
    {
        for (auto& build : preferred_skill_order_builds) {
            bool found = false;
            const auto skills = build.Skills();
            for (size_t i = 0; skills && i < 8; i++) {
                found = false;
                for (size_t j = 0; !found && j < 8; j++) {
                    const auto* skill = GW::SkillbarMgr::GetSkillConstantData(skill_ids[j]);
                    found = skill && (skill->skill_id == skills[i] || skill->skill_id_pvp == skills[i]);
                }
                if (!found) {
                    break;
                }
            }
            if (found) {
                if (build_out)
                    *build_out = &build;
                return skills;
            }
        }
        return nullptr;
    }

    // Triggered when a set of skills is about to be loaded on player or hero
    void OnUIMessage(GW::HookStatus*, GW::UI::UIMessage message_id, void* wparam, void*) {
        switch (message_id) {
        case GW::UI::UIMessage::kSendLoadSkillTemplate: {
            const auto packet = (GW::UI::UIPacket::kSendLoadSkillTemplate*)wparam;
            const auto skills = packet->skill_template ? packet->skill_template->skills : nullptr;
            ASSERT(skills);
            const auto found = GetPreferredSkillOrder(skills);
            if (found && memcmp(skills, found, sizeof(*skills) * 8) != 0) {
                memcpy(skills, found, sizeof(*skills) * 8);
                Log::Flash("Preferred skill order loaded");
            }
        } break;
        }
    }

    bool BuildSkillTemplateString(const TeamBuild& tbuild, size_t idx, std::string* out)
    {
        if (!out || idx >= tbuild.builds.size())
            return false;
        const Build& build = tbuild.builds[idx];
        if (build.name.empty() && build.code.empty())
            return false;

        if (build.name.empty()) {
            *out = std::format("[{} {};{}]", tbuild.name, idx + 1, build.code);
            return true;
        }
        if (build.code.empty()) {
            *out = build.name;
            return true;
        }
        if (tbuild.show_numbers) {
            *out = std::format("[{} - {};{}]", idx + 1, build.name, build.code);
            return true;
        }
        *out = std::format("[{};{}]", build.name, build.code);
        return true;
    }

    void SendPcons(const TeamBuild& tbuild, size_t idx, const bool include_build_name = false)
    {
        if (idx >= tbuild.builds.size()) return;
        const Build& build = tbuild.builds[idx];
        if (build.pcons.empty()) return;

        std::string pconsStr("[Pcons] ");
        if (include_build_name) {
            if (build.name.empty())
                pconsStr = std::format("[Pcons][{} {}] ", tbuild.name, idx + 1);
            else
                pconsStr = std::format("[Pcons][{}] ", build.name);
        }
        size_t cnt = 0;
        for (const auto pcon : PconsWindow::Instance().pcons) {
            if (!build.pcons.contains(pcon->ini))
                continue;
            if (cnt)
                pconsStr += ", ";
            cnt = 1;
            pconsStr += pcon->abbrev;
        }
        if (cnt)
            Build::EnqueueSend(pconsStr);
    }

    BuildRef Find(const char* tbuild_name = nullptr, const char* build_name = nullptr) {
        if (!build_name)
            return {};
        GW::SkillbarMgr::SkillTemplate t;
        const auto prof = static_cast<GW::Constants::Profession>(GW::Agents::GetControlledCharacter()->primary);
        const bool is_skill_template = DecodeSkillTemplate(t, build_name);
        if (is_skill_template && t.primary != prof) {
            Log::Error("Invalid profession for %s (%s)", build_name, ToolboxUtils::GetProfessionAcronym(t.primary)->string().c_str());
            return {};
        }
        const std::string tbuild_ws = tbuild_name ? TextUtils::ToLower(tbuild_name) : "";
        const std::string build_ws = TextUtils::ToLower(build_name);

        BuildRef best_match{};
        size_t best_match_pos = 0;

        for (auto& tb : teambuilds) {
            if (tbuild_name && TextUtils::ToLower(tb.name).find(tbuild_ws.c_str()) == std::string::npos)
                continue;
            if (is_skill_template) {
                for (size_t j = 0; j < tb.builds.size(); j++) {
                    if (tb.builds[j].code == build_name) {
                        best_match = {&tb, j};
                    }
                }
            }
            else {
                for (size_t j = 0; j < tb.builds.size(); j++) {
                    const auto text_match_pos = TextUtils::ToLower(tb.builds[j].name).find(build_ws.c_str());
                    if (text_match_pos == std::string::npos)
                        continue;
                    if (!DecodeSkillTemplate(t, tb.builds[j].code.c_str()))
                        continue;
                    if (t.primary != prof)
                        continue;
                    if (best_match.valid() && text_match_pos < best_match_pos)
                        continue;
                    best_match = {&tb, j};
                    best_match_pos = text_match_pos;
                }
            }
        }
        return best_match;
    }

    bool Send(const TeamBuild& tbuild, size_t idx)
    {
        std::string buf;
        if (!BuildSkillTemplateString(tbuild, idx, &buf))
            return false;
        Build::EnqueueSend(buf);
        if (settings.auto_send_pcons)
            SendPcons(tbuild, idx);
        return true;
    }

    void Send(const TeamBuild& tbuild) {
        if (!tbuild.name.empty())
            Build::EnqueueSend(tbuild.name);
        for (size_t j = 0; j < tbuild.builds.size(); j++)
            Send(tbuild, j);
    }

    bool View(const Build& build)
    {
        GW::GameThread::Enqueue([code = build.code, name = build.name] {
            GW::UI::ChatTemplate t = { 0 };

            auto code_ws = TextUtils::StringToWString(code);
            t.code.m_buffer = code_ws.data();
            t.code.m_size = t.code.m_capacity = code_ws.size() + 1;

            auto name_ws = TextUtils::StringToWString(name);
            t.name = name_ws.data();
            SendUIMessage(GW::UI::UIMessage::kOpenTemplate, &t);
        });
        return true;
    }

    bool Load(const TeamBuild& tbuild, size_t idx) {
        if (idx >= tbuild.builds.size()) return false;
        const Build& build = tbuild.builds[idx];
        if (build.code.empty() && build.hero_id == GW::Constants::HeroID::NoHero) return false;
        build.Load();
        return true;
    }

    bool Load(BuildRef ref) {
        if (!ref.valid()) return false;
        return Load(*ref.tb, ref.idx);
    }

    bool Load(const char* tbuild_name, const char* build_name)
    {
        const auto found = Find(tbuild_name, build_name);
        if (!found.valid()) {
            Log::Error("Failed to find build for %s", build_name);
            return false;
        }
        return Load(found);
    }

    bool Load(const char* build_name)
    {
        return Load(nullptr, build_name);
    }

    const char* AddPreferredBuild(const char* code)
    {
        GW::SkillbarMgr::SkillTemplate templ;
        if (!DecodeSkillTemplate(templ, code)) {
            return "Failed to decode skill template from build code";
        }
        Build* found = nullptr;
        if (GetPreferredSkillOrder(templ.skills, &found)) {
            found->code = found->name = code;
            return nullptr;
        }
        preferred_skill_order_builds.push_back(Build(code, code));
        return nullptr;
    }

    bool GetCurrentSkillBar(char* out, const size_t out_len)
    {
        if (!(out && out_len)) return false;
        GW::SkillbarMgr::SkillTemplate skill_template;
        return GetSkillTemplate(GW::Agents::GetControlledCharacterId(), skill_template)
            && EncodeSkillTemplate(skill_template, out, out_len) && DecodeSkillTemplate(skill_template, out);
    }

    void DrawPreferredSkillOrders(IDirect3DDevice9*)
    {
        if (!preferred_skill_orders_visible) {
            return;
        }
        ImGui::SetNextWindowCenter(ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(300, 250), ImGuiCond_FirstUseEver);
        if (!ImGui::Begin("Preferred Skill Orders", &preferred_skill_orders_visible, 0)) {
            ImGui::End();
            return;
        }
        ImGui::Text("When a set of skills is loaded that matches a set from this list, reorder it to match");
        const float skill_height = ImGui::CalcTextSize(" ").y * 2.f;
        ImGui::Indent();
        for (size_t bi = 0; bi < preferred_skill_order_builds.size(); bi++) {
            auto& build = preferred_skill_order_builds[bi];
            const GW::Constants::SkillID* skills = build.Skills();
            for (size_t i = 0; skills && i < 8; i++) {
                if (i) {
                    ImGui::SameLine(0, 0);
                }
                ImGui::ImageCropped(*Resources::GetSkillImage(skills[i]), ImVec2(skill_height, skill_height));
                if (ImGui::IsItemHovered()) {
                    const GW::Skill* s = GW::SkillbarMgr::GetSkillConstantData(skills[i]);
                    if (s) {
                        preferred_skill_order_tooltip.reset(s->name);
                        ImGui::SetTooltip("%s", preferred_skill_order_tooltip.string().c_str());
                    }
                }
            }
            ImGui::SameLine();
            char btn_label[48];
            snprintf(btn_label, sizeof(btn_label), "%s Remove###remove_preferred_skill_order_%zu", reinterpret_cast<const char*>(ICON_FA_TRASH), bi);
            if (ImGui::Button(btn_label, ImVec2(0, skill_height))) {
                preferred_skill_order_builds.erase(preferred_skill_order_builds.begin() + static_cast<ptrdiff_t>(bi));
                Log::Flash("Preferred skill order removed");
                break;
            }
        }
        ImGui::Unindent();
        ImGui::Separator();
        ImGui::InputText("Build code###preferred_skill_order_code", preferred_skill_order_code, sizeof(preferred_skill_order_code));
        ImGui::SameLine();
        const bool add_current = ImGui::Button(ICON_FA_COPY "###use_current_build_code");
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Copy current build");
        }
        if (add_current) {
            GetCurrentSkillBar(preferred_skill_order_code, sizeof(preferred_skill_order_code));
        }

        if (ImGui::Button("Add###add_preferred_skill_order")) {
            const char* err = AddPreferredBuild(preferred_skill_order_code);
            if (err) {
                Log::Warning("%s", err);
            }
            else {
                builds_changed = true;
                Log::Flash("Preferred skill order updated");
            }
        }
        ImGui::End();
    }

    const char* BuildName(const unsigned int idx)
    {
        if (idx < teambuilds.size()) {
            return teambuilds[idx].name.c_str();
        }
        return nullptr;
    }

    // Load builds from the Guild Wars Templates directory
    bool LoadFromBuildsFolder();
    // Save toolbox builds to Guild Wars Templates directory
    bool SaveToBuildsFolder();

    void LoadFromJson(const std::filesystem::path& path)
    {
        std::string buffer;
        BuildsWindow::BuildsFile file;
        if (!Resources::ReadFile(path, buffer) || glz::read<glz::opts{.error_on_unknown_keys = false}>(file, buffer)) {
            Log::Warning("Failed to read %ls", path.filename().c_str());
            return;
        }
        for (const auto& code : file.preferred_skill_orders) {
            AddPreferredBuild(code.c_str());
        }
        for (const auto& entry : file.teambuilds) {
            TeamBuild tbuild(entry.name, entry.ui_id);
            tbuild.has_hero_slots = false;
            tbuild.show_numbers = entry.show_numbers;
            for (const auto& build_entry : entry.builds) {
                Build build(build_entry.name, build_entry.code);
                build.pcons.insert(build_entry.pcons.begin(), build_entry.pcons.end());
                tbuild.builds.push_back(std::move(build));
            }
            teambuilds.push_back(std::move(tbuild));
        }
    }

    // Legacy builds.ini parser; only used when builds.json doesn't exist yet.
    void LoadFromIni()
    {
        ToolboxIni inifile(false, false, false);
        inifile.LoadFile(Resources::GetLegacySettingFile(INI_FILENAME).c_str());

        TNamesDepend entries;
        inifile.GetAllKeys("preferred_skill_orders", entries);
        for (const auto& entry : entries) {
            AddPreferredBuild(entry.pItem);
        }

        entries.clear();
        inifile.GetAllSections(entries);
        for (const auto& entry : entries) {
            if (memcmp(entry.pItem, "builds", 6) != 0) {
                continue;
            }
            const char* section = entry.pItem;
            const int count = inifile.GetLongValue(section, "count", 12);
            const char* saved_ui_id = inifile.GetValue(section, "uiid", "");
            TeamBuild tbuild(inifile.GetValue(section, "buildname", ""), saved_ui_id);
            tbuild.has_hero_slots = false;
            tbuild.show_numbers = inifile.GetBoolValue(section, "showNumbers", true);
            char key[16];
            for (int i = 0; i < count; ++i) {
                snprintf(key, _countof(key), "name%d", i);
                const char* nameval = inifile.GetValue(section, key, "");
                snprintf(key, _countof(key), "template%d", i);
                const char* templateval = inifile.GetValue(section, key, "");
                snprintf(key, _countof(key), "pcons%d", i);
                std::string pconsval = inifile.GetValue(section, key, "");

                Build build(nameval, templateval);

                size_t pos = 0;
                std::string token;
                while ((pos = pconsval.find(",")) != std::string::npos) {
                    token = pconsval.substr(0, pos);
                    build.pcons.emplace(token.c_str());
                    pconsval.erase(0, pos + 1);
                }
                if (pconsval.length()) {
                    build.pcons.emplace(pconsval.c_str());
                }
                tbuild.builds.push_back(std::move(build));
            }
            teambuilds.push_back(std::move(tbuild));
        }
    }

    void LoadFromFile()
    {
        ClearAllBuilds();

        const auto json_path = Resources::GetSettingFile(JSON_FILENAME);
        if (std::filesystem::exists(json_path)) {
            LoadFromJson(json_path);
        }
        else {
            LoadFromIni();
        }
        if (settings.order_by_name) {
            std::ranges::sort(teambuilds, [](const TeamBuild& a, const TeamBuild& b) {
                return _stricmp(a.name.c_str(), b.name.c_str()) < 0;
            });
        }
        // Advance the shared counter past all restored IDs so new builds don't collide.
        for (const auto& tb : teambuilds) {
            uint32_t numeric_id = 0;
            if (std::from_chars(tb.ui_id.data(), tb.ui_id.data() + tb.ui_id.size(), numeric_id).ec == std::errc{})
                TeamBuild::s_cur_ui_id = std::max(TeamBuild::s_cur_ui_id, numeric_id);
        }
        builds_changed = false;
        LoadFromBuildsFolder();
    }

    std::filesystem::path GetBuildsFolder() {
        const auto gw_builds_folder = GW::MemoryMgr::GetBuildsDir();
        if (gw_builds_folder.empty()) return L"";
        return gw_builds_folder / L"GWToolbox" / L"Builds";
    }

    bool SaveToBuildsFolder()
    {
        const auto tb_builds_folder = GetBuildsFolder();
        if (tb_builds_folder.empty()) return false;

        std::set<std::filesystem::path> expected_paths;
        expected_paths.emplace(tb_builds_folder);

        for (const auto& tbuild : teambuilds) {
            if (tbuild.name.empty()) continue;

            const std::filesystem::path tbuild_folder = tb_builds_folder / TextUtils::SanitiseFilename(tbuild.name);
            expected_paths.emplace(tbuild_folder);

            const auto tbuild_name_path = tbuild_folder / "tbuild.name";
            if (!Resources::WriteFile(tbuild_name_path, tbuild.name)) return false;
            expected_paths.emplace(tbuild_name_path);

            for (size_t j = 0; j < tbuild.builds.size(); j++) {
                const auto& build = tbuild.builds[j];
                if (build.name.empty() && build.code.empty()) continue;

                const std::string file_stem = TextUtils::SanitiseFilename(build.name.empty() ? std::format("Build_{}", j + 1) : build.name);

                if (!build.name.empty()) {
                    const auto p = tbuild_folder / (file_stem + ".name");
                    if (!Resources::WriteFile(p, build.name)) return false;
                    expected_paths.emplace(p);
                }
                if (!build.code.empty()) {
                    const auto p = tbuild_folder / (file_stem + ".txt");
                    if (!Resources::WriteFile(p, build.code)) return false;
                    expected_paths.emplace(p);
                }
                if (!build.pcons.empty()) {
                    const auto p = tbuild_folder / (file_stem + ".pcons");
                    if (!Resources::WriteFile(p, TextUtils::Join({build.pcons.begin(), build.pcons.end()}, "\n"))) return false;
                    expected_paths.emplace(p);
                }
            }
        }
        remove_stale_builds:
        if (std::filesystem::is_directory(tb_builds_folder)) {
            for (const auto& entry : std::filesystem::recursive_directory_iterator(tb_builds_folder)) {
                if (expected_paths.contains(entry.path())) continue;
                std::error_code ec;
                std::filesystem::remove_all(entry.path(), ec);
                if (ec) {
                    Log::Warning("Failed to remove stale build file: %s", ec.message().c_str());
                    break;
                }
                goto remove_stale_builds;
            }
        }

        return true;
    }

    bool LoadFromBuildsFolder()
    {
        const auto tb_builds_folder = GetBuildsFolder();
        if (tb_builds_folder.empty() || !std::filesystem::is_directory(tb_builds_folder)) return false;

        for (const auto& tbuild_entry : std::filesystem::directory_iterator(tb_builds_folder)) {
            if (!tbuild_entry.is_directory()) continue;

            std::string tbuild_name;
            const auto tbuild_name_path = tbuild_entry.path() / "tbuild.name";
            if (!Resources::ReadFile(tbuild_name_path, tbuild_name))
                tbuild_name = TextUtils::WStringToString(tbuild_entry.path().filename().wstring());
            tbuild_name = TextUtils::trim(tbuild_name);

            auto it = std::ranges::find_if(teambuilds, [&](const TeamBuild& tb) {
                return _stricmp(tb.name.c_str(), tbuild_name.c_str()) == 0;
            });
            TeamBuild* tbuild_ptr;
            if (it != teambuilds.end()) {
                tbuild_ptr = &(*it);
            }
            else {
                TeamBuild new_tb(tbuild_name);
                new_tb.has_hero_slots = false;
                teambuilds.push_back(std::move(new_tb));
                tbuild_ptr = &teambuilds.back();
            }

            for (const auto& file_entry : std::filesystem::directory_iterator(tbuild_entry.path())) {
                if (!file_entry.is_regular_file()) continue;
                const auto& path = file_entry.path();
                if (path.extension() != L".txt") continue;

                std::string code;
                if (!Resources::ReadFile(path, code)) continue;
                code = TextUtils::trim(code);
                if (code.empty()) continue;

                const auto stem = path.stem().wstring();

                std::string build_name;
                const auto name_path = path.parent_path() / (stem + L".name");
                if (!Resources::ReadFile(name_path, build_name)) build_name = TextUtils::WStringToString(stem);
                build_name = TextUtils::trim(build_name);

                auto bit = std::ranges::find_if(tbuild_ptr->builds, [&](const Build& b) {
                    return _stricmp(b.name.c_str(), build_name.c_str()) == 0;
                });
                if (bit != tbuild_ptr->builds.end()) {
                    bit->code = code;
                    bit->pcons.clear();
                }
                else {
                    tbuild_ptr->builds.push_back(Build(build_name, code));
                    bit = tbuild_ptr->builds.end() - 1;
                }

                const auto pcons_path = path.parent_path() / (stem + L".pcons");
                std::string pcons_content;
                if (Resources::ReadFile(pcons_path, pcons_content)) {
                    for (const auto& pcon : TextUtils::Split(TextUtils::trim(pcons_content), "\n"))
                        if (!pcon.empty()) bit->pcons.emplace(pcon);
                }
            }
        }

        builds_changed = false;
        return true;
    }

    void SaveToFile()
    {
        BuildsWindow::BuildsFile file;

        for (const auto& build : preferred_skill_order_builds) {
            file.preferred_skill_orders.push_back(build.code);
        }

        for (const auto& tbuild : teambuilds) {
            auto& entry = file.teambuilds.emplace_back();
            entry.name = tbuild.name;
            entry.ui_id = tbuild.ui_id;
            entry.show_numbers = tbuild.show_numbers;
            for (const auto& build : tbuild.builds) {
                auto& build_entry = entry.builds.emplace_back();
                build_entry.name = build.name;
                build_entry.code = build.code;
                build_entry.pcons.assign(build.pcons.begin(), build.pcons.end());
            }
        }

        std::string buffer;
        ASSERT(!glz::write<glz::opts{.prettify = true}>(file, buffer));
        ASSERT(Resources::WriteFile(Resources::GetSettingFile(JSON_FILENAME), buffer));
        SaveToBuildsFolder();
    }

    bool MoveOldBuilds(ToolboxIni* ini)
    {
        if (!teambuilds.empty()) {
            return false;
        }

        bool found_old_build = false;
        TNamesDepend oldentries;
        ini->GetAllSections(oldentries);
        for (const auto& oldentry : oldentries) {
            const char* section = oldentry.pItem;
            if (strncmp(section, "builds", 6) != 0)
                continue;
            const int count = ini->GetLongValue(section, "count", 12);
            TeamBuild tbuild(ini->GetValue(section, "buildname", ""));
            tbuild.has_hero_slots = false;
            tbuild.show_numbers = ini->GetBoolValue(section, "showNumbers", true);
            char namekey[16];
            char templatekey[16];
            for (int i = 0; i < count; ++i) {
                snprintf(namekey, _countof(namekey), "name%d", i);
                snprintf(templatekey, _countof(templatekey), "template%d", i);
                const char* nameval = ini->GetValue(section, namekey, "");
                const char* templateval = ini->GetValue(section, templatekey, "");
                tbuild.builds.push_back(Build(nameval, templateval));
            }
            found_old_build = true;
            teambuilds.push_back(std::move(tbuild));
            ini->Delete(section, nullptr);
        }

        if (found_old_build) {
            builds_changed = true;
            SaveToFile();
            return true;
        }
        return false;
    }

    BuildRef FindBuildFromChatCmd(int argc, const LPWSTR* argv) {
        if (argc > 2) {
            const std::string build_name = TextUtils::WStringToString(argv[2]);
            const std::string team_build_name = TextUtils::WStringToString(argv[1]);
            return Find(team_build_name.c_str(), build_name.c_str());
        }
        if (argc > 1) {
            const std::string build_name = TextUtils::WStringToString(argv[1]);
            return Find(nullptr, build_name.c_str());
        }
        return {};
    }

    void CHAT_CMD_FUNC(CmdLoad)
    {
        if (GW::Map::GetInstanceType() != GW::Constants::InstanceType::Outpost) {
            return;
        }
        if (argc < 2) {
            Log::WarningW(L"Syntax: /%s [teambuild_name] [build_name|build_code]\n/%s [build_name|build_code]", *argv, *argv);
            return;
        }
        Load(FindBuildFromChatCmd(argc, argv));
    }
    void CHAT_CMD_FUNC(CmdPing)
    {
        if (argc < 2) {
            Log::WarningW(L"Syntax: /%s [teambuild_name] [build_name|build_code]\n/%s [build_name|build_code]", *argv, *argv);
            return;
        }
        const auto ref = FindBuildFromChatCmd(argc, argv);
        if (ref.valid()) Send(*ref.tb, ref.idx);
    }

    namespace LiteBuilds {
        const Build* pcons_editing = nullptr;
        std::set<std::string> pcons_draft;

        void DrawBuildPcons(Build& build)
        {
            const auto scale = ImGui::FontScale();
            const auto& style = ImGui::GetStyle();
            if (pcons_editing == &build) {
                Lite::SectionLabel("PCONS DE CE BUILD");
                LitePconsWidget::DrawPconGroups(28.f * scale, false, [](const Pcon* pcon) { return pcons_draft.contains(pcon->ini); }, [](Pcon* pcon) {
                    if (!pcons_draft.erase(pcon->ini)) {
                        pcons_draft.insert(pcon->ini);
                    }
                });
                const auto half = (ImGui::GetContentRegionAvail().x - style.ItemSpacing.x) / 2.f;
                Lite::PushActionButtonStyle();
                if (ImGui::Button(ICON_FA_CHECK " Enregistrer", {half, 0.f})) {
                    build.pcons = pcons_draft;
                    builds_changed = true;
                    pcons_editing = nullptr;
                }
                Lite::PopActionButtonStyle();
                ImGui::SameLine();
                if (ImGui::Button("Annuler", {half, 0.f})) {
                    pcons_editing = nullptr;
                }
                return;
            }
            const auto icon = 20.f * scale;
            const auto square = ImGui::GetFrameHeight();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(Lite::muted, "Pcons");
            auto any = false;
            for (const auto pcon : PconsWindow::Instance().pcons) {
                if (!build.pcons.contains(pcon->ini)) {
                    continue;
                }
                any = true;
                ImGui::SameLine(0.f, 4.f * scale);
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (square - icon) / 2.f);
                Lite::DrawImage(LitePconsWidget::PconIcon(pcon), icon);
                Lite::Tooltip(pcon->chat.empty() ? pcon->ini.c_str() : pcon->chat.c_str());
            }
            if (!any) {
                ImGui::SameLine(0.f, 6.f * scale);
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("aucun");
            }
            ImGui::SameLine(0.f, 6.f * scale);
            if (Lite::GhostSquareButton("##edit_pcons", ICON_FA_PEN, square)) {
                pcons_editing = &build;
                pcons_draft = build.pcons;
            }
            Lite::Tooltip("Modifier les pcons de ce build");
            Lite::SwitchRow("Charger aussi ses pcons", &settings.auto_load_pcons, "Ta barre de pcons prend la liste de ce build");
        }

        void BeginList(const char* id)
        {
            ImGui::SetNextWindowSizeConstraints({0.f, 0.f}, {FLT_MAX, 340.f * ImGui::FontScale()});
            ImGui::BeginChild(id, {0.f, 0.f}, ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoBackground);
        }

        void MutedWrapped(const char* text)
        {
            ImGui::PushTextWrapPos(0.f);
            ImGui::TextColored(Lite::muted, "%s", text);
            ImGui::PopTextWrapPos();
        }

        void DrawMyBuilds()
        {
            const auto scale = ImGui::FontScale();
            const auto& style = ImGui::GetStyle();
            const auto folder_count = static_cast<int>(teambuilds.size());
            if (selected_folder >= folder_count || (selected_folder >= 0 && selected_build >= static_cast<int>(teambuilds[selected_folder].builds.size()))) {
                selected_folder = selected_build = -1;
            }

            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputTextWithHint("##search", ICON_FA_SEARCH " Chercher un build", search, sizeof(search));
            const auto needle = TextUtils::ToLower(search);
            const auto searching = !needle.empty();

            int hovered_folder = -1;
            int hovered_build = -1;
            bool any_shown = false;
            BeginList("##builds_list");
            for (int i = 0; i < folder_count; i++) {
                auto& folder = teambuilds[i];
                const auto folder_matches = searching && TextUtils::ToLower(folder.name).contains(needle);
                std::vector<int> visible_builds;
                for (int j = 0; j < static_cast<int>(folder.builds.size()); j++) {
                    if (!searching || folder_matches || TextUtils::ToLower(folder.builds[j].DisplayName()).contains(needle)) {
                        visible_builds.push_back(j);
                    }
                }
                if (searching && visible_builds.empty()) {
                    continue;
                }
                any_shown = true;
                const auto open = searching || open_folder == i;
                ImGui::PushID(i);
                bool edit_clicked = false;
                if (FolderRow(folder.name.c_str(), folder.builds.size(), folder.builds.size() == 1 ? "build" : "builds", open, &edit_clicked) && !searching) {
                    open_folder = open ? -1 : i;
                }
                if (edit_clicked) {
                    folder.edit_open = true;
                }
                if (open) {
                    ImGui::Indent(14.f * scale);
                    for (const auto j : visible_builds) {
                        auto& build = folder.builds[j];
                        const auto selected = selected_folder == i && selected_build == j;
                        bool hovered = false;
                        ImGui::PushID(j);
                        if (NameRow("##build", build.Decode(), build.DisplayName().c_str(), selected, &hovered)) {
                            selected_folder = selected ? -1 : i;
                            selected_build = selected ? -1 : j;
                        }
                        ImGui::PopID();
                        if (hovered) {
                            hovered_folder = i;
                            hovered_build = j;
                        }
                    }
                    if (folder.builds.empty()) {
                        ImGui::TextColored(Lite::muted, "Dossier vide");
                    }
                    ImGui::Unindent(14.f * scale);
                }
                ImGui::PopID();
            }
            if (!any_shown) {
                MutedWrapped(searching ? "Aucun build ne correspond." : "Aucun build pour l'instant. Ajoute ta barre actuelle ou colle un code.");
            }
            ImGui::EndChild();

            Lite::GoldDivider();
            const auto preview = hovered_folder >= 0 && !(hovered_folder == selected_folder && hovered_build == selected_build);
            const auto footer_folder = preview ? hovered_folder : selected_folder;
            const auto footer_build = preview ? hovered_build : selected_build;
            const auto half_width = (ImGui::GetContentRegionAvail().x - style.ItemSpacing.x) / 2.f;
            if (footer_folder >= 0) {
                auto& build = teambuilds[footer_folder].builds[footer_build];
                ImGui::PushTextWrapPos(0.f);
                ImGui::TextColored(Lite::gold, "%s", build.DisplayName().c_str());
                ImGui::PopTextWrapPos();
                const auto decoded = build.Decode();
                const auto line = ImGui::GetTextLineHeight();
                if (decoded) {
                    Lite::DrawImage(Resources::GetProfessionIcon(decoded->primary), line);
                    ImGui::SameLine(0.f, 4.f * scale);
                    ImGui::TextColored(Lite::muted, "%s  /", ToolboxUtils::GetProfessionName(decoded->primary)->string().c_str());
                    ImGui::SameLine(0.f, 6.f * scale);
                    if (decoded->secondary != GW::Constants::Profession::None) {
                        Lite::DrawImage(Resources::GetProfessionIcon(decoded->secondary), line);
                        ImGui::SameLine(0.f, 4.f * scale);
                        ImGui::TextColored(Lite::muted, "%s%s", ToolboxUtils::GetProfessionName(decoded->secondary)->string().c_str(), preview ? "  · aperçu" : "");
                    }
                    else {
                        ImGui::TextDisabled("sans 2de profession%s", preview ? "  · aperçu" : "");
                    }
                }
                else {
                    ImGui::TextColored(Lite::muted, "Code invalide%s", preview ? "  · aperçu" : "");
                }
                const auto gap = 3.f * scale;
                SkillStrip(build.Skills(), std::min(34.f * scale, (ImGui::GetContentRegionAvail().x - 7.f * gap) / 8.f), gap, preview ? 190 : 255);
                if (!preview) {
                    DrawBuildPcons(build);
                }
                if (preview) {
                    ImGui::BeginDisabled();
                    ImGui::Button("Clic sur le nom pour le choisir", {-FLT_MIN, 0.f});
                    ImGui::EndDisabled();
                }
                else {
                    Lite::PushActionButtonStyle();
                    if (ImGui::Button(ICON_FA_DOWNLOAD " Charger", {half_width, 0.f})) {
                        Load(teambuilds[footer_folder], static_cast<size_t>(footer_build));
                    }
                    Lite::PopActionButtonStyle();
                    Lite::Tooltip("Charge ce build sur ton personnage (en avant-poste)");
                    ImGui::SameLine();
                    if (ImGui::Button(ICON_FA_COMMENT " Envoyer", {half_width, 0.f})) {
                        Send(teambuilds[footer_folder], static_cast<size_t>(footer_build));
                    }
                    Lite::Tooltip("Envoie le code du build dans le chat d'équipe");
                }
            }
            else {
                const auto folder_button = ImGui::GetFrameHeight();
                const auto button_width = (ImGui::GetContentRegionAvail().x - folder_button - style.ItemSpacing.x * 2.f) / 2.f;
                bool open_popup = false;
                if (ImGui::Button(ICON_FA_PLUS " Nouveau", {button_width, 0.f})) {
                    new_name[0] = 0;
                    new_code[0] = 0;
                    GetCurrentSkillBar(new_code, sizeof(new_code));
                    open_popup = true;
                }
                Lite::Tooltip("Enregistre ta barre de compétences actuelle");
                ImGui::SameLine();
                if (ImGui::Button(ICON_FA_PASTE " Coller un code", {button_width, 0.f})) {
                    new_name[0] = 0;
                    const auto clipboard = ImGui::GetClipboardText();
                    snprintf(new_code, sizeof(new_code), "%s", clipboard ? clipboard : "");
                    open_popup = true;
                }
                ImGui::SameLine();
                if (Lite::GhostSquareButton("##new_folder", ICON_FA_FOLDER_PLUS, folder_button)) {
                    TeamBuild folder("Nouveau dossier");
                    folder.has_hero_slots = false;
                    folder.edit_open = true;
                    teambuilds.push_back(std::move(folder));
                    open_folder = static_cast<int>(teambuilds.size()) - 1;
                    builds_changed = true;
                }
                Lite::Tooltip("Nouveau dossier");
                if (open_popup) {
                    ImGui::OpenPopup("##new_build");
                }
            }

            if (ImGui::BeginPopup("##new_build")) {
                Lite::SectionLabel("Nouveau build");
                const auto field_width = 260.f * scale;
                if (ImGui::IsWindowAppearing()) {
                    ImGui::SetKeyboardFocusHere();
                }
                ImGui::SetNextItemWidth(field_width);
                ImGui::InputTextWithHint("##name", "Nom (ex. Necro Cathedral Farm)", new_name, sizeof(new_name));
                ImGui::SetNextItemWidth(field_width);
                ImGui::InputTextWithHint("##code", "Code du build", new_code, sizeof(new_code));
                GW::SkillbarMgr::SkillTemplate decoded{};
                const auto valid = *new_code && GW::SkillbarMgr::DecodeSkillTemplate(decoded, new_code);
                if (valid) {
                    ImGui::TextColored(Lite::muted, "%s", ProfessionPair(&decoded).c_str());
                    SkillStrip(decoded.skills, 26.f * scale, 2.f * scale);
                }
                else if (*new_code) {
                    ImGui::TextColored(Lite::muted, "Code invalide");
                }
                ImGui::BeginDisabled(!valid);
                Lite::PushActionButtonStyle();
                if (ImGui::Button("Ajouter")) {
                    if (teambuilds.empty()) {
                        TeamBuild folder("Mes builds");
                        folder.has_hero_slots = false;
                        teambuilds.push_back(std::move(folder));
                    }
                    const auto target = open_folder >= 0 && open_folder < static_cast<int>(teambuilds.size()) ? open_folder : 0;
                    auto& folder = teambuilds[target];
                    folder.builds.emplace_back(new_name, new_code);
                    folder.ResetEncodedCache();
                    builds_changed = true;
                    open_folder = selected_folder = target;
                    selected_build = static_cast<int>(folder.builds.size()) - 1;
                    ImGui::CloseCurrentPopup();
                }
                Lite::PopActionButtonStyle();
                ImGui::EndDisabled();
                ImGui::SameLine();
                if (Lite::Chip("Annuler", false)) {
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }

        void DrawHeroes()
        {
            const auto scale = ImGui::FontScale();
            auto& hero_teams = HeroBuildsWindow::Instance().Teambuilds();
            const auto team_count = static_cast<int>(hero_teams.size());
            if (open_hero_team >= team_count) {
                open_hero_team = -1;
            }

            BeginList("##hero_list");
            for (int i = 0; i < team_count; i++) {
                auto& team = hero_teams[i];
                const auto open = open_hero_team == i;
                ImGui::PushID(i);
                bool edit_clicked = false;
                if (FolderRow(team.name.c_str(), team.builds.size(), "héros", open, &edit_clicked)) {
                    open_hero_team = open ? -1 : i;
                }
                if (edit_clicked) {
                    team.edit_open = true;
                }
                if (open) {
                    const auto draw_list = ImGui::GetWindowDrawList();
                    const auto row_height = 24.f * scale;
                    const auto line = ImGui::GetTextLineHeight();
                    const auto name_width = 54.f * scale;
                    const auto behavior_width = 16.f * scale;
                    for (auto& build : team.builds) {
                        const auto pos = ImGui::GetCursorScreenPos();
                        const auto mid = pos.y + row_height / 2.f;
                        const auto decoded = build.Decode();
                        const auto stack = ProfessionStackSize();
                        ProfessionStack(draw_list, {pos.x, mid - stack.y / 2.f}, decoded);
                        const auto name = build.IsPlayerBuild() ? std::string("Toi") : Resources::GetHeroName(build.hero_id)->string();
                        const auto name_x = pos.x + stack.x + 4.f * scale;
                        Lite::ShadowText(draw_list, {name_x, mid - line / 2.f}, IM_COL32(241, 233, 216, 255), Lite::FitText(name.c_str(), name_width).c_str());
                        const auto behavior_x = name_x + name_width + 4.f * scale;
                        const auto behavior_icon = build.behavior == 0 ? ICON_FA_FIST_RAISED : build.behavior == 2 ? ICON_FA_DOVE : ICON_FA_SHIELD_ALT;
                        const auto behavior_label = build.behavior == 0 ? "Combat" : build.behavior == 2 ? "Évite le combat" : "Défensif";
                        if (!build.IsPlayerBuild()) {
                            draw_list->AddText({behavior_x, mid - line / 2.f}, ImGui::GetColorU32(Lite::muted), behavior_icon);
                            if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect({behavior_x, pos.y}, {behavior_x + behavior_width, pos.y + row_height})) {
                                ImGui::SetTooltip("%s", behavior_label);
                            }
                        }
                        const auto skills_x = behavior_x + behavior_width + 4.f * scale;
                        const auto gap = 2.f * scale;
                        const auto skill_size = std::min(21.f * scale, (pos.x + ImGui::GetContentRegionAvail().x - skills_x - 7.f * gap) / 8.f);
                        ImGui::SetCursorScreenPos({skills_x, mid - skill_size / 2.f});
                        SkillStrip(build.Skills(), skill_size, gap);
                        ImGui::SetCursorScreenPos({pos.x, pos.y + row_height});
                        ImGui::Dummy({0.f, 0.f});
                    }
                }
                ImGui::PopID();
            }
            if (!team_count) {
                MutedWrapped("Aucune équipe de héros. Compose ton groupe en jeu puis enregistre-le.");
            }
            ImGui::EndChild();

            Lite::GoldDivider();
            const auto& style = ImGui::GetStyle();
            if (open_hero_team >= 0) {
                auto& team = hero_teams[open_hero_team];
                ImGui::PushTextWrapPos(0.f);
                ImGui::TextColored(Lite::gold, "%s", team.name.c_str());
                ImGui::PopTextWrapPos();
                const auto folder_button = ImGui::GetFrameHeight();
                Lite::PushActionButtonStyle();
                if (ImGui::Button(ICON_FA_DOWNLOAD " Charger l'équipe", {ImGui::GetContentRegionAvail().x - folder_button - style.ItemSpacing.x, 0.f})) {
                    team.Load();
                }
                Lite::PopActionButtonStyle();
                Lite::Tooltip("Ajoute les héros et charge toutes leurs barres (en avant-poste)");
                ImGui::SameLine();
                if (Lite::GhostSquareButton("##save_team", ICON_FA_USERS, folder_button)) {
                    HeroBuildsWindow::Instance().AddFromCurrentTeam();
                    open_hero_team = static_cast<int>(hero_teams.size()) - 1;
                }
                Lite::Tooltip("Enregistrer mon groupe actuel comme nouvelle équipe");
            }
            else if (ImGui::Button(ICON_FA_USERS " Enregistrer mon groupe actuel", {-FLT_MIN, 0.f})) {
                HeroBuildsWindow::Instance().AddFromCurrentTeam();
                open_hero_team = static_cast<int>(hero_teams.size()) - 1;
            }
        }

        void DrawWindow(bool* visible)
        {
            const auto scale = ImGui::FontScale();
            const auto& style = ImGui::GetStyle();
            const auto content_width = ImGui::GetContentRegionAvail().x;
            const auto square = ImGui::GetFrameHeight();
            const auto ghost = square - 4.f * scale;

            Lite::DrawImage(BuildsWindow::ProfessionEliteIcon(), square);
            ImGui::SameLine(0.f, 6.f * scale);
            ImGui::AlignTextToFramePadding();
            Lite::GoldTitle("Builds");
            ImGui::SameLine(style.WindowPadding.x + content_width - ghost);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (square - ghost) / 2.f);
            if (Lite::GhostSquareButton("##close", ICON_FA_TIMES, ghost)) {
                *visible = false;
            }
            Lite::Tooltip("Fermer");
            Lite::GoldDivider();

            const auto seg_pos = ImGui::GetCursorScreenPos();
            const auto seg_height = 26.f * scale;
            const auto pad = 2.f * scale;
            constexpr const char* tabs[] = {"Mes builds", "Héros"};
            const auto cell_width = (content_width - pad * 2.f - 2.f * scale) / 2.f;
            const auto draw_list = ImGui::GetWindowDrawList();
            draw_list->AddRectFilled(seg_pos, {seg_pos.x + content_width, seg_pos.y + seg_height + pad * 2.f}, IM_COL32(0, 0, 0, 128), 7.f * scale);
            draw_list->AddRect(seg_pos, {seg_pos.x + content_width, seg_pos.y + seg_height + pad * 2.f}, IM_COL32(168, 128, 63, 128), 7.f * scale, 0, 1.f);
            for (int i = 0; i < 2; i++) {
                const auto cell_min = ImVec2(seg_pos.x + pad + i * (cell_width + 2.f * scale), seg_pos.y + pad);
                const auto cell_max = ImVec2(cell_min.x + cell_width, cell_min.y + seg_height);
                ImGui::SetCursorScreenPos(cell_min);
                ImGui::PushID(i);
                if (ImGui::InvisibleButton("##builds_tab", {cell_width, seg_height})) {
                    tab = i;
                }
                const auto hovered = ImGui::IsItemHovered();
                ImGui::PopID();
                const auto active = tab == i;
                if (active) {
                    draw_list->AddRectFilledMultiColor(cell_min, cell_max, IM_COL32(241, 213, 142, 255), IM_COL32(241, 213, 142, 255), IM_COL32(184, 135, 62, 255), IM_COL32(184, 135, 62, 255));
                }
                else if (hovered) {
                    draw_list->AddRectFilled(cell_min, cell_max, IM_COL32(255, 232, 180, 20), 5.f * scale);
                }
                const auto label_size = ImGui::CalcTextSize(tabs[i]);
                draw_list->AddText({cell_min.x + (cell_width - label_size.x) / 2.f, cell_min.y + (seg_height - label_size.y) / 2.f}, active ? IM_COL32(26, 18, 8, 255) : IM_COL32(232, 220, 194, 255), tabs[i]);
            }
            ImGui::SetCursorScreenPos({seg_pos.x, seg_pos.y + seg_height + pad * 2.f + style.ItemSpacing.y});

            if (tab == 1) {
                DrawHeroes();
            }
            else {
                DrawMyBuilds();
            }

            if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::IsAnyItemActive() && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                *visible = false;
            }
        }
    }

}


void BuildsWindow::AddTeambuild(TeamBuild tbuild)
{
    tbuild.edit_open = false;
    teambuilds.push_back(std::move(tbuild));
    builds_changed = true;
}

void BuildsWindow::Terminate()
{
    ToolboxWindow::Terminate();
    ClearAllBuilds();
    GW::Chat::DeleteCommand(&ChatCmd_HookEntry);
    GW::UI::RemoveUIMessageCallback(&OnUIMessage_HookEntry);
}

void BuildsWindow::DrawSettingsInternal()
{
    ImGui::Checkbox("Hide Build windows when entering explorable area", &settings.hide_when_entering_explorable);
    ImGui::CheckboxWithHelp("Only show one teambuild window at a time", &settings.one_teambuild_at_a_time, "Close other teambuild windows when you open a new one");
    ImGui::CheckboxWithHelp("Auto load pcons", &settings.auto_load_pcons, "Automatically load pcons for a build when loaded onto a character");
    ImGui::CheckboxWithHelp("Send pcons when pinging a build", &settings.auto_send_pcons, "Automatically send a second message after the build template in team chat,\nshowing the pcons that the build uses.");
    ImGui::Text("Order team builds by: ");
    ImGui::SameLine(0, -1);
    if (ImGui::Checkbox("Index", &order_by_index)) {
        order_by_changed = true;
        settings.order_by_name = !order_by_index;
    }
    ImGui::SameLine(0, -1);
    if (ImGui::Checkbox("Name", &settings.order_by_name)) {
        order_by_changed = true;
        order_by_index = !settings.order_by_name;
    }
    if (ImGui::Button(ICON_FA_USER_COG " View Preferred Skill Orders")) {
        preferred_skill_orders_visible = !preferred_skill_orders_visible;
    }
}

bool BuildsWindow::LoadsPcons()
{
    return settings.auto_load_pcons;
}

IDirect3DTexture9** BuildsWindow::ProfessionEliteIcon()
{
    const auto me = GW::Agents::GetControlledCharacter();
    return Resources::GetSkillImage(LiteBuilds::AnniversaryElite(me ? static_cast<GW::Constants::Profession>(me->primary) : GW::Constants::Profession::None));
}

void BuildsWindow::Draw(IDirect3DDevice9* pDevice)
{
    DrawPreferredSkillOrders(pDevice);
    static auto last_instance_type = GW::Constants::InstanceType::Loading;
    const GW::Constants::InstanceType instance_type = GW::Map::GetInstanceType();

    if (instance_type != last_instance_type) {
        if (settings.hide_when_entering_explorable && instance_type == GW::Constants::InstanceType::Explorable) {
            for (auto& hb : teambuilds) {
                hb.edit_open = false;
            }
            visible = false;
        }
        last_instance_type = instance_type;
    }

    HeroBuildsWindow::Instance().visible = false;
    if (visible) {
        ImGui::SetNextWindowSize({330.f * ImGui::FontScale(), 0.f}, ImGuiCond_Always);
        Lite::PushPanelStyle();
        if (ImGui::Begin(Name(), GetVisiblePtr(), GetWinFlags(ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse))) {
            Lite::BeginPanelFrame();
            LiteBuilds::DrawWindow(GetVisiblePtr());
            Lite::EndVeilFrame({{0.f, 204}, {1.f, 204}});
        }
        ImGui::End();
        Lite::PopPanelStyle();
    }

    for (size_t i = 0; i < teambuilds.size(); i++) {
        if (!teambuilds[i].edit_open) continue;
        if (!teambuilds[i].DrawEditWindow(i, teambuilds, builds_changed)) {
            break; // teambuild deleted; vector modified
        }
    }
}

void BuildsWindow::Update(const float)
{
    if (order_by_changed) {
        LoadFromFile();
        order_by_changed = false;
    }
    static bool old_visible = false;
    bool cur_visible = false;
    cur_visible |= visible;
    for (const auto& tbuild : teambuilds) {
        cur_visible |= tbuild.edit_open;
    }

    if (cur_visible != old_visible) {
        old_visible = cur_visible;
        if (cur_visible) {
            LoadFromFile();
        }
        else {
            SaveToFile();
        }
    }
}

void BuildsWindow::LoadSettings(SettingsDoc& doc, ToolboxIni* legacy)
{
    ToolboxWindow::LoadSettings(doc, legacy);
    doc.GetStruct(Name(), settings);

    order_by_index = !settings.order_by_name;

    if (legacy && MoveOldBuilds(legacy)) {
        // loaded
    }
    else {
        LoadFromFile();
    }
}

void BuildsWindow::SaveSettings(SettingsDoc& doc)
{
    ToolboxWindow::SaveSettings(doc);
    doc.SetStruct(Name(), settings);
    SaveToFile();
}

void BuildsWindow::Initialize()
{
    ToolboxWindow::Initialize();
    SettingsRegistry::Register(this, settings);

    GW::Chat::CreateCommand(&ChatCmd_HookEntry, L"loadbuild", CmdLoad);
    GW::Chat::CreateCommand(&ChatCmd_HookEntry, L"pingbuild", CmdPing);
    RegisterUIMessageCallback(&OnUIMessage_HookEntry, GW::UI::UIMessage::kSendLoadSkillTemplate, OnUIMessage);
}

void BuildsWindow::DrawHelp()
{
    if (!ImGui::TreeNodeEx("Build Chat Commands", ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_SpanAvailWidth)) {
        return;
    }
    ImGui::Bullet();
    ImGui::Text("'/load [build template|build name] [Hero index]' loads a build via Guild Wars builds. The build name must be between quotes if it contains spaces. First Hero index is 1, last is 7. Leave out for player");
    ImGui::Bullet();
    ImGui::Text("'/loadbuild [teambuild] <build name|build code>' loads a build via GWToolbox Builds window. Does a partial search on team build name/build name/build code. Matches current player's profession.");
    ImGui::TreePop();
}
