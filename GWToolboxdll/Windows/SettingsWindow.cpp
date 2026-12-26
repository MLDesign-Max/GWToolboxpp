#include <GWCA/Constants/Constants.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/GameThreadMgr.h>

#include <Defines.h>
#include <GWToolbox.h>
#include <Utils/GuiUtils.h>

#include <Modules/ChatCommands.h>
#include <Modules/Resources.h>
#include <Modules/ToolboxSettings.h>
#include <Modules/ToolboxTheme.h>
#include <Modules/Updater.h>
#include <Windows/SettingsWindow.h>
#include <Windows/HotkeysWindow.h>
#include <Modules/ChatFilter.h>
#include <Modules/CodeOptimiserModule.h>
#include <Modules/FpsFix.h>
#include <Modules/ItemTooltipModule.h>
#include <Modules/InventoryManager.h>
#include <Modules/LootBeaconsModule.h>
#include <Modules/LiteEffectTimers.h>
#include <Modules/KeyboardLanguageFix.h>
#include <Modules/MouseFix.h>
#include <Modules/QuestModule.h>
#include <Modules/ToastNotifications.h>
#include <Widgets/LiteWidgets.h>
#include <Widgets/LiteHeroes.h>
#include <Widgets/LitePcons.h>
#include <Widgets/Minimap/Minimap.h>
#include <Widgets/PartyDamage.h>
#include <Widgets/TimerWidget.h>
#include <Widgets/SkillbarWidget.h>
#include <Widgets/VanquishWidget.h>
#include <Widgets/TitleTrackerWidget.h>
#include <ToolboxWidget.h>
#include <ToolboxWindow.h>

#include <Utils/TextUtils.h>
#include <unordered_map>
#include <imgui_test_engine_hooks/imgui_test_engine_hooks.h>

namespace {
    char search_buf[128] = "";
    bool focus_full_search = false;

    struct LiteSetting {
        const char* label;
        int tab;
        const char* keywords;
    };
    constexpr const char* lite_tabs[] = {"Raccourcis", "Héros", "Filtre du chat", "Minicarte", "En jeu", "Widgets", "Pcons", "Objets", "Avancé"};
    constexpr LiteSetting lite_settings[] = {
        {"Ouvrir Voyager", 0, "raccourci touche voyager voyage travel ctrl"},
        {"Afficher / masquer Aujourd'hui", 0, "raccourci touche aujourd'hui zaishen nicholas"},
        {"Ouvrir le coffre", 0, "raccourci touche coffre xunlai"},
        {"Changer de personnage", 0, "raccourci touche personnage perso reroll"},
        {"Ouvrir l'Armurerie", 0, "raccourci touche armurerie armure teinture"},
        {"Ouvrir les Réglages", 0, "raccourci touche reglages parametres"},
        {"Ouvrir les Builds", 0, "raccourci touche builds"},
        {"Allumer / couper les pcons", 0, "raccourci touche pcons consommables"},
        {"Anneau de bulles autour de la minicarte", 1, "heros drapeaux flag anneau bulles minicarte"},
        {"Placer les héros", 1, "heros drapeaux flag touches raccourci"},
        {"Mes formations", 1, "formation heros drapeaux flag eventail ligne derriere"},
        {"Tous les raccourcis de la Toolbox", 0, "hotkeys raccourcis touches"},
        {"Masquer le butin", 2, "butin objet rare commun drop loot chat"},
        {"Masquer les messages du jeu", 2, "messages jeu faction points competence faveur inventaire plein chat"},
        {"Masquer les messages contenant", 2, "mots messages contenant filtre chat"},
        {"Canaux à filtrer", 2, "canaux local guilde equipe commerce alliance emotes chat"},
        {"Coller à la boussole du jeu", 3, "minicarte boussole compass"},
        {"Rotation de la carte", 3, "minicarte rotation"},
        {"Masquer la boussole du jeu", 3, "minicarte boussole compass"},
        {"Toutes les quêtes sur la carte", 3, "minicarte quetes"},
        {"Chemin de la quête", 3, "minicarte carte mission chemin trace quete"},
        {"Guide lumineux vers la quête active", 4, "guide lumineux lucioles quete chemin sol en jeu"},
        {"Guide lumineux vers une destination", 4, "guide lumineux lucioles destination aujourd'hui farmer y aller nicholas or"},
        {"Couleur de la quête", 4, "guide lumineux lucioles couleur quete vert bleu blanc etoile"},
        {"Quantité, taille et hauteur du guide lumineux", 4, "guide lumineux lucioles intensite densite quantite taille grosseur hauteur sol fines"},
        {"Colonnes sur les derniers ennemis", 4, "vanquish colonnes ennemis restants lumiere"},
        {"Halo sous le butin", 4, "butin halo objets dores violets nicholas sol"},
        {"Secondes sur les effets", 4, "effets pcons temps restant secondes duree enchantements"},
        {"Cercles de portée", 3, "minicarte cercles portee aggro sorts esprits range"},
        {"Clic à travers la minicarte", 3, "minicarte clic souris"},
        {"Barre rapide", 5, "widget barre rapide afficher verrouiller epingler icones coffre voyager armurerie completion builds personnage"},
        {"Aujourd'hui", 5, "widget aujourd'hui zaishen nicholas"},
        {"Dégâts du groupe", 5, "widget degats groupe damage"},
        {"Suivi de Vanquish", 5, "widget vanquish ennemis"},
        {"Titre de la zone", 5, "widget titres title suivi progression rang norn asura lumiere lance soleil kurzick luxon"},
        {"Chrono", 5, "widget chrono timer temps"},
        {"Rechargement des compétences", 5, "widget recharge competences cooldown skillbar"},
        {"Minicarte", 5, "widget minicarte afficher"},
        {"Barre de pcons", 5, "widget pcons barre afficher"},
        {"Ma barre de pcons", 6, "pcons consommables barre conset bonbons"},
        {"Compléter depuis le coffre", 6, "pcons coffre refill"},
        {"Couper un pcon introuvable", 6, "pcons introuvable"},
        {"Couper en fin de mission", 6, "pcons mission donjon vanquish fin"},
        {"Couper en quittant la zone", 6, "pcons zone quitter"},
        {"Un réglage par personnage", 6, "pcons personnage"},
        {"Cacher l'ivresse et les lunars", 6, "pcons alcool ivresse lunars"},
        {"Seuil d'alerte", 6, "pcons seuil stock alerte"},
        {"Icônes par ligne", 6, "pcons icones ligne"},
        {"Prix chez les marchands", 7, "objets bulle prix marchand runes insignes teintures kamadan"},
        {"Recyclage", 7, "objets bulle recyclage materiaux salvage"},
        {"Prix des matériaux de recyclage", 7, "objets bulle recyclage materiaux prix"},
        {"Nicholas le Voyageur", 7, "objets bulle nicholas voyageur collecte"},
        {"Prix en doré dès", 7, "objets bulle prix seuil or"},
        {"Corriger la caméra et la souris", 8, "camera souris mouse"},
        {"Débloquer les images par seconde", 8, "fps images seconde"},
        {"Optimiser le jeu", 8, "optimiser performances"},
        {"Bloquer le clavier anglais", 8, "clavier anglais langue"},
        {"Versions de test", 8, "beta test dev branche mise a jour version"},
        {"Notifications Windows", 8, "notifications windows toast"},
        {"Améliorations du journal de quêtes", 8, "quetes journal"},
        {"Ouvrir les réglages complets", 8, "complets avance tous"},
    };

