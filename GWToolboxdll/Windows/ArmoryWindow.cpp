#include "stdafx.h"


#include <GWCA/Constants/Constants.h>

#include <GWCA/GameEntities/Agent.h>
#include <GWCA/GameEntities/Item.h>

#include <GWCA/Utilities/Scanner.h>
#include <GWCA/Utilities/Hooker.h>

#include <GWCA/Managers/AgentMgr.h>
#include <GWCA/Managers/ItemMgr.h>

#include <Modules/GwDatModule.h>

#include <Windows/ArmoryWindow_Constants.h>
#include <Windows/ArmoryWindow.h>
#include <ImGuiAddons.h>
#include <ToolboxWindow.h>

#include <Utils/TextUtils.h>
#include <Utils/GuiUtils.h>

#include <GWCA/Managers/GameThreadMgr.h>
#include <Modules/Resources.h>
#include <Utils/ToolboxUtils.h>
#include <Widgets/LiteWidgets.h>

namespace armory_snapshot {
    struct WeaponEntry {
        std::string name;
        uint32_t model_file_id = 0;
        uint8_t type = 0;
        uint32_t interaction = 0;
        uint8_t dye_tint = 0;
    };
}

namespace GWArmory {

    bool use_global_color;
    std::array<GW::DyeColor, 4> global_dyes = {};
    char search_buffer[128] = {};
    std::string search_term;

    constexpr size_t costume_count = 0x17;
    struct CostumeData {
        // [costume_model_file_id][profession] = { chest file id, legs file id, hands file id, legs file id }
        uint32_t sets[costume_count][10][4];
    };

    CostumeData* costume_data_ptr = nullptr;

    constexpr size_t festival_hat_sets_count = 0x3c;
    struct FestivalHatData {
        // [festival_hat_set_id][profession] = { headpiece file id }
        uint32_t sets[festival_hat_sets_count][10][1];
    };
    bool SetArmorItem(const GW::ItemData* item_data);

    
    bool IsBothHands(ItemType type)
    {
        switch (type) {
            case ItemType::Staff:
            case ItemType::Bow:
            case ItemType::Scythe:
            case ItemType::Hammer:
                return true;
            default:
                return false;
        }
    }
    bool IsWeapon(ItemType type)
    {
        switch (type) {
            case ItemType::Wand:
            case ItemType::Shield:
            case ItemType::Sword:
            case ItemType::Axe:
            case ItemType::Daggers:
            case ItemType::Scythe:
            case ItemType::Spear:
            case ItemType::Staff:
            case ItemType::Bow:
            case ItemType::Hammer:
            case ItemType::Offhand:
                return true;
            default:
                return false;
        }
    }

    bool IsBodyArmor(ItemSlot slot)
    {
        switch (slot) {
            case ItemSlot::Leggings:
            case ItemSlot::Boots:
            case ItemSlot::Chestpiece:
            case ItemSlot::Gloves:
                return true;
        }
        return false;
    }
    bool IsArmor(ItemType type)
    {
        switch (type) {
            case ItemType::Headpiece:
            case ItemType::Gloves:
            case ItemType::Boots:
            case ItemType::Chestpiece:
            case ItemType::Leggings:
                return true;
            default:
                return false;
        }
    }
    GW::Constants::ProfessionByte GetItemProfession(GW::Item* item) {
        if ((item->interaction & 0x4) == 0) 
            return GW::Constants::ProfessionByte::None;
        const auto model_file_info = GW::Items::GetCompositeModelInfo(item->model_file_id);
        if (!model_file_info) 
            return GW::Constants::ProfessionByte::None;
        return (GW::Constants::ProfessionByte)((model_file_info->class_flags >> 0x12) & 0xf);
    }

    FestivalHatData* festival_hat_data_ptr = nullptr;

    // Returns pointer to the model_file_id for the profession and slot given that matches the costume for the costume_model_file_id
    // If nullptr, costume_model_file_id isn't a costume.
    const uint32_t* GetFileIdsForCostume(uint32_t costume_model_file_id, GW::Constants::Profession profession = GW::Constants::Profession::Warrior, ItemSlot slot = ItemSlot::Boots) {
        if (!(costume_data_ptr && costume_model_file_id))
            return nullptr;
        uint32_t profession_idx = std::to_underlying(profession) - 1;
        uint32_t slot_idx = 0;
        switch (slot) {
        case ItemSlot::Boots:
            slot_idx = 0;
            break;
        case ItemSlot::Leggings:
            slot_idx = 1;
            break;
        case ItemSlot::Gloves:
            slot_idx = 2;
            break;
        case ItemSlot::Chestpiece:
            slot_idx = 3;
            break;
        default:
            return nullptr;
        }
        for (const auto& set : costume_data_ptr->sets) {
            for (const auto& profession_file_ids : set) {
                for (const auto& file_id : profession_file_ids) {
                    if (file_id == costume_model_file_id) {
                        return &set[profession_idx][slot_idx];
                    }
                }
            }
        }
        return nullptr;
    }
    // Returns pointer to the headpiece model_file_id for the profession given that matches the festival hat for the festival_hat_model_file_id
    // If nullptr, festival_hat_model_file_id isn't a festival hat.
    const uint32_t* GetFileIdForFestivalHat(uint32_t festival_hat_model_file_id, GW::Constants::Profession profession = GW::Constants::Profession::Warrior) {
        if (!(festival_hat_data_ptr && festival_hat_model_file_id))
            return nullptr;
        uint32_t profession_idx = std::to_underlying(profession) - 1;
        for (const auto& set : festival_hat_data_ptr->sets) {
            for (const auto& profession_file_ids : set) {
                for (const auto& file_id : profession_file_ids) {
                    if (file_id == festival_hat_model_file_id) {
                        return &set[profession_idx][0];
                    }
                }
            }
        }
        return nullptr;
    }

    bool IsEquipmentSlotSupportedByArmory(ItemSlot slot) {
        switch (slot) {
        case ItemSlot::LeftHand:
        case ItemSlot::RightHand:
            // @Enhancement: atm weapons aren't being redrawn after being set - the hand will change, but the model of the weapon remains.

            // Set this to true to play around
            return true;
        case ItemSlot::Unknown:
            return false;
        }
        return true;
    }

    // Record of armor pieces actually drawn; this will differ from the Equipment because we spoof it.
    GW::ItemData original_pieces[_countof(GW::NPCEquipment::items)];
    GW::ItemData drawn_pieces[_countof(GW::NPCEquipment::items)];
    GW::ItemData imgui_armor_pieces[_countof(GW::NPCEquipment::items)];

    GW::NPCEquipment* equip_cached = 0;

    ComboListState combo_list_states[_countof(GW::NPCEquipment::items)];

    GW::Constants::Profession current_profession = GW::Constants::Profession::None;
    Campaign current_campaign = Campaign::BonusMissionPack;

    bool gwarmory_setitem = false;
    bool pending_reset_equipment = true;
    bool pending_initialise_equipment = true;

    // Fake item storage - static to keep it alive
    GW::ItemModifier empty_mod_struct[1] = {0xc0000000};

    void ItemDataToGWItem(const GW::ItemData* in, GW::Item* out)
    {
        memset(out, 0, sizeof(*out));
        out->mod_struct = empty_mod_struct;
        out->dye = in->dye;
        out->interaction = in->interaction;
        out->model_file_id = in->model_file_id;
        out->type = in->type;
        out->h0040[0] = 0x2;
    }
    void GwItemToItemData(const GW::Item* in, GW::ItemData* out)
    {
        memset(out, 0, sizeof(*out));
        if (!in) return;
        out->dye = in->dye;
        out->interaction = in->interaction;
        out->model_file_id = in->model_file_id;
        out->type = in->type;
    }

    bool Reset();
    bool ClearArmorItem(ItemSlot slot);

    GW::NPCEquipment* GetPlayerEquipment()
    {
        const auto player = GW::Agents::GetControlledCharacter();
        return player && player->equip ? *player->equip : nullptr;
    }

    GW::ItemData* GetSlotItemData(ItemSlot slot)
    {
        const auto equip = GetPlayerEquipment();
        if (!equip) return nullptr;
        return &equip->items[slot];
    }

    Armor* GetArmorsPerProfession(const GW::Constants::Profession prof, size_t* count)
    {
        switch (prof) {
            case GW::Constants::Profession::Warrior:
                *count = _countof(warrior_armors);
                return warrior_armors;
            case GW::Constants::Profession::Ranger:
                *count = _countof(ranger_armors);
                return ranger_armors;
            case GW::Constants::Profession::Monk:
                *count = _countof(monk_armors);
                return monk_armors;
            case GW::Constants::Profession::Necromancer:
                *count = _countof(necromancer_armors);
                return necromancer_armors;
            case GW::Constants::Profession::Mesmer:
                *count = _countof(mesmer_armors);
                return mesmer_armors;
            case GW::Constants::Profession::Elementalist:
                *count = _countof(elementalist_armors);
                return elementalist_armors;
            case GW::Constants::Profession::Assassin:
                *count = _countof(assassin_armors);
                return assassin_armors;
            case GW::Constants::Profession::Ritualist:
                *count = _countof(ritualist_armors);
                return ritualist_armors;
            case GW::Constants::Profession::Paragon:
                *count = _countof(paragon_armors);
                return paragon_armors;
            case GW::Constants::Profession::Dervish:
                *count = _countof(dervish_armors);
                return dervish_armors;
            case GW::Constants::Profession::None:
            default:
                *count = 0;
                return nullptr;
        }
    }

    GW::DyeColor DyeColorFromInt(size_t color)
    {
        const auto col = static_cast<GW::DyeColor>(color);
        switch (col) {
            case GW::DyeColor::Blue:
            case GW::DyeColor::Green:
            case GW::DyeColor::Purple:
            case GW::DyeColor::Red:
            case GW::DyeColor::Yellow:
            case GW::DyeColor::Brown:
            case GW::DyeColor::Orange:
            case GW::DyeColor::Silver:
            case GW::DyeColor::Black:
            case GW::DyeColor::Gray:
            case GW::DyeColor::White:
            case GW::DyeColor::Pink:
                return col;
            default:
                return GW::DyeColor::None;
        }
    }

    ImVec4 ImVec4FromDyeColor(GW::DyeColor color)
    {
        const uint32_t color_id = std::to_underlying(color) - std::to_underlying(GW::DyeColor::Blue);
        switch (color) {
            case GW::DyeColor::Blue:
            case GW::DyeColor::Green:
            case GW::DyeColor::Purple:
            case GW::DyeColor::Red:
            case GW::DyeColor::Yellow:
            case GW::DyeColor::Brown:
            case GW::DyeColor::Orange:
            case GW::DyeColor::Silver:
            case GW::DyeColor::Black:
            case GW::DyeColor::Gray:
            case GW::DyeColor::White:
            case GW::DyeColor::Pink: assert(color_id < _countof(palette));
                return palette[color_id];
            default:
                return {};
        }
    }


