#include "stdafx.h"

#include <GWCA/Constants/Constants.h>

#include <GWCA/GameContainers/GamePos.h>

#include <GWCA/GameEntities/Guild.h>
#include <GWCA/GameEntities/Map.h>
#include <GWCA/GameEntities/Quest.h>

#include <GWCA/Context/GameContext.h>
#include <GWCA/Context/PartyContext.h>
#include <GWCA/Context/GuildContext.h>

#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/GuildMgr.h>
#include <GWCA/Managers/PartyMgr.h>
#include <GWCA/Managers/ChatMgr.h>
#include <GWCA/Managers/ItemMgr.h>
#include <GWCA/Managers/GameThreadMgr.h>
#include <GWCA/Managers/UIMgr.h>

#include <Utils/GuiUtils.h>
#include <Widgets/CartographerWidget.h>
#include <Modules/Resources.h>
#include <Windows/DailyQuestsWindow.h>
#include <Windows/TravelWindow.h>
#include <Windows/TravelWindowConstants.h>
#include <Constants/MapAdjacency.h>
#include <Utils/TextUtils.h>
#include <GWCA/Managers/QuestMgr.h>
#include <Utils/ToolboxUtils.h>
#include <Widgets/WorldMapWidget.h>
#include <Widgets/LiteWidgets.h>

namespace {
    GW::HookEntry ChatCmd_HookEntry;
    TravelWindow::Settings settings;

    std::string SanitiseForSearch(const std::wstring& in)
    {
        using namespace TextUtils;
        std::string sanitised = ToLower(RemovePunctuation(WStringToString(in)));
        // Remove "the " from front of entered string
        const size_t found = sanitised.rfind("the ");
        if (found == 0) {
            sanitised.replace(found, 4, "");
        }
        return sanitised;
    }

    // Maps map id to a searchable char array via Name()
    struct SearchableArea {
    protected:
        char* name = nullptr;
        std::unique_ptr<GuiUtils::EncString> enc_name;

    public:
        GW::Constants::MapID map_id = GW::Constants::MapID::None;

        SearchableArea(GW::Constants::MapID _map_id)
            : map_id(_map_id)
        {
            const auto map_info = GW::Map::GetMapInfo(map_id);
            if (!map_info) {
                name = new char[1];
            }
            else {
                enc_name = std::make_unique<GuiUtils::EncString>(map_info->name_id);
                if (settings.search_in_english)
                    enc_name->language(GW::Constants::Language::English);
                enc_name->wstring();
            }
        }

        ~SearchableArea()
        {
            delete[] name;
        }

        const char* Name()
        {
            if (name) {
                return name;
            }
            if (!enc_name) {
                name = new char[1];
                return name;
            }
            if (enc_name->IsDecoding())
                return nullptr;
            const auto sanitised = SanitiseForSearch(enc_name->wstring());
            name = new char[sanitised.length() + 1];
            strcpy(name, sanitised.c_str());
            enc_name.reset();
            return name;
        }
    };

    enum class FetchedMapNames : uint8_t {
        Pending,
        Decoding,
        Ready
    };

    // Owning lists of searchable travel destinations split by world
    std::vector<SearchableArea*> pre_searchable_areas{};
    std::vector<SearchableArea*> post_searchable_areas{};
    // Points to whichever of the two lists matches the player's current world
    std::vector<SearchableArea*>* visible_searchable_areas = nullptr;

    FetchedMapNames fetched_searchable_areas = FetchedMapNames::Pending;

    TravelWindow& Instance()
    {
        return TravelWindow::Instance();
    }

    bool IsInGH()
    {
        const auto* p = GW::GuildMgr::GetPlayerGuild();
        return p && p == GW::GuildMgr::GetCurrentGH();
    }

    bool IsLuxon()
    {
        GW::GuildContext* c = GW::GetGuildContext();
        return c && c->player_guild_index && c->guilds[c->player_guild_index]->faction;
    }

    bool IsAlreadyInOutpost(const GW::Constants::MapID outpost_id, const GW::Constants::District _district, const uint32_t _district_number = 0)
    {
        return GW::Map::GetInstanceType() == GW::Constants::InstanceType::Outpost
               && GW::Map::GetMapID() == outpost_id
               && GW::Map::RegionFromDistrict(_district) == GW::Map::GetRegion()
               && GW::Map::LanguageFromDistrict(_district) == GW::Map::GetLanguage()
               && (!_district_number || _district_number == static_cast<uint32_t>(GW::Map::GetDistrict()));
    }



    bool IsValidOutpost(const GW::Constants::MapID map_id)
    {
        if (map_id == GW::Constants::MapID::Gate_of_Anguish_elite_mission)
            return false;
        const auto map_info = GW::Map::GetMapInfo(map_id);
        if (!GW::Map::HasMapDisplayInfo(map_info) || GW::Map::IsExcludedMapInfo(map_info))
            return false;
        switch (map_info->type) {
            case GW::RegionType::City:
            case GW::RegionType::Challenge:
            case GW::RegionType::CompetitiveMission:
            case GW::RegionType::CooperativeMission:
            case GW::RegionType::EliteMission:
            case GW::RegionType::MissionOutpost:
            case GW::RegionType::Outpost:
                break;
            default:
                return false;
        }
        return true;
    }

    struct MapStruct {
        GW::Constants::MapID map_id = GW::Constants::MapID::None;
        GW::Constants::ServerRegion region_id = GW::Constants::ServerRegion::International;
        GW::Constants::Language language_id = GW::Constants::Language::English;
        uint32_t district_number = 0;
    };

    std::vector<TravelWindow::AliasEntry> user_aliases{};

    void PopulateDefaultAliases()
    {
        user_aliases.clear();
        for (const auto& [key, val] : default_outpost_aliases) {
            TravelWindow::AliasEntry entry{};
            entry.alias = key;
            entry.map_id = val.map_id;
            entry.district = val.district;
            entry.district_number = val.district_number;
            user_aliases.push_back(entry);
        }
        std::ranges::sort(user_aliases, [](const TravelWindow::AliasEntry& a, const TravelWindow::AliasEntry& b) {
            return a.alias < b.alias;
        });
    }

    int DistrictToAliasIndex(const GW::Constants::District d)
    {
        for (size_t i = 0; i < alias_district_ids.size(); i++) {
            if (alias_district_ids[i] == d)
                return static_cast<int>(i);
        }
        return 0;
    }

    struct UIErrorMessage {
        int error_index;
        wchar_t* message;
    };

    MapStruct pending_map_travel;

    constexpr auto messages_to_hook = {
        GW::UI::UIMessage::kErrorMessage,
        GW::UI::UIMessage::kMapChange,
        GW::UI::UIMessage::kTravel
    };
    GW::HookEntry OnUIMessage_HookEntry;


    const std::vector<TravelWindow::UserDestEntry> default_user_destinations = {
        {GW::Constants::MapID::Temple_of_the_Ages},
        {GW::Constants::MapID::Domain_of_Anguish},
        {GW::Constants::MapID::Kamadan_Jewel_of_Istan_outpost},
        {GW::Constants::MapID::Embark_Beach},
        {GW::Constants::MapID::Vloxs_Falls},
        {GW::Constants::MapID::Gadds_Encampment_outpost},
        {GW::Constants::MapID::Urgozs_Warren},
        {GW::Constants::MapID::The_Deep},
    };

    // ==== User-defined travel destinations (shown as 2-column buttons in main window) ====
    std::vector<TravelWindow::UserDestEntry> user_destinations{};

    void PopulateDefaultDestinations()
    {
        user_destinations = default_user_destinations;
    }

    // ==== scroll to outpost ====
    GW::Constants::MapID scroll_to_outpost_id = GW::Constants::MapID::None;   // Which outpost do we want to end up in?
    GW::Constants::MapID scroll_from_outpost_id = GW::Constants::MapID::None; // Which outpost did we start from?

    bool map_travel_countdown_started = false;

    bool to_minimize = false;

    IDirect3DTexture9** scroll_texture = nullptr;

    void OnUIMessage(GW::HookStatus* status, const GW::UI::UIMessage message_id, void* wparam, void*)
    {
        switch (message_id) {
            case GW::UI::UIMessage::kMapChange: {
                pending_map_travel.map_id = GW::Constants::MapID::None;
            }
            break;
            case GW::UI::UIMessage::kTravel: {
                const auto t = static_cast<MapStruct*>(wparam);
                if (t && t != &pending_map_travel) {
                    pending_map_travel = *t;
                }
            }
            break;
            case GW::UI::UIMessage::kErrorMessage: {
                if (!(settings.retry_map_travel && pending_map_travel.map_id != GW::Constants::MapID::None)) {
                    break;
                }
                const auto msg = static_cast<UIErrorMessage*>(wparam);
                if (msg && msg->message && *msg->message == 0xb25) {
                    // Travel failed, but we want to retry
                    // NB: 0xb25 = "That district is full. Please select another."
                    status->blocked = true;
                    SendUIMessage(GW::UI::UIMessage::kTravel, &pending_map_travel);
                }
            }
            break;
        }
    }

    // ==== Helpers ====
    GW::Constants::MapID IndexToOutpostID(const int index)
    {
        if (visible_searchable_areas && static_cast<size_t>(index) < visible_searchable_areas->size()) {
            return (*visible_searchable_areas)[index]->map_id;
        }
        return GW::Constants::MapID::Great_Temple_of_Balthazar_outpost;
    }

    int OutpostIDToIndex(GW::Constants::MapID map_id)
    {
        if (!visible_searchable_areas) return -1;
        for (size_t i = 0, size = visible_searchable_areas->size(); i < size; i++) {
            if ((*visible_searchable_areas)[i]->map_id == map_id)
                return i;
        }
        return -1;
    }