    bool LiteSettingMatches(const LiteSetting& setting, const std::string& query)
    {
        return TextUtils::ToLower(setting.label).contains(query) || std::string_view(setting.keywords).contains(query) || TextUtils::ToLower(lite_tabs[setting.tab]).contains(query);
    }

    struct SearchResult {
        std::string nav_section; // SettingsName() used for NavigateToSection
        std::string label;       // empty for category results
        std::string row_label;
        int score = 0;
    };

    // Settings sub-headers (ImGui::TreeNodeEx within a section's draw) declared via RegisterSubSection,
    // so search can surface them even while the parent section is collapsed.
    std::vector<std::pair<std::string, std::string>> sub_sections; // {section, label}

    // -1 = no match; lower is better: exact prefix > word prefix > substring
    int MatchScore(const std::string& text_lower, const std::string& query_lower)
    {
        const auto pos = text_lower.find(query_lower);
        if (pos == std::string::npos) {
            return -1;
        }
        if (pos == 0) {
            return 0;
        }
        if (text_lower[pos - 1] == ' ') {
            return 1;
        }
        return 2;
    }

    // Pending jump-to-setting: matched via the imgui test-engine item hooks after NavigateToSection
    struct SettingsLocate {
        std::string target_label_lower;
        int frames_remaining = 0;
        ImGuiID matched_id = 0;
        ImRect item_rect;
        bool rect_valid = false;
        bool scrolled = false;
        double highlight_until = 0.0;

        [[nodiscard]] bool HooksNeeded() const { return frames_remaining > 0 || highlight_until > 0.0; }

        void Arm(const std::string& label)
        {
            *this = {};
            target_label_lower = TextUtils::ToLower(label);
            frames_remaining = 120;
        }
    } locate;

    // ItemAdd fires before ItemInfo within a widget; remember it so a label match can resolve its rect same-frame
    ImGuiID last_item_id = 0;
    ImRect last_item_rect;

    void OnLocateItemFound(ImGuiContext* ctx, ImGuiWindow* window, const ImRect& bb)
    {
        locate.item_rect = bb;
        locate.rect_valid = true;
        if (!locate.scrolled) {
            locate.scrolled = true;
            locate.frames_remaining = 0;
            locate.highlight_until = ctx->Time + 2.0;
            ImGui::ScrollToRect(window, bb, ImGuiScrollFlags_KeepVisibleCenterY);
        }
    }

    void OnImGuiItemAdd(ImGuiContext* ctx, const ImGuiID id, const ImRect& bb, const ImGuiLastItemData*)
    {
        if (!(ctx && ctx->CurrentWindow)) {
            return;
        }
        last_item_id = id;
        last_item_rect = bb;
        if (locate.matched_id && id == locate.matched_id) {
            OnLocateItemFound(ctx, ctx->CurrentWindow, bb);
        }
    }

    void OnImGuiItemInfo(ImGuiContext* ctx, const ImGuiID id, const char* label, ImGuiItemStatusFlags)
    {
        if (locate.frames_remaining <= 0 || locate.matched_id) {
            return;
        }
        if (!(ctx && ctx->CurrentWindow && ctx->CurrentWindow->RootWindow)) {
            return;
        }
        if (strcmp(ctx->CurrentWindow->RootWindow->Name, "Settings") != 0) {
            return;
        }
        if (!(label && *label)) {
            return;
        }
        const auto visible_end = ImGui::FindRenderedTextEnd(label);
        const auto visible_label = TextUtils::ToLower(std::string(label, visible_end));
        if (visible_label.empty()) {
            return;
        }
        const auto& target = locate.target_label_lower;
        const bool exact = visible_label == target;
        // Give exact matches a head start before accepting fuzzier substring hits
        const bool fuzzy_allowed = locate.frames_remaining < 90;
        const bool fuzzy = fuzzy_allowed && (visible_label.find(target) != std::string::npos || target.find(visible_label) != std::string::npos);
        if (!(exact || fuzzy)) {
            return;
        }
        locate.matched_id = id;
        if (id == last_item_id) {
            OnLocateItemFound(ctx, ctx->CurrentWindow, last_item_rect);
        }
    }