    GW::Constants::Profession GetAgentProfession(GW::AgentLiving* agent)
    {
        if (!agent) {
            return GW::Constants::Profession::None;
        }
        const auto primary = static_cast<GW::Constants::Profession>(agent->primary);
        switch (primary) {
            case GW::Constants::Profession::None:
            case GW::Constants::Profession::Warrior:
            case GW::Constants::Profession::Ranger:
            case GW::Constants::Profession::Monk:
            case GW::Constants::Profession::Necromancer:
            case GW::Constants::Profession::Mesmer:
            case GW::Constants::Profession::Elementalist:
            case GW::Constants::Profession::Assassin:
            case GW::Constants::Profession::Ritualist:
            case GW::Constants::Profession::Paragon:
            case GW::Constants::Profession::Dervish:
                return primary;
            default:
                return GW::Constants::Profession::None;
        }
    }

    bool armor_filter_array_getter(void*, const int idx, const char** out_text)
    {
        switch (static_cast<GW::Constants::Campaign>(idx)) {
            case GW::Constants::Campaign::Core:
                *out_text = "Core";
                break;
            case GW::Constants::Campaign::Prophecies:
                *out_text = "Prophecies";
                break;
            case GW::Constants::Campaign::Factions:
                *out_text = "Factions";
                break;
            case GW::Constants::Campaign::Nightfall:
                *out_text = "Nightfall";
                break;
            case GW::Constants::Campaign::EyeOfTheNorth:
                *out_text = "Eye of the North";
                break;
            default:
                *out_text = "All";
                break;
        }
        return true;
    }

    ItemSlot GetSlotFromItemType(GW::Constants::ItemType type) {
        switch (type) {
        case GW::Constants::ItemType::Chestpiece:
            return ItemSlot::Chestpiece;
        case GW::Constants::ItemType::Leggings:
            return ItemSlot::Leggings;
        case GW::Constants::ItemType::Gloves:
            return ItemSlot::Gloves;
        case GW::Constants::ItemType::Boots:
            return ItemSlot::Boots;
        case GW::Constants::ItemType::Headpiece:
            return ItemSlot::Headpiece;
        case GW::Constants::ItemType::Costume_Headpiece:
            return ItemSlot::CostumeHead;
        case GW::Constants::ItemType::Costume:
            return ItemSlot::CostumeBody;
        case GW::Constants::ItemType::Offhand:
        case GW::Constants::ItemType::Shield:
            return ItemSlot::LeftHand;
        }
        if (IsWeapon(type)) return ItemSlot::RightHand;
        return ItemSlot::Unknown;
    }
    const char* GetSlotName(ItemSlot slot) {
        switch (slot) {
        case ItemSlot::RightHand:
            return "Right Hand";
        case ItemSlot::LeftHand:
            return "Left Hand";
        case ItemSlot::Chestpiece:
            return "Chest";
        case ItemSlot::Leggings:
            return "Legs";
        case ItemSlot::Boots:
            return "Boots";
        case ItemSlot::Gloves:
            return "Gloves";
        case ItemSlot::Headpiece:
            return "Head";
        case ItemSlot::CostumeBody:
            return "Costume";
        case ItemSlot::CostumeHead:
            return "Costume Head";
        }
        return "Unknown";
    }

    const char* GetWeaponTypeName(ItemType type)
    {
        switch (type) {
        case ItemType::Axe:     return "Axes";
        case ItemType::Bow:     return "Bows";
        case ItemType::Daggers: return "Daggers";
        case ItemType::Hammer:  return "Hammers";
        case ItemType::Offhand: return "Off-hand";
        case ItemType::Scythe:  return "Scythes";
        case ItemType::Shield:  return "Shields";
        case ItemType::Spear:   return "Spears";
        case ItemType::Staff:   return "Staves";
        case ItemType::Sword:   return "Swords";
        case ItemType::Wand:    return "Wands";
        default:                return "Weapons";
        }
    }

    bool armor_pieces_array_getter(void* data, const int idx, const char** out_text)
    {
        const auto armors = static_cast<Armor**>(data);
        *out_text = armors[idx]->label;
        return true;
    }

    uint32_t CreateColor(GW::DyeColor col1, GW::DyeColor col2 = GW::DyeColor::None, GW::DyeColor col3 = GW::DyeColor::None, GW::DyeColor col4 = GW::DyeColor::None)
    {
        if (col1 == GW::DyeColor::None && col2 == GW::DyeColor::None && col3 == GW::DyeColor::None && col4 == GW::DyeColor::None) {
            col1 = GW::DyeColor::Gray;
        }
        const auto c1 = std::to_underlying(col1);
        const auto c2 = std::to_underlying(col2);
        const auto c3 = std::to_underlying(col3);
        const auto c4 = std::to_underlying(col4);
        const uint32_t composite = c1 | c2 << 4 | c3 << 8 | c4 << 12;
        return composite;
    }
 
    GW::Item* GetEquippedItem(ItemSlot slot) {
        const auto equip = GetPlayerEquipment();
        if (!equip)
            return nullptr;
        const auto bag = GW::Items::GetBag(GW::Constants::Bag::Equipped_Items);
        return bag ? bag->items[slot] : nullptr;
    }

    const Armor* FindArmorItem(std::string_view item_name)
    {
        const auto me = GW::Agents::GetControlledCharacter();
        if (!me) return nullptr;
        size_t armor_cnt = 0;
        const auto armors = GetArmorsPerProfession((GW::Constants::Profession)me->primary, &armor_cnt);
        for (size_t i = 0; i < armor_cnt && armors; i++) {
            const auto& armor = armors[i];
            if (TextUtils::Stricmp(armor.label, item_name) == 0) return &armor;
        }
        for (size_t i = 0; i < _countof(costumes); i++) {
            const auto& armor = costumes[i];
            if (TextUtils::Stricmp(armor.label, item_name) == 0) return &armor;
        }
        for (size_t i = 0; i < _countof(costume_heads); i++) {
            const auto& armor = costume_heads[i];
            if (TextUtils::Stricmp(armor.label, item_name) == 0) return &armor;
        }
        for (size_t i = 0; i < _countof(weapons); i++) {
            const auto& weapon = weapons[i];
            if (TextUtils::Stricmp(weapon.label, item_name) == 0) return &weapon;
        }
        for (size_t i = 0; i < _countof(unequipped_armors); i++) {
            const auto& armor = unequipped_armors[i];
            if (TextUtils::Stricmp(armor.label, item_name) == 0) return &armor;
        }
        return nullptr;
    }

    GW::Constants::Profession GetPlayerProfession() {
        return GetAgentProfession(GW::Agents::GetControlledCharacter());
    }
    bool IsCostumeFileId(uint32_t model_file_id) {
        return model_file_id && GetFileIdsForCostume(model_file_id) != nullptr;
    }

    void UpdateArmorsFilter()
    {
        for (auto& state : combo_list_states) {
            state.pieces.clear();
            state.current_piece_index = -1;
            state.current_piece = nullptr;
        }
        const auto& c = current_campaign;
        auto appendArmors = [c](Armor* armor_arr, size_t length) {
            for (size_t i = 0; i < length; i++) {
                auto& armor = armor_arr[i];
                const auto slot = GetSlotFromItemType(armor.type);
                if (!IsEquipmentSlotSupportedByArmory(slot))
                    continue;
                if (c != Campaign::BonusMissionPack && armor.campaign != c)
                    continue;
                if (!search_term.empty() && TextUtils::ToLower(armor.label).find(search_term) == std::string::npos)
                    continue;
                ASSERT(slot != ItemSlot::Unknown);
                const auto piece = &drawn_pieces[slot];
                const auto state = &combo_list_states[slot];

                if (piece->model_file_id == armor.model_file_id) {
                    state->current_piece = &armor;
                }
                state->pieces.push_back(&armor);
            }
        };
        size_t count = 0;
        const auto profession_armors = GetArmorsPerProfession(current_profession, &count);
        appendArmors(profession_armors, count);
        appendArmors(costume_heads, _countof(costume_heads));
        appendArmors(costumes, _countof(costumes));

        appendArmors(weapons, _countof(weapons));

    }

    GW::HookEntry ChatCmd_HookEntry;

    bool Reset()
    {
        const auto equip = GetPlayerEquipment();
        if (!equip) return false;

        current_campaign = Campaign::BonusMissionPack;
        current_profession = GetPlayerProfession();

        for (size_t slot = 0; slot < _countof(GW::NPCEquipment::items); slot++) {
            ClearArmorItem((ItemSlot)slot);
            SetArmorItem(&original_pieces[slot]);
        }

        UpdateArmorsFilter();
        return true;
    }

    void CHAT_CMD_FUNC(CmdArmory)
    {
        const auto syntax = "Syntax: '/armory [armor_item_name] [dye1] [dye2] [dye3] [dye4]' (e.g. '/armory \"Elite Sunspear Raiment\"  2 1 10 4')";
        if (argc <= 1) {
            Log::Warning(syntax);
            return;
        }
        const auto item_name = TextUtils::WStringToString(argv[1]);
        if (item_name == "reset") {
            GW::GameThread::Enqueue(Reset);
            return;
        }

        const auto found = FindArmorItem(item_name);
        if (!found) {
            Log::Warning("Failed to find armor item: %s", item_name.c_str());
            return;
        }

        GW::ItemData data = {
            .model_file_id = found->model_file_id, 
            .type = found->type,
            .interaction = found->interaction,
        };

        const auto existing_item_data = GetSlotItemData(GetSlotFromItemType(found->type));
        if (existing_item_data) {
            data.dye = existing_item_data->dye;
        }
        data.dye.dye_tint = found->dye_tint;

        uint32_t col = 0;
        if (argc > 2) {
            if (!(TextUtils::ParseUInt(argv[2], &col, 10) && col <= std::to_underlying(GW::DyeColor::Pink))) {
                Log::Warning(syntax);
                return;
            }
            data.dye.dye1 = (GW::DyeColor)(col & 0xff);
        }
        if (argc > 3) {
            if (!(TextUtils::ParseUInt(argv[3], &col, 10) && col <= std::to_underlying(GW::DyeColor::Pink))) {
                Log::Warning(syntax);
                return;
            }
            data.dye.dye2 = (GW::DyeColor)(col & 0xff);
        }
        if (argc > 4) {
            if (!(TextUtils::ParseUInt(argv[4], &col, 10) && col <= std::to_underlying(GW::DyeColor::Pink))) {
                Log::Warning(syntax);
                return;
            }
            data.dye.dye3 = (GW::DyeColor)(col & 0xff);
        }
        if (argc > 5) {
            if (!(TextUtils::ParseUInt(argv[5], &col, 10) && col <= std::to_underlying(GW::DyeColor::Pink))) {
                Log::Warning(syntax);
                return;
            }
            data.dye.dye4 = (GW::DyeColor)(col & 0xff);
        }

        GW::GameThread::Enqueue([cpy = data]() {
            SetArmorItem(&cpy);
        });
    }