    bool ParseOutpost(const std::wstring& s, GW::Constants::MapID& outpost, GW::Constants::District& district, const uint32_t&)
    {
        // By Map ID e.g. "/tp 77" for house zu heltzer
        uint32_t map_id = 0;
        if (TextUtils::ParseUInt(s.c_str(), &map_id)) {
            return outpost = static_cast<GW::Constants::MapID>(map_id), true;
        }

        // By full outpost name (without punctuation) e.g. "/tp GrEaT TemplE oF BalthaZAR"
        std::string compare = SanitiseForSearch(s);

        // Shortcut words e.g "/tp doa" for domain of anguish
        const std::string first_word = compare.substr(0, compare.find(' '));
        for (const auto& entry : user_aliases) {
            if (first_word == entry.alias) {
                outpost = entry.map_id;
                if (entry.district != GW::Constants::District::Current)
                    district = entry.district;
                return true;
            }
        }

        auto FindMatchingMap = [](const char* compare, const char* const* map_names, const GW::Constants::MapID* map_ids, const size_t map_count) -> GW::Constants::MapID {
            const char* bestMatchMapName = nullptr;
            auto bestMatchMapID = GW::Constants::MapID::None;

            const auto searchStringLength = compare ? strlen(compare) : 0;
            if (!searchStringLength) {
                return bestMatchMapID;
            }
            for (size_t i = 0; i < map_count; i++) {
                const auto thisMapLength = strlen(map_names[i]);
                if (searchStringLength > thisMapLength) {
                    continue; // String entered by user is longer than this outpost name.
                }
                if (strncmp(map_names[i], compare, searchStringLength) != 0) {
                    continue; // No match
                }
                if (thisMapLength == searchStringLength) {
                    return map_ids[i]; // Exact match, break.
                }
                if (!bestMatchMapName || strcmp(map_names[i], bestMatchMapName) < 0) {
                    bestMatchMapID = map_ids[i];
                    bestMatchMapName = map_names[i];
                }
            }
            return bestMatchMapID;
        };
        auto FindMatchingMapVec = [](const char* compare, std::vector<SearchableArea*>& maps) -> GW::Constants::MapID {
            const char* bestMatchMapName = nullptr;
            auto bestMatchMapID = GW::Constants::MapID::None;
            bool bestMatchIsOutpost = false;

            const auto searchStringLength = compare ? strlen(compare) : 0;
            if (!searchStringLength) {
                return bestMatchMapID;
            }
            for (auto it : maps) {
                auto& map = *it;
                if (!map.Name())
                    continue;
                const auto thisMapLength = strlen(map.Name());
                if (searchStringLength > thisMapLength) {
                    continue; // String entered by user is longer than this outpost name.
                }
                if (strncmp(map.Name(), compare, searchStringLength) != 0) {
                    continue; // No match
                }
                if (thisMapLength == searchStringLength) {
                    return map.map_id; // Exact match, break.
                }
                const bool thisIsOutpost = IsValidOutpost(map.map_id);
                if (!bestMatchMapName || (thisIsOutpost && !bestMatchIsOutpost) ||
                    (thisIsOutpost == bestMatchIsOutpost && strcmp(map.Name(), bestMatchMapName) < 0)) {
                    bestMatchMapID = map.map_id;
                    bestMatchMapName = map.Name();
                    bestMatchIsOutpost = thisIsOutpost;
                }
            }
            return bestMatchMapID;
        };
        auto best_match_map_id = GW::Constants::MapID::None;
        if (fetched_searchable_areas == FetchedMapNames::Ready && visible_searchable_areas) {
            best_match_map_id = FindMatchingMapVec(compare.c_str(), *visible_searchable_areas);
        }

        if (best_match_map_id != GW::Constants::MapID::None) {
            return outpost = best_match_map_id, true; // Exact match
        }
        return false;
    }

    bool ParseDistrict(const std::wstring& s, GW::Constants::District& district, uint32_t& number)
    {
        std::string compare = TextUtils::ToLower(TextUtils::RemovePunctuation(TextUtils::WStringToString(s)));
        const std::string first_word = compare.substr(0, compare.find(' '));

        static constexpr ctll::fixed_string district_regex = "([a-z]{2,3})(\\d+)?";
        if (auto m = ctre::match<district_regex>(first_word)) {
            const auto& shorthand_outpost = shorthand_district_names.find(m.get<1>().to_string());
            if (shorthand_outpost == shorthand_district_names.end()) {
                return false;
            }
            district = shorthand_outpost->second.district;
            if (m.size() > 2 && !TextUtils::ParseUInt(m.get<2>().to_string().c_str(), &number)) {
                number = 0;
            }
            return true;
        }
        return false;
    }

    void CHAT_CMD_FUNC(CmdTP)
    {
        if (argc == 1) {
            Log::Error("[Error] Please provide an argument");
            return;
        }
        GW::Constants::MapID outpost = GW::Map::GetMapID();
        auto district = GW::Constants::District::Current;
        uint32_t district_number = 0;

        std::wstring argOutpost = TextUtils::ToLower(argv[1]);
        const std::wstring argDistrict = TextUtils::ToLower(argv[argc - 1]);
        if (argOutpost == L"stop") {
            pending_map_travel.map_id = GW::Constants::MapID::None;
            return;
        }
        if (argOutpost == L"gh") {
            if (IsInGH()) {
                GW::GuildMgr::LeaveGH();
            }
            else {
                GW::GuildMgr::TravelGH();
            }
            return;
        }

        if (argOutpost == L"zv") {
            GW::Chat::SendChat('/', L"zv travel");
            return;
        }
        if (argOutpost == L"zm") {
            GW::Chat::SendChat('/', L"zm travel");
            return;
        }
        if (argOutpost == L"zb") {
            GW::Chat::SendChat('/', L"zb travel");
            return;
        }

        TravelWindow& instance = Instance();
        if (argOutpost == L"outpost") {
            instance.TravelNearest(TravelWindow::GetNearestOutpostToPlayer());
            return;
        }
        if (argOutpost == L"nick" || argOutpost == L"nicholas") {
            const auto nick = DailyQuests::GetNicholasTheTraveller();
            instance.TravelNearest(nick.quest->map_id);
            return;
        }
        if (argOutpost == L"quest") {
            const auto quest = GW::QuestMgr::GetActiveQuest();
            if (quest && quest->map_to != GW::Constants::MapID::None) {
                instance.TravelNearest(quest->map_to);
            }
            return;
        }
        if (argOutpost == L"carto") {
            GW::Vec2f target_wm;
            if (!CartographerWidget::GetCurrentTargetWorldPos(target_wm)) {
                Log::Error("[Error] The cartographer helper has no current target");
                return;
            }
            instance.TravelNearest(WorldMapWidget::GetMapIdForLocation(target_wm));
            return;
        }
        if (argOutpost.size() > 2 && argOutpost.compare(0, 3, L"fav", 3) == 0) {
            const std::wstring fav_s_num = argOutpost.substr(3, std::wstring::npos);
            if (fav_s_num.empty()) {
                instance.TravelFavorite(0);
                return;
            }
            uint32_t fav_num;
            if (TextUtils::ParseUInt(fav_s_num.c_str(), &fav_num) && fav_num > 0) {
                instance.TravelFavorite(fav_num - 1);
                return;
            }
            Log::Error("[Error] Did not recognize favourite");
            return;
        }
        for (auto i = 2; i < argc - 1; i++) {
            // Outpost name can be anything after "/tp" but before the district e.g. "/tp house zu heltzer ae1"
            argOutpost.append(L" ");
            argOutpost.append(TextUtils::ToLower(argv[i]));
        }
        const bool isValidDistrict = ParseDistrict(argDistrict, district, district_number);
        if (isValidDistrict && argc == 2) {
            // e.g. "/tp ae1"
            instance.Travel(outpost, district, district_number); // NOTE: ParseDistrict sets district and district_number vars by reference.
            return;
        }
        if (!isValidDistrict && argc > 2) {
            // e.g. "/tp house zu heltzer"
            argOutpost.append(L" ");
            argOutpost.append(argDistrict);
        }
        if (ParseOutpost(argOutpost, outpost, district, district_number)) {
            const wchar_t first_char_of_last_arg = *argv[argc - 1];
            switch (outpost) {
                case GW::Constants::MapID::Vizunah_Square_Foreign_Quarter_outpost:
                case GW::Constants::MapID::Vizunah_Square_Local_Quarter_outpost:
                    if (first_char_of_last_arg == 'l') // - e.g. /tp viz local
                    {
                        outpost = GW::Constants::MapID::Vizunah_Square_Local_Quarter_outpost;
                    }
                    else if (first_char_of_last_arg == 'f') {
                        outpost = GW::Constants::MapID::Vizunah_Square_Foreign_Quarter_outpost;
                    }
                    break;
                case GW::Constants::MapID::Fort_Aspenwood_Luxon_outpost:
                case GW::Constants::MapID::Fort_Aspenwood_Kurzick_outpost:
                    if (first_char_of_last_arg == 'l') // - e.g. /tp fa lux
                    {
                        outpost = GW::Constants::MapID::Fort_Aspenwood_Luxon_outpost;
                    }
                    else if (first_char_of_last_arg == 'k') {
                        outpost = GW::Constants::MapID::Fort_Aspenwood_Kurzick_outpost;
                    }
                    else {
                        outpost = IsLuxon() ? GW::Constants::MapID::Fort_Aspenwood_Luxon_outpost : GW::Constants::MapID::Fort_Aspenwood_Kurzick_outpost;
                    }
                    break;
                case GW::Constants::MapID::The_Jade_Quarry_Kurzick_outpost:
                case GW::Constants::MapID::The_Jade_Quarry_Luxon_outpost:
                    if (first_char_of_last_arg == 'l') // - e.g. /tp jq lux
                    {
                        outpost = GW::Constants::MapID::The_Jade_Quarry_Luxon_outpost;
                    }
                    else if (first_char_of_last_arg == 'k') {
                        outpost = GW::Constants::MapID::The_Jade_Quarry_Kurzick_outpost;
                    }
                    else {
                        outpost = IsLuxon() ? GW::Constants::MapID::The_Jade_Quarry_Luxon_outpost : GW::Constants::MapID::The_Jade_Quarry_Kurzick_outpost;
                    }
                    break;
                default:
                    break;
            }
            instance.Travel(outpost, district, district_number); // NOTE: ParseOutpost sets outpost, district and district_number vars by reference.
            return;
        }
        Log::Error("[Error] Did not recognize outpost '%ls'", argOutpost.c_str());
    }

    const char* GetMapName(GW::Constants::MapID map_id)
    {
        if (map_id < GW::Constants::MapID::None || map_id > GW::Constants::MapID::Count)
            return "...";
        return Resources::GetMapName(map_id)->string().c_str();
    }

    bool outpost_name_array_getter(void* /* _data */, int idx, const char** out_text)
    {
        if (!visible_searchable_areas || idx < 0 || static_cast<size_t>(idx) >= visible_searchable_areas->size()) {
            return false;
        }

        *out_text = GetMapName((*visible_searchable_areas)[idx]->map_id);
        return true;
    }