    void UpdateLocate()
    {
        const auto ctx = ImGui::GetCurrentContext();
        if (!ctx) {
            return;
        }
        if (locate.frames_remaining > 0) {
            locate.frames_remaining--;
        }
        if (locate.highlight_until > 0.0) {
            const auto remaining = locate.highlight_until - ctx->Time;
            if (remaining <= 0.0) {
                locate = {};
            }
            else if (locate.rect_valid) {
                const auto alpha = static_cast<float>(std::min(remaining, 1.0));
                const auto color = ImGui::ColorConvertFloat4ToU32({1.f, 0.85f, 0.f, alpha});
                const ImVec2 min = {locate.item_rect.Min.x - 4.f, locate.item_rect.Min.y - 4.f};
                const ImVec2 max = {locate.item_rect.Max.x + 4.f, locate.item_rect.Max.y + 4.f};
                ImGui::GetForegroundDrawList()->AddRect(min, max, color, 4.f, 0, 2.f);
            }
        }
        ctx->TestEngineHookItems = locate.HooksNeeded();
    }

    std::string NavSectionForModule(ToolboxModule* module)
    {
        if (!module) {
            return {};
        }
        const auto& callbacks = ToolboxModule::GetSettingsCallbacks();
        const auto* settings_name = module->SettingsName();
        if (callbacks.contains(settings_name)) {
            return settings_name;
        }
        std::string found;
        for (const auto& [section, list] : callbacks) {
            const auto drawn_here = std::ranges::any_of(list, [module](const SectionDrawCallbackInfo& info) {
                return info.module == module;
            });
            if (drawn_here && (found.empty() || section < found)) {
                found = section;
            }
        }
        return found;
    }

    const std::string& CachedToLower(const std::string& s)
    {
        static std::unordered_map<std::string, std::string> lowered;
        const auto found = lowered.find(s);
        if (found != lowered.end()) {
            return found->second;
        }
        return lowered.emplace(s, TextUtils::ToLower(s)).first->second;
    }

    std::vector<SearchResult> BuildSearchResults(const std::string& query_lower)
    {
        std::vector<SearchResult> results;
        for (const auto& section : ToolboxModule::GetSettingsCallbacks() | std::views::keys) {
            const auto score = MatchScore(CachedToLower(section), query_lower);
            if (score >= 0) {
                results.push_back({.nav_section = section, .score = score});
            }
        }
        for (const auto& e : SettingsRegistry::GetEntries()) {
            if (!e.in_settings_window) {
                continue; // Drawn by the module's own UI; navigating here would land on nothing
            }
            auto best = MatchScore(CachedToLower(e.label), query_lower);
            for (const auto& text : {e.section, e.description}) {
                if (text.empty()) {
                    continue;
                }
                const auto score = MatchScore(CachedToLower(text), query_lower);
                if (score >= 0 && (best < 0 || score < best)) {
                    best = score;
                }
            }
            if (best < 0) {
                continue;
            }
            if (const auto nav_section = NavSectionForModule(e.module); !nav_section.empty()) {
                results.push_back({.nav_section = nav_section, .label = e.label, .score = best});
            }
        }
        for (const auto& [section, label] : sub_sections) {
            const auto score = MatchScore(CachedToLower(label), query_lower);
            if (score >= 0) {
                results.push_back({.nav_section = section, .label = label, .score = score});
            }
        }
        // The "Enable the following features" checkboxes; labels match the checkbox text so locate works
        const auto* toggles_section = ToolboxSettings::Instance().SettingsName();
        for (const auto& [name, description] : ToolboxSettings::GetOptionalModuleToggles()) {
            auto best = MatchScore(CachedToLower(name), query_lower);
            if (*description) {
                const auto score = MatchScore(CachedToLower(description), query_lower);
                if (score >= 0 && (best < 0 || score < best)) {
                    best = score;
                }
            }
            if (best >= 0) {
                results.push_back({.nav_section = toggles_section, .label = name, .score = best});
            }
        }
        std::ranges::sort(results, [](const SearchResult& a, const SearchResult& b) {
            return std::tie(a.score, a.nav_section, a.label) < std::tie(b.score, b.nav_section, b.label);
        });
        constexpr size_t max_results = 50;
        if (results.size() > max_results) {
            results.resize(max_results);
        }
        const auto& icons = ToolboxModule::GetSettingsIcons();
        for (size_t i = 0; i < results.size(); i++) {
            auto& result = results[i];
            const char* icon = nullptr;
            if (const auto it = icons.find(result.nav_section); it != icons.end()) {
                icon = it->second;
            }
            result.row_label = result.label.empty()
                                   ? std::format("{}  {}##result_{}", icon ? icon : " ", result.nav_section, i)
                                   : std::format("{}  {} > {}##result_{}", icon ? icon : " ", result.nav_section, result.label, i);
        }
        return results;
    }