    bool DyePicker(const char* label, GW::DyeColor* color)
    {
        ImGui::PushID(label);

        const ImVec4 current_color = ImVec4FromDyeColor(*color);

        bool value_changed = false;
        const char* label_display_end = ImGui::FindRenderedTextEnd(label);

        if (ImGui::ColorButton("##ColorButton", current_color, 0)) {
            ImGui::OpenPopup("picker");
        }

        if (ImGui::BeginPopup("picker")) {
            if (label != label_display_end) {
                ImGui::TextUnformatted(label, label_display_end);
                ImGui::Separator();
            }
            size_t palette_index;
            if (ImGui::ColorPalette("##picker", &palette_index, palette, _countof(palette), 7, ImGuiColorEditFlags_NoAlpha)) {
                if (palette_index < _countof(palette)) {
                    *color = DyeColorFromInt(palette_index + static_cast<size_t>(GW::DyeColor::Blue));
                }
                else {
                    *color = GW::DyeColor::None;
                }
                value_changed = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }

        ImGui::PopID();
        return value_changed;
    }

    bool GetIsFemale() {
        const auto player = GW::Agents::GetControlledCharacter();
        return player && player->GetIsFemale();
    }

    uint32_t ChosenDyes(const GW::ItemData* player_piece) {
        const GW::DyeColor slots[4] = {player_piece->dye.dye1, player_piece->dye.dye2,
                                       player_piece->dye.dye3, player_piece->dye.dye4};
        const auto follows_global = use_global_color && IsArmor(player_piece->type);
        uint32_t dyes = 0;
        for (int i = 0; i < 4; ++i)
            dyes |= static_cast<uint32_t>(follows_global ? global_dyes[i] : slots[i]) << (i * 8);
        return dyes;
    }

    bool armor_icon_missing = false;

    IDirect3DTexture9** GetArmorPieceImage(uint32_t model_file_id, uint32_t interaction, uint32_t dyes = 0, bool* failed_out = nullptr) {
        IDirect3DTexture9** result = Resources::GetItemImage(model_file_id, interaction, dyes, GetIsFemale(), failed_out);
        if (!*result)
            armor_icon_missing = true;
        return result;
    }

    // Grid slot for an icon whose decode has permanently failed - keeps the piece selectable and in the
    // grid (rather than silently vanishing), but visually distinct from a loaded icon.
    bool DrawFailedIconButton(const ImVec2& size)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.35f, 0.1f, 0.1f, 0.6f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.5f, 0.15f, 0.15f, 0.8f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.6f, 0.2f, 0.2f, 0.9f));
        const bool clicked = ImGui::Button("?", size);
        ImGui::PopStyleColor(3);
        return clicked;
    }

    std::string GetChatCommand(Armor* armor, GW::ItemData* data)
    {
        return std::format("/armory \"{}\" {} {} {} {}", armor->label, std::to_underlying(data->dye.dye1), std::to_underlying(data->dye.dye2), std::to_underlying(data->dye.dye3), std::to_underlying(data->dye.dye4));
    }

    GW::ItemData context_menu_piece;
    bool ArmorItemContextMenu(void* wparam)
    {
        const auto armor_item = (Armor*)wparam;
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0, 0));
        ImGui::PushStyleColor(ImGuiCol_Button, ImColor(0, 0, 0, 0).Value);
        const auto size = ImVec2(250.0f * ImGui::FontScale(), 0);
        ImGui::TextUnformatted(armor_item->label);
        const auto chat_cmd = GetChatCommand(armor_item, &context_menu_piece);
        ImGui::TextDisabled(chat_cmd.c_str());
        ImGui::Separator();
        if (ImGui::Button("Copy chat command", size)) {
            ImGui::CloseCurrentPopup();
            ImGui::SetClipboardText(chat_cmd.c_str());
            Log::Info("'%s' copied to clipboard", chat_cmd.c_str());
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
            return false;
        }
        if (ImGui::Button("Guild Wars Wiki", size)) {
            ImGui::CloseCurrentPopup();
            GuiUtils::SearchWiki(TextUtils::StringToWString(armor_item->label));
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
            return false;
        }
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
        return true;
    }

    const std::map<ItemSlot, std::string_view> empty_slot_names = std::map<ItemSlot, std::string_view> {
        { ItemSlot::Headpiece, "NoHead" },
        { ItemSlot::Chestpiece, "NoChest" },
        { ItemSlot::Gloves, "NoGloves" },
        { ItemSlot::Leggings, "NoLegs" },
        { ItemSlot::Boots, "NoBoots" },
        { ItemSlot::CostumeHead, "NoCostumeHead" },
        { ItemSlot::CostumeBody, "NoCostume" },
        { ItemSlot::LeftHand, "NoLeftHand" },
        { ItemSlot::RightHand, "NoRightHand" }
    };

    bool DrawArmorPieceNew(ItemSlot slot) {
        ImGui::PushID(slot);
        const auto state = &combo_list_states[slot];
        const auto player_piece = &imgui_armor_pieces[slot];
        bool value_changed = false;

        if (!search_term.empty() && state->pieces.empty()) {
            ImGui::PopID();
            return false;
        }

        const float scale = ImGui::FontScale();

        ImGui::Separator();
        ImGui::TextUnformatted(GetSlotName(slot));

        ImGui::PushID(slot);

        auto tmpDyeColor = player_piece->dye.dye1;
        ImGui::SameLine(128.f * scale);
        if (DyePicker("color1", &tmpDyeColor) || use_global_color && tmpDyeColor != global_dyes[0]) {
            value_changed = true;
            player_piece->dye.dye1 = use_global_color ? global_dyes[0] : tmpDyeColor;
        }

        tmpDyeColor = player_piece->dye.dye2;
        ImGui::SameLine();
        if (DyePicker("color2", &tmpDyeColor) || use_global_color && tmpDyeColor != global_dyes[1]) {
            value_changed = true;
            player_piece->dye.dye2 = use_global_color ? global_dyes[1] : tmpDyeColor;
        }

        tmpDyeColor = player_piece->dye.dye3;
        ImGui::SameLine();
        if (DyePicker("color3", &tmpDyeColor) || use_global_color && tmpDyeColor != global_dyes[2]) {
            value_changed = true;
            player_piece->dye.dye3 = use_global_color ? global_dyes[2] : tmpDyeColor;
        }

        tmpDyeColor = player_piece->dye.dye4;
        ImGui::SameLine();
        if (DyePicker("color4", &tmpDyeColor) || use_global_color && tmpDyeColor != global_dyes[3]) {
            value_changed = true;
            player_piece->dye.dye4 = use_global_color ? global_dyes[3] : tmpDyeColor;
        }

        ImGui::SameLine(280.f * scale);
        if (ImGui::SmallButton("None")) {
            player_piece->model_file_id = 0;
            value_changed = true;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip([slot]() {
                ImGui::TextUnformatted("Empty Slot");
                ImGui::TextDisabled("/armory %s", empty_slot_names.at(slot).data());
            });
        }

        ImGui::PopID();
        
        constexpr ImVec4 tint(1, 1, 1, 1);
        constexpr auto uv0 = ImVec2(0, 0);

        const ImVec2 icon_size = { 48.f, 48.f };

        ImVec2 scaled_size(icon_size.x * scale, icon_size.y * scale);

        const auto equipped_color = ImColor(IM_COL32(0, 0x99, 0, 192));
        const auto normal_bg = ImColor(IM_COL32(0, 0, 0, 0));


        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.f, 0.5f));

        ImGui::StartSpacedElements(icon_size.x);