    void BuildSearchableAreas(std::vector<SearchableArea*>& vec, const std::function<bool(GW::Constants::MapID, const GW::AreaInfo*)>& cmp)
    {
        for (const auto ptr : vec) {
            delete ptr;
        }
        vec.clear();
        std::unordered_map<uint32_t, bool> added_map_name_ids;
        for (auto i = 1u; i < static_cast<uint32_t>(GW::Constants::MapID::Count); i++) {
            const auto& map_id = static_cast<GW::Constants::MapID>(i);
            const GW::AreaInfo* map = GW::Map::GetMapInfo(map_id);
            if (!cmp(map_id, map))
                continue;
            vec.push_back(new SearchableArea(map_id));
        }
    }

    bool CheckSearchableAreasDecoded(std::vector<SearchableArea*>& vec)
    {
        std::unordered_map<std::string, SearchableArea*> searchable_area_indeces_by_name;
        for (size_t i = 0, size = vec.size(); i < size; i++) {
            const auto it = vec[i];
            if (!it->Name())
                return false;
            // Now that this one has decoded, check that there's nothing yet in the searchable areas that have the same name, e.g. festival outposts
            if (searchable_area_indeces_by_name.contains(it->Name())) {
                auto* existing = searchable_area_indeces_by_name[it->Name()];
                // Prefer outposts over non-outposts (e.g. The Eternal Grove outpost vs explorable)
                if (IsValidOutpost(it->map_id) && !IsValidOutpost(existing->map_id)) {
                    auto existing_pos = std::ranges::find(vec, existing);
                    vec.erase(existing_pos);
                    delete existing;
                } else {
                    vec.erase(vec.begin() + i);
                    delete it;
                }
                return CheckSearchableAreasDecoded(vec);
            }
            searchable_area_indeces_by_name[it->Name()] = it;
        }
        std::ranges::sort(vec, [](const SearchableArea* lhs, const SearchableArea* rhs) {
            return strcmp(GetMapName(lhs->map_id), GetMapName(rhs->map_id)) < 0;
        });
        return true;
    }

    char search_text[64] = "";
    std::string last_search;
    std::vector<SearchableArea*> search_results;
    int selected_result = 0;
    std::map<std::tuple<uint32_t, uint32_t, uint32_t>, int> known_region_counts;

    struct DistrictChoice {
        const char* label;
        GW::Constants::District district;
        const char* flag;
    };

    constexpr DistrictChoice main_districts[] = {
        {"Français", GW::Constants::District::EuropeFrench, "fr.png"},
        {"Anglais", GW::Constants::District::EuropeEnglish, "gb.png"},
        {"Amérique", GW::Constants::District::American, "us.png"},
        {"International", GW::Constants::District::International, nullptr},
    };

    constexpr DistrictChoice other_districts[] = {
        {"Allemand", GW::Constants::District::EuropeGerman, "de.png"},
        {"Italien", GW::Constants::District::EuropeItalian, "it.png"},
        {"Espagnol", GW::Constants::District::EuropeSpanish, "es.png"},
        {"Polonais", GW::Constants::District::EuropePolish, "pl.png"},
        {"Russe", GW::Constants::District::EuropeRussian, "ru.png"},
        {"Coréen", GW::Constants::District::AsiaKorean, "kr.png"},
        {"Chinois", GW::Constants::District::AsiaChinese, "tw.png"},
        {"Japonais", GW::Constants::District::AsiaJapanese, "jp.png"},
    };

    const char* PlaceKind(const GW::Constants::MapID map_id)
    {
        const auto map_info = GW::Map::GetMapInfo(map_id);
        if (!map_info) {
            return "";
        }
        switch (map_info->type) {
            case GW::RegionType::City:
                return "Ville";
            case GW::RegionType::Outpost:
                return "Avant-poste";
            case GW::RegionType::ExplorableZone:
                return "Zone explorable";
            case GW::RegionType::Dungeon:
                return "Donjon";
            default:
                return "Mission";
        }
    }

    std::map<GW::Constants::MapID, std::unique_ptr<GuiUtils::EncString>> english_map_names;

    IDirect3DTexture9** PlaceTexture(const GW::Constants::MapID map_id)
    {
        auto& english_name = english_map_names[map_id];
        if (!english_name) {
            const auto map_info = GW::Map::GetMapInfo(map_id);
            if (!map_info) {
                return nullptr;
            }
            english_name = std::make_unique<GuiUtils::EncString>(map_info->name_id);
            english_name->language(GW::Constants::Language::English);
        }
        const auto& decoded = english_name->wstring();
        if (english_name->IsDecoding() || decoded.empty()) {
            return nullptr;
        }
        return Lite::Image("places", Lite::LettersKey(TextUtils::StringToWString(SanitiseForSearch(decoded))) + ".jpg");
    }

    void DrawPlaceImage(const GW::Constants::MapID map_id, const ImVec2& size)
    {
        const auto texture = PlaceTexture(map_id);
        const auto pos = ImGui::GetCursorScreenPos();
        const auto end = ImVec2(pos.x + size.x, pos.y + size.y);
        const auto draw_list = ImGui::GetWindowDrawList();
        D3DSURFACE_DESC desc{};
        if (texture && *texture && SUCCEEDED((*texture)->GetLevelDesc(0, &desc)) && desc.Height) {
            const auto target_ratio = size.x / size.y;
            const auto texture_ratio = static_cast<float>(desc.Width) / static_cast<float>(desc.Height);
            ImVec2 uv0 = {0.f, 0.f};
            ImVec2 uv1 = {1.f, 1.f};
            if (texture_ratio > target_ratio) {
                const auto kept = target_ratio / texture_ratio;
                uv0.x = (1.f - kept) / 2.f;
                uv1.x = 1.f - uv0.x;
            }
            else {
                const auto kept = texture_ratio / target_ratio;
                uv0.y = (1.f - kept) / 2.f;
                uv1.y = 1.f - uv0.y;
            }
            draw_list->AddImage(*texture, pos, end, uv0, uv1);
        }
        else {
            draw_list->AddRectFilledMultiColor(pos, end, IM_COL32(74, 61, 43, 255), IM_COL32(50, 41, 30, 255), IM_COL32(26, 22, 17, 255), IM_COL32(40, 33, 25, 255));
            const auto icon_size = ImGui::CalcTextSize(ICON_FA_MAP_MARKER_ALT);
            draw_list->AddText({pos.x + (size.x - icon_size.x) / 2.f, pos.y + (size.y - icon_size.y) / 2.f}, IM_COL32(163, 157, 146, 255), ICON_FA_MAP_MARKER_ALT);
        }
        draw_list->AddRect(pos, end, IM_COL32(140, 110, 60, 255), 2.f);
        ImGui::Dummy(size);
    }

    void ChipText(ImDrawList* draw_list, const ImVec2& pos, const float height, const char* icon, const ImU32 icon_color, const char* label, const ImU32 label_color, const float padding)
    {
        const auto& style = ImGui::GetStyle();
        auto x = pos.x + padding;
        if (icon) {
            draw_list->AddText({x, pos.y + (height - ImGui::GetTextLineHeight()) / 2.f}, icon_color, icon);
            x += ImGui::CalcTextSize(icon).x + style.ItemInnerSpacing.x;
        }
        draw_list->AddText({x, pos.y + (height - ImGui::GetTextLineHeight()) / 2.f}, label_color, label);
    }

    float ChipWidth(const char* icon, const char* label)
    {
        const auto padding = 10.f * ImGui::FontScale();
        const auto icon_width = icon ? ImGui::CalcTextSize(icon).x + ImGui::GetStyle().ItemInnerSpacing.x : 0.f;
        return padding * 2.f + icon_width + ImGui::CalcTextSize(label).x;
    }

    bool FavouriteChip(const char* label)
    {
        const auto height = ImGui::GetFrameHeight();
        const auto size = ImVec2(ChipWidth(ICON_FA_STAR, label), height);
        const auto pos = ImGui::GetCursorScreenPos();
        const auto end = ImVec2(pos.x + size.x, pos.y + size.y);
        const auto clicked = ImGui::InvisibleButton(label, size);
        const auto hovered = ImGui::IsItemHovered();
        const auto draw_list = ImGui::GetWindowDrawList();
        draw_list->AddRectFilled(pos, end, hovered ? IM_COL32(74, 61, 43, 220) : IM_COL32(0, 0, 0, 115), height / 2.f);
        draw_list->AddRect(pos, end, hovered ? IM_COL32(233, 205, 132, 255) : IM_COL32(168, 128, 63, 180), height / 2.f);
        ChipText(draw_list, pos, height, ICON_FA_STAR, IM_COL32(233, 205, 132, 255), label, IM_COL32(241, 233, 216, 255), 10.f * ImGui::FontScale());
        return clicked;
    }

    bool AddPlaceChip(const char* label)
    {
        const auto height = ImGui::GetFrameHeight();
        const auto size = ImVec2(ChipWidth(ICON_FA_PLUS, label), height);
        const auto pos = ImGui::GetCursorScreenPos();
        const auto end = ImVec2(pos.x + size.x, pos.y + size.y);
        const auto clicked = ImGui::InvisibleButton(label, size);
        const auto hovered = ImGui::IsItemHovered();
        const auto draw_list = ImGui::GetWindowDrawList();
        if (hovered) {
            draw_list->AddRectFilled(pos, end, IM_COL32(184, 135, 62, 40), 3.f);
        }
        const auto dash = 4.f * ImGui::FontScale();
        const auto color = IM_COL32(168, 128, 63, 255);
        for (auto x = pos.x; x < end.x; x += dash * 2.f) {
            const auto dash_end = std::min(x + dash, end.x);
            draw_list->AddLine({x, pos.y}, {dash_end, pos.y}, color);
            draw_list->AddLine({x, end.y - 1.f}, {dash_end, end.y - 1.f}, color);
        }
        for (auto y = pos.y; y < end.y; y += dash * 2.f) {
            const auto dash_end = std::min(y + dash, end.y);
            draw_list->AddLine({pos.x, y}, {pos.x, dash_end}, color);
            draw_list->AddLine({end.x - 1.f, y}, {end.x - 1.f, dash_end}, color);
        }
        ChipText(draw_list, pos, height, ICON_FA_PLUS, IM_COL32(233, 205, 132, 255), label, IM_COL32(233, 205, 132, 255), 10.f * ImGui::FontScale());
        return clicked;
    }