    void DrawSearchResults(const bool activate_selected)
    {
        static int selected_index = 0;
        static std::string last_query;
        static std::vector<SearchResult> results;
        if (last_query != search_buf) {
            last_query = search_buf;
            selected_index = 0;
            results = BuildSearchResults(TextUtils::ToLower(search_buf));
        }
        if (results.empty()) {
            ImGui::TextDisabled("No settings match '%s'", search_buf);
            return;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
            selected_index++;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
            selected_index--;
        }
        selected_index = std::clamp(selected_index, 0, static_cast<int>(results.size()) - 1);

        const SearchResult* activated = nullptr;
        if (ImGui::BeginChild("##settings_search_results")) {
            for (size_t i = 0; i < results.size(); i++) {
                const auto& result = results[i];
                const bool is_selected = static_cast<int>(i) == selected_index;
                if (ImGui::Selectable(result.row_label.c_str(), is_selected) || (is_selected && activate_selected)) {
                    activated = &result;
                }
            }
        }
        ImGui::EndChild();
        if (activated) {
            const auto section = activated->nav_section;
            const auto label = activated->label;
            search_buf[0] = 0;
            last_query.clear();
            SettingsWindow::Instance().NavigateToSection(section.c_str(), !label.empty());
            if (!label.empty()) {
                locate.Arm(label);
            }
        }
    }
} // namespace

void SettingsWindow::NavigateToSection(const char* section, const bool expand_subsections)
{
    visible = true;
    pending_uncollapse = true;
    pending_navigate_to = section;
    pending_expand_subsections = expand_subsections;
}

void SettingsWindow::RegisterSubSection(const char* section, const char* label)
{
    const auto exists = std::ranges::any_of(sub_sections, [&](const auto& e) {
        return e.first == section && e.second == label;
    });
    if (!exists) {
        sub_sections.emplace_back(section, label);
    }
}

bool SettingsWindow::SubSectionHeader(const char* section, const char* label)
{
    auto& self = Instance();
    if (self.pending_expand_subsections && self.pending_navigate_to == section) {
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    }
    return ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_SpanAvailWidth);
}

void SettingsWindow::Initialize()
{
    ToolboxWindow::Initialize();
    SettingsRegistry::RegisterField(this, "hide_when_entering_explorable", &hide_when_entering_explorable);
    SettingsRegistry::RegisterField(this, "lite_ingame_tab_seen", &lite_ingame_tab_seen);
    imgui_test_engine_hook_callbacks.item_add = OnImGuiItemAdd;
    imgui_test_engine_hook_callbacks.item_info = OnImGuiItemInfo;
}

void SettingsWindow::Terminate()
{
    ToolboxWindow::Terminate();
    imgui_test_engine_hook_callbacks.item_add = nullptr;
    imgui_test_engine_hook_callbacks.item_info = nullptr;
    locate = {};
    if (const auto ctx = ImGui::GetCurrentContext()) {
        ctx->TestEngineHookItems = false;
    }
}