#if 0
        static Armor debug_piece("Debug Piece", 0, Profession::None, ItemType::Unknown, Campaign::Core, 0, 0);
        if (ImGui::CollapsingHeader("Debug Item")) {
            constexpr static std::array profession_names = {
                "None", "Warrior", "Ranger", "Monk", "Necromancer", "Mesmer", "Elementalist", "Assassin", "Ritualist", "Paragon", "Dervish"
            };
            constexpr static std::array campaign_names = {
                "Core", "Prophecies", "Factions", "Nightfall", "Eye of the North", "BonusMissionPack"
            };
            if (slot == Headpiece) {
                ImGui::InputInt("model_file_id", (int*)&debug_piece.model_file_id);
                ImGui::Combo("profession", (int*)&debug_piece.profession, profession_names.data(), profession_names.size());
                ImGui::InputInt("type", (int*)&debug_piece.type);
                ImGui::Combo("campaign", (int*)&debug_piece.campaign, campaign_names.data(), campaign_names.size());
                ImGui::InputInt("dye_tint", (int*)&debug_piece.dye_tint);
                ImGui::InputInt("interaction", (int*)&debug_piece.interaction);
            }
        }
        std::vector<Armor*> pieces{};
        if (slot == Headpiece && debug_piece.profession != Profession::None && debug_piece.interaction && debug_piece.model_file_id && debug_piece.type != ItemType::Unknown) {
            pieces.push_back(&debug_piece);
        }
        pieces.append_range(state->pieces);
        for (const auto& piece : pieces) {
#else
        for (const auto& piece : state->pieces) {
#endif
            ImGui::PushID(piece->label);

            if (0 <= state->current_piece_index && static_cast<size_t>(state->current_piece_index) < state->pieces.size()) {
                state->current_piece = state->pieces[state->current_piece_index];

                player_piece->model_file_id = state->current_piece->model_file_id;
                player_piece->interaction = state->current_piece->interaction;
                player_piece->type = state->current_piece->type;
                player_piece->dye.dye_tint = state->current_piece->dye_tint;
            }

            bool image_failed = false;
            const auto texture = GetArmorPieceImage(piece->model_file_id, piece->interaction, ChosenDyes(player_piece), &image_failed);
            if (!texture || (!*texture && !image_failed)) {
                ImGui::PopID();
                continue; // not decoded yet - skip for now, will show once it resolves
            }

            const auto& bg = player_piece->model_file_id == piece->model_file_id ? equipped_color : normal_bg;
            ImGui::NextSpacedElement();
            bool clicked;
            if (*texture) {
                const auto uv1 = ImGui::CalculateUvCrop(*texture, scaled_size);
                clicked = ImGui::ImageButton(*texture, scaled_size, uv0, uv1, -1, bg, tint);
            }
            else {
                clicked = DrawFailedIconButton(scaled_size);
            }
            if (clicked) {
                player_piece->model_file_id = piece->model_file_id;
                player_piece->interaction = piece->interaction;
                player_piece->type = piece->type;
                player_piece->dye.dye_tint = piece->dye_tint;
                value_changed = true;
            }

            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip([piece, player_piece, image_failed]() {
                    if (image_failed) {
                        ImGui::TextUnformatted(std::format("Image load failed for {}", piece->label).c_str());
                    }
                    else {
                        ImGui::TextUnformatted(piece->label);
                        ImGui::TextDisabled(GetChatCommand(piece, player_piece).c_str());
                    }
                });
            }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                context_menu_piece = *player_piece;
                ImGui::SetContextMenu(ArmorItemContextMenu, piece);
            }
            ImGui::PopID();
        }
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
        ImGui::PopStyleVar();
        ImGui::PopID();
        return value_changed;
    }

    bool DrawWeaponsByType(ItemType type)
    {
        const ItemSlot slot = GetSlotFromItemType(type);
        const auto state = &combo_list_states[slot];
        const auto player_piece = &imgui_armor_pieces[slot];
        bool value_changed = false;

        std::vector<Armor*> type_pieces;
        for (auto* piece : state->pieces) {
            if (piece->type == type)
                type_pieces.push_back(piece);
        }
        if (type_pieces.empty())
            return false;

        ImGui::PushID(static_cast<int>(type));

        const float scale = ImGui::FontScale();

        ImGui::Separator();
        ImGui::TextUnformatted(GetWeaponTypeName(type));

        ImGui::PushID(slot);

        auto tmpDyeColor = player_piece->dye.dye1;
        ImGui::SameLine(128.f * scale);
        if (DyePicker("color1", &tmpDyeColor) || use_global_color && tmpDyeColor != global_dyes[0]) {
            value_changed = true;
            player_piece->dye.dye1 = use_global_color ? global_dyes[0] : tmpDyeColor;
        }

        tmpDyeColor = player_piece->dye.dye2;
        ImGui::SameLine();
        if (DyePicker("color2", &tmpDyeColor) || use_global_color && tmpDyeColor != global_dyes[1]) {
            value_changed = true;
            player_piece->dye.dye2 = use_global_color ? global_dyes[1] : tmpDyeColor;
        }

        tmpDyeColor = player_piece->dye.dye3;
        ImGui::SameLine();
        if (DyePicker("color3", &tmpDyeColor) || use_global_color && tmpDyeColor != global_dyes[2]) {
            value_changed = true;
            player_piece->dye.dye3 = use_global_color ? global_dyes[2] : tmpDyeColor;
        }

        tmpDyeColor = player_piece->dye.dye4;
        ImGui::SameLine();
        if (DyePicker("color4", &tmpDyeColor) || use_global_color && tmpDyeColor != global_dyes[3]) {
            value_changed = true;
            player_piece->dye.dye4 = use_global_color ? global_dyes[3] : tmpDyeColor;
        }

        ImGui::SameLine(280.f * scale);
        if (ImGui::SmallButton("None")) {
            player_piece->model_file_id = 0;
            value_changed = true;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip([slot]() {
                ImGui::TextUnformatted("Empty Slot");
                ImGui::TextDisabled("/armory %s", empty_slot_names.at(slot).data());
            });
        }

        ImGui::PopID();

        constexpr ImVec4 tint(1, 1, 1, 1);
        constexpr auto uv0 = ImVec2(0, 0);
        const ImVec2 icon_size = { 48.f, 48.f };
        ImVec2 scaled_size(icon_size.x * scale, icon_size.y * scale);

        const auto equipped_color = ImColor(IM_COL32(0, 0x99, 0, 192));
        const auto normal_bg = ImColor(IM_COL32(0, 0, 0, 0));

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.f, 0.5f));

        ImGui::StartSpacedElements(icon_size.x);

        for (const auto& piece : type_pieces) {
            ImGui::PushID(piece->label);

            bool image_failed = false;
            const auto texture = GetArmorPieceImage(piece->model_file_id, piece->interaction, ChosenDyes(player_piece), &image_failed);
            if (!texture || (!*texture && !image_failed)) {
                ImGui::PopID();
                continue; // not decoded yet - skip for now, will show once it resolves
            }

            const auto& bg = player_piece->model_file_id == piece->model_file_id ? equipped_color : normal_bg;
            ImGui::NextSpacedElement();
            bool clicked;
            if (*texture) {
                const auto uv1 = ImGui::CalculateUvCrop(*texture, scaled_size);
                clicked = ImGui::ImageButton(*texture, scaled_size, uv0, uv1, -1, bg, tint);
            }
            else {
                clicked = DrawFailedIconButton(scaled_size);
            }
            if (clicked) {
                player_piece->model_file_id = piece->model_file_id;
                player_piece->interaction = piece->interaction;
                player_piece->type = piece->type;
                player_piece->dye.dye_tint = piece->dye_tint;
                value_changed = true;
            }

            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip([piece, player_piece, image_failed]() {
                    if (image_failed) {
                        ImGui::TextUnformatted(std::format("Image load failed for {}", piece->label).c_str());
                    }
                    else {
                        ImGui::TextUnformatted(piece->label);
                        ImGui::TextDisabled(GetChatCommand(piece, player_piece).c_str());
                    }
                });
            }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                context_menu_piece = *player_piece;
                ImGui::SetContextMenu(ArmorItemContextMenu, piece);
            }
            ImGui::PopID();
        }

        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
        ImGui::PopStyleVar();
        ImGui::PopID();
        return value_changed;
    }

    constexpr std::array dye_names = {"Bleu", "Vert", "Violet", "Rouge", "Jaune", "Brun", "Orange", "Argent", "Noir", "Gris", "Blanc", "Rose"};
    constexpr ItemSlot lite_armor_order[] = {Headpiece, Chestpiece, Gloves, Leggings, Boots};
    constexpr ItemType lite_weapon_types[] = {ItemType::Sword, ItemType::Axe, ItemType::Hammer, ItemType::Bow, ItemType::Daggers, ItemType::Scythe, ItemType::Spear, ItemType::Staff, ItemType::Wand, ItemType::Shield, ItemType::Offhand};
    constexpr const char* lite_armory_tabs[] = {"Armure", "Armes", "Costume"};
    int lite_armory_tab = 0;
    char lite_piece_search[64] = "";
    std::optional<ItemType> lite_type_filter;

    const char* LiteTypeName(const ItemType type)
    {
        switch (type) {
            case ItemType::Sword:
                return "Épée";
            case ItemType::Axe:
                return "Hache";
            case ItemType::Hammer:
                return "Marteau";
            case ItemType::Bow:
                return "Arc";
            case ItemType::Daggers:
                return "Dagues";
            case ItemType::Scythe:
                return "Faux";
            case ItemType::Spear:
                return "Lance";
            case ItemType::Staff:
                return "Bâton";
            case ItemType::Wand:
                return "Baguette";
            case ItemType::Shield:
                return "Bouclier";
            case ItemType::Offhand:
                return "Focus";
            default:
                return nullptr;
        }
    }

    bool IsLiteWeaponSlot(const ItemSlot slot)
    {
        return slot == RightHand || slot == LeftHand;
    }

    const char* LiteSlotName(const ItemSlot slot)
    {
        switch (slot) {
            case Headpiece:
                return "Tête";
            case Chestpiece:
                return "Torse";
            case Gloves:
                return "Mains";
            case Leggings:
                return "Jambes";
            case Boots:
                return "Pieds";
            case RightHand:
                return "Main principale";
            case LeftHand:
                return "Main secondaire";
            case CostumeBody:
                return "Costume";
            case CostumeHead:
                return "Couvre-chef";
            default:
                return GetSlotName(slot);
        }
    }

    std::array<GW::DyeColor, 4> PieceDyes(const GW::ItemData* piece)
    {
        return {piece->dye.dye1, piece->dye.dye2, piece->dye.dye3, piece->dye.dye4};
    }

    void SetPieceDyes(GW::ItemData* piece, const std::array<GW::DyeColor, 4>& dyes)
    {
        piece->dye.dye1 = dyes[0];
        piece->dye.dye2 = dyes[1];
        piece->dye.dye3 = dyes[2];
        piece->dye.dye4 = dyes[3];
    }

    bool LiteDyeSlot(const char* id, GW::DyeColor* color, const float size, const char* popup_title)
    {
        const auto scale = ImGui::FontScale();
        ImGui::PushID(id);
        const auto pos = ImGui::GetCursorScreenPos();
        const auto clicked = ImGui::InvisibleButton("##slot", {size, size});
        const auto hovered = ImGui::IsItemHovered();
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto center = ImVec2(pos.x + size / 2.f, pos.y + size / 2.f);
        const auto radius = size / 2.f - 1.f;
        const auto is_empty = *color == GW::DyeColor::None;
        bool changed = false;
        if (is_empty) {
            const auto line = IM_COL32(233, 205, 132, hovered ? 230 : 150);
            draw_list->AddCircle(center, radius, line, 0, 1.f);
            const auto arm = radius * 0.45f;
            draw_list->AddLine({center.x - arm, center.y}, {center.x + arm, center.y}, line);
            draw_list->AddLine({center.x, center.y - arm}, {center.x, center.y + arm}, line);
        }
        else {
            draw_list->AddCircleFilled(center, radius, ImGui::GetColorU32(ImVec4FromDyeColor(*color)));
            draw_list->AddCircle(center, radius, hovered ? IM_COL32(233, 205, 132, 255) : IM_COL32(0, 0, 0, 170), 0, hovered ? 2.f : 1.f);
        }
        if (hovered) {
            const auto dye_index = std::to_underlying(*color) - std::to_underlying(GW::DyeColor::Blue);
            ImGui::SetTooltip("%s", is_empty ? "Emplacement vide" : dye_names[dye_index]);
        }
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && !is_empty) {
            *color = GW::DyeColor::None;
            changed = true;
        }
        if (clicked) {
            ImGui::OpenPopup("dyes");
        }
        if (ImGui::BeginPopup("dyes")) {
            ImGui::TextColored(Lite::muted, "%s", popup_title);
            const auto swatch = 22.f * scale;
            const auto cell = ImVec2(52.f * scale, swatch + ImGui::GetTextLineHeight() + 4.f * scale);
            const auto popup_draw_list = ImGui::GetWindowDrawList();
            for (size_t i = 0; i < dye_names.size(); i++) {
                const auto dye = DyeColorFromInt(i + static_cast<size_t>(GW::DyeColor::Blue));
                ImGui::PushID(static_cast<int>(i));
                if (i % 6) {
                    ImGui::SameLine(0.f, 0.f);
                }
                const auto cell_pos = ImGui::GetCursorScreenPos();
                if (ImGui::InvisibleButton("##dye", cell)) {
                    *color = dye;
                    changed = true;
                    ImGui::CloseCurrentPopup();
                }
                const auto highlighted = *color == dye || ImGui::IsItemHovered();
                const auto swatch_center = ImVec2(cell_pos.x + cell.x / 2.f, cell_pos.y + swatch / 2.f);
                popup_draw_list->AddCircleFilled(swatch_center, swatch / 2.f - 1.f, ImGui::GetColorU32(ImVec4FromDyeColor(dye)));
                popup_draw_list->AddCircle(swatch_center, swatch / 2.f - 1.f, highlighted ? IM_COL32(233, 205, 132, 255) : IM_COL32(0, 0, 0, 170), 0, highlighted ? 2.f : 1.f);
                const auto name_width = ImGui::CalcTextSize(dye_names[i]).x;
                popup_draw_list->AddText({cell_pos.x + (cell.x - name_width) / 2.f, cell_pos.y + swatch + 3.f * scale}, ImGui::GetColorU32(highlighted ? Lite::gold : Lite::muted), dye_names[i]);
                ImGui::PopID();
            }
            if (ImGui::Selectable("Vider l'emplacement")) {
                *color = GW::DyeColor::None;
                changed = true;
            }
            ImGui::TextColored(Lite::muted, "Clic droit sur une pastille : vider");
            ImGui::EndPopup();
        }
        ImGui::PopID();
        return changed;
    }

    bool LiteDyeSlots(const char* id, std::array<GW::DyeColor, 4>& dyes, const char* title)
    {
        const auto scale = ImGui::FontScale();
        bool changed = false;
        ImGui::PushID(id);
        for (int i = 0; i < 4; i++) {
            if (i) {
                ImGui::SameLine(0.f, 5.f * scale);
            }
            const auto popup_title = std::format("{} · emplacement {}", title, i + 1);
            changed |= LiteDyeSlot(std::to_string(i).c_str(), &dyes[i], 18.f * scale, popup_title.c_str());
        }
        ImGui::PopID();
        return changed;
    }

    float LiteDyeSlotsWidth()
    {
        const auto scale = ImGui::FontScale();
        return 18.f * scale * 4.f + 5.f * scale * 3.f;
    }

    const Armor* FindPiece(const ItemSlot slot, const uint32_t model_file_id)
    {
        for (const auto piece : combo_list_states[slot].pieces) {
            if (piece->model_file_id == model_file_id) {
                return piece;
            }
        }
        return nullptr;
    }

    void ApplyPiece(const ItemSlot slot, const Armor* piece)
    {
        auto& player_piece = imgui_armor_pieces[slot];
        player_piece.model_file_id = piece->model_file_id;
        player_piece.interaction = piece->interaction;
        player_piece.type = piece->type;
        player_piece.dye.dye_tint = piece->dye_tint;
        SetArmorItem(&player_piece);
    }

    std::string_view SetName(const Armor* piece)
    {
        const std::string_view label = piece->label ? piece->label : "";
        const auto last_space = label.rfind(' ');
        return last_space == std::string_view::npos ? label : label.substr(0, last_space);
    }

    void DrawLiteSetStrip(const float width)
    {
        const auto scale = ImGui::FontScale();
        const auto icon = 42.f * scale;
        const auto cell_width = 56.f * scale;
        const auto line = ImGui::GetTextLineHeight();
        const auto current_chest = imgui_armor_pieces[Chestpiece].model_file_id;
        std::vector<std::string_view> seen;
        ImGui::BeginChild("##sets", {width, icon + line + 10.f * scale + ImGui::GetStyle().ScrollbarSize}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoBackground);
        const auto draw_list = ImGui::GetWindowDrawList();
        for (const auto chest : combo_list_states[Chestpiece].pieces) {
            const auto set_name = SetName(chest);
            if (set_name.empty() || std::ranges::find(seen, set_name) != seen.end()) {
                continue;
            }
            seen.push_back(set_name);
            ImGui::PushID(chest->label);
            if (seen.size() > 1) {
                ImGui::SameLine(0.f, 6.f * scale);
            }
            const auto cell_pos = ImGui::GetCursorScreenPos();
            const auto clicked = ImGui::InvisibleButton("##set", {cell_width, icon + line + 4.f * scale});
            const auto hovered = ImGui::IsItemHovered();
            const auto active = chest->model_file_id == current_chest;
            const auto icon_min = ImVec2(cell_pos.x + (cell_width - icon) / 2.f, cell_pos.y);
            const auto icon_max = ImVec2(icon_min.x + icon, icon_min.y + icon);
            draw_list->AddRectFilled(icon_min, icon_max, IM_COL32(0, 0, 0, 128), 6.f * scale);
            bool image_failed = false;
            const auto texture = GetArmorPieceImage(chest->model_file_id, chest->interaction, 0, &image_failed);
            if (texture && *texture) {
                const auto inset = 3.f * scale;
                const auto uv1 = ImGui::CalculateUvCrop(*texture, {icon - inset * 2.f, icon - inset * 2.f});
                draw_list->AddImage(*texture, {icon_min.x + inset, icon_min.y + inset}, {icon_max.x - inset, icon_max.y - inset}, {0.f, 0.f}, uv1);
            }
            draw_list->AddRect({icon_min.x + 0.5f, icon_min.y + 0.5f}, {icon_max.x - 0.5f, icon_max.y - 0.5f}, active || hovered ? IM_COL32(233, 205, 132, 255) : IM_COL32(168, 128, 63, 89), 6.f * scale, 0, 1.f);
            const std::string name(set_name);
            const ImVec4 clip = {cell_pos.x, cell_pos.y, cell_pos.x + cell_width, cell_pos.y + icon + line + 4.f * scale};
            const auto name_width = std::min(ImGui::CalcTextSize(name.c_str()).x, cell_width);
            draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.85f, {cell_pos.x + (cell_width - name_width * 0.85f) / 2.f, icon_max.y + 3.f * scale}, ImGui::GetColorU32(active ? Lite::gold : Lite::muted), name.c_str(), nullptr, 0.f, &clip);
            if (hovered) {
                ImGui::SetTooltip("%s", name.c_str());
            }
            if (clicked) {
                for (const auto slot : lite_armor_order) {
                    for (const auto piece : combo_list_states[slot].pieces) {
                        if (SetName(piece) == set_name) {
                            ApplyPiece(slot, piece);
                            break;
                        }
                    }
                }
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
    }

    void DrawLitePieceRow(const ItemSlot slot, const float width)
    {
        const auto scale = ImGui::FontScale();
        const auto icon = 42.f * scale;
        const auto inset = 3.f * scale;
        auto player_piece = &imgui_armor_pieces[slot];
        ImGui::PushID(slot);
        const auto row_pos = ImGui::GetCursorScreenPos();
        const auto draw_list = ImGui::GetWindowDrawList();
        const auto pick = ImGui::InvisibleButton("##piece", {icon, icon});
        const auto icon_hovered = ImGui::IsItemHovered();
        const auto icon_max = ImVec2(row_pos.x + icon, row_pos.y + icon);
        draw_list->AddRectFilled(row_pos, icon_max, IM_COL32(0, 0, 0, 128), 6.f * scale);
        if (player_piece->model_file_id) {
            bool image_failed = false;
            const auto texture = GetArmorPieceImage(player_piece->model_file_id, player_piece->interaction, ChosenDyes(player_piece), &image_failed);
            if (texture && *texture) {
                const auto uv1 = ImGui::CalculateUvCrop(*texture, {icon - inset * 2.f, icon - inset * 2.f});
                draw_list->AddImage(*texture, {row_pos.x + inset, row_pos.y + inset}, {icon_max.x - inset, icon_max.y - inset}, {0.f, 0.f}, uv1);
            }
        }
        draw_list->AddRect({row_pos.x + 0.5f, row_pos.y + 0.5f}, {icon_max.x - 0.5f, icon_max.y - 0.5f}, icon_hovered ? IM_COL32(233, 205, 132, 255) : IM_COL32(168, 128, 63, 89), 6.f * scale, 0, 1.f);
        if (icon_hovered) {
            ImGui::SetTooltip(IsLiteWeaponSlot(slot) ? "Changer d'arme" : "Changer de pièce");
        }
        const auto weapon_slot = IsLiteWeaponSlot(slot);
        if (pick) {
            lite_piece_search[0] = 0;
            lite_type_filter.reset();
            if (weapon_slot && player_piece->model_file_id) {
                lite_type_filter = player_piece->type;
            }
            ImGui::OpenPopup("pieces");
        }

        const auto current = FindPiece(slot, player_piece->model_file_id);
        const auto empty_name = weapon_slot ? "Aucune arme" : slot == CostumeBody || slot == CostumeHead ? "Aucun costume" : "Aucune pièce";
        const auto piece_name = current && current->label ? current->label : player_piece->model_file_id ? "Pièce actuelle" : empty_name;
        const auto type_name = player_piece->model_file_id ? LiteTypeName(player_piece->type) : nullptr;
        ImGui::SameLine(0.f, 10.f * scale);
        ImGui::SetCursorScreenPos({ImGui::GetCursorScreenPos().x, row_pos.y + (icon - ImGui::GetTextLineHeight() * 2.f - 2.f * scale) / 2.f});
        ImGui::BeginGroup();
        ImGui::PushTextWrapPos(width - LiteDyeSlotsWidth() - 12.f * scale);
        ImGui::TextUnformatted(piece_name);
        ImGui::PopTextWrapPos();
        if (type_name) {
            ImGui::TextColored(Lite::muted, "%s · %s", LiteSlotName(slot), type_name);
        }
        else {
            ImGui::TextColored(Lite::muted, "%s", LiteSlotName(slot));
        }
        ImGui::EndGroup();

        ImGui::SetCursorScreenPos({row_pos.x + width - LiteDyeSlotsWidth(), row_pos.y + (icon - 18.f * scale) / 2.f});
        const auto follows_global = use_global_color && std::ranges::find(lite_armor_order, slot) != std::end(lite_armor_order);
        auto dyes = follows_global ? global_dyes : PieceDyes(player_piece);
        if (LiteDyeSlots("dyes", dyes, LiteSlotName(slot))) {
            if (follows_global) {
                global_dyes = dyes;
            }
            else {
                SetPieceDyes(player_piece, dyes);
                SetArmorItem(player_piece);
            }
        }

        const auto window = ImGui::GetCurrentWindow();
        ImGui::SetNextWindowPos({window->Pos.x, icon_max.y + 4.f * scale}, ImGuiCond_Appearing);
        ImGui::SetNextWindowSize({window->Size.x, 0.f}, ImGuiCond_Always);
        ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.04f, 0.03f, 0.02f, 0.94f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.91f, 0.8f, 0.52f, 0.45f));
        const auto popup_open = ImGui::BeginPopup("pieces");
        ImGui::PopStyleColor(2);
        if (popup_open) {
            const auto has_verified_name = [](const Armor* piece) { return !piece->label || !std::string_view(piece->label).starts_with("0x"); };
            std::vector<Armor*> all_pieces;
            std::ranges::copy_if(combo_list_states[slot].pieces, std::back_inserter(all_pieces), has_verified_name);
            const auto query = TextUtils::ToLower(lite_piece_search);
            const auto header_pos = ImGui::GetCursorScreenPos();
            const auto header_width = ImGui::GetContentRegionAvail().x;
            ImGui::NewLine();
            const auto removable = player_piece->model_file_id && (weapon_slot || slot == CostumeBody || slot == CostumeHead);
            if (all_pieces.size() > 12) {
                const auto clear_label = "Retirer";
                const auto clear_width = removable ? ImGui::CalcTextSize(clear_label).x + 26.f * scale : 0.f;
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.f * scale);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.66f, 0.5f, 0.25f, 1.f));
                ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.f, 0.f, 0.f, 0.5f));
                ImGui::SetNextItemWidth(header_width - clear_width);
                ImGui::InputTextWithHint("##piece_search", ICON_FA_SEARCH "  Chercher", lite_piece_search, sizeof(lite_piece_search));
                ImGui::PopStyleColor(2);
                ImGui::PopStyleVar(2);
                if (removable) {
                    ImGui::SameLine(0.f, 6.f * scale);
                    if (Lite::Chip(clear_label, false)) {
                        GW::ItemData empty = {};
                        empty.type = player_piece->type;
                        SetArmorItem(&empty);
                        ImGui::CloseCurrentPopup();
                    }
                }
            }
            else if (removable && Lite::Chip("Retirer", false)) {
                GW::ItemData empty = {};
                empty.type = player_piece->type;
                SetArmorItem(&empty);
                ImGui::CloseCurrentPopup();
            }
            if (weapon_slot) {
                std::vector<std::pair<ItemType, int>> type_counts;
                for (const auto type : lite_weapon_types) {
                    const auto count = std::ranges::count_if(all_pieces, [type](const Armor* piece) { return piece->type == type; });
                    if (count) {
                        type_counts.emplace_back(type, static_cast<int>(count));
                    }
                }
                if (type_counts.size() > 1) {
                    const auto chips_right = ImGui::GetCursorScreenPos().x + header_width;
                    const auto chip_gap = 5.f * scale;
                    const auto all_label = std::format("Tout  {}##all", all_pieces.size());
                    if (Lite::Chip(all_label.c_str(), !lite_type_filter)) {
                        lite_type_filter.reset();
                    }
                    for (const auto& [type, count] : type_counts) {
                        const auto label = std::format("{}  {}##{}", LiteTypeName(type), count, std::to_underlying(type));
                        const auto on = lite_type_filter == type;
                        const auto chip_width = ImGui::CalcTextSize(label.c_str(), nullptr, true).x + 20.f * scale;
                        if (ImGui::GetItemRectMax().x + chip_gap + chip_width <= chips_right) {
                            ImGui::SameLine(0.f, chip_gap);
                        }
                        if (Lite::Chip(label.c_str(), on)) {
                            lite_type_filter = type;
                        }
                    }
                }
            }
            std::vector<std::pair<Armor*, IDirect3DTexture9**>> choices;
            for (const auto piece : all_pieces) {
                if (lite_type_filter && piece->type != *lite_type_filter) {
                    continue;
                }
                if (!query.empty() && !TextUtils::ToLower(piece->label ? piece->label : "").contains(query)) {
                    continue;
                }
                bool image_failed = false;
                const auto texture = GetArmorPieceImage(piece->model_file_id, piece->interaction, ChosenDyes(player_piece), &image_failed);
                if (texture && (*texture || image_failed)) {
                    choices.emplace_back(piece, texture);
                }
            }
            ImGui::GetWindowDrawList()->AddText(header_pos, ImGui::GetColorU32(Lite::muted), std::format("{} · {} {}", LiteSlotName(slot), choices.size(), weapon_slot ? "armes" : "pièces").c_str());
            const auto cell = ImVec2(56.f * scale, 52.f * scale);
            const auto gap = 6.f * scale;
            const auto scrollbar = 4.f * scale;
            const auto columns = std::max(1, static_cast<int>((header_width - scrollbar - 8.f * scale + gap) / (cell.x + gap)));
            const auto rows = (static_cast<int>(choices.size()) + columns - 1) / columns;
            constexpr auto visible_rows = 3;
            const auto grid_height = rows > visible_rows ? (cell.y + gap) * (visible_rows + 0.5f) : (cell.y + gap) * static_cast<float>(rows);
            ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, scrollbar);
            ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, scrollbar / 2.f);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {gap, gap});
            ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0.f, 0.f, 0.f, 0.5f));
            ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, ImVec4(0.72f, 0.53f, 0.24f, 1.f));
            ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, ImVec4(0.91f, 0.8f, 0.52f, 1.f));
            ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, ImVec4(0.91f, 0.8f, 0.52f, 1.f));
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.f, 0.f, 0.f, 0.f));
            const char* hovered_label = nullptr;
            if (ImGui::BeginChild("grid", {0.f, grid_height})) {
                const auto grid_draw_list = ImGui::GetWindowDrawList();
                for (int i = 0; i < static_cast<int>(choices.size()); i++) {
                    const auto [piece, texture] = choices[i];
                    if (i % columns) {
                        ImGui::SameLine();
                    }
                    ImGui::PushID(i);
                    const auto cell_min = ImGui::GetCursorScreenPos();
                    const auto clicked = ImGui::InvisibleButton("##piece", cell);
                    const auto hovered = ImGui::IsItemHovered();
                    ImGui::PopID();
                    const auto cell_max = ImVec2(cell_min.x + cell.x, cell_min.y + cell.y);
                    const auto current_piece = piece->model_file_id == player_piece->model_file_id;
                    grid_draw_list->AddRectFilled(cell_min, cell_max, current_piece ? IM_COL32(184, 135, 62, 115) : IM_COL32(0, 0, 0, 128), 6.f * scale);
                    if (*texture) {
                        const auto image_min = ImVec2(cell_min.x + inset, cell_min.y + inset);
                        const auto image_max = ImVec2(cell_max.x - inset, cell_max.y - inset);
                        const auto uv1 = ImGui::CalculateUvCrop(*texture, {image_max.x - image_min.x, image_max.y - image_min.y});
                        grid_draw_list->AddImage(*texture, image_min, image_max, {0.f, 0.f}, uv1, hovered ? IM_COL32_WHITE : IM_COL32(220, 220, 220, 255));
                    }
                    const auto border = hovered ? IM_COL32(233, 205, 132, 255) : current_piece ? IM_COL32(233, 205, 132, 204) : IM_COL32(168, 128, 63, 89);
                    grid_draw_list->AddRect({cell_min.x + 0.5f, cell_min.y + 0.5f}, {cell_max.x - 0.5f, cell_max.y - 0.5f}, border, 6.f * scale, 0, 1.f);
                    if (hovered) {
                        hovered_label = piece->label;
                    }
                    if (clicked) {
                        ApplyPiece(slot, piece);
                        ImGui::CloseCurrentPopup();
                    }
                }
                const auto scroll_left = ImGui::GetScrollMaxY() - ImGui::GetScrollY();
                if (scroll_left > 1.f) {
                    const auto child_pos = ImGui::GetWindowPos();
                    const auto child_size = ImGui::GetWindowSize();
                    const auto fade_top = child_pos.y + child_size.y - 30.f * scale;
                    const auto fade_right = child_pos.x + child_size.x - scrollbar - 4.f * scale;
                    grid_draw_list->AddRectFilledMultiColor({child_pos.x, fade_top}, {fade_right, child_pos.y + child_size.y}, IM_COL32(10, 8, 6, 0), IM_COL32(10, 8, 6, 0), IM_COL32(10, 8, 6, 242), IM_COL32(10, 8, 6, 242));
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor(5);
            ImGui::PopStyleVar(3);
            if (const auto label = hovered_label ? hovered_label : current && current->label ? current->label : nullptr) {
                const auto label_width = ImGui::CalcTextSize(label).x;
                ImGui::GetWindowDrawList()->AddText({header_pos.x + header_width - label_width, header_pos.y}, ImGui::GetColorU32(Lite::gold), label);
            }
            ImGui::EndPopup();
        }

        ImGui::SetCursorScreenPos({row_pos.x, icon_max.y + 8.f * scale});
        ImGui::Dummy({0.f, 0.f});
        ImGui::PopID();
    }

    void DrawLiteArmory(bool* visible)
    {
        const auto scale = ImGui::FontScale();
        const auto& style = ImGui::GetStyle();
        const auto content_width = ImGui::GetContentRegionAvail().x;
        const auto square = ImGui::GetFrameHeight();
        const auto ghost = square - 4.f * scale;

        if (const auto helm = Lite::Image("quickbar", "armory.png"); helm && *helm) {
            Lite::DrawImage(helm, square);
            ImGui::SameLine(0.f, 6.f * scale);
        }
        ImGui::AlignTextToFramePadding();
        Lite::GoldTitle("Armurerie");
        ImGui::SameLine(style.WindowPadding.x + content_width - ghost);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (square - ghost) / 2.f);
        if (Lite::GhostSquareButton("##close", ICON_FA_TIMES, ghost)) {
            *visible = false;
        }
        Lite::Tooltip("Fermer");
        Lite::GoldDivider();

        if (armor_icon_missing && GwDatModule::MissingDatData()) {
            ImGui::PushTextWrapPos(content_width);
            ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.0f, 1.0f), "Des icônes manquent : ton Gw.dat est incomplet. Lance Guild Wars une fois avec l'option -image, puis redémarre.");
            ImGui::PopTextWrapPos();
        }
        armor_icon_missing = false;

        {
            const auto seg_pos = ImGui::GetCursorScreenPos();
            const auto seg_height = 28.f * scale;
            const auto pad = 2.f * scale;
            const auto tab_count = static_cast<int>(std::size(lite_armory_tabs));
            const auto cell_width = (content_width - pad * 2.f - 2.f * scale * (tab_count - 1)) / tab_count;
            const auto seg_draw_list = ImGui::GetWindowDrawList();
            seg_draw_list->AddRectFilled(seg_pos, {seg_pos.x + content_width, seg_pos.y + seg_height + pad * 2.f}, IM_COL32(0, 0, 0, 128), 7.f * scale);
            seg_draw_list->AddRect(seg_pos, {seg_pos.x + content_width, seg_pos.y + seg_height + pad * 2.f}, IM_COL32(168, 128, 63, 128), 7.f * scale, 0, 1.f);
            for (int i = 0; i < tab_count; i++) {
                const auto cell_min = ImVec2(seg_pos.x + pad + i * (cell_width + 2.f * scale), seg_pos.y + pad);
                const auto cell_max = ImVec2(cell_min.x + cell_width, cell_min.y + seg_height);
                ImGui::SetCursorScreenPos(cell_min);
                ImGui::PushID(i);
                if (ImGui::InvisibleButton("##armory_tab", {cell_width, seg_height})) {
                    lite_armory_tab = i;
                }
                const auto hovered = ImGui::IsItemHovered();
                ImGui::PopID();
                const auto active = lite_armory_tab == i;
                if (active) {
                    seg_draw_list->AddRectFilledMultiColor(cell_min, cell_max, IM_COL32(241, 213, 142, 255), IM_COL32(241, 213, 142, 255), IM_COL32(184, 135, 62, 255), IM_COL32(184, 135, 62, 255));
                }
                else if (hovered) {
                    seg_draw_list->AddRectFilled(cell_min, cell_max, IM_COL32(255, 232, 180, 20), 5.f * scale);
                }
                const auto label_size = ImGui::CalcTextSize(lite_armory_tabs[i]);
                seg_draw_list->AddText({cell_min.x + (cell_width - label_size.x) / 2.f, cell_min.y + (seg_height - label_size.y) / 2.f}, active ? IM_COL32(26, 18, 8, 255) : IM_COL32(232, 220, 194, 255), lite_armory_tabs[i]);
            }
            ImGui::SetCursorScreenPos({seg_pos.x, seg_pos.y + seg_height + pad * 2.f + style.ItemSpacing.y});
            Lite::GoldDivider();
        }

        if (lite_armory_tab == 1) {
            DrawLitePieceRow(RightHand, content_width);
            DrawLitePieceRow(LeftHand, content_width);
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + content_width);
            ImGui::TextColored(Lite::muted, "Une arme à deux mains libère la main secondaire.");
            ImGui::PopTextWrapPos();
        }
        else if (lite_armory_tab == 2) {
            DrawLitePieceRow(CostumeBody, content_width);
            DrawLitePieceRow(CostumeHead, content_width);
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + content_width);
            ImGui::TextColored(Lite::muted, "Un costume masque l'armure, comme en jeu.");
            ImGui::PopTextWrapPos();
        }
        else {
            ImGui::TextColored(Lite::muted, "ARMURE");
            DrawLiteSetStrip(content_width);
            Lite::GoldDivider();

            const auto row_top = ImGui::GetCursorScreenPos();
            const auto line = ImGui::GetTextLineHeight();
            const auto row_height = line * 2.f + 2.f * scale;
            const auto slots_x = row_top.x + content_width - LiteDyeSlotsWidth();
            const auto switch_size = Lite::SwitchSize();
            if (ImGui::InvisibleButton("##same_everywhere", {slots_x - row_top.x - 10.f * scale, row_height})) {
                use_global_color = !use_global_color;
            }
            const auto toggle_hovered = ImGui::IsItemHovered();
            const auto row_draw_list = ImGui::GetWindowDrawList();
            Lite::DrawSwitch(row_draw_list, {row_top.x, row_top.y + (row_height - switch_size.y) / 2.f}, use_global_color);
            const auto text_x = row_top.x + switch_size.x + 10.f * scale;
            row_draw_list->AddText({text_x, row_top.y}, toggle_hovered ? IM_COL32(255, 244, 220, 255) : IM_COL32(241, 233, 216, 255), "Même teinture partout");
            row_draw_list->AddText({text_x, row_top.y + line + 2.f * scale}, ImGui::GetColorU32(Lite::muted), "Sur les 5 pièces");
            ImGui::SetCursorScreenPos({slots_x, row_top.y + (row_height - 18.f * scale) / 2.f});
            auto dyes = global_dyes;
            if (LiteDyeSlots("global", dyes, "Toutes les pièces")) {
                global_dyes = dyes;
            }
            ImGui::SetCursorScreenPos({row_top.x, row_top.y + row_height + style.ItemSpacing.y});
            Lite::GoldDivider();

            for (const auto slot : lite_armor_order) {
                DrawLitePieceRow(slot, content_width);
            }
            if (use_global_color) {
                for (const auto slot : lite_armor_order) {
                    auto& piece = imgui_armor_pieces[slot];
                    if (piece.model_file_id && PieceDyes(&piece) != global_dyes) {
                        SetPieceDyes(&piece, global_dyes);
                        SetArmorItem(&piece);
                    }
                }
            }
        }

        Lite::GoldDivider();
        Lite::PushActionButtonStyle();
        if (ImGui::Button("Revenir à mon équipement")) {
            pending_reset_equipment = true;
        }
        Lite::PopActionButtonStyle();
        const auto note = "Visible par toi seul";
        ImGui::SameLine(style.WindowPadding.x + content_width - ImGui::CalcTextSize(note).x);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(Lite::muted, "%s", note);
    }

    enum SnapshotState { Idle, Pending, WaitingForDecode };
    SnapshotState state = SnapshotState::Idle;
    std::map<uint32_t, std::unique_ptr<GuiUtils::EncString>> pending_decodes;
    std::map<uint32_t, GW::Item*> pending_items;

    void SnapshotToFile()
    {
        switch (state) {
            case SnapshotState::Idle:
                return;
            case SnapshotState::Pending: {
                pending_decodes.clear();
                pending_items.clear();
                for (uint8_t i = (uint8_t)GW::Constants::Bag::Backpack; i < (uint8_t)GW::Constants::Bag::Max; i++) {
                    const auto bag = GW::Items::GetBag((GW::Constants::Bag)i);
                    if (!bag) continue;
                    for (auto item : bag->items) {
                        if (!(item && IsWeapon(item->type))) continue;
                        if (pending_items.contains(item->model_file_id)) continue;
                        pending_decodes[item->model_file_id] = std::make_unique<GuiUtils::EncString>(item->name_enc);
                        pending_decodes[item->model_file_id]->string(); // Trigger decode
                        pending_items[item->model_file_id] = item;
                    }
                }
                state = SnapshotState::WaitingForDecode;
            } break;
            case SnapshotState::WaitingForDecode: {
                for (auto& it : pending_decodes) {
                    if (it.second->IsDecoding()) return;
                }

                std::vector<armory_snapshot::WeaponEntry> output;
                output.reserve(pending_decodes.size());
                for (auto& it : pending_decodes) {
                    const auto item = pending_items[it.first];
                    output.push_back({
                        .name = it.second->string(),
                        .model_file_id = item->model_file_id,
                        .type = static_cast<uint8_t>(item->type),
                        .interaction = item->interaction,
                        .dye_tint = item->dye.dye_tint,
                    });
                }

                const auto filename = Resources::GetPath("weapon_snapshot.json");
                std::ofstream file(filename);
                if (file.is_open()) {
                    file << glz::write<glz::opts{.prettify = true}>(output).value_or(std::string{}); // Pretty print
                    file.close();
                    Log::Info("Weapon snapshot saved to %s", filename.string().c_str());
                }
                else {
                    Log::Error("Failed to write weapon snapshot to %s", filename.string().c_str());
                }

                pending_decodes.clear();
                pending_items.clear();
                state = SnapshotState::Idle;
            } break;
        }
    }

    using EquipmentSlotAction_pt = void(__fastcall*)(GW::NPCEquipment* equip, uint32_t edx, uint32_t equipment_slot);
    EquipmentSlotAction_pt EquipItem_Func = nullptr, EquipItem_Ret = nullptr;
    EquipmentSlotAction_pt ClearItem_Func = nullptr, ClearItem_Ret = nullptr;

    void __fastcall OnEquipItem(GW::NPCEquipment* equip, uint32_t edx, uint32_t slot) {
        GW::Hook::EnterHook();
        if(equip->items[slot].model_file_id)
            EquipItem_Ret(equip, edx, slot);
        GW::Hook::LeaveHook();
        if (equip != GetPlayerEquipment()) return;
        if (equip != equip_cached) {
            equip_cached = equip;
            memcpy(&original_pieces, &equip->items, sizeof(original_pieces));
            memcpy(&drawn_pieces, &equip->items, sizeof(drawn_pieces));
            memcpy(&imgui_armor_pieces, &equip->items, sizeof(drawn_pieces));
        }
        drawn_pieces[slot] = equip->items[slot];
        imgui_armor_pieces[slot] = drawn_pieces[slot];
        if (!gwarmory_setitem) {
            original_pieces[slot] = drawn_pieces[slot];
        }
        UpdateArmorsFilter();
    }
    void __fastcall OnClearItem(GW::NPCEquipment* equip, uint32_t edx, uint32_t slot)
    {
        GW::Hook::EnterHook();
        if (equip->items[slot].model_file_id)
            ClearItem_Ret(equip, edx, slot);
        GW::Hook::LeaveHook();
        if (equip != GetPlayerEquipment()) return;
        if (equip != equip_cached) {
            equip_cached = equip;
            memcpy(&original_pieces, &equip->items, sizeof(original_pieces));
            memcpy(&drawn_pieces, &equip->items, sizeof(drawn_pieces));
            memcpy(&imgui_armor_pieces, &equip->items, sizeof(imgui_armor_pieces));
        }
        drawn_pieces[slot] = {0};
        imgui_armor_pieces[slot] = drawn_pieces[slot];
        if (!gwarmory_setitem) {
            original_pieces[slot] = drawn_pieces[slot];
        }
        UpdateArmorsFilter();
    }

    bool HookEquipmentActions() {
        if (EquipItem_Func && ClearItem_Func) return true;
        const auto equip = GetPlayerEquipment();
        if (!equip)
            return false;
        equip_cached = equip;
        EquipItem_Func = equip->vtable->EquipItem;
        GW::Hook::CreateHook((void**)&EquipItem_Func, OnEquipItem, (void**)&EquipItem_Ret);
        GW::Hook::EnableHooks(EquipItem_Func);
        ClearItem_Func = equip->vtable->RemoveItem;
        GW::Hook::CreateHook((void**)&ClearItem_Func, OnClearItem, (void**)&ClearItem_Ret);
        GW::Hook::EnableHooks(ClearItem_Func);
        return true;
    }

    bool IsEquipped(GW::NPCEquipment* _equip, uint32_t _item_id)
    {
        for (auto item_id : _equip->item_ids) {
            if (item_id == _item_id) return true;
        }
        return false;
    }

    typedef void(__fastcall* UpdateWeaponAnimation_pt)(GW::AgentLiving* agent, uint32_t edx, uint32_t weapon_item_id, uint32_t offhand_item_id);
    UpdateWeaponAnimation_pt UpdateWeaponAnimation_Func = 0;

    bool UpdateWeaponDisplay() {
        if (!UpdateWeaponAnimation_Func) return false;
        const auto agent = GW::Agents::GetControlledCharacter();
        if(!(agent && agent->equip && *agent->equip)) 
            return false;
        const auto equip = *agent->equip;
        auto item_array = GW::Items::GetItemArray();
        if (!item_array) return false;

        GW::Item fake1;
        ItemDataToGWItem(&equip->items[ItemSlot::RightHand], &fake1);
        fake1.item_id = item_array->size() - 1;
        while (IsEquipped(equip, fake1.item_id)) {
            fake1.item_id--;
        }

        GW::Item fake2;
        ItemDataToGWItem(&equip->items[ItemSlot::LeftHand], &fake2);
        fake2.item_id = fake1.item_id - 1;
        while (IsEquipped(equip, fake2.item_id)) {
            fake2.item_id--;
        }

        GW::Item* original_weapon = (*item_array)[fake1.item_id];
        (*item_array)[fake1.item_id] = &fake1;

        GW::Item* original_offhand = (*item_array)[fake2.item_id];
        (*item_array)[fake2.item_id] = &fake2;

        gwarmory_setitem = true;
        UpdateWeaponAnimation_Func(agent, 0, fake1.model_file_id ? fake1.item_id : 0, fake2.model_file_id ? fake2.item_id : 0);
        (*item_array)[fake1.item_id] = original_weapon;
        (*item_array)[fake2.item_id] = original_offhand;
        gwarmory_setitem = false;
        return true;
    }

    bool ClearArmorItem(ItemSlot slot) {
        if (!HookEquipmentActions()) return false;
        const auto equip = GetPlayerEquipment();
        if (!equip) return false;
        if (!equip->items[slot].model_file_id) return true;
        gwarmory_setitem = true;
        equip->UndrawEquipmentSlot(slot);
        equip->items[slot] = {0};
        gwarmory_setitem = false;
        return true;
    }

    void RevertCostumePieces()
    {
        const auto equip = GetPlayerEquipment();
        if (!equip) return;
        gwarmory_setitem = true;
        const ItemSlot toCheck[] = {ItemSlot::Chestpiece, ItemSlot::Leggings, ItemSlot::Gloves, ItemSlot::Boots};
        for (auto slot : toCheck) {
            if (!IsCostumeFileId(drawn_pieces[slot].model_file_id)) 
                continue;
            if (equip->items[slot].model_file_id && !IsCostumeFileId(equip->items[slot].model_file_id)) {
                equip->RedrawEquipmentSlot(slot);
                continue;
            }
            if (!equip->item_ids[slot]) {
                if (equip->items[slot].model_file_id) {
                    equip->UndrawEquipmentSlot(slot);
                    equip->items[slot] = {0};
                }
                continue;
            }
            const auto item = GW::Items::GetItemById(equip->item_ids[slot]);
            if (item && item->model_file_id && !IsCostumeFileId(item->model_file_id)) {
                GwItemToItemData(item, &equip->items[slot]);
                equip->RedrawEquipmentSlot(slot);
            }
        }
        gwarmory_setitem = false;
    }

    bool SetArmorItem(const GW::ItemData* item_data) {
        const auto slot = GetSlotFromItemType(item_data->type);
        if (slot == ItemSlot::Unknown) return false;
        if (!HookEquipmentActions()) return false;
        const auto equip = GetPlayerEquipment();
        if (!equip) return false;

        if (!item_data->model_file_id) {
            if (slot == ItemSlot::CostumeHead && GetFileIdForFestivalHat(drawn_pieces[slot].model_file_id, current_profession)) {
                ClearArmorItem(ItemSlot::Headpiece);
            }
            if (slot == ItemSlot::CostumeBody || slot == ItemSlot::Chestpiece || slot == ItemSlot::Gloves || slot == ItemSlot::Leggings || slot == ItemSlot::Boots) {
                RevertCostumePieces();
            }
            ClearArmorItem(slot);
            if (slot == ItemSlot::RightHand || slot == ItemSlot::LeftHand) 
                UpdateWeaponDisplay();
            return true;
        }

        const auto cpy = *item_data;
        
        if (IsWeapon(item_data->type)) {
            if (IsBothHands(item_data->type)) {
                ClearArmorItem(ItemSlot::LeftHand);
            }
            if (IsBothHands(equip->items[ItemSlot::RightHand].type)) {
                ClearArmorItem(ItemSlot::RightHand);
            }
        }
        if (slot == ItemSlot::Headpiece) {
            
            ClearArmorItem(ItemSlot::CostumeHead);
        }
        if (IsBodyArmor(slot) && !IsCostumeFileId(item_data->model_file_id)) {
            ClearArmorItem(ItemSlot::CostumeBody);
            RevertCostumePieces();
        }
        ClearArmorItem(slot);
        gwarmory_setitem = true;
        equip->items[slot] = cpy;
        equip->RedrawEquipmentSlot(slot);

        if (slot == ItemSlot::CostumeHead) {
            // If we're a festival hat, set the correct model file id for this character's profession
            if (const auto hat_found = GetFileIdForFestivalHat(cpy.model_file_id, current_profession)) {
                equip->items[ItemSlot::Headpiece] = cpy;
                equip->items[ItemSlot::Headpiece].model_file_id = *hat_found;
                equip->RedrawEquipmentSlot(ItemSlot::Headpiece);
            }
        }
        if (slot == ItemSlot::CostumeBody) {
            if (const auto costume_found = GetFileIdsForCostume(cpy.model_file_id, current_profession)) {
                // If we're a costume, set all of the other armor piece model file ids for this character's profession
                equip->items[ItemSlot::Boots] = cpy;
                equip->items[ItemSlot::Boots].model_file_id = costume_found[0];
                equip->RedrawEquipmentSlot(ItemSlot::Boots);
                equip->items[ItemSlot::Leggings] = cpy;
                equip->items[ItemSlot::Leggings].model_file_id = costume_found[1];
                equip->RedrawEquipmentSlot(ItemSlot::Leggings);
                equip->items[ItemSlot::Gloves] = cpy;
                equip->items[ItemSlot::Gloves].model_file_id = costume_found[2];
                equip->RedrawEquipmentSlot(ItemSlot::Gloves);
                equip->items[ItemSlot::Chestpiece] = cpy;
                equip->items[ItemSlot::Chestpiece].model_file_id = costume_found[3];
                equip->RedrawEquipmentSlot(ItemSlot::Chestpiece);
            }
        }
        gwarmory_setitem = false;
        if(slot == ItemSlot::RightHand || slot == ItemSlot::LeftHand)
            UpdateWeaponDisplay();
        return true;
    }
    
}