    bool RoundChip(const char* label, const bool selected)
    {
        const auto height = ImGui::GetFrameHeight();
        const auto size = ImVec2(std::max(height * 1.25f, ImGui::CalcTextSize(label).x + 16.f * ImGui::FontScale()), height);
        const auto pos = ImGui::GetCursorScreenPos();
        const auto end = ImVec2(pos.x + size.x, pos.y + size.y);
        const auto clicked = ImGui::InvisibleButton(label, size);
        const auto hovered = ImGui::IsItemHovered();
        const auto draw_list = ImGui::GetWindowDrawList();
        if (selected) {
            draw_list->AddRectFilled(pos, end, IM_COL32(217, 179, 106, 255), height / 2.f);
        }
        else {
            draw_list->AddRectFilled(pos, end, hovered ? IM_COL32(74, 61, 43, 220) : IM_COL32(0, 0, 0, 115), height / 2.f);
            draw_list->AddRect(pos, end, IM_COL32(168, 128, 63, 153), height / 2.f);
        }
        const auto text_size = ImGui::CalcTextSize(label);
        draw_list->AddText({pos.x + (size.x - text_size.x) / 2.f, pos.y + (height - text_size.y) / 2.f}, selected ? IM_COL32(26, 18, 8, 255) : IM_COL32(232, 220, 194, 255), label);
        return clicked;
    }

    bool DistrictRow(const DistrictChoice& choice, const bool selected, const float width)
    {
        const auto height = ImGui::GetFrameHeight() + 4.f * ImGui::FontScale();
        const auto pos = ImGui::GetCursorScreenPos();
        const auto end = ImVec2(pos.x + width, pos.y + height);
        const auto clicked = ImGui::InvisibleButton(choice.label, {width, height});
        const auto draw_list = ImGui::GetWindowDrawList();
        if (selected) {
            Lite::GradientRect(draw_list, pos, end, {{0.f, 72}, {1.f, 10}}, IM_COL32(184, 135, 62, 0), true);
            draw_list->AddRectFilled(pos, {pos.x + 2.f, end.y}, IM_COL32(217, 179, 106, 255));
        }
        else if (ImGui::IsItemHovered()) {
            draw_list->AddRectFilled(pos, end, IM_COL32(255, 232, 180, 20));
        }
        const auto flag_size = ImVec2(18.f * ImGui::FontScale(), 12.f * ImGui::FontScale());
        const auto padding = 10.f * ImGui::FontScale();
        const auto flag_pos = ImVec2(pos.x + padding, pos.y + (height - flag_size.y) / 2.f);
        if (choice.flag) {
            if (const auto flag = Lite::Image("flags", choice.flag); flag && *flag) {
                draw_list->AddImage(*flag, flag_pos, {flag_pos.x + flag_size.x, flag_pos.y + flag_size.y});
            }
        }
        else {
            draw_list->AddText({flag_pos.x + 2.f, pos.y + (height - ImGui::GetTextLineHeight()) / 2.f}, IM_COL32(232, 220, 194, 255), ICON_FA_GLOBE);
        }
        draw_list->AddText({flag_pos.x + flag_size.x + padding * 0.8f, pos.y + (height - ImGui::GetTextLineHeight()) / 2.f}, selected ? IM_COL32(248, 233, 198, 255) : IM_COL32(232, 220, 194, 255), choice.label);
        return clicked;
    }

    const DistrictChoice* FindDistrictChoice(const GW::Constants::District district_to_find)
    {
        for (const auto& choice : main_districts) {
            if (choice.district == district_to_find) {
                return &choice;
            }
        }
        for (const auto& choice : other_districts) {
            if (choice.district == district_to_find) {
                return &choice;
            }
        }
        return nullptr;
    }

    std::string DistrictCode(const DistrictChoice* choice)
    {
        if (!choice) {
            return "Actuel";
        }
        if (!choice->flag) {
            return "INT";
        }
        std::string code = {static_cast<char>(toupper(choice->flag[0])), static_cast<char>(toupper(choice->flag[1]))};
        return code == "GB" ? "EN" : code;
    }

    void SectionLabel(const char* text)
    {
        ImGui::Dummy({0.f, 2.f});
        ImGui::TextColored(Lite::muted, "%s", text);
    }

    std::vector<SearchableArea*> FindPlaces(const std::string& query)
    {
        std::vector<std::pair<int, SearchableArea*>> ranked;
        if (!visible_searchable_areas || query.empty()) {
            return {};
        }
        for (const auto area : *visible_searchable_areas) {
            const auto english = area->Name();
            if (!english) {
                continue;
            }
            const auto local = SanitiseForSearch(TextUtils::StringToWString(GetMapName(area->map_id)));
            const auto english_found = std::string_view(english).find(query);
            const auto local_found = local.find(query);
            if (english_found == std::string_view::npos && local_found == std::string::npos) {
                continue;
            }
            const auto starts = english_found == 0 || local_found == 0;
            const auto outpost = IsValidOutpost(area->map_id);
            ranked.emplace_back((starts ? 0 : 2) + (outpost ? 0 : 1), area);
        }
        std::ranges::stable_sort(ranked, {}, &std::pair<int, SearchableArea*>::first);
        std::vector<SearchableArea*> results;
        for (const auto& [rank, area] : ranked) {
            results.push_back(area);
            if (results.size() == 8) {
                break;
            }
        }
        return results;
    }
}

void TravelWindow::Initialize()
{
    ToolboxWindow::Initialize();
    SettingsRegistry::Register(this, settings);
    scroll_texture = Resources::GetItemImage(L"Passage Scroll to the Deep");
    district = GW::Constants::District::EuropeFrench;
    district_number = 0;

    GW::Chat::CreateCommand(&ChatCmd_HookEntry, L"tp", &CmdTP);
    GW::Chat::CreateCommand(&ChatCmd_HookEntry, L"to", &CmdTP);
    GW::Chat::CreateCommand(&ChatCmd_HookEntry, L"travel", &CmdTP);

    for (const auto message_id : messages_to_hook) {
        RegisterUIMessageCallback(&OnUIMessage_HookEntry, message_id, OnUIMessage);
    }
}

IDirect3DTexture9** TravelWindow::PlaceImage(const GW::Constants::MapID map_id)
{
    return PlaceTexture(map_id);
}

void TravelWindow::Terminate()
{
    ToolboxWindow::Terminate();
    for (auto& s : pre_searchable_areas) delete s;
    pre_searchable_areas.clear();
    for (auto& s : post_searchable_areas) delete s;
    post_searchable_areas.clear();
    visible_searchable_areas = nullptr;
    english_map_names.clear();
    search_results.clear();
    GW::UI::RemoveUIMessageCallback(&OnUIMessage_HookEntry);
}

void TravelWindow::TravelButton(const GW::Constants::MapID mapid, const int x_idx, const GW::Constants::District dest_district, const uint32_t dest_district_number) const
{
    const auto text = GetMapName(mapid);
    if (!(text && *text))
        return;
    if (x_idx != 0) {
        ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
    }
    const float w = (ImGui::GetWindowWidth() - ImGui::GetStyle().ItemInnerSpacing.x) / 2 - 2.f * ImGui::GetStyle().WindowPadding.x;
    bool clicked = false;
    switch (mapid) {
        case GW::Constants::MapID::The_Deep:
        case GW::Constants::MapID::Urgozs_Warren:
            clicked |= ImGui::IconButton(text, *scroll_texture, ImVec2(w, 0));
            break;
        default:
            clicked |= ImGui::Button(text, ImVec2(w, 0));
            break;
    }
    if (clicked) {
        Instance().Travel(mapid, dest_district, dest_district_number);
    }
}

