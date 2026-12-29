#include <Widgets/LiteWidgets.h>

namespace {
    enum class LiteSection { Missions, Vanquish, Outposts, Elites, Heroes, Titles };

    struct LiteTally {
        size_t done = 0;
        size_t total = 0;
        void Add(const LiteTally& other)
        {
            done += other.done;
            total += other.total;
        }
    };

    struct LiteTab {
        Campaign campaign;
        const char* label;
        const char* art;
        const char* art_off;
        ImU32 color;
    };

    constexpr LiteTab lite_tabs[] = {
        {Campaign::Prophecies, "Prophéties", "prophecies_tab.jpg", "prophecies_tab_off.jpg", IM_COL32(37, 43, 75, 255)},
        {Campaign::Factions, "Factions", "factions_tab.jpg", "factions_tab_off.jpg", IM_COL32(74, 42, 26, 255)},
        {Campaign::Nightfall, "Nightfall", "nightfall_tab.jpg", "nightfall_tab_off.jpg", IM_COL32(26, 39, 70, 255)},
        {Campaign::EyeOfTheNorth, "EotN", "eotn_tab.jpg", "eotn_tab_off.jpg", IM_COL32(116, 40, 26, 255)},
    };

    constexpr const char* lite_profession_names[] = {"Toutes", "Guerrier", "Rôdeur", "Moine", "Nécromant", "Envoûteur", "Élémentaliste", "Assassin", "Ritualiste", "Parangon", "Derviche"};
    constexpr ImU32 lite_gold = IM_COL32(233, 205, 132, 255);
    constexpr ImU32 lite_gold_hover = IM_COL32(233, 205, 132, 217);
    constexpr ImU32 lite_bronze = IM_COL32(168, 128, 63, 115);
    constexpr ImU32 lite_text = IM_COL32(232, 220, 194, 255);
    constexpr ImU32 lite_muted = IM_COL32(203, 191, 166, 255);
    constexpr ImU32 lite_dim = IM_COL32(163, 157, 146, 255);

    LiteSection lite_section = LiteSection::Missions;
    std::map<LiteSection, Campaign> lite_campaign = {
        {LiteSection::Missions, Campaign::Prophecies},
        {LiteSection::Vanquish, Campaign::Prophecies},
        {LiteSection::Outposts, Campaign::Prophecies},
        {LiteSection::Heroes, Campaign::Nightfall},
    };
    bool lite_dungeons = false;
    int lite_profession = -1;
    std::function<void()> lite_wiki_action;
    bool lite_wiki_requested = false;
    ImVec2 lite_wiki_anchor;
    PvESkill* lite_elite = nullptr;
    bool lite_elite_requested = false;

    bool LiteDone(LiteSection section, Mission* m)
    {
        return section == LiteSection::Missions ? m->is_completed && m->bonus : m->is_completed;
    }

    template <typename T>
    LiteTally LiteCount(LiteSection section, const std::vector<T*>& list)
    {
        LiteTally tally;
        for (const auto m : list) {
            tally.total++;
            if (LiteDone(section, m)) tally.done++;
        }
        return tally;
    }

    template <typename T>
    LiteTally LiteCountIn(LiteSection section, const std::map<Campaign, std::vector<T*>>& by_campaign, Campaign campaign)
    {
        const auto found = by_campaign.find(campaign);
        return found == by_campaign.end() ? LiteTally{} : LiteCount(section, found->second);
    }

    std::vector<Mission*> LiteList(LiteSection section, Campaign campaign)
    {
        std::vector<Mission*> out;
        const auto append = [&out](const auto& by_campaign, Campaign key) {
            if (const auto found = by_campaign.find(key); found != by_campaign.end()) {
                out.insert(out.end(), found->second.begin(), found->second.end());
            }
        };
        switch (section) {
            case LiteSection::Missions:
                append(missions, campaign == Campaign::EyeOfTheNorth && lite_dungeons ? Campaign::BonusMissionPack : campaign);
                break;
            case LiteSection::Vanquish:
                append(vanquishes, campaign);
                break;
            case LiteSection::Outposts:
                append(outposts, campaign);
                break;
            case LiteSection::Heroes:
                append(heros, campaign);
                break;
            case LiteSection::Elites:
            case LiteSection::Titles:
                break;
        }
        return out;
    }

    LiteTally LiteTabTally(LiteSection section, Campaign campaign)
    {
        switch (section) {
            case LiteSection::Missions: {
                auto tally = LiteCountIn(section, missions, campaign);
                if (campaign == Campaign::EyeOfTheNorth) tally.Add(LiteCountIn(section, missions, Campaign::BonusMissionPack));
                return tally;
            }
            case LiteSection::Vanquish:
                return LiteCountIn(section, vanquishes, campaign);
            case LiteSection::Outposts:
                return LiteCountIn(section, outposts, campaign);
            case LiteSection::Heroes:
                return LiteCountIn(section, heros, campaign);
            case LiteSection::Elites:
                return LiteCountIn(section, elite_skills, campaign);
            case LiteSection::Titles:
                return {};
        }
        return {};
    }

    std::vector<Campaign> LiteCampaigns(LiteSection section)
    {
        switch (section) {
            case LiteSection::Vanquish: {
                std::vector<Campaign> out = {Campaign::Prophecies, Campaign::Factions, Campaign::Nightfall};
                if (vanquishes.contains(Campaign::EyeOfTheNorth) && !vanquishes.at(Campaign::EyeOfTheNorth).empty()) out.push_back(Campaign::EyeOfTheNorth);
                return out;
            }
            case LiteSection::Heroes: {
                std::vector<Campaign> out;
                for (const auto c : {Campaign::Nightfall, Campaign::EyeOfTheNorth, Campaign::Factions, Campaign::Prophecies, Campaign::Core}) {
                    if (heros.contains(c) && !heros.at(c).empty()) out.push_back(c);
                }
                return out;
            }
            default:
                return {Campaign::Prophecies, Campaign::Factions, Campaign::Nightfall, Campaign::EyeOfTheNorth};
        }
    }

    LiteTally LiteSectionTally(LiteSection section)
    {
        LiteTally tally;
        if (section == LiteSection::Elites) {
            for (const auto& [campaign, list] : elite_skills) tally.Add(LiteCount(section, list));
            return tally;
        }
        for (const auto c : LiteCampaigns(section)) tally.Add(LiteTabTally(section, c));
        return tally;
    }

    const LiteTab* LiteTabFor(Campaign campaign)
    {
        for (const auto& tab : lite_tabs) {
            if (tab.campaign == campaign) return &tab;
        }
        return nullptr;
    }

    const char* LiteCampaignLabel(Campaign campaign)
    {
        if (const auto tab = LiteTabFor(campaign)) return tab->label;
        return campaign == Campaign::Core ? "Commun" : CampaignName(campaign);
    }

    CharacterCompletion* LiteChosen()
    {
        const auto found = character_completion.find(chosen_player_name);
        return found == character_completion.end() ? nullptr : found->second;
    }

    bool LiteHasData(const CharacterCompletion* c)
    {
        return c && !(c->mission.empty() && c->maps_unlocked.empty() && c->skills.empty() && c->heroes.empty());
    }

    void LiteChoose(const std::wstring& name)
    {
        chosen_player_name = name;
        chosen_player_name_s = TextUtils::WStringToString(name);
        CompletionWindow::Instance().CheckProgress();
    }

    void LiteGauge(ImDrawList* draw_list, const ImVec2& min, const ImVec2& max, float fraction, bool bright)
    {
        draw_list->AddRectFilled(min, max, IM_COL32(0, 0, 0, 165), 2.f);
        const auto vertical = max.y - min.y > max.x - min.x;
        const auto fill_min = vertical ? ImVec2(min.x, max.y - (max.y - min.y) * fraction) : min;
        const auto fill_max = vertical ? max : ImVec2(min.x + (max.x - min.x) * fraction, max.y);
        if (fraction > 0.f) draw_list->AddRectFilled(fill_min, fill_max, bright ? lite_gold : IM_COL32(233, 205, 132, 150), 2.f);
    }

    float LiteFraction(const LiteTally& t)
    {
        return t.total ? static_cast<float>(t.done) / static_cast<float>(t.total) : 0.f;
    }

    void LiteCover(ImDrawList* draw_list, IDirect3DTexture9* texture, const ImVec2& min, const ImVec2& max, ImU32 tint, float rounding)
    {
        D3DSURFACE_DESC desc{};
        if (!texture || FAILED(texture->GetLevelDesc(0, &desc)) || !desc.Height || max.x <= min.x || max.y <= min.y) return;
        const auto target_ratio = (max.x - min.x) / (max.y - min.y);
        const auto texture_ratio = static_cast<float>(desc.Width) / static_cast<float>(desc.Height);
        ImVec2 uv0 = {0.f, 0.f};
        ImVec2 uv1 = {1.f, 1.f};
        if (texture_ratio > target_ratio) {
            uv0.x = (1.f - target_ratio / texture_ratio) / 2.f;
            uv1.x = 1.f - uv0.x;
        }
        else {
            uv0.y = (1.f - texture_ratio / target_ratio) / 2.f;
            uv1.y = 1.f - uv0.y;
        }
        draw_list->AddImageRounded(texture, min, max, uv0, uv1, tint, rounding);
    }

    std::unordered_map<IDirect3DTexture9*, ImVec4> lite_opaque_bounds;