using namespace GWArmory;

bool ArmoryWindow::CanPreviewItem(GW::Item* item) {
    if (!item) return false;
    if (IsWeapon(item->type)) return true;
    if (!equip_cached) return false; // aka not initialised?
    if (IsArmor(item->type)) {
        const auto profession = GetItemProfession(item);
        return profession == GW::Constants::ProfessionByte::None || profession == (GW::Constants::ProfessionByte)GetPlayerProfession();
    }
    if (item->type == ItemType::Costume || item->type == ItemType::Costume_Headpiece) {
        return true;
    }
    return false;
}

void ArmoryWindow::PreviewItem(GW::Item* item) {
    
    GW::GameThread::Enqueue([item]() {
        if (!CanPreviewItem(item)) 
            return;
        GW::ItemData data;
        GwItemToItemData(item, &data);
        if(data.model_file_id)
            SetArmorItem(&data);
        });
}

void ArmoryWindow::Update(float) {
    if (pending_initialise_equipment) {
        const auto equip = GetPlayerEquipment();
        if (equip) {
            equip_cached = equip;
            memcpy(&original_pieces, &equip->items, sizeof(original_pieces));
            memcpy(&drawn_pieces, &equip->items, sizeof(drawn_pieces));
            memcpy(&imgui_armor_pieces, &equip->items, sizeof(imgui_armor_pieces));
            HookEquipmentActions();
            pending_initialise_equipment = false;
            pending_reset_equipment = true;
        }
    }
}