void TravelWindow::Draw(IDirect3DDevice9*)
{
    if (!visible) {
        return;
    }
    const auto scale = ImGui::FontScale();
    const auto width = 480.f * scale;
    const auto& io = ImGui::GetIO();
    Lite::PushPanelStyle();
    ImGui::SetNextWindowPos({io.DisplaySize.x / 2.f, 64.f * scale}, ImGuiCond_Appearing, {0.5f, 0.f});
    ImGui::SetNextWindowSize({width, 0.f}, ImGuiCond_Always);
    if (to_minimize) {
        visible = false;
        to_minimize = false;
    }
    if (ImGui::Begin(Name(), GetVisiblePtr(), GetWinFlags(ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse))) {
        Lite::BeginPanelFrame();
        const auto& style = ImGui::GetStyle();
        const auto square = ImGui::GetFrameHeight();
        const auto right_edge = width - style.WindowPadding.x;
        const auto window_pos = ImGui::GetWindowPos();
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto window_focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
        if (window_focused && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            visible = false;
        }
        const auto pre_searing = GW::Map::IsPreSearing();
        auto region_map = GW::Map::GetMapID();
        auto submitted = false;
        ImVec2 district_menu_pos = {0.f, 0.f};

        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(Lite::gold, ICON_FA_SEARCH);
        ImGui::SameLine();
        const auto escape_width = ImGui::CalcTextSize("Échap").x;
        if (pre_searing) {
            Lite::GoldTitle("Voyager");
            ImGui::SameLine(right_edge - escape_width);
            ImGui::TextColored(Lite::muted, "Échap");
        }
        else {
            const auto choice = FindDistrictChoice(district);
            const auto code = DistrictCode(choice);
            const auto region_text = district_number ? std::format("· {}", district_number) : std::string("· Auto");
            const auto flag_size = ImVec2(18.f * scale, 12.f * scale);
            const auto pad = 6.f * scale;
            const auto control_width = pad + flag_size.x + pad + ImGui::CalcTextSize(code.c_str()).x + pad + ImGui::CalcTextSize(region_text.c_str()).x + pad + ImGui::CalcTextSize(ICON_FA_CARET_DOWN).x + pad;
            const auto input_width = right_edge - ImGui::GetCursorPosX() - control_width - escape_width - style.ItemSpacing.x * 3.f - 1.f;
            if (ImGui::IsWindowAppearing()) {
                ImGui::SetKeyboardFocusHere();
            }
            ImGui::SetNextItemWidth(input_width);
            ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.f, 0.f, 0.f, 0.f));
            ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.f, 0.f, 0.f, 0.f));
            ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.f, 0.f, 0.f, 0.f));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
            submitted = ImGui::InputTextWithHint("##search", "Où aller ?", search_text, sizeof(search_text), ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::PopStyleVar();
            ImGui::PopStyleColor(3);
            ImGui::SameLine();
            const auto control_pos = ImGui::GetCursorScreenPos();
            const auto control_end = ImVec2(control_pos.x + control_width, control_pos.y + square);
            draw_list->AddLine({control_pos.x - style.ItemSpacing.x * 0.5f, control_pos.y + 3.f}, {control_pos.x - style.ItemSpacing.x * 0.5f, control_end.y - 3.f}, IM_COL32(168, 128, 63, 153));
            if (ImGui::InvisibleButton("##district", {control_width, square})) {
                ImGui::OpenPopup("district_menu");
            }
            const auto menu_open = ImGui::IsPopupOpen("district_menu");
            if (menu_open || ImGui::IsItemHovered()) {
                draw_list->AddRectFilled(control_pos, control_end, IM_COL32(184, 135, 62, menu_open ? 64 : 32), 3.f);
            }
            Lite::Tooltip("District et région d'arrivée");
            auto x = control_pos.x + pad;
            const auto text_y = control_pos.y + (square - ImGui::GetTextLineHeight()) / 2.f;
            const auto flag_y = control_pos.y + (square - flag_size.y) / 2.f;
            if (choice && choice->flag) {
                if (const auto flag = Lite::Image("flags", choice->flag); flag && *flag) {
                    draw_list->AddImage(*flag, {x, flag_y}, {x + flag_size.x, flag_y + flag_size.y});
                }
            }
            else {
                draw_list->AddText({x + 2.f, text_y}, IM_COL32(232, 220, 194, 255), ICON_FA_GLOBE);
            }
            x += flag_size.x + pad;
            draw_list->AddText({x, text_y}, IM_COL32(241, 233, 216, 255), code.c_str());
            x += ImGui::CalcTextSize(code.c_str()).x + pad;
            draw_list->AddText({x, text_y}, IM_COL32(163, 157, 146, 255), region_text.c_str());
            x += ImGui::CalcTextSize(region_text.c_str()).x + pad;
            draw_list->AddText({x, text_y}, IM_COL32(203, 191, 166, 255), ICON_FA_CARET_DOWN);
            district_menu_pos = {control_pos.x, control_end.y + style.WindowPadding.y + 4.f * scale};
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(Lite::muted, "Échap");
        }
        const auto header_bottom = ImGui::GetCursorScreenPos().y - style.ItemSpacing.y * 0.5f + 2.f * scale;
        ImGui::Dummy({0.f, 4.f * scale});

        if (pre_searing) {
            TravelButton(GW::Constants::MapID::Ascalon_City_pre_searing, 0);
            TravelButton(GW::Constants::MapID::Ashford_Abbey_outpost, 1);
            TravelButton(GW::Constants::MapID::Foibles_Fair_outpost, 0);
            TravelButton(GW::Constants::MapID::Fort_Ranik_pre_Searing_outpost, 1);
            TravelButton(GW::Constants::MapID::The_Barradin_Estate_outpost, 0);
            TravelButton(GW::Constants::MapID::Piken_Square_pre_Searing_outpost, 1);
        }
        else {
            const auto query = SanitiseForSearch(TextUtils::StringToWString(search_text));
            if (query != last_search) {
                last_search = query;
                search_results = FindPlaces(query);
                selected_result = 0;
            }
            const auto result_count = static_cast<int>(search_results.size());
            if (result_count && window_focused) {
                if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
                    selected_result = (selected_result + 1) % result_count;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
                    selected_result = (selected_result + result_count - 1) % result_count;
                }
            }
            if (submitted && result_count) {
                Travel(search_results[selected_result]->map_id, district, district_number);
            }

            if (query.empty()) {
                SectionLabel("SUGGÉRÉ AUJOURD'HUI");
                const auto nicholas = DailyQuests::GetNicholasTheTraveller().quest;
                const auto mission = DailyQuests::GetZaishenMission().quest;
                const auto vanquish = DailyQuests::GetZaishenVanquish().quest;
                const std::pair<const char*, DailyQuests::QuestData*> suggestions[] = {
                    {"Nicholas", nicholas},
                    {"Mission", mission},
                    {"Vanquish", vanquish},
                };
                const auto gap = 10.f * scale;
                const auto card_width = (right_edge - style.WindowPadding.x - gap * 2.f) / 3.f;
                const auto image_size = ImVec2(card_width, 78.f * scale);
                auto first = true;
                for (const auto& [tag, quest] : suggestions) {
                    if (!quest) {
                        continue;
                    }
                    if (!first) {
                        ImGui::SameLine(0.f, gap);
                    }
                    first = false;
                    ImGui::PushID(tag);
                    ImGui::BeginGroup();
                    const auto card_pos = ImGui::GetCursorScreenPos();
                    DrawPlaceImage(quest->map_id, image_size);
                    const auto tag_size = ImGui::CalcTextSize(tag);
                    draw_list->AddRectFilled({card_pos.x + 4.f, card_pos.y + 4.f}, {card_pos.x + 12.f + tag_size.x, card_pos.y + 6.f + tag_size.y}, IM_COL32(0, 0, 0, 170), 3.f);
                    draw_list->AddText({card_pos.x + 8.f, card_pos.y + 5.f}, ImGui::GetColorU32(Lite::gold), tag);
                    const auto map_name = quest->GetMapName();
                    const auto fitted_name = Lite::FitText(map_name, card_width);
                    ImGui::TextUnformatted(fitted_name.c_str());
                    ImGui::TextColored(Lite::muted, "%s", IsValidOutpost(quest->map_id) ? "avant-poste" : "avant-poste proche");
                    ImGui::EndGroup();
                    if (ImGui::IsItemHovered()) {
                        draw_list->AddRect(card_pos, {card_pos.x + card_width, card_pos.y + image_size.y}, IM_COL32(233, 205, 132, 255), 2.f);
                        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                        if (fitted_name != map_name) {
                            Lite::Tooltip(map_name);
                        }
                    }
                    if (ImGui::IsItemClicked()) {
                        Travel(quest->map_id, district, district_number);
                    }
                    ImGui::PopID();
                }

                ImGui::Dummy({0.f, 4.f * scale});
                SectionLabel("FAVORIS");
                const auto chip_spacing = 6.f * scale;
                auto line_x = 0.f;
                const auto line_width = right_edge - style.WindowPadding.x;
                auto place_chip = [&](const float chip_width) {
                    if (line_x > 0.f && line_x + chip_spacing + chip_width <= line_width) {
                        ImGui::SameLine(0.f, chip_spacing);
                        line_x += chip_spacing + chip_width;
                    }
                    else {
                        line_x = chip_width;
                    }
                };
                for (size_t i = 0; i < user_destinations.size(); i++) {
                    const auto& dest = user_destinations[i];
                    if (dest.map_id == GW::Constants::MapID::None) {
                        continue;
                    }
                    const auto name = GetMapName(dest.map_id);
                    place_chip(ChipWidth(ICON_FA_STAR, name));
                    ImGui::PushID(static_cast<int>(i));
                    if (FavouriteChip(name)) {
                        const auto use_own = dest.district != GW::Constants::District::Current;
                        Travel(dest.map_id, use_own ? dest.district : district, use_own ? dest.district_number : district_number);
                    }
                    Lite::Tooltip("Clic droit : retirer des favoris");
                    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                        user_destinations.erase(user_destinations.begin() + static_cast<std::ptrdiff_t>(i));
                        ImGui::PopID();
                        break;
                    }
                    ImGui::PopID();
                }
                const auto current_map = GW::Map::GetMapID();
                const auto can_add_current = GW::Map::GetInstanceType() == GW::Constants::InstanceType::Outpost
                                             && std::ranges::none_of(user_destinations, [current_map](const UserDestEntry& dest) { return dest.map_id == current_map; });
                if (can_add_current) {
                    place_chip(ChipWidth(ICON_FA_PLUS, "Lieu actuel"));
                    if (AddPlaceChip("Lieu actuel")) {
                        user_destinations.push_back({current_map});
                    }
                    Lite::Tooltip("Ajouter le lieu où tu es aux favoris");
                }
            }
            else {
                SectionLabel(result_count ? std::format("{} RÉSULTAT{}", result_count, result_count > 1 ? "S" : "").c_str() : "AUCUN LIEU TROUVÉ");
                const auto thumb = ImVec2(72.f * scale, 42.f * scale);
                const auto row_height = thumb.y + 12.f * scale;
                for (int i = 0; i < result_count; i++) {
                    const auto area = search_results[i];
                    ImGui::PushID(i);
                    const auto row_pos = ImGui::GetCursorScreenPos();
                    const auto row_start = ImVec2(window_pos.x, row_pos.y);
                    const auto row_end = ImVec2(window_pos.x + width, row_pos.y + row_height);
                    if (i == selected_result) {
                        Lite::GradientRect(draw_list, row_start, row_end, {{0.f, 72}, {1.f, 12}}, IM_COL32(184, 135, 62, 0), true);
                        draw_list->AddRectFilled(row_start, {row_start.x + 2.f, row_end.y}, IM_COL32(217, 179, 106, 255));
                    }
                    ImGui::SetCursorScreenPos({row_pos.x, row_pos.y + 6.f * scale});
                    DrawPlaceImage(area->map_id, thumb);
                    ImGui::SameLine(0.f, 12.f * scale);
                    ImGui::BeginGroup();
                    ImGui::TextUnformatted(GetMapName(area->map_id));
                    ImGui::TextColored(Lite::muted, "%s", PlaceKind(area->map_id));
                    ImGui::EndGroup();
                    const auto favourite = std::ranges::find_if(user_destinations, [area](const UserDestEntry& dest) { return dest.map_id == area->map_id; });
                    const auto is_favourite = favourite != user_destinations.end();
                    const auto buttons_pos = ImVec2(window_pos.x + right_edge - square * 2.f - 4.f, row_pos.y + (row_height - square) / 2.f);
                    ImGui::SetCursorScreenPos(buttons_pos);
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0.f, 0.f});
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
                    ImGui::PushStyleColor(ImGuiCol_Text, is_favourite ? Lite::gold : Lite::muted);
                    if (ImGui::Button(ICON_FA_STAR "##fav", {square, square})) {
                        if (is_favourite) {
                            user_destinations.erase(favourite);
                        }
                        else {
                            user_destinations.push_back({area->map_id});
                        }
                    }
                    ImGui::PopStyleColor(2);
                    ImGui::PopStyleVar();
                    Lite::Tooltip(is_favourite ? "Retirer des favoris" : "Ajouter aux favoris");
                    ImGui::SetCursorScreenPos({buttons_pos.x + square + 4.f, buttons_pos.y});
                    if (Lite::GameSquareButton("##go", ICON_FA_ARROW_RIGHT, true, square)) {
                        Travel(area->map_id, district, district_number);
                    }
                    Lite::Tooltip("Y aller");
                    ImGui::SetCursorScreenPos(row_pos);
                    if (ImGui::InvisibleButton("##row", {right_edge - square * 2.f - 12.f - style.WindowPadding.x, row_height})) {
                        selected_result = i;
                    }
                    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                        Travel(area->map_id, district, district_number);
                    }
                    ImGui::SetCursorScreenPos({row_pos.x, row_end.y});
                    ImGui::Dummy({0.f, 0.f});
                    ImGui::PopID();
                }
                if (result_count) {
                    region_map = search_results[selected_result]->map_id;
                    ImGui::TextColored(Lite::muted, "Entrée pour partir · flèches pour choisir");
                }
            }
        }
        if (pending_map_travel.map_id != GW::Constants::MapID::None && IsValidOutpost(pending_map_travel.map_id)) {
            const auto abort_str = std::format("Arrêter de réessayer le voyage vers {}", GetMapName(pending_map_travel.map_id));
            if (ImGui::Button(abort_str.c_str())) {
                pending_map_travel.map_id = GW::Constants::MapID::None;
            }
        }
        ImGui::Dummy({0.f, 4.f * scale});

        if (!pre_searing) {
            ImGui::SetNextWindowPos(district_menu_pos, ImGuiCond_Always);
            ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.04f, 0.03f, 0.02f, 0.9f));
            ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0.f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 8.f * scale});
            if (ImGui::BeginPopup("district_menu")) {
                static bool show_other_districts = false;
                const auto menu_width = 250.f * scale;
                const auto inset = 12.f * scale;
                ImGui::SetCursorPosX(inset);
                ImGui::TextColored(Lite::muted, "DISTRICT");
                auto pick = [&](const DistrictChoice& choice) {
                    if (DistrictRow(choice, district == choice.district, menu_width)) {
                        district = choice.district;
                        district_number = 0;
                    }
                };
                for (const auto& choice : main_districts) {
                    pick(choice);
                }
                const auto other_selected = std::ranges::any_of(other_districts, [this](const DistrictChoice& choice) { return choice.district == district; });
                const auto expanded = show_other_districts || other_selected;
                ImGui::SetCursorPosX(inset);
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
                if (ImGui::Button(expanded ? "Autres langues " ICON_FA_CARET_UP : "Autres langues " ICON_FA_CARET_RIGHT)) {
                    show_other_districts = !show_other_districts;
                }
                ImGui::PopStyleColor();
                if (expanded) {
                    for (const auto& choice : other_districts) {
                        pick(choice);
                    }
                }
                ImGui::Dummy({0.f, 2.f});
                const auto divider_y = ImGui::GetCursorScreenPos().y;
                const auto menu_x = ImGui::GetWindowPos().x;
                Lite::GradientRect(ImGui::GetWindowDrawList(), {menu_x + inset, divider_y}, {menu_x + menu_width - inset, divider_y + 1.f}, {{0.f, 0}, {0.5f, 255}, {1.f, 0}}, IM_COL32(233, 205, 132, 0), true);
                ImGui::Dummy({0.f, 6.f * scale});
                const auto region = district == GW::Constants::District::Current ? GW::Map::GetRegion() : GW::Map::RegionFromDistrict(district);
                const auto language = district == GW::Constants::District::Current ? GW::Map::GetLanguage() : GW::Map::LanguageFromDistrict(district);
                const auto known = known_region_counts.find({static_cast<uint32_t>(region_map), static_cast<uint32_t>(region), static_cast<uint32_t>(language)});
                const auto region_count = known != known_region_counts.end() ? known->second : 0;
                ImGui::SetCursorPosX(inset);
                ImGui::TextColored(Lite::muted, "RÉGION");
                ImGui::SetCursorPosX(inset);
                if (RoundChip("Auto", district_number == 0)) {
                    district_number = 0;
                }
                for (int number = 1; number <= region_count; number++) {
                    ImGui::SameLine(0.f, 6.f * scale);
                    const auto label = std::to_string(number);
                    if (RoundChip(label.c_str(), district_number == static_cast<uint32_t>(number))) {
                        district_number = static_cast<uint32_t>(number);
                    }
                }
                if (!region_count) {
                    ImGui::SetCursorPosX(inset);
                    ImGui::PushTextWrapPos(menu_width - inset);
                    ImGui::TextColored(Lite::muted, "Les numéros apparaissent une fois le lieu visité.");
                    ImGui::PopTextWrapPos();
                }
                ImGui::Dummy({menu_width, 2.f});
                ImGui::EndPopup();
            }
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor();
        }

        draw_list->ChannelsSetCurrent(0);
        draw_list->PushClipRectFullScreen();
        const auto window_end = ImVec2(window_pos.x + width, window_pos.y + ImGui::GetWindowHeight());
        const auto black = IM_COL32(10, 8, 6, 0);
        const auto has_body = window_end.y > header_bottom + 1.f;
        Lite::RoundedVeil(draw_list, window_pos, {window_end.x, header_bottom}, {{0.f, 204}, {1.f, 204}}, black, true, Lite::veil_rounding, has_body ? ImDrawFlags_RoundCornersTop : ImDrawFlags_RoundCornersAll);
        if (has_body) {
            Lite::RoundedVeil(draw_list, {window_pos.x, header_bottom}, window_end, {{0.f, 204}, {1.f, 204}}, black, false, Lite::veil_rounding, ImDrawFlags_RoundCornersBottom);
        }
        Lite::GradientRect(draw_list, {window_pos.x, header_bottom - 1.f}, {window_end.x, header_bottom}, {{0.f, 0}, {0.2f, 255}, {0.8f, 255}, {1.f, 0}}, IM_COL32(217, 179, 106, 0), true);
        draw_list->PopClipRect();
        draw_list->ChannelsMerge();
    }
    ImGui::End();
    Lite::PopPanelStyle();
}