    std::optional<ImVec4> LiteOpaqueBounds(IDirect3DTexture9* texture)
    {
        if (const auto found = lite_opaque_bounds.find(texture); found != lite_opaque_bounds.end()) return found->second;
        D3DSURFACE_DESC desc;
        if (FAILED(texture->GetLevelDesc(0, &desc)) || desc.Format != D3DFMT_A8R8G8B8 || !desc.Width || !desc.Height) return std::nullopt;
        D3DLOCKED_RECT locked;
        if (FAILED(texture->LockRect(0, &locked, nullptr, D3DLOCK_READONLY))) return std::nullopt;
        const auto frame = ImGui::CalculateUvCrop(texture, {1.f, 1.f});
        const auto frame_w = std::clamp(static_cast<UINT>(frame.x * static_cast<float>(desc.Width) + 0.5f), 1u, desc.Width);
        const auto frame_h = std::clamp(static_cast<UINT>(frame.y * static_cast<float>(desc.Height) + 0.5f), 1u, desc.Height);
        auto min_x = frame_w, min_y = frame_h, max_x = 0u, max_y = 0u;
        for (auto y = 0u; y < frame_h; y++) {
            const auto row = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(locked.pBits) + y * locked.Pitch);
            for (auto x = 0u; x < frame_w; x++) {
                if ((row[x] >> 24) < 24) continue;
                min_x = std::min(min_x, x);
                min_y = std::min(min_y, y);
                max_x = std::max(max_x, x + 1);
                max_y = std::max(max_y, y + 1);
            }
        }
        texture->UnlockRect(0);
        if (max_x <= min_x || max_y <= min_y) return std::nullopt;
        const auto w = static_cast<float>(desc.Width);
        const auto h = static_cast<float>(desc.Height);
        const ImVec4 bounds = {static_cast<float>(min_x) / w, static_cast<float>(min_y) / h, static_cast<float>(max_x) / w, static_cast<float>(max_y) / h};
        lite_opaque_bounds.emplace(texture, bounds);
        return bounds;
    }

    std::unordered_map<IDirect3DTexture9*, IDirect3DTexture9*> lite_gray_textures;

    IDirect3DTexture9* LiteGray(IDirect3DTexture9* texture)
    {
        if (const auto found = lite_gray_textures.find(texture); found != lite_gray_textures.end()) return found->second ? found->second : texture;
        D3DSURFACE_DESC desc;
        IDirect3DDevice9* device = nullptr;
        IDirect3DTexture9* gray = nullptr;
        auto copied = false;
        if (SUCCEEDED(texture->GetLevelDesc(0, &desc)) && desc.Format == D3DFMT_A8R8G8B8 && SUCCEEDED(texture->GetDevice(&device))) {
            if (SUCCEEDED(device->CreateTexture(desc.Width, desc.Height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &gray, nullptr))) {
                D3DLOCKED_RECT from, to;
                if (SUCCEEDED(texture->LockRect(0, &from, nullptr, D3DLOCK_READONLY))) {
                    if (SUCCEEDED(gray->LockRect(0, &to, nullptr, 0))) {
                        for (auto y = 0u; y < desc.Height; y++) {
                            const auto src = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(from.pBits) + y * from.Pitch);
                            const auto dst = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(to.pBits) + y * to.Pitch);
                            for (auto x = 0u; x < desc.Width; x++) {
                                const auto c = src[x];
                                const auto luma = (((c >> 16) & 0xff) * 77u + ((c >> 8) & 0xff) * 150u + (c & 0xff) * 29u) >> 8;
                                const auto lifted = std::min(255u, luma * 5u / 4u + 20u);
                                dst[x] = (c & 0xff000000u) | (lifted << 16) | (lifted << 8) | lifted;
                            }
                        }
                        gray->UnlockRect(0);
                        copied = true;
                    }
                    texture->UnlockRect(0);
                }
            }
            device->Release();
        }
        if (gray && !copied) {
            gray->Release();
            gray = nullptr;
        }
        lite_gray_textures.emplace(texture, gray);
        return gray ? gray : texture;
    }

    void LiteIcons(ImDrawList* draw_list, Mission* m, const ImVec2& min, float size, bool gray)
    {
        const auto tint = gray ? IM_COL32(255, 255, 255, 128) : IM_COL32_WHITE;
        IDirect3DTexture9* icons_out[4] = {nullptr};
        const auto count = m->GetLoadedIcons(icons_out);
        if (!count) return;
        if (m->IconUv0().x != m->IconUv1().x || m->IconUv0().y != m->IconUv1().y) {
            for (size_t i = 0; i < count; i++) {
                draw_list->AddImage(gray ? LiteGray(icons_out[i]) : icons_out[i], min, {min.x + size, min.y + size}, m->IconUv0(), m->IconUv1(), tint);
            }
            return;
        }
        ImVec4 bounds = {1.f, 1.f, 0.f, 0.f};
        for (size_t i = 0; i < count; i++) {
            const auto frame = ImGui::CalculateUvCrop(icons_out[i], {1.f, 1.f});
            const auto layer = LiteOpaqueBounds(icons_out[i]).value_or(ImVec4{0.f, 0.f, frame.x, frame.y});
            bounds = {std::min(bounds.x, layer.x), std::min(bounds.y, layer.y), std::max(bounds.z, layer.z), std::max(bounds.w, layer.w)};
        }
        D3DSURFACE_DESC desc;
        const auto aspect_known = SUCCEEDED(icons_out[0]->GetLevelDesc(0, &desc)) && desc.Height;
        const auto texture_aspect = aspect_known ? static_cast<float>(desc.Width) / static_cast<float>(desc.Height) : 1.f;
        const auto content_aspect = (bounds.z - bounds.x) * texture_aspect / (bounds.w - bounds.y);
        const auto fit = size * 0.84f;
        const auto draw_w = content_aspect >= 1.f ? fit : fit * content_aspect;
        const auto draw_h = content_aspect >= 1.f ? fit / content_aspect : fit;
        const ImVec2 draw_min = {min.x + (size - draw_w) / 2.f, min.y + (size - draw_h) / 2.f};
        for (size_t i = 0; i < count; i++) {
            draw_list->AddImage(gray ? LiteGray(icons_out[i]) : icons_out[i], draw_min, {draw_min.x + draw_w, draw_min.y + draw_h}, {bounds.x, bounds.y}, {bounds.z, bounds.w}, tint);
        }
    }

    void LiteAskWiki(std::function<void()> action)
    {
        if (settings.lite_wiki_no_ask) {
            action();
            return;
        }
        lite_wiki_action = std::move(action);
        lite_wiki_requested = true;
        lite_wiki_anchor = ImGui::GetMousePos();
    }

    void LiteCharactersTooltip(const std::vector<CharacterCompletion*>& missing, const char* title)
    {
        std::vector<CharacterCompletion*> others;
        for (const auto c : missing) {
            if (c && c->name_str != chosen_player_name_s) others.push_back(c);
        }
        if (others.empty()) return;
        ImGui::Separator();
        ImGui::TextColored(Lite::muted, "%s", title);
        const auto line = ImGui::GetTextLineHeight();
        for (const auto c : others) {
            if (const auto icon = Resources::GetProfessionIcon(c->profession); icon && *icon) {
                ImGui::Image(*icon, {line, line});
                ImGui::SameLine();
            }
            ImGui::TextUnformatted(c->name_str.c_str());
        }
    }

    std::string LiteMissionSub(Mission* m)
    {
        const auto state = m->State();
        if (m->is_completed && m->bonus) return "Terminée";
        if (!m->is_completed && !(state & ToolboxUtils::MissionState::Primary)) return "Jamais faite";
        const auto info = GW::Map::GetMapInfo(m->Area());
        const auto three_rewards = info && (info->campaign == Campaign::Factions || info->campaign == Campaign::Nightfall);
        if (!three_rewards) return "Faite · il manque le bonus";
        const auto expert = (state & ToolboxUtils::MissionState::Expert) != 0;
        const auto master = (state & ToolboxUtils::MissionState::Master) != 0;
        if (!expert && !master) return "Faite · il manque Expert et Maître";
        return expert ? "Faite · il manque Maître" : "Faite · il manque Expert";
    }

    std::string LiteSub(LiteSection section, Mission* m)
    {
        switch (section) {
            case LiteSection::Missions:
                return LiteMissionSub(m);
            case LiteSection::Vanquish:
                return m->is_completed ? "Vaincue" : "Pas encore vaincue";
            case LiteSection::Outposts:
                return m->is_completed ? "Débloqué" : "Pas encore débloqué";
            default:
                return {};
        }
    }

    void LiteRowTooltip(LiteSection section, Mission* m)
    {
        ImGui::BeginTooltip();
        ImGui::TextColored(Lite::gold, "%s", m->Name());
        if (section == LiteSection::Outposts && !m->is_completed) {
            ImGui::SameLine();
            ImGui::TextUnformatted("· au plus proche");
        }
        switch (section) {
            case LiteSection::Missions:
                LiteCharactersTooltip(CompletionWindow::GetCharactersWithoutAreaComplete(m->Area(), hard_mode ? CompletionCheck::HardMode : CompletionCheck::NormalMode), "Encore à faire pour");
                break;
            case LiteSection::Vanquish:
                LiteCharactersTooltip(CompletionWindow::GetCharactersWithoutAreaComplete(m->Area(), CompletionCheck::HardMode), "Encore à vaincre pour");
                break;
            case LiteSection::Outposts:
                LiteCharactersTooltip(CompletionWindow::GetCharactersWithoutAreaUnlocked(m->Area()), "Encore à débloquer pour");
                break;
            default:
                break;
        }
        ImGui::EndTooltip();
    }

    void LiteZaishenPill(ImDrawList* draw_list, const ImVec2& right_center)
    {
        const auto scale = ImGui::FontScale();
        constexpr auto label = "Zaishen du jour";
        const auto text = ImGui::CalcTextSize(label);
        const auto pad = ImVec2(9.f * scale, 4.f * scale);
        const auto star = ImGui::CalcTextSize(ICON_FA_STAR);
        const auto width = star.x * 0.8f + 4.f * scale + text.x + pad.x * 2.f;
        const auto min = ImVec2(right_center.x - width, right_center.y - text.y / 2.f - pad.y);
        const auto max = ImVec2(right_center.x, right_center.y + text.y / 2.f + pad.y);
        draw_list->AddRectFilled(min, max, IM_COL32(233, 205, 132, 20), (max.y - min.y) / 2.f);
        draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.8f, {min.x + pad.x, min.y + pad.y + 1.f}, lite_gold, ICON_FA_STAR);
        draw_list->AddText({min.x + pad.x + star.x * 0.8f + 4.f * scale, min.y + pad.y}, IM_COL32(217, 196, 142, 255), label);
    }

    void LiteTravelButton(ImDrawList* draw_list, const ImVec2& right_center)
    {
        const auto scale = ImGui::FontScale();
        constexpr auto label = ICON_FA_ARROW_RIGHT "  Voyager";
        const auto text = ImGui::CalcTextSize(label);
        const auto min = ImVec2(right_center.x - text.x - 18.f * scale, right_center.y - 11.f * scale);
        const auto max = ImVec2(right_center.x, right_center.y + 11.f * scale);
        draw_list->AddRectFilledMultiColor(min, max, IM_COL32(90, 74, 51, 255), IM_COL32(90, 74, 51, 255), IM_COL32(44, 35, 24, 255), IM_COL32(44, 35, 24, 255));
        draw_list->AddRect(min, max, IM_COL32(168, 128, 63, 200), 3.f * scale);
        Lite::ShadowText(draw_list, {min.x + 9.f * scale, right_center.y - text.y / 2.f}, lite_text, label);
    }

    void LiteListRow(LiteSection section, Mission* m)
    {
        const auto scale = ImGui::FontScale();
        const auto width = ImGui::GetContentRegionAvail().x;
        const auto height = 44.f * scale;
        const auto pos = ImGui::GetCursorScreenPos();
        ImGui::PushID(m);
        const auto clicked = ImGui::InvisibleButton("##row", {width, height});
        const auto hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        const auto draw_list = ImGui::GetWindowDrawList();
        if (hovered) {
            Lite::GradientRect(draw_list, pos, {pos.x + width, pos.y + height}, {{0.f, 60}, {1.f, 12}}, IM_COL32(184, 135, 62, 0), true);
        }
        const auto thumb_min = ImVec2(pos.x + 14.f * scale, pos.y + 5.f * scale);
        const auto thumb_max = ImVec2(thumb_min.x + 58.f * scale, thumb_min.y + 34.f * scale);
        draw_list->AddRectFilled(thumb_min, thumb_max, IM_COL32(20, 16, 12, 255), 4.f * scale);
        if (const auto place = TravelWindow::PlaceImage(m->Area()); place && *place) {
            LiteCover(draw_list, *place, thumb_min, thumb_max, m->is_completed || section != LiteSection::Outposts ? IM_COL32_WHITE : IM_COL32(150, 150, 150, 255), 4.f * scale);
        }
        draw_list->AddRect(thumb_min, thumb_max, IM_COL32(168, 128, 63, 128), 4.f * scale);
        const auto text_x = thumb_max.x + 10.f * scale;
        const auto line = ImGui::GetTextLineHeight();
        const auto top = pos.y + (height - line * 2.f) / 2.f;
        Lite::ShadowText(draw_list, {text_x, top}, lite_text, m->Name());
        const auto sub = LiteSub(section, m);
        draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.85f, {text_x, top + line + 1.f}, lite_dim, sub.c_str());

        const auto right = ImVec2(pos.x + width - 14.f * scale, pos.y + height / 2.f);
        if (hovered) {
            LiteTravelButton(draw_list, right);
            LiteRowTooltip(section, m);
        }
        else {
            const auto icon_size = 34.f * scale;
            {
                const auto campaign = lite_campaign[section];
                const auto own_icons = section == LiteSection::Missions && (campaign == Campaign::Prophecies || campaign == Campaign::Factions || campaign == Campaign::Nightfall);
                const auto icon_min = ImVec2(right.x - icon_size, right.y - icon_size / 2.f);
                if (own_icons) {
                    const auto state = m->State();
                    const auto primary = (state & ToolboxUtils::MissionState::Primary) != 0;
                    const auto expert = (state & ToolboxUtils::MissionState::Expert) != 0;
                    const auto master = (state & ToolboxUtils::MissionState::Master) != 0;
                    std::string file;
                    if (campaign == Campaign::Prophecies && !hard_mode) {
                        file = expert ? "mission_prophecies_bonus.png" : primary ? "mission_prophecies_primary.png" : "mission_prophecies_none.png";
                    }
                    else {
                        const auto prefix = hard_mode ? "hardmode" : campaign == Campaign::Factions ? "factions" : "nightfall";
                        const auto all_done = master || (campaign == Campaign::Prophecies && primary && expert);
                        file = std::format("mission_{}_{}.png", prefix, all_done ? "master" : expert ? "expert" : primary ? "standard" : "none");
                    }
                    const auto nothing_done = !primary && !expert && !master;
                    if (const auto texture = Lite::Image("completion", file); texture && *texture) {
                        draw_list->AddImage(nothing_done ? LiteGray(*texture) : *texture, icon_min, {icon_min.x + icon_size, icon_min.y + icon_size}, {0.f, 0.f}, {1.f, 1.f}, nothing_done ? IM_COL32(255, 255, 255, 128) : IM_COL32_WHITE);
                    }
                }
                else {
                    const auto progress = m->State() & (ToolboxUtils::MissionState::Primary | ToolboxUtils::MissionState::Expert | ToolboxUtils::MissionState::Master);
                    const auto nothing_done = !m->is_completed && (section != LiteSection::Missions || !progress);
                    LiteIcons(draw_list, m, icon_min, icon_size, nothing_done);
                    if (section == LiteSection::Outposts && !m->is_completed) {
                        const auto radius = icon_size * 0.24f;
                        const ImVec2 center = {icon_min.x + icon_size - radius + 2.f, icon_min.y + icon_size - radius + 2.f};
                        draw_list->AddCircleFilled(center, radius, IM_COL32(12, 10, 8, 240));
                        draw_list->AddCircle(center, radius, IM_COL32(168, 128, 63, 210), 0, 1.f);
                        const auto font_size = radius * 1.15f;
                        const auto glyph = ImGui::GetFont()->CalcTextSizeA(font_size, FLT_MAX, 0.f, ICON_FA_LOCK);
                        draw_list->AddText(ImGui::GetFont(), font_size, {center.x - glyph.x / 2.f, center.y - glyph.y / 2.f}, IM_COL32(203, 191, 166, 255), ICON_FA_LOCK);
                    }
                }
            }
            if (m->IsDaily()) {
                LiteZaishenPill(draw_list, {right.x - icon_size - 12.f * scale, right.y});
            }
        }
        if (clicked) {
            m->OnClick();
        }
    }

    bool LiteSwitch(const char* label, bool* value)
    {
        const auto scale = ImGui::FontScale();
        const auto text = ImGui::CalcTextSize(label);
        const auto sw = Lite::SwitchSize();
        const auto width = text.x + 10.f * scale + sw.x;
        const auto height = std::max(text.y, sw.y);
        const auto pos = ImGui::GetCursorScreenPos();
        ImGui::PushID(label);
        const auto clicked = ImGui::InvisibleButton("##switch", {width, height});
        ImGui::PopID();
        if (clicked) *value = !*value;
        const auto draw_list = ImGui::GetWindowDrawList();
        Lite::ShadowText(draw_list, {pos.x, pos.y + (height - text.y) / 2.f}, lite_text, label);
        Lite::DrawSwitch(draw_list, {pos.x + text.x + 10.f * scale, pos.y + (height - sw.y) / 2.f}, *value);
        return clicked;
    }

    void LiteToolbar(const std::string& left_text, bool show_switch)
    {
        const auto scale = ImGui::FontScale();
        const auto width = ImGui::GetContentRegionAvail().x;
        const auto start = ImGui::GetCursorPos();
        ImGui::SetCursorPosX(start.x + 14.f * scale);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(left_text.c_str());
        if (show_switch) {
            const auto label = "Masquer ce qui est fait";
            const auto switch_width = ImGui::CalcTextSize(label).x + 10.f * scale + Lite::SwitchSize().x;
            ImGui::SameLine(start.x + width - switch_width - 14.f * scale);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetFrameHeight() - ImGui::GetTextLineHeight()) / 2.f);
            LiteSwitch(label, &settings.lite_hide_done);
        }
    }

    struct LiteSlant {
        ImVec2 top_left;
        ImVec2 top_right;
        ImVec2 bottom_right;
        ImVec2 bottom_left;
        [[nodiscard]] ImVec2 Top(const float t) const { return {top_left.x + (top_right.x - top_left.x) * t, top_left.y}; }
        [[nodiscard]] ImVec2 Bottom(const float t) const { return {bottom_left.x + (bottom_right.x - bottom_left.x) * t, bottom_left.y}; }
        [[nodiscard]] LiteSlant Slice(const float from, const float to) const { return {Top(from), Top(to), Bottom(to), Bottom(from)}; }
    };

    ImU32 LiteWithAlpha(const ImU32 color, const int alpha)
    {
        return (color & ~IM_COL32_A_MASK) | (static_cast<ImU32>(std::clamp(alpha, 0, 255)) << IM_COL32_A_SHIFT);
    }

    void LiteSlantGradient(ImDrawList* draw_list, const LiteSlant& shape, const ImU32 color, const int alpha_left, const int alpha_right)
    {
        const auto left = LiteWithAlpha(color, alpha_left);
        const auto right = LiteWithAlpha(color, alpha_right);
        const auto uv = draw_list->_Data->TexUvWhitePixel;
        const auto first = static_cast<ImDrawIdx>(draw_list->_VtxCurrentIdx);
        draw_list->PrimReserve(6, 4);
        draw_list->PrimWriteIdx(first);
        draw_list->PrimWriteIdx(static_cast<ImDrawIdx>(first + 1));
        draw_list->PrimWriteIdx(static_cast<ImDrawIdx>(first + 2));
        draw_list->PrimWriteIdx(first);
        draw_list->PrimWriteIdx(static_cast<ImDrawIdx>(first + 2));
        draw_list->PrimWriteIdx(static_cast<ImDrawIdx>(first + 3));
        draw_list->PrimWriteVtx(shape.top_left, uv, left);
        draw_list->PrimWriteVtx(shape.top_right, uv, right);
        draw_list->PrimWriteVtx(shape.bottom_right, uv, right);
        draw_list->PrimWriteVtx(shape.bottom_left, uv, left);
    }

    void LiteSlantCard(ImDrawList* draw_list, const LiteSlant& shape, IDirect3DTexture9** texture, const ImU32 background, const ImU32 tint, const ImU32 border, const float border_width)
    {
        const auto scale = ImGui::FontScale();
        const ImVec2 outline[4] = {shape.top_left, shape.top_right, shape.bottom_right, shape.bottom_left};
        draw_list->AddConvexPolyFilled(outline, 4, LiteWithAlpha(background, 255));
        const auto height = shape.bottom_left.y - shape.top_left.y;
        const auto top_width = shape.top_right.x - shape.top_left.x;
        if (texture && *texture && top_width > 0.f) {
            const auto art_from = std::max(0.f, 1.f - height * 2.f / top_width);
            const auto art = shape.Slice(art_from, 1.f);
            const auto box_left = std::min(art.top_left.x, art.bottom_left.x);
            const auto box_width = std::max(art.top_right.x, art.bottom_right.x) - box_left;
            D3DSURFACE_DESC desc{};
            ImVec2 uv0 = {0.f, 0.f};
            ImVec2 uv1 = {1.f, 1.f};
            if (SUCCEEDED((*texture)->GetLevelDesc(0, &desc)) && desc.Height) {
                const auto target_ratio = box_width / height;
                const auto texture_ratio = static_cast<float>(desc.Width) / static_cast<float>(desc.Height);
                if (texture_ratio > target_ratio) {
                    uv0.x = (1.f - target_ratio / texture_ratio) / 2.f;
                    uv1.x = 1.f - uv0.x;
                }
                else {
                    uv0.y = (1.f - texture_ratio / target_ratio) / 2.f;
                    uv1.y = 1.f - uv0.y;
                }
            }
            const auto uv_at = [&](const ImVec2& point) {
                return ImVec2(uv0.x + (uv1.x - uv0.x) * (point.x - box_left) / box_width, uv0.y + (uv1.y - uv0.y) * (point.y - art.top_left.y) / height);
            };
            draw_list->AddImageQuad(*texture, art.top_left, art.top_right, art.bottom_right, art.bottom_left, uv_at(art.top_left), uv_at(art.top_right), uv_at(art.bottom_right),
                                    uv_at(art.bottom_left), tint);
            LiteSlantGradient(draw_list, art.Slice(0.f, 0.35f), background, 255, 0);
        }
        const auto shade = IM_COL32(12, 9, 6, 0);
        LiteSlantGradient(draw_list, shape.Slice(0.f, 0.42f), shade, 235, 153);
        LiteSlantGradient(draw_list, shape.Slice(0.42f, 1.f), shade, 153, 13);
        draw_list->AddPolyline(outline, 4, border, ImDrawFlags_Closed, border_width * scale);
    }

    LiteSlant LiteSlantAt(const ImVec2& min, const ImVec2& max, const bool first, const bool last)
    {
        const auto slant = 12.f * ImGui::FontScale();
        return {{first ? min.x : min.x + slant, min.y}, {max.x, min.y}, {last ? max.x : max.x - slant, max.y}, {min.x, max.y}};
    }

    void LiteCampaignTabs(LiteSection section)
    {
        const auto scale = ImGui::FontScale();
        const auto campaigns = LiteCampaigns(section);
        if (campaigns.empty()) return;
        auto& active = lite_campaign[section];
        if (std::ranges::find(campaigns, active) == campaigns.end()) active = campaigns.front();
        const auto width = ImGui::GetContentRegionAvail().x - 28.f * scale;
        const auto overlap = 8.f * scale;
        const auto tab_count = static_cast<float>(campaigns.size());
        const auto tab_width = (width + overlap * (tab_count - 1.f)) / tab_count;
        const auto height = 58.f * scale;
        const auto origin = ImGui::GetCursorScreenPos();
        const auto draw_list = ImGui::GetWindowDrawList();
        for (size_t i = 0; i < campaigns.size(); i++) {
            const auto campaign = campaigns[i];
            const auto tab = LiteTabFor(campaign);
            const auto first = i == 0;
            const auto last = i + 1 == campaigns.size();
            const auto min = ImVec2(origin.x + 14.f * scale + static_cast<float>(i) * (tab_width - overlap), origin.y);
            const auto max = ImVec2(min.x + tab_width, min.y + height);
            ImGui::SetCursorScreenPos(min);
            ImGui::PushID(static_cast<int>(campaign));
            if (ImGui::InvisibleButton("##tab", {tab_width, height})) active = campaign;
            const auto hovered = ImGui::IsItemHovered();
            ImGui::PopID();
            const auto on = active == campaign;
            const auto color = tab ? tab->color : IM_COL32(30, 24, 18, 255);
            const auto r = static_cast<float>((color >> IM_COL32_R_SHIFT) & 0xFF);
            const auto g = static_cast<float>((color >> IM_COL32_G_SHIFT) & 0xFF);
            const auto b = static_cast<float>((color >> IM_COL32_B_SHIFT) & 0xFF);
            const auto luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
            const auto dim = [luma](const float channel) { return static_cast<int>((channel * 0.3f + luma * 0.7f) * 0.55f); };
            const auto background = on ? color : IM_COL32(dim(r), dim(g), dim(b), 255);
            const auto art = tab ? Lite::Image("completion", on ? tab->art : tab->art_off) : nullptr;
            LiteSlantCard(draw_list, LiteSlantAt(min, max, first, last), art, background, on ? IM_COL32_WHITE : IM_COL32(140, 140, 140, 255),
                          on ? lite_gold : hovered ? lite_gold_hover : lite_bronze, on ? 1.5f : 1.f);
            const auto tally = LiteTabTally(section, campaign);
            const auto line = ImGui::GetTextLineHeight();
            const auto top = min.y + (height - line * 2.f - 7.f * scale) / 2.f;
            const auto text_x = min.x + (first ? 14.f : 22.f) * scale;
            const auto complete = tally.total && tally.done == tally.total;
            const auto name = complete ? std::format("{} " ICON_FA_CHECK, LiteCampaignLabel(campaign)) : std::string(LiteCampaignLabel(campaign));
            Lite::ShadowText(draw_list, {text_x, top}, on || complete ? lite_gold : lite_text, name.c_str());
            const auto count = std::format("{}/{}", tally.done, tally.total);
            Lite::ShadowText(draw_list, {text_x, top + line}, complete ? lite_gold : lite_muted, count.c_str());
            const auto bar_min = ImVec2(text_x, top + line * 2.f + 4.f * scale);
            LiteGauge(draw_list, bar_min, {bar_min.x + 64.f * scale, bar_min.y + 3.f * scale}, LiteFraction(tally), on);
        }
        ImGui::SetCursorScreenPos({origin.x, origin.y + height + 8.f * scale});
    }

    void LiteEmpty(IDirect3DTexture9** icon, const char* title, const char* text)
    {
        const auto scale = ImGui::FontScale();
        const auto avail = ImGui::GetContentRegionAvail();
        const auto origin = ImGui::GetCursorScreenPos();
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto icon_size = 44.f * scale;
        const auto wrap = std::min(avail.x - 60.f * scale, 380.f * scale);
        const auto title_size = ImGui::CalcTextSize(title);
        const auto text_size = ImGui::CalcTextSize(text, nullptr, false, wrap);
        const auto block = icon_size + 10.f * scale + title_size.y + 8.f * scale + text_size.y;
        auto y = origin.y + std::max(0.f, (avail.y - block) / 2.f);
        const auto cx = origin.x + avail.x / 2.f;
        if (icon && *icon) {
            draw_list->AddImage(*icon, {cx - icon_size / 2.f, y}, {cx + icon_size / 2.f, y + icon_size});
        }
        y += icon_size + 10.f * scale;
        Lite::ShadowText(draw_list, {cx - title_size.x / 2.f, y}, lite_gold, title);
        y += title_size.y + 8.f * scale;
        ImGui::SetCursorScreenPos({cx - wrap / 2.f, y});
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrap);
        ImGui::TextColored(Lite::muted, "%s", text);
        ImGui::PopTextWrapPos();
    }

    void LiteBeginList(const char* id)
    {
        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 5.f * ImGui::FontScale());
        ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, IM_COL32(0, 0, 0, 90));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, IM_COL32(233, 205, 132, 190));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, lite_gold);
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, lite_gold);
        ImGui::BeginChild(id, {0.f, 0.f}, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    }

    void LiteEndList()
    {
        ImGui::EndChild();
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar();
    }

    void LiteSegment(const char* left, const char* right, bool* right_on)
    {
        const auto scale = ImGui::FontScale();
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto pad = ImVec2(12.f * scale, 4.f * scale);
        const char* labels[] = {left, right};
        auto pos = ImGui::GetCursorScreenPos();
        const auto height = ImGui::GetTextLineHeight() + pad.y * 2.f;
        const auto start = pos;
        for (int i = 0; i < 2; i++) {
            const auto size = ImGui::CalcTextSize(labels[i]);
            const auto w = size.x + pad.x * 2.f;
            ImGui::SetCursorScreenPos(pos);
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("##seg", {w, height})) *right_on = i == 1;
            ImGui::PopID();
            const auto on = (i == 1) == *right_on;
            if (on) {
                draw_list->AddRectFilled(pos, {pos.x + w, pos.y + height}, IM_COL32(184, 135, 62, 77), 3.f * scale);
                draw_list->AddRect(pos, {pos.x + w, pos.y + height}, lite_gold, 3.f * scale);
            }
            Lite::ShadowText(draw_list, {pos.x + pad.x, pos.y + pad.y}, on ? lite_gold : lite_text, labels[i]);
            pos.x += w;
        }
        draw_list->AddRect(start, {pos.x, start.y + height}, IM_COL32(168, 128, 63, 115), 3.f * scale);
        ImGui::SetCursorScreenPos({pos.x, start.y});
        ImGui::Dummy({0.f, height});
    }

    void LiteDrawList(LiteSection section)
    {
        const auto scale = ImGui::FontScale();
        LiteCampaignTabs(section);
        const auto campaign = lite_campaign[section];
        const auto list = LiteList(section, campaign);
        const auto tally = LiteCount(section, list);
        const auto left = tally.total - tally.done;
        const char* noun = section == LiteSection::Vanquish ? "zones encore à vaincre" : section == LiteSection::Outposts ? "avant-postes encore fermés" : lite_dungeons && campaign == Campaign::EyeOfTheNorth ? "donjons encore à finir" : "missions encore à finir";
        const auto start_y = ImGui::GetCursorPosY();
        if (section == LiteSection::Missions && campaign == Campaign::EyeOfTheNorth) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 14.f * scale);
            LiteSegment("Missions", "Donjons", &lite_dungeons);
            ImGui::SameLine(0.f, 12.f * scale);
            ImGui::SetCursorPosY(start_y);
            ImGui::AlignTextToFramePadding();
            ImGui::Text("%zu %s", left, noun);
            ImGui::SameLine();
            ImGui::SetCursorPosY(start_y);
            ImGui::SetCursorPosX(0.f);
            LiteToolbar("", true);
        }
        else {
            LiteToolbar(std::format("{} {}", left, noun), true);
        }
        ImGui::Dummy({0.f, 4.f * scale});
        LiteBeginList("##lite_list");
        size_t shown = 0;
        for (const auto m : list) {
            if (settings.lite_hide_done && LiteDone(section, m)) continue;
            LiteListRow(section, m);
            shown++;
        }
        if (!shown) {
            const auto title = std::format("{} terminé", LiteCampaignLabel(campaign));
            LiteEmpty(Lite::Image("completion", "missions.png"), title.c_str(), "");
        }
        LiteEndList();
    }

    void LiteGridTile(Mission* m, float size, bool done, std::function<void()> tooltip, std::function<void()> on_click)
    {
        const auto scale = ImGui::FontScale();
        const auto pos = ImGui::GetCursorScreenPos();
        ImGui::PushID(m);
        const auto clicked = ImGui::InvisibleButton("##tile", {size, size});
        const auto hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto max = ImVec2(pos.x + size, pos.y + size);
        IDirect3DTexture9* icons_out[4] = {nullptr};
        if (m->GetLoadedIcons(icons_out) && icons_out[0]) {
            draw_list->AddImageRounded(icons_out[0], pos, max, {0.f, 0.f}, {1.f, 1.f}, done ? IM_COL32_WHITE : IM_COL32(110, 104, 98, 255), 3.f * scale);
        }
        else {
            draw_list->AddRectFilled(pos, max, IM_COL32(20, 16, 12, 255), 3.f * scale);
        }
        if (!done) {
            draw_list->AddRectFilled(pos, max, IM_COL32(12, 9, 6, 110), 3.f * scale);
        }
        draw_list->AddRect(pos, max, hovered ? IM_COL32(255, 243, 214, 230) : done ? lite_gold : IM_COL32(168, 128, 63, 110), 3.f * scale, 0, done || hovered ? 2.f : 1.f);
        if (hovered) {
            ImGui::BeginTooltip();
            tooltip();
            ImGui::EndTooltip();
        }
        if (clicked) {
            on_click();
        }
    }

    struct LiteEliteCounts {
        std::map<int, LiteTally> by_profession;
        std::map<Campaign, LiteTally> by_campaign;
    };

    LiteEliteCounts LiteCountElites()
    {
        LiteEliteCounts counts;
        for (const auto& [campaign, list] : elite_skills) {
            for (const auto s : list) {
                auto& p = counts.by_profession[static_cast<int>(s->profession)];
                auto& c = counts.by_campaign[campaign];
                p.total++;
                c.total++;
                if (s->is_completed) {
                    p.done++;
                    c.done++;
                }
            }
        }
        return counts;
    }

    bool LiteProfessionUnread(const LiteEliteCounts& counts, int profession)
    {
        const auto chosen = LiteChosen();
        const auto found = counts.by_profession.find(profession);
        const auto learned = found == counts.by_profession.end() ? 0 : found->second.done;
        return learned == 0 && !(chosen && static_cast<int>(chosen->profession) == profession);
    }

    void LiteTitleCards(const LiteEliteCounts& counts)
    {
        const auto scale = ImGui::FontScale();
        const auto draw_list = ImGui::GetWindowDrawList();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 14.f * scale);
        ImGui::TextColored(Lite::muted, "CHASSEUR DE COMPÉTENCES ÉLITES");
        const auto core = counts.by_campaign.contains(Campaign::Core) ? counts.by_campaign.at(Campaign::Core) : LiteTally{};
        const std::pair<const char*, Campaign> titles[] = {
            {LiteCampaignLabel(Campaign::Prophecies), Campaign::Prophecies},
            {LiteCampaignLabel(Campaign::Factions), Campaign::Factions},
            {LiteCampaignLabel(Campaign::Nightfall), Campaign::Nightfall},
        };
        LiteTally tallies[3];
        int maxed = 0;
        for (int i = 0; i < 3; i++) {
            tallies[i] = counts.by_campaign.contains(titles[i].second) ? counts.by_campaign.at(titles[i].second) : LiteTally{};
            tallies[i].Add(core);
            if (tallies[i].total && tallies[i].done == tallies[i].total) maxed++;
        }
        const auto start = ImGui::GetCursorScreenPos();
        const auto width = ImGui::GetContentRegionAvail().x - 28.f * scale;
        const auto overlap = 8.f * scale;
        const auto card_width = (width + overlap * 3.f) / 4.f;
        const auto height = 58.f * scale;
        const auto origin = ImVec2(start.x + 14.f * scale, start.y + 2.f * scale);
        const auto line = ImGui::GetTextLineHeight();
        const auto gauge_width = 64.f * scale;
        const auto gold = ImGui::ColorConvertU32ToFloat4(lite_gold);
        const auto muted = ImGui::ColorConvertU32ToFloat4(lite_muted);
        const auto dim = ImGui::ColorConvertU32ToFloat4(lite_dim);
        for (int i = 0; i < 4; i++) {
            const auto min = ImVec2(origin.x + static_cast<float>(i) * (card_width - overlap), origin.y);
            const auto max = ImVec2(min.x + card_width, min.y + height);
            ImGui::SetCursorScreenPos(min);
            ImGui::PushID(i);
            ImGui::InvisibleButton("##title", {card_width, height});
            const auto hovered = ImGui::IsItemHovered();
            ImGui::PopID();
            const auto shape = LiteSlantAt(min, max, i == 0, i == 3);
            const auto legendary = i == 3;
            const auto done = !legendary && tallies[i].total && tallies[i].done == tallies[i].total;
            const auto tab = legendary ? nullptr : LiteTabFor(titles[i].second);
            const auto art = legendary ? Lite::Image("completion", "legendary.jpg") : tab ? Lite::Image("completion", tab->art) : nullptr;
            const auto background = tab ? tab->color : IM_COL32(12, 9, 6, 255);
            const auto framed = legendary || done;
            LiteSlantCard(draw_list, shape, art, background, IM_COL32_WHITE, framed ? lite_gold : hovered ? lite_gold_hover : lite_bronze, framed ? 1.5f : 1.f);
            if (hovered) {
                const ImVec2 outline[4] = {shape.top_left, shape.top_right, shape.bottom_right, shape.bottom_left};
                draw_list->AddConvexPolyFilled(outline, 4, IM_COL32(255, 228, 170, 18));
            }
            const auto text_x = min.x + (i == 0 ? 14.f : 22.f) * scale;
            const auto top = min.y + (height - line * 2.f - 7.f * scale) / 2.f;
            const auto bar_min = ImVec2(text_x, top + line * 2.f + 4.f * scale);
            if (legendary) {
                Lite::ShadowText(draw_list, {text_x, top}, lite_gold, ICON_FA_STAR " Légendaire");
                const auto legend = std::format("{} sur 3", maxed);
                Lite::ShadowText(draw_list, {text_x, top + line}, lite_muted, legend.c_str());
                const auto segment = (gauge_width - 6.f * scale) / 3.f;
                for (int k = 0; k < 3; k++) {
                    const auto s_min = ImVec2(bar_min.x + static_cast<float>(k) * (segment + 3.f * scale), bar_min.y);
                    draw_list->AddRectFilled(s_min, {s_min.x + segment, s_min.y + 3.f * scale}, k < maxed ? lite_gold : IM_COL32(0, 0, 0, 178), 2.f);
                }
                if (hovered) {
                    ImGui::BeginTooltip();
                    ImGui::TextColored(gold, ICON_FA_STAR " Légendaire · %d sur 3", maxed);
                    ImGui::TextColored(muted, "Les 3 titres de campagne");
                    for (int k = 0; k < 3; k++) {
                        const auto title_done = tallies[k].total && tallies[k].done == tallies[k].total;
                        ImGui::TextColored(title_done ? gold : ImGui::ColorConvertU32ToFloat4(lite_text), "%s", titles[k].first);
                        ImGui::SameLine(110.f * scale);
                        if (title_done) ImGui::TextColored(gold, ICON_FA_CHECK " terminé");
                        else ImGui::Text("%zu / %zu", tallies[k].done, tallies[k].total);
                    }
                    ImGui::EndTooltip();
                }
                continue;
            }
            const auto& tally = tallies[i];
            const auto name = done ? std::format("{} " ICON_FA_CHECK, titles[i].first) : std::string(titles[i].first);
            Lite::ShadowText(draw_list, {text_x, top}, done ? lite_gold : lite_text, name.c_str());
            const auto count = done ? std::format("Terminé · {}/{}", tally.total, tally.total) : std::format("{}/{}", tally.done, tally.total);
            Lite::ShadowText(draw_list, {text_x, top + line}, done ? lite_gold : lite_muted, count.c_str());
            LiteGauge(draw_list, bar_min, {bar_min.x + gauge_width, bar_min.y + 3.f * scale}, LiteFraction(tally), true);
            if (hovered) {
                ImGui::BeginTooltip();
                ImGui::TextColored(gold, "%s · %zu / %zu", titles[i].first, tally.done, tally.total);
                ImGui::TextColored(muted, "Élites de %s + élites communes", LiteCampaignLabel(titles[i].second));
                if (done) {
                    ImGui::TextColored(gold, "Titre terminé");
                }
                else {
                    ImGui::Text("%zu encore à capturer", tally.total - tally.done);
                    if (lite_profession > 0) {
                        size_t missing = 0;
                        for (const auto campaign : {titles[i].second, Campaign::Core}) {
                            if (!elite_skills.contains(campaign)) continue;
                            for (const auto skill : elite_skills.at(campaign)) {
                                if (static_cast<int>(skill->profession) == lite_profession && !skill->is_completed) missing++;
                            }
                        }
                        ImGui::TextColored(dim, "dont %zu pour ton %s", missing, lite_profession_names[lite_profession]);
                    }
                }
                ImGui::EndTooltip();
            }
        }
        ImGui::SetCursorScreenPos({start.x, origin.y + height + 8.f * scale});
    }

    void LiteProfessionMenu(const LiteEliteCounts& counts)
    {
        const auto scale = ImGui::FontScale();
        ImGui::SetNextWindowSize({290.f * scale, 0.f});
        if (!ImGui::BeginPopup("##lite_professions")) return;
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto row = [&](int profession, const LiteTally& tally, bool unread) {
            const auto pos = ImGui::GetCursorScreenPos();
            const auto width = ImGui::GetContentRegionAvail().x;
            const auto height = 30.f * scale;
            ImGui::PushID(profession);
            if (ImGui::InvisibleButton("##prof", {width, height})) {
                lite_profession = profession;
                ImGui::CloseCurrentPopup();
            }
            const auto hovered = ImGui::IsItemHovered();
            ImGui::PopID();
            const auto on = lite_profession == profession;
            if (on || hovered) {
                draw_list->AddRectFilled(pos, {pos.x + width, pos.y + height}, on ? IM_COL32(184, 135, 62, 56) : IM_COL32(255, 243, 214, 18), 4.f * scale);
            }
            const auto icon_size = 20.f * scale;
            const auto icon_min = ImVec2(pos.x + 8.f * scale, pos.y + (height - icon_size) / 2.f);
            if (profession) {
                if (const auto icon = Resources::GetProfessionIcon(static_cast<GW::Constants::Profession>(profession)); icon && *icon) {
                    draw_list->AddImage(*icon, icon_min, {icon_min.x + icon_size, icon_min.y + icon_size}, {0.f, 0.f}, {1.f, 1.f}, unread ? IM_COL32(140, 140, 140, 150) : IM_COL32_WHITE);
                }
            }
            else {
                draw_list->AddText({icon_min.x + 3.f * scale, pos.y + (height - ImGui::GetTextLineHeight()) / 2.f}, lite_gold, ICON_FA_STAR);
            }
            const auto text_y = pos.y + (height - ImGui::GetTextLineHeight()) / 2.f;
            Lite::ShadowText(draw_list, {icon_min.x + icon_size + 10.f * scale, text_y}, on ? lite_gold : unread ? lite_dim : lite_text, lite_profession_names[profession]);
            const auto right = pos.x + width - 8.f * scale;
            if (unread) {
                const auto label = "à vérifier";
                const auto size = ImGui::CalcTextSize(label);
                draw_list->AddText({right - size.x, text_y}, IM_COL32(140, 126, 102, 255), label);
                return;
            }
            const auto count = std::format("{}/{}", tally.done, tally.total);
            const auto count_w = ImGui::CalcTextSize(count.c_str()).x;
            draw_list->AddText({right - count_w, text_y}, lite_muted, count.c_str());
            const auto gauge_min = ImVec2(right - 50.f * scale - 56.f * scale, pos.y + height / 2.f - 1.5f * scale);
            LiteGauge(draw_list, gauge_min, {gauge_min.x + 56.f * scale, gauge_min.y + 3.f * scale}, LiteFraction(tally), on);
        };
        LiteTally all;
        int unread_count = 0;
        for (int p = 1; p <= 10; p++) {
            if (LiteProfessionUnread(counts, p)) {
                unread_count++;
                continue;
            }
            if (counts.by_profession.contains(p)) all.Add(counts.by_profession.at(p));
        }
        row(0, all, false);
        ImGui::Separator();
        for (int p = 1; p <= 10; p++) {
            const auto found = counts.by_profession.find(p);
            row(p, found == counts.by_profession.end() ? LiteTally{} : found->second, LiteProfessionUnread(counts, p));
        }
        if (unread_count) {
            ImGui::Separator();
            ImGui::TextColored(Lite::muted, "%d professions pas encore lues", unread_count);
            const auto current = GetPlayerName();
            const auto can_check = current && chosen_player_name == current && GW::Map::GetInstanceType() == GW::Constants::InstanceType::Outpost;
            const auto check_label = "Vérifier";
            const auto check_width = ImGui::CalcTextSize(check_label).x + ImGui::GetStyle().FramePadding.x * 2.f;
            ImGui::SameLine();
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - check_width);
            ImGui::BeginDisabled(!can_check);
            Lite::PushActionButtonStyle();
            if (ImGui::Button(check_label)) {
                GW::GameThread::Enqueue(CheckAllSkills);
            }
            Lite::PopActionButtonStyle();
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                ImGui::SetTooltip(can_check ? "Change ta secondaire un instant" : "En avant-poste, avec ce perso.");
            }
        }
        ImGui::EndPopup();
    }

    void LiteDrawElites()
    {
        const auto scale = ImGui::FontScale();
        const auto chosen = LiteChosen();
        if (lite_profession < 0) {
            lite_profession = chosen ? static_cast<int>(chosen->profession) : 0;
        }
        const auto counts = LiteCountElites();
        LiteTitleCards(counts);

        const auto draw_list = ImGui::GetWindowDrawList();
        const auto start = ImGui::GetCursorScreenPos();
        const auto profession_tally = lite_profession ? (counts.by_profession.contains(lite_profession) ? counts.by_profession.at(lite_profession) : LiteTally{}) : LiteSectionTally(LiteSection::Elites);
        const auto label = std::format("{}  {}/{}  " ICON_FA_CARET_DOWN, lite_profession_names[lite_profession], profession_tally.done, profession_tally.total);
        const auto label_size = ImGui::CalcTextSize(label.c_str());
        const auto icon_size = 18.f * scale;
        const auto button_size = ImVec2(icon_size + label_size.x + 26.f * scale, ImGui::GetFrameHeight() + 4.f * scale);
        const auto button_min = ImVec2(start.x + 14.f * scale, start.y);
        ImGui::SetCursorScreenPos(button_min);
        if (ImGui::InvisibleButton("##profession_button", button_size)) {
            ImGui::OpenPopup("##lite_professions");
        }
        const auto button_max = ImVec2(button_min.x + button_size.x, button_min.y + button_size.y);
        draw_list->AddRectFilled(button_min, button_max, IM_COL32(184, 135, 62, 56), 4.f * scale);
        draw_list->AddRect(button_min, button_max, lite_gold, 4.f * scale);
        const auto icon_min = ImVec2(button_min.x + 8.f * scale, button_min.y + (button_size.y - icon_size) / 2.f);
        if (lite_profession) {
            if (const auto icon = Resources::GetProfessionIcon(static_cast<GW::Constants::Profession>(lite_profession)); icon && *icon) {
                draw_list->AddImage(*icon, icon_min, {icon_min.x + icon_size, icon_min.y + icon_size});
            }
        }
        else {
            draw_list->AddText({icon_min.x + 2.f * scale, button_min.y + (button_size.y - label_size.y) / 2.f}, lite_gold, ICON_FA_STAR);
        }
        Lite::ShadowText(draw_list, {icon_min.x + icon_size + 8.f * scale, button_min.y + (button_size.y - label_size.y) / 2.f}, lite_gold, label.c_str());
        ImGui::SetNextWindowPos({button_min.x, button_max.y + 2.f * scale});
        LiteProfessionMenu(counts);

        std::vector<std::pair<Campaign, std::vector<PvESkill*>>> groups;
        LiteTally shown_tally;
        for (const auto campaign : {Campaign::Core, Campaign::Prophecies, Campaign::Factions, Campaign::Nightfall}) {
            if (!elite_skills.contains(campaign)) continue;
            std::vector<PvESkill*> skills;
            for (const auto s : elite_skills.at(campaign)) {
                if (lite_profession && static_cast<int>(s->profession) != lite_profession) continue;
                skills.push_back(s);
                shown_tally.total++;
                if (s->is_completed) shown_tally.done++;
            }
            if (!skills.empty()) groups.emplace_back(campaign, std::move(skills));
        }
        ImGui::SameLine(0.f, 12.f * scale);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2.f * scale);
        const auto summary = settings.lite_hide_done ? std::format("{} élites à capturer", shown_tally.total - shown_tally.done) : std::format("{} sur {} capturées", shown_tally.done, shown_tally.total);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(summary.c_str());
        const auto toggle_label = "Masquer ce qui est fait";
        const auto switch_width = ImGui::CalcTextSize(toggle_label).x + 10.f * scale + Lite::SwitchSize().x;
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - switch_width - 14.f * scale);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetFrameHeight() - ImGui::GetTextLineHeight()) / 2.f);
        LiteSwitch(toggle_label, &settings.lite_hide_done);
        ImGui::SetCursorScreenPos({start.x, button_max.y + 8.f * scale});

        LiteBeginList("##lite_elites");
        const auto tile = 40.f * scale;
        const auto gap = 8.f * scale;
        const auto per_row = std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x - 28.f * scale + gap) / (tile + gap)));
        size_t shown = 0;
        for (const auto& [campaign, skills] : groups) {
            LiteTally group;
            for (const auto s : skills) {
                group.total++;
                if (s->is_completed) group.done++;
            }
            if (settings.lite_hide_done && group.done == group.total) continue;
            ImGui::SetCursorPosX(14.f * scale);
            ImGui::TextColored(Lite::gold, "%s", LiteCampaignLabel(campaign));
            if (campaign == Campaign::Core) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.64f, 0.62f, 0.57f, 1.f), "· compte pour les 3 titres");
            }
            const auto right_text = settings.lite_hide_done ? std::format("{} à capturer sur {}", group.total - group.done, group.total) : std::format("{}/{} capturées", group.done, group.total);
            ImGui::SameLine();
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(right_text.c_str()).x - 14.f * scale);
            ImGui::TextColored(ImVec4(0.64f, 0.62f, 0.57f, 1.f), "%s", right_text.c_str());
            int col = 0;
            for (const auto s : skills) {
                if (settings.lite_hide_done && s->is_completed) continue;
                if (col == 0) ImGui::SetCursorPosX(14.f * scale);
                else ImGui::SameLine(0.f, gap);
                LiteGridTile(s, tile, s->is_completed, [s, campaign] {
                    ImGui::TextColored(Lite::gold, "%s", s->Name());
                    ImGui::SameLine();
                    ImGui::Text("· %s", s->is_completed ? "capturée" : LiteCampaignLabel(campaign));
                    LiteCharactersTooltip(CompletionWindow::GetCharactersWithoutSkillUnlocked(s->SkillId()), "Encore à capturer pour");
                }, [s] {
                    if (!s->is_completed && !WorldMapWidget::GetEliteBosses(s->SkillId()).empty()) {
                        lite_elite = s;
                        lite_elite_requested = true;
                        lite_wiki_anchor = ImGui::GetMousePos();
                        return;
                    }
                    LiteAskWiki([s] { s->OnClick(); });
                });
                shown++;
                col = (col + 1) % per_row;
            }
            ImGui::Dummy({0.f, 6.f * scale});
        }
        if (!shown) {
            LiteEmpty(Resources::GetProfessionIcon(static_cast<GW::Constants::Profession>(std::max(lite_profession, 0))), "Toutes capturées", "");
        }
        LiteEndList();
    }

    void LiteDrawHeroes()
    {
        const auto scale = ImGui::FontScale();
        LiteCampaignTabs(LiteSection::Heroes);
        const auto campaign = lite_campaign[LiteSection::Heroes];
        const auto list = LiteList(LiteSection::Heroes, campaign);
        const auto tally = LiteCount(LiteSection::Heroes, list);
        LiteToolbar(std::format("{} héros à débloquer", tally.total - tally.done), true);
        ImGui::Dummy({0.f, 4.f * scale});
        LiteBeginList("##lite_heroes");
        const auto tile = 48.f * scale;
        const auto cell = 78.f * scale;
        const auto row_height = tile + ImGui::GetTextLineHeight() + 14.f * scale;
        const auto per_row = std::max<size_t>(1, static_cast<size_t>((ImGui::GetContentRegionAvail().x - 28.f * scale) / cell));
        const auto grid = ImVec2(ImGui::GetCursorScreenPos().x + 14.f * scale, ImGui::GetCursorScreenPos().y);
        size_t shown = 0;
        const auto draw_list = ImGui::GetWindowDrawList();
        for (const auto m : list) {
            if (settings.lite_hide_done && m->is_completed) continue;
            const auto origin = ImVec2(grid.x + static_cast<float>(shown % per_row) * cell, grid.y + static_cast<float>(shown / per_row) * row_height);
            ImGui::SetCursorScreenPos({origin.x + (cell - tile) / 2.f, origin.y});
            LiteGridTile(m, tile, m->is_completed, [m] {
                ImGui::TextColored(Lite::gold, "%s", m->Name());
            }, [m] { LiteAskWiki([m] { m->OnClick(); }); });
            if (!m->is_completed) {
                const auto badge = ImVec2(origin.x + (cell + tile) / 2.f - 4.f * scale, origin.y + tile - 4.f * scale);
                draw_list->AddCircleFilled(badge, 8.5f * scale, IM_COL32(12, 9, 6, 235));
                draw_list->AddCircle(badge, 8.5f * scale, IM_COL32(168, 128, 63, 180));
                const auto lock_size = ImGui::GetFontSize() * 0.7f;
                const auto lock = ImGui::GetFont()->CalcTextSizeA(lock_size, FLT_MAX, 0.f, ICON_FA_LOCK);
                draw_list->AddText(ImGui::GetFont(), lock_size, {badge.x - lock.x / 2.f, badge.y - lock.y / 2.f}, lite_muted, ICON_FA_LOCK);
            }
            const auto name = Lite::FitText(m->Name(), cell - 4.f * scale);
            const auto name_size = ImGui::CalcTextSize(name.c_str());
            Lite::ShadowText(draw_list, {origin.x + (cell - name_size.x) / 2.f, origin.y + tile + 4.f * scale}, m->is_completed ? lite_text : lite_muted, name.c_str());
            shown++;
        }
        if (shown) {
            const auto rows = (shown + per_row - 1) / per_row;
            ImGui::SetCursorScreenPos({grid.x, grid.y + static_cast<float>(rows) * row_height});
            ImGui::Dummy({0.f, 0.f});
        }
        if (!shown) {
            LiteEmpty(nullptr, "Tous débloqués", "");
        }
        LiteEndList();
    }

    struct LiteTitleGroup {
        const char* label;
        const char* note;
        bool pvp;
    };

    constexpr LiteTitleGroup lite_title_groups[] = {
        {"RÉPUTATION", "", false},
        {"EXPLORATION", "", false},
        {"CONSOMMABLES", "", false},
        {"CHANCE ET COFFRES", "partagés par le compte", false},
        {"EXPLOITS", "", false},
        {"ARÈNES ET COMBATS", "partagés par le compte", true},
        {"CAMPAGNES", "", false},
    };

    struct LiteTitle {
        GW::Constants::TitleID id;
        size_t group;
        GW::Constants::MapID place;
        const char* icon;
        bool account;
        const char* wiki;
        LiteSection open_section = LiteSection::Titles;
        Campaign open_campaign = Campaign::Core;
        bool open_hard_mode = false;
    };

    constexpr LiteTitle lite_titles[] = {
        {GW::Constants::TitleID::Asuran, 0, GW::Constants::MapID::Rata_Sum_outpost, nullptr, false, "Asura_rank"},
        {GW::Constants::TitleID::Deldrimor, 0, GW::Constants::MapID::Central_Transfer_Chamber_outpost, nullptr, false, "Deldrimor_rank"},
        {GW::Constants::TitleID::Vanguard, 0, GW::Constants::MapID::Doomlore_Shrine_outpost, nullptr, false, "Ebon_Vanguard_rank"},
        {GW::Constants::TitleID::Norn, 0, GW::Constants::MapID::Gunnars_Hold_outpost, nullptr, false, "Norn_rank"},
        {GW::Constants::TitleID::Sunspear, 0, GW::Constants::MapID::Sunspear_Great_Hall_outpost, nullptr, false, "Sunspear_rank"},
        {GW::Constants::TitleID::Lightbringer, 0, GW::Constants::MapID::Gate_of_Desolation, nullptr, false, "Lightbringer_rank"},
        {GW::Constants::TitleID::Kurzick, 0, GW::Constants::MapID::House_zu_Heltzer_outpost, nullptr, true, "Kurzick_rank"},
        {GW::Constants::TitleID::Luxon, 0, GW::Constants::MapID::Cavalon_outpost, nullptr, true, "Luxon_rank"},
        {GW::Constants::TitleID::TyrianCarto, 1, GW::Constants::MapID::Lions_Arch_outpost, nullptr, false, "Tyrian_Cartographer"},
        {GW::Constants::TitleID::CanthanCarto, 1, GW::Constants::MapID::Kaineng_Center_outpost, nullptr, false, "Canthan_Cartographer"},
        {GW::Constants::TitleID::ElonianCarto, 1, GW::Constants::MapID::Kamadan_Jewel_of_Istan_outpost, nullptr, false, "Elonian_Cartographer"},
        {GW::Constants::TitleID::LegendaryCarto, 1, GW::Constants::MapID::Hall_of_Monuments, nullptr, false, "Legendary_Cartographer"},
        {GW::Constants::TitleID::Drunkard, 2, GW::Constants::MapID::None, "drunkard.png", false, "Drunkard"},
        {GW::Constants::TitleID::Sweets, 2, GW::Constants::MapID::None, "sweets.png", false, "Sweet_Tooth"},
        {GW::Constants::TitleID::Party, 2, GW::Constants::MapID::None, "party.png", false, "Party_Animal"},
        {GW::Constants::TitleID::Lucky, 3, GW::Constants::MapID::None, "lockpick.png", true, "Lucky_and_Unlucky"},
        {GW::Constants::TitleID::Unlucky, 3, GW::Constants::MapID::None, "lockpick.png", true, "Lucky_and_Unlucky"},
        {GW::Constants::TitleID::TreasureHunter, 3, GW::Constants::MapID::None, "lockpick.png", true, "Treasure_Hunter"},
        {GW::Constants::TitleID::Wisdom, 3, GW::Constants::MapID::None, "wisdom.png", true, "Wisdom"},
        {GW::Constants::TitleID::Survivor, 4, GW::Constants::MapID::None, "survivor.png", false, "Survivor"},
        {GW::Constants::TitleID::LDoA, 4, GW::Constants::MapID::Ashford_Abbey_outpost, nullptr, false, "Legendary_Defender_of_Ascalon"},
        {GW::Constants::TitleID::MasterOfTheNorth, 4, GW::Constants::MapID::Eye_of_the_North_outpost, nullptr, false, "Master_of_the_North"},
        {GW::Constants::TitleID::KoaBD, 4, GW::Constants::MapID::Hall_of_Monuments, nullptr, false, "Kind_of_a_Big_Deal"},
        {GW::Constants::TitleID::Hero, 5, GW::Constants::MapID::Heroes_Ascent_outpost, nullptr, true, "Hero_(title)"},
        {GW::Constants::TitleID::Gladiator, 5, GW::Constants::MapID::Random_Arenas_outpost, nullptr, true, "Gladiator"},
        {GW::Constants::TitleID::Champion, 5, GW::Constants::MapID::Great_Temple_of_Balthazar_outpost, nullptr, true, "Champion"},
        {GW::Constants::TitleID::Codex, 5, GW::Constants::MapID::Codex_Arena_outpost, nullptr, true, "Codex_Title"},
        {GW::Constants::TitleID::Gamer, 5, GW::Constants::MapID::Fort_Aspenwood_mission, nullptr, true, "Gamer"},
        {GW::Constants::TitleID::Zaishen, 5, GW::Constants::MapID::Zaishen_Challenge_outpost, nullptr, true, "Zaishen_rank"},
        {GW::Constants::TitleID::ProtectorTyria, 6, GW::Constants::MapID::Lions_Arch_outpost, nullptr, false, "Protector_of_Tyria", LiteSection::Missions, Campaign::Prophecies, false},
        {GW::Constants::TitleID::GuardianTyria, 6, GW::Constants::MapID::Lions_Arch_outpost, nullptr, false, "Guardian_of_Tyria", LiteSection::Missions, Campaign::Prophecies, true},
        {GW::Constants::TitleID::VanquisherTyria, 6, GW::Constants::MapID::Lions_Arch_outpost, nullptr, false, "Tyrian_Vanquisher", LiteSection::Vanquish, Campaign::Prophecies, true},
        {GW::Constants::TitleID::SkillHunterTyria, 6, GW::Constants::MapID::Lions_Arch_outpost, nullptr, false, "Tyrian_Skill_Hunter", LiteSection::Elites, Campaign::Prophecies, false},
        {GW::Constants::TitleID::ProtectorCantha, 6, GW::Constants::MapID::Kaineng_Center_outpost, nullptr, false, "Protector_of_Cantha", LiteSection::Missions, Campaign::Factions, false},
        {GW::Constants::TitleID::GuardianCantha, 6, GW::Constants::MapID::Kaineng_Center_outpost, nullptr, false, "Guardian_of_Cantha", LiteSection::Missions, Campaign::Factions, true},
        {GW::Constants::TitleID::VanquisherCantha, 6, GW::Constants::MapID::Kaineng_Center_outpost, nullptr, false, "Canthan_Vanquisher", LiteSection::Vanquish, Campaign::Factions, true},
        {GW::Constants::TitleID::SkillHunterCantha, 6, GW::Constants::MapID::Kaineng_Center_outpost, nullptr, false, "Canthan_Skill_Hunter", LiteSection::Elites, Campaign::Factions, false},
        {GW::Constants::TitleID::ProtectorElona, 6, GW::Constants::MapID::Kamadan_Jewel_of_Istan_outpost, nullptr, false, "Protector_of_Elona", LiteSection::Missions, Campaign::Nightfall, false},
        {GW::Constants::TitleID::GuardianElona, 6, GW::Constants::MapID::Kamadan_Jewel_of_Istan_outpost, nullptr, false, "Guardian_of_Elona", LiteSection::Missions, Campaign::Nightfall, true},
        {GW::Constants::TitleID::VanquisherElona, 6, GW::Constants::MapID::Kamadan_Jewel_of_Istan_outpost, nullptr, false, "Elonian_Vanquisher", LiteSection::Vanquish, Campaign::Nightfall, true},
        {GW::Constants::TitleID::SkillHunterElona, 6, GW::Constants::MapID::Kamadan_Jewel_of_Istan_outpost, nullptr, false, "Elonian_Skill_Hunter", LiteSection::Elites, Campaign::Nightfall, false},
        {GW::Constants::TitleID::LegendaryGuardian, 6, GW::Constants::MapID::Hall_of_Monuments, nullptr, false, "Legendary_Guardian", LiteSection::Missions, Campaign::Prophecies, true},
        {GW::Constants::TitleID::LegendaryVanquisher, 6, GW::Constants::MapID::Hall_of_Monuments, nullptr, false, "Legendary_Vanquisher", LiteSection::Vanquish, Campaign::Prophecies, true},
        {GW::Constants::TitleID::LegendarySkillHunter, 6, GW::Constants::MapID::Hall_of_Monuments, nullptr, false, "Legendary_Skill_Hunter", LiteSection::Elites, Campaign::Prophecies, false},
    };

    struct LiteTitleLabels {
        GuiUtils::EncString name;
        GuiUtils::EncString tier;
        GuiUtils::EncString next;
        uint32_t tier_index = 0xFFFFFFFF;
        uint32_t next_index = 0xFFFFFFFF;
        bool named = false;
    };

    std::map<GW::Constants::TitleID, LiteTitleLabels> lite_title_labels;
    bool lite_titles_pvp = false;

    struct LiteTitleState {
        const LiteTitle* def = nullptr;
        GW::Title* track = nullptr;
        LiteTitleLabels* labels = nullptr;
        uint32_t rank = 0;
        uint32_t max_rank = 1;
        float fraction = 0.f;
        uint32_t points_left = 0;
        bool maxed = false;
        bool zone = false;
        bool faction_full = false;
    };

    bool LiteTitlesLive()
    {
        const auto player = GetPlayerName();
        return player && *player && chosen_player_name == player;
    }

    constexpr std::array cartographer_thresholds = {600u, 700u, 800u, 900u, 950u, 1000u};

    LiteTitleState LiteTitleRead(const LiteTitle& def, const std::vector<GW::Constants::TitleID>& zone_titles)
    {
        LiteTitleState state;
        state.def = &def;
        const auto w = GW::GetWorldContext();
        state.track = w ? GW::PlayerMgr::GetTitleTrack(def.id) : nullptr;
        if (!state.track) return state;
        const auto track = state.track;
        auto& labels = lite_title_labels[def.id];
        state.labels = &labels;
        if (!labels.named) {
            if (const auto data = GW::PlayerMgr::GetTitleData(def.id)) {
                labels.name.reset(data->name_id);
                labels.named = true;
            }
        }
        auto& tiers = w->title_tiers;
        const auto current = track->current_title_tier_index;
        if (current < tiers.size()) {
            state.rank = tiers[current].tier_number;
            if (labels.tier_index != track->current_title_tier_index) {
                labels.tier.reset(tiers[track->current_title_tier_index].tier_name_enc);
                labels.tier_index = track->current_title_tier_index;
            }
        }
        state.maxed = track->points_needed_next_rank == 0xFFFFFFFF;
        if (!state.maxed && track->next_title_tier_index < tiers.size() && labels.next_index != track->next_title_tier_index) {
            labels.next.reset(tiers[track->next_title_tier_index].tier_name_enc);
            labels.next_index = track->next_title_tier_index;
        }
        if (track->is_percentage_based()) {
            state.rank = static_cast<uint32_t>(std::ranges::count_if(cartographer_thresholds, [track](const uint32_t threshold) { return track->current_points >= threshold; }));
            state.max_rank = static_cast<uint32_t>(cartographer_thresholds.size());
        }
        else {
            state.max_rank = track->max_title_rank;
        }
        state.max_rank = std::min(std::max({state.max_rank, state.rank, 1u}), 20u);
        auto floor_points = track->points_needed_current_rank;
        auto next_points = track->points_needed_next_rank;
        if (track->is_percentage_based()) {
            state.maxed = state.rank >= state.max_rank;
            floor_points = state.rank > 0 ? cartographer_thresholds[state.rank - 1] : 0;
            next_points = state.maxed ? floor_points : cartographer_thresholds[state.rank];
        }
        if (state.maxed) {
            state.fraction = 1.f;
        }
        else if (next_points > floor_points) {
            const auto span = static_cast<float>(next_points - floor_points);
            const auto gained = static_cast<float>(track->current_points > floor_points ? track->current_points - floor_points : 0);
            state.fraction = std::clamp(gained / span, 0.f, 1.f);
            state.points_left = next_points > track->current_points ? next_points - track->current_points : 0;
        }
        state.zone = std::ranges::find(zone_titles, def.id) != zone_titles.end();
        if (def.id == GW::Constants::TitleID::Kurzick) state.faction_full = w->max_kurzick && w->current_kurzick >= w->max_kurzick;
        if (def.id == GW::Constants::TitleID::Luxon) state.faction_full = w->max_luxon && w->current_luxon >= w->max_luxon;
        return state;
    }

    std::vector<LiteTitleState> LiteTitleStates(bool pvp)
    {
        std::vector<LiteTitleState> out;
        const auto zone_titles = GW::Map::GetTitlesForMap(GW::Map::GetMapID());
        for (const auto& def : lite_titles) {
            if (lite_title_groups[def.group].pvp != pvp) continue;
            auto state = LiteTitleRead(def, zone_titles);
            if (state.track) out.push_back(state);
        }
        return out;
    }

    std::string LiteThousands(uint32_t value)
    {
        auto digits = std::to_string(value);
        for (auto i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) {
            digits.insert(static_cast<size_t>(i), " ");
        }
        return digits;
    }

    std::string LiteTitlePoints(GW::Title* track, uint32_t points)
    {
        if (!track->is_percentage_based()) return LiteThousands(points);
        auto text = std::format("{:.1f} %", static_cast<float>(points) / 10.f);
        std::ranges::replace(text, '.', ',');
        return text;
    }

    void LiteTitleTooltip(const LiteTitleState& s)
    {
        const auto track = s.track;
        const auto& tier = s.labels->tier.string();
        const auto& name = s.labels->name.string();
        ImGui::BeginTooltip();
        ImGui::TextColored(Lite::gold, "%s", tier.empty() ? name.c_str() : tier.c_str());
        ImGui::SameLine();
        ImGui::Text("· %s, rang %u sur %u · %s", name.c_str(), s.rank, s.max_rank, LiteTitlePoints(track, track->current_points).c_str());
        if (s.maxed) {
            ImGui::TextColored(Lite::gold, "Au max");
        }
        else {
            ImGui::Text("Prochain : %s à %s", s.labels->next.string().c_str(), LiteTitlePoints(track, track->current_points + s.points_left).c_str());
        }
        if (const auto w = GW::GetWorldContext(); w && (s.def->id == GW::Constants::TitleID::Kurzick || s.def->id == GW::Constants::TitleID::Luxon)) {
            const auto kurzick = s.def->id == GW::Constants::TitleID::Kurzick;
            const auto current = kurzick ? w->current_kurzick : w->current_luxon;
            const auto max = kurzick ? w->max_kurzick : w->max_luxon;
            const auto line = std::format("Faction : {} / {}", LiteThousands(current), LiteThousands(max));
            if (s.faction_full) {
                ImGui::TextColored(ImColor(IM_COL32(224, 122, 95, 255)), "%s", line.c_str());
                ImGui::TextColored(Lite::muted, "Surplus perdu : échange ta faction.");
            }
            else {
                ImGui::TextUnformatted(line.c_str());
            }
        }
        if (s.def->account) ImGui::TextColored(Lite::muted, "Titre de compte");
        ImGui::EndTooltip();
    }

    void LiteTitleRow(const LiteTitleState& s, bool striped)
    {
        const auto scale = ImGui::FontScale();
        const auto width = ImGui::GetContentRegionAvail().x;
        const auto height = 48.f * scale;
        const auto pos = ImGui::GetCursorScreenPos();
        ImGui::PushID(s.def);
        const auto clicked = ImGui::InvisibleButton("##title", {width, height});
        const auto hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto row_max = ImVec2(pos.x + width, pos.y + height);
        if (s.zone) {
            Lite::GradientRect(draw_list, pos, row_max, {{0.f, 64}, {1.f, 10}}, IM_COL32(184, 135, 62, 0), true);
            draw_list->AddRectFilled(pos, {pos.x + 2.f * scale, row_max.y}, lite_gold);
        }
        else if (hovered) {
            draw_list->AddRectFilled(pos, row_max, IM_COL32(233, 205, 132, 20), 3.f * scale);
        }
        else if (striped) {
            draw_list->AddRectFilled(pos, row_max, IM_COL32(233, 205, 132, 9), 3.f * scale);
        }

        const auto started = s.rank > 0 || s.maxed;
        const auto tint = started ? IM_COL32_WHITE : IM_COL32(110, 104, 98, 255);
        const auto thumb_min = ImVec2(pos.x + 14.f * scale, pos.y + (height - 32.f * scale) / 2.f);
        const auto thumb_max = ImVec2(thumb_min.x + 58.f * scale, thumb_min.y + 32.f * scale);
        draw_list->AddRectFilled(thumb_min, thumb_max, IM_COL32(20, 16, 12, 255), 4.f * scale);
        if (s.def->icon) {
            if (const auto icon = Lite::Image("titles", s.def->icon); icon && *icon) {
                const auto icon_size = 28.f * scale;
                const auto icon_min = ImVec2((thumb_min.x + thumb_max.x - icon_size) / 2.f, (thumb_min.y + thumb_max.y - icon_size) / 2.f);
                draw_list->AddImage(*icon, icon_min, {icon_min.x + icon_size, icon_min.y + icon_size}, {0.f, 0.f}, {1.f, 1.f}, tint);
            }
        }
        else if (const auto place = TravelWindow::PlaceImage(s.def->place); place && *place) {
            LiteCover(draw_list, *place, thumb_min, thumb_max, tint, 4.f * scale);
        }
        if (s.maxed) {
            draw_list->AddRect(thumb_min, thumb_max, IM_COL32(233, 205, 132, 204), 4.f * scale, 0, 1.5f * scale);
        }
        else {
            draw_list->AddRect(thumb_min, thumb_max, IM_COL32(168, 128, 63, 115), 4.f * scale);
        }

        const auto font = ImGui::GetFont();
        const auto right = row_max.x - 14.f * scale;
        const auto meter_w = 230.f * scale;
        const auto quiet = IM_COL32(143, 136, 124, 255);
        const auto small_size = ImGui::GetFontSize() * 0.78f;

        const auto& tier = s.labels->tier.string();
        const auto& next = s.labels->next.string();
        const auto& name = s.labels->name.string();
        const auto& headline = s.rank && !tier.empty() ? tier : !next.empty() ? next : name;
        const auto name_color = s.maxed ? IM_COL32(233, 205, 132, 217) : started ? lite_text : lite_muted;
        const auto text_x = thumb_max.x + 12.f * scale;
        const auto text_y = pos.y + (height - ImGui::GetTextLineHeight()) / 2.f;
        draw_list->PushClipRect({text_x, pos.y}, {right - (s.maxed ? 90.f * scale : meter_w + 12.f * scale), row_max.y}, true);
        Lite::ShadowText(draw_list, {text_x, text_y}, name_color, headline.c_str());
        if (s.faction_full) {
            const auto headline_w = ImGui::CalcTextSize(headline.c_str()).x;
            draw_list->AddText(font, ImGui::GetFontSize() * 0.85f, {text_x + headline_w + 6.f * scale, text_y + 1.f}, IM_COL32(224, 122, 95, 255), ICON_FA_EXCLAMATION_TRIANGLE);
        }
        draw_list->PopClipRect();

        if (s.maxed) {
            const auto label = ICON_FA_CHECK "  Au max";
            const auto label_size = ImGui::GetFontSize() * 0.85f;
            const auto label_w = font->CalcTextSizeA(label_size, FLT_MAX, 0.f, label).x;
            draw_list->AddText(font, label_size, {right - label_w, pos.y + (height - label_size) / 2.f}, IM_COL32(233, 205, 132, 204), label);
        }
        else {
            const auto meter_h = 6.f * scale;
            const auto gap = 2.f * scale;
            const auto line_gap = 5.f * scale;
            const auto number_size = ImGui::GetFontSize() * 0.92f;
            auto y = pos.y + (height - (small_size + line_gap + meter_h + line_gap + number_size)) / 2.f;

            const auto rank_text = std::format("rang {}", s.rank + 1);
            constexpr auto next_label = "Prochain rang : ";
            const auto rank_w = font->CalcTextSizeA(small_size, FLT_MAX, 0.f, rank_text.c_str()).x;
            const auto next_w = font->CalcTextSizeA(small_size, FLT_MAX, 0.f, next_label).x;
            draw_list->AddText(font, small_size, {right - rank_w, y}, lite_gold, rank_text.c_str());
            draw_list->AddText(font, small_size, {right - rank_w - next_w, y}, quiet, next_label);
            y += small_size + line_gap;

            const auto rounding = 1.f * scale;
            const auto segment_w = (meter_w - gap * static_cast<float>(s.max_rank - 1)) / static_cast<float>(s.max_rank);
            for (uint32_t i = 0; i < s.max_rank; i++) {
                const auto seg_min = ImVec2(right - meter_w + static_cast<float>(i) * (segment_w + gap), y);
                const auto seg_max = ImVec2(seg_min.x + segment_w, y + meter_h);
                if (i < s.rank) {
                    draw_list->AddRectFilled(seg_min, seg_max, IM_COL32(233, 205, 132, 128), rounding);
                }
                else if (i == s.rank) {
                    draw_list->AddRectFilled(seg_min, seg_max, IM_COL32(233, 205, 132, 41), rounding);
                    draw_list->AddRect(seg_min, seg_max, IM_COL32(233, 205, 132, 89), rounding);
                    if (s.fraction > 0.f) {
                        const auto fill_max = ImVec2(seg_min.x + segment_w * s.fraction, seg_max.y);
                        draw_list->AddRectFilled({seg_min.x - scale, seg_min.y - scale}, {fill_max.x + scale, fill_max.y + scale}, IM_COL32(246, 221, 152, 70), 2.f * scale);
                        draw_list->AddRectFilled(seg_min, fill_max, IM_COL32(246, 221, 152, 255), rounding);
                    }
                }
                else {
                    draw_list->AddRectFilled(seg_min, seg_max, IM_COL32(168, 128, 63, 36), rounding);
                }
            }
            y += meter_h + line_gap;

            const auto remaining = LiteTitlePoints(s.track, s.points_left);
            const auto unit = s.track->is_percentage_based() ? "" : " points";
            constexpr auto lead = "encore ";
            const auto unit_w = font->CalcTextSizeA(small_size, FLT_MAX, 0.f, unit).x;
            const auto number_w = font->CalcTextSizeA(number_size, FLT_MAX, 0.f, remaining.c_str()).x;
            const auto lead_w = font->CalcTextSizeA(small_size, FLT_MAX, 0.f, lead).x;
            const auto small_y = y + number_size - small_size;
            draw_list->AddText(font, small_size, {right - unit_w, small_y}, quiet, unit);
            draw_list->AddText(font, number_size, {right - unit_w - number_w, y}, IM_COL32(255, 243, 214, 255), remaining.c_str());
            draw_list->AddText(font, small_size, {right - unit_w - number_w - lead_w, small_y}, quiet, lead);
        }

        if (hovered) LiteTitleTooltip(s);
        if (clicked && s.def->open_section != LiteSection::Titles) {
            lite_section = s.def->open_section;
            lite_campaign[s.def->open_section] = s.def->open_campaign;
            if (s.def->open_section != LiteSection::Elites && hard_mode != s.def->open_hard_mode) {
                hard_mode = s.def->open_hard_mode;
                CompletionWindow::Instance().CheckProgress();
            }
        }
        else if (clicked) {
            const std::wstring page = TextUtils::StringToWString(s.def->wiki);
            LiteAskWiki([page] {
                GW::GameThread::Enqueue([page] { GuiUtils::OpenWiki(page); });
            });
        }
    }

    LiteTally LiteTitlesTally()
    {
        LiteTally tally;
        if (!LiteTitlesLive()) return tally;
        for (const auto pvp : {false, true}) {
            for (const auto& s : LiteTitleStates(pvp)) {
                tally.total++;
                if (s.maxed) tally.done++;
            }
        }
        return tally;
    }

    void LiteDrawTitles()
    {
        const auto scale = ImGui::FontScale();
        if (!LiteTitlesLive()) {
            const auto player = GetPlayerName();
            const auto text = std::format("Choisis {} pour voir ses titres.", player ? TextUtils::WStringToString(player) : "ton perso en jeu");
            LiteEmpty(nullptr, "Perso non connecté", text.c_str());
            return;
        }
        auto states = LiteTitleStates(lite_titles_pvp);
        std::ranges::stable_sort(states, [](const LiteTitleState& a, const LiteTitleState& b) {
            if (a.zone != b.zone) return a.zone;
            if (a.maxed != b.maxed) return !a.maxed;
            return a.fraction > b.fraction;
        });
        const auto left = std::ranges::count_if(states, [](const LiteTitleState& s) { return !s.maxed; });
        const auto start_y = ImGui::GetCursorPosY();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 14.f * scale);
        LiteSegment("JcE", "JcJ", &lite_titles_pvp);
        ImGui::SameLine(0.f, 12.f * scale);
        ImGui::SetCursorPosY(start_y);
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%zu titres à monter", static_cast<size_t>(left));
        ImGui::SameLine();
        ImGui::SetCursorPosY(start_y);
        ImGui::SetCursorPosX(0.f);
        LiteToolbar("", true);
        ImGui::Dummy({0.f, 4.f * scale});
        LiteBeginList("##lite_titles");
        size_t shown = 0;
        for (size_t g = 0; g < std::size(lite_title_groups); g++) {
            const auto& group = lite_title_groups[g];
            if (group.pvp != lite_titles_pvp) continue;
            size_t total = 0;
            size_t maxed = 0;
            for (const auto& s : states) {
                if (s.def->group != g) continue;
                total++;
                if (s.maxed) maxed++;
            }
            if (!total) continue;
            const auto draw_list = ImGui::GetWindowDrawList();
            const auto font = ImGui::GetFont();
            const auto header = ImGui::GetCursorScreenPos();
            const auto small_size = ImGui::GetFontSize() * 0.8f;
            const auto header_h = small_size + 22.f * scale;
            const auto y = header.y + 16.f * scale;
            const auto left_x = header.x + 14.f * scale;
            const auto right_x = header.x + ImGui::GetContentRegionAvail().x - 14.f * scale;
            const auto label_w = font->CalcTextSizeA(small_size, FLT_MAX, 0.f, group.label).x;
            const auto note_x = left_x + label_w + 8.f * scale;
            const auto note_w = font->CalcTextSizeA(small_size, FLT_MAX, 0.f, group.note).x;
            const auto count = maxed == total ? std::string("tout au max") : std::format("{} au max sur {}", maxed, total);
            const auto count_w = font->CalcTextSizeA(small_size, FLT_MAX, 0.f, count.c_str()).x;
            draw_list->AddText(font, small_size, {left_x, y}, lite_gold, group.label);
            draw_list->AddText(font, small_size, {note_x, y}, IM_COL32(143, 136, 124, 255), group.note);
            const auto rule_min = ImVec2(note_x + note_w + 12.f * scale, y + small_size / 2.f);
            const auto rule_max = ImVec2(right_x - count_w - 12.f * scale, rule_min.y + std::max(1.f, scale));
            if (rule_max.x > rule_min.x) Lite::GradientRect(draw_list, rule_min, rule_max, {{0.f, 89}, {1.f, 0}}, IM_COL32(233, 205, 132, 0), true);
            draw_list->AddText(font, small_size, {right_x - count_w, y}, lite_muted, count.c_str());
            ImGui::Dummy({0.f, header_h});
            size_t row_index = 0;
            for (const auto& s : states) {
                if (s.def->group != g) continue;
                if (settings.lite_hide_done && s.maxed) continue;
                LiteTitleRow(s, row_index++ % 2 == 1);
                shown++;
            }
        }
        if (!shown && states.empty()) {
            LiteEmpty(nullptr, "Aucun titre commencé", "");
        }
        LiteEndList();
    }

    IDirect3DTexture9** LiteNavIcon(LiteSection section)
    {
        switch (section) {
            case LiteSection::Missions:
                return Lite::Image("completion", "missions.png");
            case LiteSection::Vanquish:
                return Lite::Image("completion", "mission_hardmode_none.png");
            case LiteSection::Outposts:
                return Lite::Image("completion", "outposts.png");
            case LiteSection::Elites: {
                const auto chosen = LiteChosen();
                const auto profession = chosen ? chosen->profession : GW::Constants::Profession::None;
                for (const auto& [campaign, list] : elite_skills) {
                    for (const auto s : list) {
                        if (static_cast<GW::Constants::Profession>(s->profession) == profession) {
                            IDirect3DTexture9* icons_out[4] = {nullptr};
                            if (s->GetLoadedIcons(icons_out)) return s->Icon();
                        }
                    }
                }
                return nullptr;
            }
            case LiteSection::Heroes:
                for (const auto& [campaign, list] : heros) {
                    if (!list.empty()) {
                        IDirect3DTexture9* icons_out[4] = {nullptr};
                        if (list.front()->GetLoadedIcons(icons_out)) return list.front()->Icon();
                    }
                }
                return nullptr;
            case LiteSection::Titles: {
                const auto zone_titles = GW::Map::GetTitlesForMap(GW::Map::GetMapID());
                for (const auto& def : lite_titles) {
                    if (def.place != GW::Constants::MapID::None && std::ranges::find(zone_titles, def.id) != zone_titles.end()) return TravelWindow::PlaceImage(def.place);
                }
                return TravelWindow::PlaceImage(GW::Constants::MapID::Hall_of_Monuments);
            }
        }
        return nullptr;
    }

    void LiteNav()
    {
        const auto scale = ImGui::FontScale();
        struct Entry {
            LiteSection section;
            const char* label;
        };
        constexpr Entry entries[] = {
            {LiteSection::Missions, "Missions"},
            {LiteSection::Vanquish, "Vainqueur"},
            {LiteSection::Outposts, "Avant-postes"},
            {LiteSection::Elites, "Élites"},
            {LiteSection::Heroes, "Héros"},
            {LiteSection::Titles, "Titres"},
        };
        const auto width = ImGui::GetContentRegionAvail().x;
        const auto height = 46.f * scale;
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto line = ImGui::GetTextLineHeight();
        for (const auto& entry : entries) {
            const auto pos = ImGui::GetCursorScreenPos();
            ImGui::PushID(static_cast<int>(entry.section));
            if (ImGui::InvisibleButton("##nav", {width, height})) lite_section = entry.section;
            const auto hovered = ImGui::IsItemHovered();
            ImGui::PopID();
            const auto on = lite_section == entry.section;
            if (on || hovered) {
                Lite::GradientRect(draw_list, pos, {pos.x + width, pos.y + height}, {{0.f, on ? 77 : 30}, {1.f, 0}}, IM_COL32(184, 135, 62, 0), true);
            }
            if (on) {
                draw_list->AddRectFilled(pos, {pos.x + 2.f * scale, pos.y + height}, lite_gold);
            }
            const auto icon_size = 28.f * scale;
            const auto icon_min = ImVec2(pos.x + 12.f * scale, pos.y + (height - icon_size) / 2.f);
            if (const auto icon = LiteNavIcon(entry.section); icon && *icon) {
                draw_list->AddImage(*icon, icon_min, {icon_min.x + icon_size, icon_min.y + icon_size});
            }
            const auto tally = entry.section == LiteSection::Titles ? LiteTitlesTally() : LiteSectionTally(entry.section);
            const auto top = pos.y + (height - line * 2.f) / 2.f;
            const auto text_x = icon_min.x + icon_size + 10.f * scale;
            Lite::ShadowText(draw_list, {text_x, top}, on ? lite_gold : lite_text, entry.label);
            const auto count = std::format("{} / {}", tally.done, tally.total);
            draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.82f, {text_x, top + line}, lite_muted, count.c_str());
            const auto percent = std::format("{:.0f} %", LiteFraction(tally) * 100.f);
            const auto percent_w = ImGui::CalcTextSize(percent.c_str()).x * 0.85f;
            const auto bar_x = pos.x + width - 14.f * scale;
            draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.85f, {bar_x - 8.f * scale - percent_w, pos.y + (height - line) / 2.f}, lite_muted, percent.c_str());
            LiteGauge(draw_list, {bar_x, pos.y + 8.f * scale}, {bar_x + 3.f * scale, pos.y + height - 8.f * scale}, LiteFraction(tally), on);
        }
    }

    void LiteCharacterMenu()
    {
        const auto scale = ImGui::FontScale();
        ImGui::SetNextWindowSize({300.f * scale, 0.f});
        if (!ImGui::BeginPopup("##lite_characters")) return;
        ImGui::TextColored(Lite::muted, "TES PERSOS");
        const auto account_id = GetCurrentAccountId();
        const auto draw_list = ImGui::GetWindowDrawList();
        for (const auto& [name, c] : character_completion) {
            if (name.empty() || !c || c->is_pvp) continue;
            if (settings.only_show_account_chars && !account_id.empty() && !c->account.empty() && c->account != account_id) continue;
            const auto pos = ImGui::GetCursorScreenPos();
            const auto width = ImGui::GetContentRegionAvail().x;
            const auto height = 32.f * scale;
            ImGui::PushID(c);
            if (ImGui::InvisibleButton("##char", {width, height})) {
                LiteChoose(name);
                ImGui::CloseCurrentPopup();
            }
            const auto hovered = ImGui::IsItemHovered();
            ImGui::PopID();
            const auto on = name == chosen_player_name;
            const auto has_data = LiteHasData(c);
            if (on || hovered) {
                draw_list->AddRectFilled(pos, {pos.x + width, pos.y + height}, on ? IM_COL32(184, 135, 62, 56) : IM_COL32(255, 243, 214, 18), 4.f * scale);
            }
            const auto icon_size = 20.f * scale;
            const auto icon_min = ImVec2(pos.x + 8.f * scale, pos.y + (height - icon_size) / 2.f);
            if (const auto icon = Resources::GetProfessionIcon(c->profession); icon && *icon) {
                draw_list->AddImage(*icon, icon_min, {icon_min.x + icon_size, icon_min.y + icon_size}, {0.f, 0.f}, {1.f, 1.f}, has_data ? IM_COL32_WHITE : IM_COL32(140, 140, 140, 150));
            }
            const auto text_y = pos.y + (height - ImGui::GetTextLineHeight()) / 2.f;
            Lite::ShadowText(draw_list, {icon_min.x + icon_size + 10.f * scale, text_y}, on ? lite_gold : has_data ? lite_text : lite_dim, c->name_str.c_str());
            if (!has_data) {
                const auto label = "pas encore lu";
                draw_list->AddText({pos.x + width - 8.f * scale - ImGui::CalcTextSize(label).x, text_y}, IM_COL32(140, 126, 102, 255), label);
            }
        }
        ImGui::EndPopup();
    }

    void LiteModeToggle(LiteSection section)
    {
        const auto scale = ImGui::FontScale();
        const auto locked = section == LiteSection::Vanquish;
        if (section != LiteSection::Missions && !locked) return;
        const auto size = 26.f * scale;
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto icon = [&](IDirect3DTexture9** texture, bool on, const char* id, const char* tip) {
            const auto pos = ImGui::GetCursorScreenPos();
            const auto clicked = ImGui::InvisibleButton(id, {size, size});
            Lite::Tooltip(tip);
            if (texture && *texture) {
                draw_list->AddImage(*texture, pos, {pos.x + size, pos.y + size}, {0.f, 0.f}, {1.f, 1.f}, on ? IM_COL32_WHITE : IM_COL32(130, 125, 115, 115));
            }
            if (on) draw_list->AddRect(pos, {pos.x + size, pos.y + size}, lite_gold, 4.f * scale, 0, 1.5f);
            return clicked && !locked;
        };
        const auto hard = locked || hard_mode;
        if (icon(Lite::Image("completion", "mission_prophecies_none.png"), !hard, "##nm", "Mode normal") && hard_mode) {
            hard_mode = false;
            CompletionWindow::Instance().CheckProgress();
        }
        ImGui::SameLine(0.f, 6.f * scale);
        if (icon(Lite::Image("completion", "mission_hardmode_none.png"), hard, "##hm", "Mode difficile") && !hard_mode) {
            hard_mode = true;
            CompletionWindow::Instance().CheckProgress();
        }
        ImGui::SameLine(0.f, 6.f * scale);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(Lite::gold, hard ? "Mode difficile" : "Mode normal");
    }

    void LiteWikiBubble()
    {
        if (lite_wiki_requested) {
            ImGui::OpenPopup("##lite_wiki");
            lite_wiki_requested = false;
        }
        const auto scale = ImGui::FontScale();
        ImGui::SetNextWindowPos({lite_wiki_anchor.x + 12.f * scale, lite_wiki_anchor.y + 12.f * scale}, ImGuiCond_Appearing);
        if (!ImGui::BeginPopup("##lite_wiki")) return;
        Lite::GoldTitle("Ouvrir la page wiki ?");
        ImGui::Checkbox("Ne plus demander", &settings.lite_wiki_no_ask);
        Lite::PushActionButtonStyle();
        if (ImGui::Button("Ouvrir")) {
            if (lite_wiki_action) lite_wiki_action();
            ImGui::CloseCurrentPopup();
        }
        Lite::PopActionButtonStyle();
        ImGui::SameLine();
        if (ImGui::Button("Annuler")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    const char* LiteContinentName(const GW::Continent continent)
    {
        switch (continent) {
            case GW::Continent::Kryta:
                return "Tyrie";
            case GW::Continent::Cantha:
                return "Cantha";
            case GW::Continent::Elona:
                return "Elona";
            case GW::Continent::RealmOfTorment:
                return "Royaume du Tourment";
            case GW::Continent::BattleIsles:
                return "îles de la Bataille";
            case GW::Continent::DevContinent:
                return "?";
        }
        return "?";
    }

    void LiteEliteBubble()
    {
        if (lite_elite_requested) {
            ImGui::OpenPopup("##lite_elite");
            lite_elite_requested = false;
        }
        const auto scale = ImGui::FontScale();
        ImGui::SetNextWindowPos({lite_wiki_anchor.x + 12.f * scale, lite_wiki_anchor.y + 12.f * scale}, ImGuiCond_Appearing);
        if (!ImGui::BeginPopup("##lite_elite")) return;
        const auto s = lite_elite;
        if (!s) {
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            return;
        }
        IDirect3DTexture9* icons_out[4] = {nullptr};
        if (s->GetLoadedIcons(icons_out) && icons_out[0]) {
            ImGui::Image(icons_out[0], {32.f * scale, 32.f * scale});
            ImGui::SameLine();
        }
        ImGui::BeginGroup();
        ImGui::TextColored(Lite::gold, "%s", s->Name());
        ImGui::TextColored(Lite::muted, "Pas encore capturée");
        ImGui::EndGroup();
        const auto bosses = WorldMapWidget::GetEliteBosses(s->SkillId());
        std::vector<GW::Constants::MapID> maps;
        for (const auto& boss : bosses) {
            if (std::ranges::find(maps, boss.map_id) == maps.end()) maps.push_back(boss.map_id);
        }
        ImGui::TextDisabled("Sur");
        ImGui::SameLine();
        ImGui::TextUnformatted(bosses.front().boss_name);
        if (bosses.size() > 1) {
            ImGui::SameLine();
            ImGui::TextDisabled("et %zu autres", bosses.size() - 1);
        }
        ImGui::TextDisabled(maps.size() > 1 ? "Zones" : "Zone");
        ImGui::SameLine();
        ImGui::TextUnformatted(Resources::GetMapName(maps.front())->string().c_str());
        if (maps.size() > 1) {
            ImGui::SameLine();
            ImGui::TextDisabled("et %zu autres", maps.size() - 1);
        }
        const auto here = GW::Map::GetMapInfo();
        const GW::AreaInfo* boss_area = nullptr;
        for (const auto& boss : bosses) {
            const auto info = GW::Map::GetMapInfo(boss.map_id);
            if (!info) continue;
            if (!boss_area) boss_area = info;
            if (here && info->continent == here->continent) {
                boss_area = info;
                break;
            }
        }
        const auto on_continent = here && boss_area && boss_area->continent == here->continent;
        if (!on_continent && here && boss_area) {
            ImGui::TextColored(Lite::muted, "Sur la carte de %s, tu es en %s", LiteContinentName(boss_area->continent), LiteContinentName(here->continent));
        }
        ImGui::Spacing();
        Lite::PushActionButtonStyle();
        if (on_continent && ImGui::Button(ICON_FA_MAP_MARKED_ALT " Voir sur la carte")) {
            WorldMapWidget::FocusEliteSkill(s->SkillId());
            ImGui::CloseCurrentPopup();
        }
        if (!on_continent && ImGui::Button(ICON_FA_ARROW_RIGHT " Voyager au plus près")) {
            WorldMapWidget::FocusEliteSkill(s->SkillId());
            TravelWindow::Instance().TravelNearest(bosses.front().map_id);
            ImGui::CloseCurrentPopup();
        }
        Lite::PopActionButtonStyle();
        ImGui::SameLine();
        if (ImGui::Button("Page wiki")) {
            s->OnClick();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void LiteHeader(bool* visible)
    {
        const auto scale = ImGui::FontScale();
        const auto& style = ImGui::GetStyle();
        const auto content_width = ImGui::GetContentRegionAvail().x;
        const auto square = ImGui::GetFrameHeight();
        const auto ghost = square - 4.f * scale;
        if (const auto icon = Lite::Image("completion", "missions.png"); icon && *icon) {
            Lite::DrawImage(icon, square);
            ImGui::SameLine(0.f, 6.f * scale);
        }
        ImGui::AlignTextToFramePadding();
        Lite::GoldTitle("Complétion");
        ImGui::SameLine(0.f, 12.f * scale);

        const auto chosen = LiteChosen();
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto chip_text = std::format("{}  " ICON_FA_CARET_DOWN, chosen_player_name_s);
        const auto text_size = ImGui::CalcTextSize(chip_text.c_str());
        const auto icon_size = 16.f * scale;
        const auto chip_size = ImVec2(icon_size + text_size.x + 22.f * scale, square);
        const auto chip_pos = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##chosen", chip_size)) {
            ImGui::SetNextWindowPos({chip_pos.x, chip_pos.y + chip_size.y + 4.f * scale});
            ImGui::OpenPopup("##lite_characters");
        }
        const auto chip_max = ImVec2(chip_pos.x + chip_size.x, chip_pos.y + chip_size.y);
        draw_list->AddRectFilled(chip_pos, chip_max, IM_COL32(0, 0, 0, 115), chip_size.y / 2.f);
        draw_list->AddRect(chip_pos, chip_max, IM_COL32(168, 128, 63, 153), chip_size.y / 2.f);
        if (chosen) {
            if (const auto icon = Resources::GetProfessionIcon(chosen->profession); icon && *icon) {
                const auto icon_min = ImVec2(chip_pos.x + 8.f * scale, chip_pos.y + (chip_size.y - icon_size) / 2.f);
                draw_list->AddImage(*icon, icon_min, {icon_min.x + icon_size, icon_min.y + icon_size});
            }
        }
        Lite::ShadowText(draw_list, {chip_pos.x + 13.f * scale + icon_size, chip_pos.y + (chip_size.y - text_size.y) / 2.f}, lite_text, chip_text.c_str());
        LiteCharacterMenu();

        const auto has_mode = lite_section == LiteSection::Vanquish || lite_section == LiteSection::Missions;
        const auto mode_width = has_mode ? 2.f * 26.f * scale + 12.f * scale + ImGui::CalcTextSize("Mode difficile").x + 8.f * scale : 0.f;
        if (mode_width > 0.f) {
            ImGui::SameLine(style.WindowPadding.x + content_width - ghost - mode_width - 10.f * scale);
            LiteModeToggle(lite_section);
        }
        ImGui::SameLine(style.WindowPadding.x + content_width - ghost);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (square - ghost) / 2.f);
        if (Lite::GhostSquareButton("##close", ICON_FA_TIMES, ghost)) {
            *visible = false;
        }
        Lite::Tooltip("Fermer");
        Lite::GoldDivider();
    }

    void LiteDrawBody()
    {
        const auto scale = ImGui::FontScale();
        const auto chosen = LiteChosen();
        if (!LiteHasData(chosen)) {
            const auto title = std::format("Pas encore lu pour {}", chosen_player_name_s);
            LiteEmpty(chosen ? Resources::GetProfessionIcon(chosen->profession) : nullptr, title.c_str(), "Connecte-toi une fois avec ce perso.");
            return;
        }
        ImGui::Dummy({0.f, 2.f * scale});
        switch (lite_section) {
            case LiteSection::Elites:
                LiteDrawElites();
                break;
            case LiteSection::Heroes:
                LiteDrawHeroes();
                break;
            case LiteSection::Titles:
                LiteDrawTitles();
                break;
            default:
                LiteDrawList(lite_section);
                break;
        }
    }
}

void CompletionWindow::Draw(IDirect3DDevice9*)
{
    if (!visible) {
        return;
    }
    if (chosen_player_name_s.empty()) {
        const auto player_name = GetPlayerName();
        if (!player_name || !*player_name) return;
        chosen_player_name = player_name;
        chosen_player_name_s = TextUtils::WStringToString(chosen_player_name);
        CheckProgress();
    }
    if (pending_sort) {
        auto sorted = true;
        const auto sort_by_name = [&sorted](auto& by_campaign) {
            for (auto& [campaign, list] : by_campaign) {
                if (std::ranges::any_of(list, [](auto* m) { return !m->Name()[0]; })) {
                    sorted = false;
                    continue;
                }
                std::ranges::sort(list, [](auto* a, auto* b) { return strcmp(a->Name(), b->Name()) < 0; });
            }
        };
        sort_by_name(outposts);
        sort_by_name(vanquishes);
        sort_by_name(heros);
        pending_sort = !sorted;
    }

    const auto scale = ImGui::FontScale();
    const auto size = ImVec2(780.f * scale, 560.f * scale);
    ImGui::SetNextWindowPos({(ImGui::GetIO().DisplaySize.x - size.x) / 2.f, 60.f * scale}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    Lite::PushPanelStyle();
    if (ImGui::Begin(Name(), GetVisiblePtr(), GetWinFlags(ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoCollapse))) {
        Lite::BeginPanelFrame();
        LiteHeader(GetVisiblePtr());
        const auto nav_width = 180.f * scale;
        ImGui::BeginChild("##lite_nav", {nav_width, 0.f}, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
        LiteNav();
        ImGui::EndChild();
        ImGui::SameLine(0.f, 0.f);
        const auto line_x = ImGui::GetCursorScreenPos().x;
        const auto line_y = ImGui::GetCursorScreenPos().y;
        ImGui::GetWindowDrawList()->AddLine({line_x, line_y}, {line_x, line_y + ImGui::GetContentRegionAvail().y}, IM_COL32(168, 128, 63, 77));
        ImGui::BeginChild("##lite_body", {0.f, 0.f}, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        LiteDrawBody();
        ImGui::EndChild();
        LiteWikiBubble();
        LiteEliteBubble();
        Lite::EndVeilFrame({{0.f, 204}, {1.f, 204}});
    }
    ImGui::End();
    Lite::PopPanelStyle();
}