void ArmoryWindow::Draw(IDirect3DDevice9*)
{
    SnapshotToFile();
    if (!visible) {
        return;
    }

    if(pending_initialise_equipment)
        return;
    if (pending_reset_equipment && Reset()) {
        pending_reset_equipment = false;
    }

    const auto scale = ImGui::FontScale();
    const auto width = 420.f * scale;
    ImGui::SetNextWindowPos({ImGui::GetIO().DisplaySize.x - width - 40.f * scale, 70.f * scale}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({width, 0.f}, ImGuiCond_Always);
    Lite::PushPanelStyle();
    if (ImGui::Begin(Name(), GetVisiblePtr(), GetWinFlags(ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse))) {
        Lite::BeginPanelFrame();
        DrawLiteArmory(GetVisiblePtr());
        Lite::EndVeilFrame({{0.f, 204}, {1.f, 204}});
    }
    ImGui::End();
    Lite::PopPanelStyle();
}

void ArmoryWindow::Initialize()
{
    ToolboxWindow::Initialize();
    UpdateWeaponAnimation_Func = (UpdateWeaponAnimation_pt)GW::Scanner::ToFunctionStart(GW::Scanner::Find("\xc6\x86\xba\x01\x00\x00\x04", "xxxxxxx", 0), 0xfff);
    
    costume_data_ptr = (CostumeData*)GW::Scanner::Find("\xe5\x09\x00\x00\xf0\x09\x00\x00", "xxxxxxxx", -0xc, GW::ScannerSection::Section_RDATA);
    festival_hat_data_ptr = (FestivalHatData*)GW::Scanner::Find("\xe3\x09\x00\x00\xef\x09\x00\x00", "xxxxxxxx", 0, GW::ScannerSection::Section_RDATA);

#ifdef _DEBUG 
    ASSERT(UpdateWeaponAnimation_Func);
    ASSERT(costume_data_ptr);
    ASSERT(festival_hat_data_ptr);
#endif

    GW::Chat::CreateCommand(&ChatCmd_HookEntry, L"armory", CmdArmory);
}

void ArmoryWindow::Terminate()
{
    Reset(); // NB: We're on the game thread, so this is ok
    if (EquipItem_Func) {
        GW::Hook::RemoveHook(EquipItem_Func);
        EquipItem_Func = nullptr;
    }
    if (ClearItem_Func) {
        GW::Hook::RemoveHook(ClearItem_Func);
        ClearItem_Func = nullptr;
    }
    pending_initialise_equipment = true;
    pending_reset_equipment = true;
    GW::Chat::DeleteCommand(&ChatCmd_HookEntry);
}