void TravelWindow::Update(const float)
{
    if (GW::Map::GetInstanceType() == GW::Constants::InstanceType::Outpost) {
        if (const auto count = static_cast<int>(GW::Map::GetDistrictCount())) {
            known_region_counts[{static_cast<uint32_t>(GW::Map::GetMapID()), static_cast<uint32_t>(GW::Map::GetRegion()), static_cast<uint32_t>(GW::Map::GetLanguage())}] = count;
        }
    }
    if (scroll_to_outpost_id != GW::Constants::MapID::None) {
        ScrollToOutpost(scroll_to_outpost_id); // We're in the process of scrolling to an outpost
    }

    // Build two separate searchable lists (pre and post searing) once on startup
    switch (fetched_searchable_areas) {
        case FetchedMapNames::Pending: {
            BuildSearchableAreas(pre_searchable_areas, [](const GW::Constants::MapID map_id, const GW::AreaInfo* map) {
                if (!map || !map->name_id) return false;
                return GW::Map::IsPreSearing(map_id) && IsValidOutpost(map_id);
            });
            BuildSearchableAreas(post_searchable_areas, [](const GW::Constants::MapID map_id, const GW::AreaInfo* map) {
                if (!map || !map->name_id || GW::Map::IsPreSearing(map_id)) return false;
                if (IsValidOutpost(map_id)) return true;
                if (map->GetIsOnWorldMap() && map->type == GW::RegionType::ExplorableZone) return true;
                if (map->type == GW::RegionType::Dungeon && !MapAdjacency::GetNeighbors(map_id).empty()) return true;
                return false;
            });
            fetched_searchable_areas = FetchedMapNames::Decoding;
        }
        break;
        case FetchedMapNames::Decoding: {
            if (CheckSearchableAreasDecoded(pre_searchable_areas) && CheckSearchableAreasDecoded(post_searchable_areas)) {
                fetched_searchable_areas = FetchedMapNames::Ready;
            }
        }
        break;
    }

    // Toggle the pointer whenever the player switches between pre and post searing
    if (fetched_searchable_areas == FetchedMapNames::Ready) {
        auto* next = GW::Map::IsPreSearing() ? &pre_searchable_areas : &post_searchable_areas;
        if (visible_searchable_areas != next)
            visible_searchable_areas = next;
    }
}

bool GetMapLabelPos(const GW::AreaInfo* map, GW::Vec2f* out)
{
    if (!map) return false;
    *out = {static_cast<float>(map->x), static_cast<float>(map->y)};
    if (!out->x) {
        out->x = static_cast<float>(map->icon_start_x + (map->icon_end_x - map->icon_start_x) / 2);
        out->y = static_cast<float>(map->icon_start_y + (map->icon_end_y - map->icon_start_y) / 2);
    }
    if (!out->x) {
        out->x = static_cast<float>(map->icon_start_x_dupe + (map->icon_end_x_dupe - map->icon_start_x_dupe) / 2);
        out->y = static_cast<float>(map->icon_start_y_dupe + (map->icon_end_y_dupe - map->icon_start_y_dupe) / 2);
    }
    return out->x != 0.f;
}

GW::Constants::MapID TravelWindow::GetNearestOutpostToLocation(const GW::AreaInfo* origin, const GW::Vec2f& world_map_pos) {
    if (!origin) return GW::Constants::MapID::None;
    float nearest_distance = std::numeric_limits<float>::max();
    auto nearest_map_id = GW::Constants::MapID::None;
    GW::Vec2f map_pos;
    for (size_t i = 0; i < static_cast<size_t>(GW::Constants::MapID::Count); i++) {
        const auto& map_id = static_cast<GW::Constants::MapID>(i);
        if (!GW::Map::GetIsMapUnlocked(map_id)) continue;
        if (!(IsValidOutpost(map_id) && GW::Map::GetMapInfo(map_id)->GetIsOnWorldMap())) continue;
        const auto map_info = GW::Map::GetMapInfo(map_id);
        if (!(map_info && map_info->continent == origin->continent && map_info->campaign == origin->campaign)) continue;
        // if ((map_info->flags & 0x5000000) != 0)
        //    continue; // e.g. "wrong" augury rock is map 119, no NPCs
        if (!GetMapLabelPos(map_info, &map_pos)) continue;
        const float dist = GetDistance(world_map_pos, map_pos);
        if (dist < nearest_distance) {
            nearest_distance = dist;
            nearest_map_id = static_cast<GW::Constants::MapID>(i);
        }
    }
    return nearest_map_id;
}

GW::Constants::MapID TravelWindow::GetNearestOutpostToPlayer()
{
    const auto my_pos = GW::PlayerMgr::GetPlayerPosition();
    if (!my_pos) return GW::Constants::MapID::None;
    GW::Vec2f world_map_pos;
    if (!WorldMapWidget::GamePosToWorldMap(*my_pos, world_map_pos)) return GW::Constants::MapID::None;
    return GetNearestOutpostToLocation(GW::Map::GetMapInfo(), world_map_pos);
}