void SettingsWindow::DrawLite()
{
    const auto scale = ImGui::FontScale();
    const auto width = 640.f * scale;
    const auto& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({(io.DisplaySize.x - width) / 2.f, 60.f * scale}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({width, 0.f}, ImGuiCond_Always);
    Lite::PushPanelStyle();
    if (ImGui::Begin("Settings##lite", GetVisiblePtr(), GetWinFlags(ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse))) {
        Lite::BeginPanelFrame();
        const auto& style = ImGui::GetStyle();
        const auto square = ImGui::GetFrameHeight();
        const auto ghost = square - 4.f * scale;
        const auto content_width = ImGui::GetContentRegionAvail().x;
        Lite::DrawImage(Lite::Image("quickbar", "settings.png"), square);
        ImGui::SameLine(0.f, 6.f * scale);
        ImGui::AlignTextToFramePadding();
        Lite::GoldTitle("Réglages");
        ImGui::SameLine(style.WindowPadding.x + content_width - ghost);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (square - ghost) / 2.f);
        if (Lite::GhostSquareButton("##close", ICON_FA_TIMES, ghost)) {
            visible = false;
        }
        Lite::Tooltip("Fermer");
        Lite::GoldDivider();

        const auto tab_width = 170.f * scale;
        const auto tab_height = 36.f * scale;
        const auto body_top = ImGui::GetCursorScreenPos();
        const auto draw_list = ImGui::GetWindowDrawList();
        for (int i = 0; i < static_cast<int>(std::size(lite_tabs)); i++) {
            const auto pos = ImGui::GetCursorScreenPos();
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("##tab", {tab_width, tab_height})) {
                lite_tab = i;
            }
            const auto hovered = ImGui::IsItemHovered();
            ImGui::PopID();
            const auto active = lite_tab == i;
            const auto end = ImVec2(pos.x + tab_width, pos.y + tab_height);
            if (active) {
                draw_list->AddRectFilledMultiColor(pos, end, IM_COL32(184, 135, 62, 77), IM_COL32(184, 135, 62, 0), IM_COL32(184, 135, 62, 0), IM_COL32(184, 135, 62, 77));
                draw_list->AddRectFilled(pos, {pos.x + 2.f * scale, end.y}, IM_COL32(233, 205, 132, 255));
            }
            else if (hovered) {
                draw_list->AddRectFilled(pos, end, IM_COL32(255, 232, 180, 16));
            }
            draw_list->AddText({pos.x + 14.f * scale, pos.y + (tab_height - ImGui::GetTextLineHeight()) / 2.f}, active ? ImGui::GetColorU32(Lite::gold) : IM_COL32(241, 233, 216, 255), lite_tabs[i]);
            if (i == 4 && !lite_ingame_tab_seen) {
                constexpr auto badge = "NOUVEAU";
                const auto badge_size = ImGui::CalcTextSize(badge);
                const auto badge_scale = 0.75f;
                const auto pad = 5.f * scale;
                const auto badge_w = badge_size.x * badge_scale + 2.f * pad;
                const auto badge_h = badge_size.y * badge_scale + 4.f * scale;
                const ImVec2 badge_min = {end.x - badge_w - 10.f * scale, pos.y + (tab_height - badge_h) / 2.f};
                draw_list->AddRectFilled(badge_min, {badge_min.x + badge_w, badge_min.y + badge_h}, IM_COL32(184, 135, 62, 90), badge_h / 2.f);
                draw_list->AddRect(badge_min, {badge_min.x + badge_w, badge_min.y + badge_h}, IM_COL32(233, 205, 132, 200), badge_h / 2.f);
                draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize() * badge_scale, {badge_min.x + pad, badge_min.y + 2.f * scale}, IM_COL32(233, 205, 132, 255), badge);
            }
        }
        const auto tabs_bottom = ImGui::GetCursorScreenPos().y;

        const auto column_x = body_top.x + tab_width + 16.f * scale;
        ImGui::SetCursorScreenPos({column_x, body_top.y});
        ImGui::BeginGroup();
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.f * scale);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.66f, 0.5f, 0.25f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.f, 0.f, 0.f, 0.5f));
        ImGui::SetNextItemWidth(-1.f);
        ImGui::InputTextWithHint("##lite_search", ICON_FA_SEARCH "  Chercher un réglage", search_buf, sizeof(search_buf));
        const auto search_active = ImGui::IsItemActive();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);

        if (search_buf[0]) {
            const auto query = TextUtils::ToLower(search_buf);
            Lite::SectionLabel("RÉSULTATS");
            const auto row_height = 30.f * scale;
            int found = 0;
            for (const auto& setting : lite_settings) {
                if (!LiteSettingMatches(setting, query)) {
                    continue;
                }
                found++;
                const auto row = ImGui::GetCursorScreenPos();
                const auto row_width = ImGui::GetContentRegionAvail().x;
                ImGui::PushID(setting.label);
                const auto picked = ImGui::InvisibleButton("##result", {row_width, row_height});
                const auto row_hovered = ImGui::IsItemHovered();
                ImGui::PopID();
                if (row_hovered) {
                    draw_list->AddRectFilled(row, {row.x + row_width, row.y + row_height}, IM_COL32(255, 232, 180, 16), 4.f * scale);
                }
                const auto text_y = row.y + (row_height - ImGui::GetTextLineHeight()) / 2.f;
                draw_list->AddText({row.x + 6.f * scale, text_y}, row_hovered ? IM_COL32(255, 244, 220, 255) : IM_COL32(241, 233, 216, 255), setting.label);
                const auto tab_name = lite_tabs[setting.tab];
                const auto tab_name_width = ImGui::CalcTextSize(tab_name).x;
                draw_list->AddText({row.x + row_width - tab_name_width - 6.f * scale, text_y}, ImGui::GetColorU32(Lite::muted), tab_name);
                if (picked) {
                    lite_tab = setting.tab;
                    search_buf[0] = 0;
                }
            }
            if (!found) {
                ImGui::TextColored(Lite::muted, "Aucun réglage simplifié ne correspond.");
            }
            Lite::SectionLabel("PLUS DE RÉGLAGES");
            if (Lite::Chip("Chercher dans les réglages complets (en anglais)", false)) {
                show_full_settings = true;
                focus_full_search = true;
            }
        }
        else switch (lite_tab) {
            case 0:
                QuickBarWidget::Instance().DrawShortcutSettings();
                Lite::SectionLabel("AUTRES RACCOURCIS");
                if (Lite::Chip("Tous les raccourcis de la Toolbox", false)) {
                    HotkeysWindow::Instance().visible = true;
                }
                break;
            case 1:
                LiteHeroes::Instance().DrawSettings();
                break;
            case 2:
                ChatFilter::Instance().DrawLiteSettings();
                break;
            case 3:
                Minimap::Instance().DrawLiteSettings();
                break;
            case 4:
                lite_ingame_tab_seen = true;
                Minimap::Instance().DrawLiteTrailSettings();
                VanquishWidget::DrawLiteBeamSettings();
                LootBeaconsModule::DrawLiteSettings();
                LiteEffectTimers::DrawLiteSettings();
                break;
            case 5: {
                Lite::SectionLabel("AFFICHER ET ÉPINGLER");
                const std::tuple<ToolboxUIElement*, const char*, const char*> widgets[] = {
                    {&QuickBarWidget::Instance(), "Barre rapide", nullptr},
                    {&TodayWidget::Instance(), "Aujourd'hui", "Zaishen et Nicholas"},
                    {&PartyDamage::Instance(), "Dégâts du groupe", "Pourcentage et trait doré à côté du groupe"},
                    {&VanquishWidget::Instance(), "Suivi de Vanquish", nullptr},
                    {&TitleTrackerWidget::Instance(), "Titre de la zone", nullptr},
                    {&TimerWidget::Instance(), "Chrono", nullptr},
                    {&SkillbarWidget::Instance(), "Rechargement des compétences", "Cadran doré et temps restant sur ta barre"},
                    {&Minimap::Instance(), "Minicarte", "Remplace la boussole du jeu"},
                    {&LitePconsWidget::Instance(), "Barre de pcons", nullptr},
                };
                const auto lock_button = 22.f * scale;
                for (const auto& [element, label, help] : widgets) {
                    ImGui::PushID(label);
                    const auto row = ImGui::GetCursorScreenPos();
                    const auto row_width = ImGui::GetContentRegionAvail().x;
                    Lite::SwitchRow(label, &element->visible, help, row_width - lock_button - 10.f * scale);
                    const auto row_bottom = ImGui::GetCursorScreenPos().y;
                    const auto locked = element->lock_move;
                    ImGui::SetCursorScreenPos({row.x + row_width - lock_button, row.y + (row_bottom - style.ItemSpacing.y - row.y - lock_button) / 2.f});
                    if (Lite::PinButton("##pin", locked, lock_button)) {
                        element->lock_move = element->lock_size = !locked;
                    }
                    Lite::Tooltip(locked ? "Désépingler" : "Épingler");
                    ImGui::SetCursorScreenPos({row.x, row_bottom});
                    if (element == &QuickBarWidget::Instance() && element->visible) {
                        QuickBarWidget::Instance().DrawIconSettings();
                    }
                    ImGui::PopID();
                }
                break;
            }
            case 6:
                LitePconsWidget::Instance().DrawLiteSettings();
                break;
            case 7:
                ItemTooltipModule::Instance().DrawLiteSettings();
                InventoryManager::DrawLiteTraderSettings();
                break;
            case 8:
                Lite::SectionLabel("CONFORT ET PERFORMANCES");
                ToolboxSettings::LiteModuleSwitch(MouseFix::Instance(), "Corriger la caméra et la souris", "Corrige un bug de caméra quand tu regardes autour de toi");
                ToolboxSettings::LiteModuleSwitch(FpsFix::Instance(), "Débloquer les images par seconde", "Lève la limite de 90 images/s");
                ToolboxSettings::LiteModuleSwitch(CodeOptimiserModule::Instance(), "Optimiser le jeu", "Accélère certaines fonctions internes de Guild Wars");
                ToolboxSettings::LiteModuleSwitch(KeyboardLanguageFix::Instance(), "Bloquer le clavier anglais", "Empêche le jeu d'ajouter le clavier en-US à Windows");
                Lite::SectionLabel("NOTIFICATIONS ET QUÊTES");
                ToolboxSettings::LiteModuleSwitch(ToastNotifications::Instance(), "Notifications Windows", "Quand le jeu est en arrière-plan");
                ToolboxSettings::LiteModuleSwitch(QuestModule::Instance(), "Améliorations du journal de quêtes");
                ImGui::TextColored(Lite::muted, "Certains changements demandent de relancer la Toolbox.");
                Lite::SectionLabel("TOOLBOX");
                Updater::DrawLiteTestSwitch();
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(Lite::muted, "Version %s %s", GWTOOLBOXDLL_VERSION, GWTOOLBOXDLL_VERSION_BETA);
                ImGui::SameLine();
                if (Lite::Chip("Ouvrir les réglages complets", false)) {
                    show_full_settings = true;
                }
                if (Lite::Chip(ICON_FA_SYNC_ALT "  Redémarrer la Toolbox", false)) {
                    GWToolbox::SignalRestart();
                }
                ImGui::SameLine();
                if (Lite::Chip(ICON_FA_POWER_OFF "  Quitter la Toolbox", false)) {
                    ImGui::OpenPopup("##quit_toolbox");
                }
                ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.04f, 0.03f, 0.02f, 0.96f));
                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.91f, 0.8f, 0.52f, 0.45f));
                if (ImGui::BeginPopup("##quit_toolbox")) {
                    ImGui::TextUnformatted("Quitter la Toolbox ?");
                    ImGui::TextColored(Lite::muted, "Jusqu'au prochain lancement.");
                    Lite::PushActionButtonStyle();
                    if (ImGui::Button("Quitter") || ImGui::IsItemClicked()) {
                        GW::GameThread::Enqueue([] { GWToolbox::SignalTerminate(); });
                        ImGui::CloseCurrentPopup();
                    }
                    Lite::PopActionButtonStyle();
                    ImGui::SameLine();
                    if (Lite::Chip("Annuler", false)) {
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::EndPopup();
                }
                ImGui::PopStyleColor(2);
                break;
            default:
                lite_tab = 0;
                break;
        }
        ImGui::Dummy({0.f, 4.f * scale});
        ImGui::EndGroup();
        const auto body_bottom = std::max(tabs_bottom, ImGui::GetItemRectMax().y);
        draw_list->AddLine({column_x - 8.f * scale, body_top.y}, {column_x - 8.f * scale, body_bottom}, IM_COL32(168, 128, 63, 77));
        ImGui::SetCursorScreenPos({body_top.x, body_bottom});
        ImGui::Dummy({0.f, 0.f});
        if (search_active && search_buf[0] && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            search_buf[0] = 0;
        }
        else if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape) && !ImGui::GetIO().WantTextInput) {
            visible = false;
        }
        Lite::EndVeilFrame({{0.f, 204}, {1.f, 204}});
    }
    ImGui::End();
    Lite::PopPanelStyle();
}