GW::Constants::MapID TravelWindow::GetNearestOutpost(const GW::Constants::MapID map_to)
{
    // If map_to is itself a valid unlocked outpost, just return it directly.
    if (IsValidOutpost(map_to) && GW::Map::GetIsMapUnlocked(map_to))
        return map_to;

    using MapID = GW::Constants::MapID;
    std::vector<MapID> queue;
    std::vector<uint32_t> depth(static_cast<size_t>(MapID::Count), UINT32_MAX);

    queue.push_back(map_to);
    depth[static_cast<size_t>(map_to)] = 0;

    // Get world map position of the target for tiebreaking
    const GW::AreaInfo* origin_info = GW::Map::GetMapInfo(map_to);
    GW::Vec2f origin_pos{};
    const bool has_origin_pos = origin_info && GetMapLabelPos(origin_info, &origin_pos);

    MapID best = MapID::None;
    uint32_t best_depth = UINT32_MAX;
    uint32_t best_party_size = 0;
    float best_distance = std::numeric_limits<float>::max();

    for (size_t head = 0; head < queue.size(); head++) {
        const auto current = queue[head];
        const auto current_depth = depth[static_cast<size_t>(current)];

        // Stop exploring once we've passed the depth of the best outpost found
        if (best != MapID::None && current_depth > best_depth)
            break;

        if (current != map_to && IsValidOutpost(current) && GW::Map::GetIsMapUnlocked(current)) {
            const auto* cur_info = GW::Map::GetMapInfo(current);
            const uint32_t party_size = cur_info ? cur_info->max_party_size : 0;

            // Tiebreak: prefer larger party size, then Euclidean distance (same-continent),
            // then adjacency array order when no world map position is available
            float dist = std::numeric_limits<float>::max();
            if (has_origin_pos && cur_info && cur_info->continent == origin_info->continent) {
                GW::Vec2f outpost_pos;
                if (GetMapLabelPos(cur_info, &outpost_pos))
                    dist = GetDistance(origin_pos, outpost_pos);
            }

            const bool is_better = best == MapID::None
                || (current_depth == best_depth && party_size > best_party_size)
                || (current_depth == best_depth && party_size == best_party_size && dist < best_distance);

            if (is_better) {
                best = current;
                best_depth = current_depth;
                best_party_size = party_size;
                best_distance = dist;
            }
        }

        for (const auto neighbor : MapAdjacency::GetNeighbors(current)) {
            const auto idx = static_cast<size_t>(neighbor);
            if (idx < depth.size() && depth[idx] == UINT32_MAX) {
                depth[idx] = current_depth + 1;
                queue.push_back(neighbor);
            }
        }
    }

    if (best != MapID::None)
        return best;

    // Fall back to Euclidean distance on the world map if not reachable via adjacency
    const GW::AreaInfo* this_map = GW::Map::GetMapInfo(map_to);
    if (!this_map) return MapID::None;

    GW::Vec2f world_map_location;
    if (!GetMapLabelPos(this_map, &world_map_location))
        return MapID::None;
    return GetNearestOutpostToLocation(this_map, world_map_location);
}

bool TravelWindow::IsWaitingForMapTravel()
{
    return GW::GetGameContext()->party != nullptr && (GW::GetGameContext()->party->flag & 0x8) > 0;
}

void TravelWindow::ScrollToOutpost(const GW::Constants::MapID outpost_id, const GW::Constants::District _district, const uint32_t _district_number)
{
    if (!GW::Map::GetIsMapLoaded() || (!GW::PartyMgr::GetIsPartyLoaded() && GW::Map::GetInstanceType() != GW::Constants::InstanceType::Explorable)) {
        map_travel_countdown_started = false;
        pending_map_travel.map_id = GW::Constants::MapID::None;
        return; // Map loading, so we're no longer waiting for travel timer to start or finish.
    }
    if (IsWaitingForMapTravel()) {
        map_travel_countdown_started = true;
        return; // Currently in travel countdown. Wait until the countdown is complete or cancelled.
    }
    if (map_travel_countdown_started) {
        pending_map_travel.map_id = GW::Constants::MapID::None;
        map_travel_countdown_started = false;
        scroll_to_outpost_id = GW::Constants::MapID::None;
        return; // We were waiting for countdown, but it was cancelled.
    }
    if (pending_map_travel.map_id != GW::Constants::MapID::None) {
        return; // Checking too soon; still waiting for either a map travel or a countdown for it.
    }

    const GW::Constants::MapID map_id = GW::Map::GetMapID();
    if (scroll_to_outpost_id == GW::Constants::MapID::None) {
        scroll_to_outpost_id = outpost_id;
        scroll_from_outpost_id = map_id;
    }
    if (scroll_to_outpost_id != outpost_id) {
        return; // Already travelling to another outpost
    }
    if (map_id == outpost_id) {
        scroll_to_outpost_id = GW::Constants::MapID::None;
        if (!IsAlreadyInOutpost(outpost_id, _district, _district_number)) {
            GW::Map::Travel(outpost_id, _district, _district_number);
        }
        return; // Already at this outpost. Called GW::Map::Travel just in case district is different.
    }

    uint32_t scroll_model_id = 0;
    bool is_ready_to_scroll = map_id == GW::Constants::MapID::Embark_Beach;
    switch (scroll_to_outpost_id) {
        case GW::Constants::MapID::The_Deep:
            scroll_model_id = 22279;
            is_ready_to_scroll |= map_id == GW::Constants::MapID::Cavalon_outpost;
            break;
        case GW::Constants::MapID::Urgozs_Warren:
            scroll_model_id = 3256;
            is_ready_to_scroll |= map_id == GW::Constants::MapID::House_zu_Heltzer_outpost;
            break;
        default:
            Log::Error("Invalid outpost for scrolling");
            return;
    }
    if (!is_ready_to_scroll && scroll_from_outpost_id != map_id) {
        scroll_to_outpost_id = GW::Constants::MapID::None;
        return; // Not in scrollable outpost, but we're not in the outpost we started from either - user has decided to travel somewhere else.
    }

    const GW::Item* scroll_to_use = GW::Items::GetItemByModelId(
        scroll_model_id,
        static_cast<int>(GW::Constants::Bag::Backpack),
        static_cast<int>(GW::Constants::Bag::Storage_14));
    if (!scroll_to_use) {
        scroll_to_outpost_id = GW::Constants::MapID::None;
        Log::Error("No scroll found in inventory for travel");
        return; // No scroll found.
    }
    if (is_ready_to_scroll) {
        scroll_to_outpost_id = GW::Constants::MapID::None;
        GW::Items::UseItem(scroll_to_use);
        return; // Done.
    }
    // Travel to embark.
    if (!Travel(GW::Constants::MapID::Embark_Beach, _district, _district_number)) {
        // Failed to move to outpost for scrolling
        scroll_to_outpost_id = GW::Constants::MapID::None;
        return;
    }
}

bool TravelWindow::TravelNearest(const GW::Constants::MapID map_id)
{
    const auto outpost = GetNearestOutpost(map_id);
    if (outpost == GW::Constants::MapID::None) {
        Log::ErrorW(L"[Error] Failed to find an unlocked outpost near %s", Resources::GetMapName(map_id)->wstring().c_str());
        return false;
    }
    return Travel(outpost);
}

bool TravelWindow::Travel(const GW::Constants::MapID map_id, const GW::Constants::District _district /*= 0*/, const uint32_t _district_number)
{
    if (GW::Map::GetInstanceType() == GW::Constants::InstanceType::Loading || map_id == GW::Constants::MapID::None) {
        return false;
    }
    // Resolve non-outpost maps (explorable zones, dungeons) to nearest accessible outpost via adjacency
    if (!IsValidOutpost(map_id)) {
        const auto nearest = GetNearestOutpost(map_id);
        if (nearest == GW::Constants::MapID::None) return false;
        return Travel(nearest, _district, _district_number);
    }
    if (!GW::Map::GetIsMapUnlocked(map_id)) {
        const GW::AreaInfo* map = GW::Map::GetMapInfo(map_id);
        wchar_t map_name_buf[8];
        constexpr wchar_t err_message_buf[256] = L"[Error] Your character does not have that map unlocked";
        if (map && map->name_id && GW::UI::UInt32ToEncStr(map->name_id, map_name_buf, 8)) {
            Log::ErrorW(L"[Error] Your character does not have \x1\x2%s\x2\x108\x107 unlocked", map_name_buf);
        }
        else {
            Log::ErrorW(err_message_buf);
        }
        return false;
    }
    if (IsAlreadyInOutpost(map_id, _district, _district_number)) {
        Log::Error("[Error] You are already in the outpost");
        return true;
    }

    if (settings.collapse_on_travel) {
        to_minimize = true;
    }

    if (settings.close_on_travel) {
        visible = false;
    }

    switch (map_id) {
        case GW::Constants::MapID::The_Deep:
        case GW::Constants::MapID::Urgozs_Warren:
            ScrollToOutpost(map_id, _district, _district_number);
            break;
        default:
            GW::Map::Travel(map_id, _district, _district_number);
            break;
    }
    return true;
}

bool TravelWindow::TravelFavorite(const unsigned int idx)
{
    if (idx >= user_destinations.size()) {
        return false;
    }
    const auto& dest = user_destinations[idx];
    const auto effective_district = dest.district != GW::Constants::District::Current ? dest.district : district;
    const auto effective_district_number = dest.district != GW::Constants::District::Current ? dest.district_number : district_number;
    Travel(dest.map_id, effective_district, effective_district_number);
    return true;
}

void TravelWindow::DrawSettingsInternal()
{
    ImGui::CheckboxWithHelp("Close on travel", &settings.close_on_travel, "Will close the travel window when clicking on a travel destination");
    ImGui::CheckboxWithHelp("Collapse on travel", &settings.collapse_on_travel, "Will collapse the travel window when clicking on a travel destination");
    ImGui::CheckboxWithHelp("Automatically retry if the district is full", &settings.retry_map_travel, "Use /tp stop to stop retrying.");
    ImGui::CheckboxWithHelp("Use English map names", &settings.search_in_english, "If this is unchecked, the /tp command will use the localized map names based on your current language.");
    ImGui::CheckboxWithHelp("Show Zaishen quest buttons", &settings.show_zaishen_buttons, "Show the Zaishen Bounty, Mission, Vanquish and Combat travel buttons in the Travel window.");

    ImGui::Separator();
    ImGui::Text("User Travel Destinations");
    ImGui::ShowHelp("Destinations shown as half-width buttons in the Travel window. Add, remove or reorder them here. Use the reset button to restore the built-in defaults.");

    {
        const auto dest_btn_w = ImGui::FontScale() * 30.f;
        const auto dest_spacing = ImGui::GetStyle().ItemSpacing.x;

        if (ImGui::BeginTable("##destinations", 4, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Map", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("District", ImGuiTableColumnFlags_WidthFixed, ImGui::FontScale() * 100.f);
            ImGui::TableSetupColumn("Dist #", ImGuiTableColumnFlags_WidthFixed, ImGui::FontScale() * 45.f);
            ImGui::TableSetupColumn("##deldest", ImGuiTableColumnFlags_WidthFixed, dest_btn_w);
            ImGui::TableHeadersRow();

            for (size_t i = 0; i < user_destinations.size(); i++) {
                ImGui::PushID(static_cast<int>(i));
                ImGui::TableNextRow();
                auto& dest = user_destinations[i];

                ImGui::TableSetColumnIndex(0);
                ImGui::SetNextItemWidth(-1);
                auto map_idx = OutpostIDToIndex(dest.map_id);
                if (ImGui::MyCombo("##destmap", "Select map...", &map_idx, outpost_name_array_getter, nullptr,
                    visible_searchable_areas ? static_cast<int>(visible_searchable_areas->size()) : 0)) {
                    dest.map_id = IndexToOutpostID(map_idx);
                }

                ImGui::TableSetColumnIndex(1);
                ImGui::SetNextItemWidth(-1);
                auto dist_idx = DistrictToAliasIndex(dest.district);
                if (ImGui::Combo("##destdistrict", &dist_idx, alias_district_names.data(), static_cast<int>(alias_district_names.size()))) {
                    dest.district = alias_district_ids[dist_idx];
                }

                ImGui::TableSetColumnIndex(2);
                ImGui::SetNextItemWidth(-1);
                auto dist_num = static_cast<int>(dest.district_number);
                if (ImGui::InputInt("##destdistnum", &dist_num, 0)) {
                    dest.district_number = static_cast<uint8_t>(std::max(0, dist_num));
                }

                ImGui::TableSetColumnIndex(3);
                if (ImGui::ButtonWithHint(ICON_FA_TRASH, "Remove destination", ImVec2(dest_btn_w, 0))) {
                    user_destinations.erase(user_destinations.begin() + i);
                    ImGui::PopID();
                    break;
                }

                ImGui::PopID();
            }
            ImGui::EndTable();
        }

        if (ImGui::Button("Add Destination", ImVec2(dest_btn_w * 3, 0))) {
            user_destinations.push_back({});
        }

        ImGui::SameLine(0, dest_spacing);

        static bool dest_reset_confirmed = false;
        if (ImGui::ConfirmButton("Reset to Defaults", &dest_reset_confirmed,
            "Reset Travel Destinations?\n\nThis will restore all destinations to the built-in defaults.")) {
            PopulateDefaultDestinations();
            dest_reset_confirmed = false;
        }
    }

    ImGui::Separator();
    ImGui::Text("Outpost Aliases");
    ImGui::ShowHelp("Custom shorthand aliases used with the /tp command.\nDistrict and district number are optional.");

    const auto btn_w = ImGui::FontScale() * 30.f;
    const auto spacing = ImGui::GetStyle().ItemSpacing.x;

    bool aliases_changed = false;

    if (ImGui::BeginTable("##aliases", 5, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Alias", ImGuiTableColumnFlags_WidthFixed, ImGui::FontScale() * 70.f);
        ImGui::TableSetupColumn("Map", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("District", ImGuiTableColumnFlags_WidthFixed, ImGui::FontScale() * 100.f);
        ImGui::TableSetupColumn("Dist #", ImGuiTableColumnFlags_WidthFixed, ImGui::FontScale() * 45.f);
        ImGui::TableSetupColumn("##del", ImGuiTableColumnFlags_WidthFixed, btn_w);
        ImGui::TableHeadersRow();

        for (size_t i = 0; i < user_aliases.size(); i++) {
            ImGui::PushID(static_cast<int>(i));
            auto& entry = user_aliases[i];

            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::SetNextItemWidth(-1);
            if (ImGui::InputText("##alias", entry.alias, 32))
                aliases_changed = true;

            ImGui::TableSetColumnIndex(1);
            ImGui::SetNextItemWidth(-1);
            auto map_idx = OutpostIDToIndex(entry.map_id);
            if (ImGui::MyCombo("##map", "Select map...", &map_idx, outpost_name_array_getter, nullptr, visible_searchable_areas ? static_cast<int>(visible_searchable_areas->size()) : 0)) {
                entry.map_id = IndexToOutpostID(map_idx);
                aliases_changed = true;
            }

            ImGui::TableSetColumnIndex(2);
            ImGui::SetNextItemWidth(-1);
            auto dist_idx = DistrictToAliasIndex(entry.district);
            if (ImGui::Combo("##district", &dist_idx, alias_district_names.data(), static_cast<int>(alias_district_names.size()))) {
                entry.district = alias_district_ids[dist_idx];
                aliases_changed = true;
            }

            ImGui::TableSetColumnIndex(3);
            ImGui::SetNextItemWidth(-1);
            auto dist_num = static_cast<int>(entry.district_number);
            if (ImGui::InputInt("##distnum", &dist_num, 0)) {
                entry.district_number = static_cast<uint8_t>(std::max(0, dist_num));
                aliases_changed = true;
            }

            ImGui::TableSetColumnIndex(4);
            if (ImGui::ButtonWithHint(ICON_FA_TRASH, "Delete alias", ImVec2(btn_w, 0))) {
                user_aliases.erase(user_aliases.begin() + i);
                aliases_changed = true;
                ImGui::PopID();
                break;
            }

            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    if (ImGui::Button("Add Alias", ImVec2(btn_w * 3, 0))) {
        user_aliases.push_back({});
    }

    ImGui::SameLine(0, spacing);

    static bool reset_confirmed = false;
    if (ImGui::ConfirmButton("Reset to Defaults", &reset_confirmed,
        "Reset Outpost Aliases?\n\nThis will restore all aliases to the built-in defaults.\nCustom aliases will be lost.")) {
        PopulateDefaultAliases();
        reset_confirmed = false;
    }

    (void)aliases_changed;
}

void TravelWindow::LoadSettings(SettingsDoc& doc, ToolboxIni* legacy)
{
    ToolboxWindow::LoadSettings(doc, legacy);
    doc.GetStruct(Name(), settings);

    user_destinations.clear();
    if (!doc.Get(Name(), "user_destinations", user_destinations)) {
        if (legacy && legacy->GetValue(Name(), "dest_count", nullptr)) {
            const auto dest_count = static_cast<size_t>(legacy->GetLongValue(Name(), "dest_count", 0));
            for (size_t i = 0; i < dest_count; i++) {
                char key[64];
                snprintf(key, _countof(key), "Dest%zu", i);
                const auto map_id = static_cast<GW::Constants::MapID>(legacy->GetLongValue(Name(), key, static_cast<int>(GW::Constants::MapID::None)));
                if (map_id < GW::Constants::MapID::Count && map_id > GW::Constants::MapID::None) {
                    UserDestEntry entry{};
                    entry.map_id = map_id;
                    snprintf(key, _countof(key), "Dest%zu_district", i);
                    entry.district = static_cast<GW::Constants::District>(legacy->GetLongValue(Name(), key, static_cast<int>(GW::Constants::District::Current)));
                    snprintf(key, _countof(key), "Dest%zu_district_num", i);
                    entry.district_number = static_cast<uint8_t>(legacy->GetLongValue(Name(), key, 0));
                    user_destinations.push_back(entry);
                }
            }
        }
        else {
            // Migrate from old fav_ keys if present
            const auto fav_count = legacy ? static_cast<size_t>(legacy->GetLongValue(Name(), "fav_count", 0)) : 0;
            for (size_t i = 0; i < fav_count; i++) {
                char key[32];
                snprintf(key, _countof(key), "Fav%d", i);
                const auto map_id = static_cast<GW::Constants::MapID>(legacy->GetLongValue(Name(), key, static_cast<int>(GW::Constants::MapID::None)));
                if (map_id < GW::Constants::MapID::Count && map_id > GW::Constants::MapID::None)
                    user_destinations.push_back({map_id});
            }
            // If still empty, populate defaults (respecting old show_default_destinations setting)
            if (user_destinations.empty()) {
                const bool old_show_defaults = legacy ? legacy->GetBoolValue(Name(), "show_default_destinations", true) : true;
                if (old_show_defaults) {
                    PopulateDefaultDestinations();
                }
            }
        }
    }

    user_aliases.clear();
    if (!doc.Get(Name(), "user_aliases", user_aliases) && legacy) {
        const auto alias_count = static_cast<size_t>(legacy->GetLongValue(Name(), "alias_count", 0));
        for (size_t i = 0; i < alias_count; i++) {
            char key[64];
            AliasEntry entry{};
            snprintf(key, sizeof(key), "Alias%zu_key", i);
            const auto* alias_str = legacy->GetValue(Name(), key, nullptr);
            if (!alias_str || !*alias_str)
                continue;
            entry.alias = alias_str;
            snprintf(key, sizeof(key), "Alias%zu_map", i);
            entry.map_id = static_cast<GW::Constants::MapID>(legacy->GetLongValue(Name(), key, static_cast<int>(GW::Constants::MapID::None)));
            snprintf(key, sizeof(key), "Alias%zu_district", i);
            entry.district = static_cast<GW::Constants::District>(legacy->GetLongValue(Name(), key, static_cast<int>(GW::Constants::District::Current)));
            snprintf(key, sizeof(key), "Alias%zu_district_num", i);
            entry.district_number = static_cast<uint8_t>(legacy->GetLongValue(Name(), key, 0));
            user_aliases.push_back(entry);
        }
    }
    if (user_aliases.empty())
        PopulateDefaultAliases();
}

void TravelWindow::SaveSettings(SettingsDoc& doc)
{
    ToolboxWindow::SaveSettings(doc);
    doc.SetStruct(Name(), settings);
    doc.Set(Name(), "user_destinations", user_destinations);
    doc.Set(Name(), "user_aliases", user_aliases);
}