void SettingsWindow::Draw(IDirect3DDevice9*)
{
    static auto last_instance_type = GW::Constants::InstanceType::Loading;
    const GW::Constants::InstanceType instance_type = GW::Map::GetInstanceType();

    if (instance_type != last_instance_type) {
        if (hide_when_entering_explorable && instance_type == GW::Constants::InstanceType::Explorable) {
            visible = false;
        }
        last_instance_type = instance_type;
    }

    if (!visible) {
        show_full_settings = false;
        if (locate.HooksNeeded()) {
            locate = {};
            if (const auto ctx = ImGui::GetCurrentContext()) {
                ctx->TestEngineHookItems = false;
            }
        }
        return;
    }
    if (!show_full_settings) {
        DrawLite();
        return;
    }
    if (pending_uncollapse) {
        ImGui::SetNextWindowCollapsed(false, ImGuiCond_Always);
        pending_uncollapse = false;
    }
    // Frame-start value: a navigate set mid-draw (by a button drawn after its target) must survive to next frame.
    const bool had_pending_navigate = !pending_navigate_to.empty();
    ImGui::SetNextWindowCenter(ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(768, 768), ImGuiCond_FirstUseEver);
    if (focus_full_search) {
        ImGui::SetNextWindowFocus();
    }
    if (ImGui::Begin(Name(), GetVisiblePtr(), GetWinFlags())) {
        if (ImGui::Button(ICON_FA_ARROW_LEFT "  Réglages simplifiés")) {
            show_full_settings = false;
            search_buf[0] = 0;
        }
        drawn_settings.clear();
        ImGui::SetNextItemWidth(-1.f);
        if (focus_full_search) {
            ImGui::SetKeyboardFocusHere();
            focus_full_search = false;
        }
        const bool enter_pressed = ImGui::InputTextWithHint("##settings_search", ICON_FA_SEARCH "  Search settings...", search_buf, sizeof(search_buf), ImGuiInputTextFlags_EnterReturnsTrue);
        if (search_buf[0] && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            search_buf[0] = 0;
        }
        if (search_buf[0]) {
            DrawSearchResults(enter_pressed);
            ImGui::End();
            UpdateLocate();
            // pending_navigate_to deliberately kept: a result activated this frame is consumed next frame
            return;
        }
        const ImColor sCol(102, 187, 238, 255);
        ImGui::PushTextWrapPos();
        ImGui::Text("GWToolbox++");
        ImGui::SameLine(0, 0);
        ImGui::TextColored(sCol, " v%s ", GWTOOLBOXDLL_VERSION);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Go to %s", GWTOOLBOX_WEBSITE);
        }
        if (ImGui::IsItemClicked()) {
            ShellExecute(nullptr, "open", GWTOOLBOX_WEBSITE, nullptr, nullptr, SW_SHOWNORMAL);
        }
        if constexpr (!std::string_view(GWTOOLBOXDLL_VERSION_BETA).empty()) {
            ImGui::SameLine();
            ImGui::Text("- %s", GWTOOLBOXDLL_VERSION_BETA);
        }
        else {
            const std::string server_version = Updater::GetServerVersion();
            if (!server_version.empty()) {
                if (server_version == GWTOOLBOXDLL_VERSION) {
                    ImGui::SameLine();
                    ImGui::Text("(Up to date)");
                }
                else {
                    ImGui::Text("Version %s is available!", server_version.c_str());
                }
            }
        }
#ifdef _DEBUG
        ImGui::SameLine();
        ImGui::Text("(Debug)");
#endif
#ifdef __clang__
        ImGui::SameLine();
        ImGui::Text("(Clang)");
#endif
        const float w = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
        if (ImGui::Button("Open current settings folder", ImVec2(w, 0))) {
            ShellExecuteW(nullptr, L"open", Resources::GetSettingsFolderPath().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
        ImGui::SameLine();
        if (ImGui::Button("Open GWToolbox++ Website", ImVec2(w, 0))) {
            ShellExecuteA(nullptr, "open", GWTOOLBOX_WEBSITE, nullptr, nullptr, SW_SHOWNORMAL);
        }
        ImGui::Checkbox("Hide Settings when entering explorable area", &hide_when_entering_explorable);
        ImGui::CheckboxWithHelp("Send anonymous gameplay stats", &ToolboxSettings::send_anonymous_gameplay_info, "Some features of toolbox allow you to contribute to the community\nby sending in-game data to remote websites.\
        \n\nFeatures that use this info:\
        \n\t- Sending outpost party information to https://party.gwtoolbox.com\
        \n\t- Sending purchase analytics to https://gwmarket.net when whispering a seller/buyer from the Market Browser");
        ImGui::Text("General:");

        if (ImGui::CollapsingHeader("Help")) {
            if (ImGui::TreeNodeEx("General Interface", ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_SpanAvailWidth)) {
                ImGui::Bullet();
                ImGui::Text("Double-click on the title bar to collapse a window.");
                ImGui::Bullet();
                ImGui::Text("Click and drag on the lower right corner to resize a window.");
                ImGui::Bullet();
                ImGui::Text("Click and drag on any empty space to move a window.");
                ImGui::Bullet();
                ImGui::Text("Mouse Wheel to scroll.");
                if (ImGui::GetIO().FontAllowUserScaling) {
                    ImGui::Bullet();
                    ImGui::Text("CTRL+Mouse Wheel to zoom window contents.");
                }
                ImGui::Bullet();
                ImGui::Text("TAB or SHIFT+TAB to cycle through keyboard editable fields.");
                ImGui::Bullet();
                ImGui::Text("CTRL+Click or Double Click on a slider or drag box to input text.");
                ImGui::Bullet();
                ImGui::Text(
                    "While editing text:\n"
                    "- Hold SHIFT or use mouse to select text\n"
                    "- CTRL+Left/Right to word jump\n"
                    "- CTRL+A or double-click to select all\n"
                    "- CTRL+X,CTRL+C,CTRL+V clipboard\n"
                    "- CTRL+Z,CTRL+Y undo/redo\n"
                    "- ESCAPE to revert\n"
                    "- You can apply arithmetic operators +,*,/ on numerical values. Use +- to subtract.\n"
                );
                ImGui::TreePop();
            }
            if (ImGui::TreeNodeEx("Opening and closing windows", ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_SpanAvailWidth)) {
                ImGui::Text("There are several ways to open and close toolbox windows and widgets:");
                ImGui::Bullet();
                ImGui::Text("Buttons in the main window.");
                ImGui::Bullet();
                ImGui::Text("Checkboxes in the Info window.");
                ImGui::Bullet();
                ImGui::Text("Checkboxes on the right of each setting header below.");
                ImGui::Bullet();
                ImGui::Text("Chat command '/hide <name>' to hide a window or widget.");
                ImGui::Bullet();
                ImGui::Text("Chat command '/show <name>' to show a window or widget.");
                ImGui::Bullet();
                ImGui::Text("Chat command '/tb <name>' to toggle a window or widget.");
                ImGui::Indent();
                ImGui::Text("In the commands above, <name> is the title of the window as shown in the title bar. For example, try '/hide settings' and '/show settings'.");
                ImGui::Text("Note: the names of the widgets without a visible title bar are the same as in the setting headers below.");
                ImGui::Unindent();
                ImGui::Bullet();
                ImGui::Text("Send Chat hotkey to enter one of the commands above.");
                ImGui::TreePop();
            }
            for (const auto module : GWToolbox::GetAllModules()) {
                module->DrawHelp();
            }
        }

        const auto& settings_sections = GetSettingsCallbacks();

        DrawSettingsSection(ToolboxTheme::Instance().SettingsName());
        DrawSettingsSection(ToolboxSettings::Instance().SettingsName());

        // Section names only change when a module is toggled or (un)registers settings content, not per frame.
        struct CachedSections {
            std::vector<ToolboxModule*> source;
            std::vector<std::string> sections;
        };
        static CachedSections modules, windows, widgets;
        static uint32_t cached_callbacks_revision = static_cast<uint32_t>(-1);

        const auto callbacks_revision = ToolboxModule::GetSettingsCallbacksRevision();
        const bool callbacks_changed = cached_callbacks_revision != callbacks_revision;
        cached_callbacks_revision = callbacks_revision;

        const auto sync_sections = [&](CachedSections& cache, const auto& src) {
            if (!callbacks_changed && std::ranges::equal(cache.source, src)) {
                return;
            }
            cache.source.assign(src.begin(), src.end());
            std::vector<ToolboxModule*> sorted(cache.source);
            std::ranges::sort(sorted, [](const ToolboxModule* a, const ToolboxModule* b) {
                return strcmp(a->Name(), b->Name()) < 0;
            });

            cache.sections.clear();
            for (const auto m : sorted) {
                if (!m->HasSettings()) {
                    continue;
                }
                for (const auto& [section, cb] : settings_sections) {
                    for (const auto& cbs : cb) {
                        if (cbs.module == m) {
                            cache.sections.push_back(section);
                            break;
                        }
                    }
                }
                cache.sections.emplace_back(m->SettingsName());
            }
            std::ranges::sort(cache.sections);
        };
        const auto draw_sections = [&](const CachedSections& cache) {
            for (const auto& s : cache.sections) {
                DrawSettingsSection(s.c_str());
            }
        };

        sync_sections(modules, GWToolbox::GetModules());
        draw_sections(modules);

        sync_sections(windows, GWToolbox::GetWindows());
        if (!windows.source.empty()) {
            ImGui::Text("Windows:");
        }
        draw_sections(windows);

        sync_sections(widgets, GWToolbox::GetWidgets());
        if (!widgets.source.empty()) {
            ImGui::Text("Widgets:");
        }
        draw_sections(widgets);

        if (ImGui::Button("Save Now", ImVec2(w, 0))) {
            GWToolbox::SaveSettings();
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Toolbox normally saves settings on exit.\nClick to save to disk now.");
        }
        ImGui::SameLine();
        if (ImGui::Button("Load Now", ImVec2(w, 0))) {
            GWToolbox::LoadSettings();
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Toolbox normally loads settings on launch.\nClick to re-load from disk now.");
        }
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
    UpdateLocate();
    // Clear only targets present at frame start (consumed or stale); keep a mid-draw set for next frame.
    if (had_pending_navigate) {
        pending_navigate_to.clear();
        pending_expand_subsections = false;
    }
}

bool SettingsWindow::DrawSettingsSection(const char* section)
{
    if (strcmp(section, "") == 0) {
        return true;
    }
    const auto& callbacks = GetSettingsCallbacks();
    const auto& icons = GetSettingsIcons();

    const auto& settings_section = callbacks.find(section);
    if (settings_section == callbacks.end()) {
        return false;
    }
    if (drawn_settings.contains(section)) {
        return true; // Already drawn
    }
    drawn_settings[section] = true;

    const char* icon = nullptr;
    if (const auto it = icons.find(section); it != icons.end()) {
        icon = it->second;
    }
    const auto text_height = ImGui::GetTextLineHeightWithSpacing();
    const auto pos = ImGui::GetCursorScreenPos();
    const auto padding = ImGui::GetStyle().FramePadding;
    float header_text_offset_x = text_height + padding.x * 3;
    const bool should_navigate = !pending_navigate_to.empty() && pending_navigate_to == section;
    if (should_navigate) {
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    }
    else if (!pending_navigate_to.empty()) {
        ImGui::SetNextItemOpen(false, ImGuiCond_Always);
    }
    ImGui::PushID(section);
    const bool is_showing = ImGui::CollapsingHeader("", ImGuiTreeNodeFlags_AllowOverlap);
    ImGui::SameLine(header_text_offset_x);
    if (icon) {
        ImGui::TextUnformatted(icon);
        ImGui::SameLine(header_text_offset_x += text_height + padding.x);
    }
    ImGui::TextUnformatted(section);
    if (should_navigate) {
        ImGui::SetScrollHereY(0.0f);
    }

    size_t i = 0;
    if (is_showing) ImGui::Indent();
    for (const auto& setting_callback : settings_section->second) {
        // if (i && is_showing) ImGui::Separator();
        ImGui::PushID(i);
        setting_callback.callback(settings_section->first, is_showing);
        i++;
        ImGui::PopID();
    }
    if (is_showing) ImGui::Unindent();
    ImGui::PopID();
    return true;
}
