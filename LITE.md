# GWToolbox Lite — dossier de projet

Fork personnel de GWToolbox++ pour Maxime (compte GitHub `MLDesign-Max`), joueur francophone de Guild Wars 1.
Ce document permet de reprendre le projet dans une nouvelle conversation. Le tenir à jour à la fin de chaque étape.

## 1. Décisions validées

- **But** : garder seulement ce que Maxime utilise, avec une interface plus belle et mieux rangée que GWToolbox.
- **Forme** : des **petits widgets en overlay**, posés dans les zones libres de l'interface du jeu (pas un grand panneau central). Les outils ponctuels (Voyager, Réglages…) s'ouvrent par raccourci ou bouton, puis se referment.
- **Style** : **« Fidèle à Guild Wars »**, choisi parmi 4 styles comparés : fonds bruns sombres, cadres bronze, titres dorés, boutons d'action rouges, barres rouges et dorées, ombre sous le texte.
- **Langue** : interface en français. Les noms de lieux, de quêtes et d'objets viennent du jeu, donc dans la langue du client.
- **Méthode** : **maquette d'abord, code ensuite.** Ne rien implémenter qui n'a pas été validé sur une maquette.
- **Limites** : pas d'automatisation de gameplay, seulement des fonctions déjà présentes dans GWToolbox (risque de sanction ArenaNet).
- **Rythme** : une conversation par grosse étape du plan (section 6).

## 2. Liens

- Fork : https://github.com/MLDesign-Max/GWToolboxpp (branche `master`)
- Compilations : https://github.com/MLDesign-Max/GWToolboxpp/actions
- Versions : https://github.com/MLDesign-Max/GWToolboxpp/releases
- Maquette de référence (canevas Claude Design) : https://claude.ai/artifact/K4EQQspCFQGnf6JBPCsi8w
  - Ligne « Fidèle à Guild Wars » : widgets, Voyager, Nicholas détaillé, Changer de personnage, Armurerie, Réglages (raccourcis, chat, minicarte, widgets), Semaine, Coffre, Vanquish.
  - Les autres lignes (Moderne, Hybride, Carnet) sont des styles écartés, gardés pour mémoire.
- Projet d'origine : https://github.com/gwdevhub/GWToolboxpp

## 3. État actuel (version 8.34.6, 9 décembre 2026)

Testé en jeu par Maxime :
- Seuls ses modules sont chargés : Travel, Daily Quests, Reroll, Armory, Hotkeys, Info, Chat Filter, Minimap et cercles de portée, Timer, Party Damage, Vanquish, Account Inventory, Item Drops, Toasts, correctifs souris/clavier/FPS, Login.
- Thème Guild Wars appliqué à toutes les fenêtres (fond brun, bordure bronze, boutons bruns).
- **Barre rapide** (haut gauche) : coffre (ouvrir/fermer), Voyager, Aujourd'hui, Armurerie, Changer de personnage, Réglages. Bouton rouge si la fenêtre est ouverte.
- **Widget Aujourd'hui** : pièce Zaishen, 4 Zaishen du jour (prendre la quête / y aller), Nicholas de la semaine (icône, zone, stock, Farmer). Repliable, masquable, déplaçable.
- Icônes : fonctionnent (objets de Nicholas et pièce Zaishen).

Retours de Maxime encore ouverts :
- Le **cadre du widget paraît sans bordure** par rapport à la maquette : renforcer le cadre bronze (à vérifier sur capture).
- Le bouton **« Semaines »** (popup des semaines suivantes de Nicholas) n'a pas été validé en maquette et son utilité n'est pas claire. À redessiner (peut-être sur une seule ligne) ou à retirer.
- Maxime a cru voir une mise à jour de la Toolbox officielle. Le 9 décembre, le dépôt officiel était toujours en 8.34, la base de notre fork. Si un message de mise à jour apparaît, demander une capture.

## 4. Fonctionnement technique

### Compiler et publier
- Chaque push sur `master` qui touche du code lance le workflow **CMake** (environ 7 à 10 minutes). Il compile puis publie une release si le tag n'existe pas encore.
- **Numéro de version** : `GWTOOLBOXDLL_VERSION` dans `CMakeLists.txt`, au format `8.34.N`, avec `GWTOOLBOXDLL_VERSION_BETA ""`. Le tag est `8.34.N_Release`. **Incrémenter N à chaque publication.** Le vérificateur de mises à jour ne reconnaît que `_Release` et `_Beta`.
- **Ne jamais modifier un fichier `.github/workflows/*` pendant qu'une compilation tourne.** GitHub refuse alors de créer le tag, car il contiendrait un changement de workflow.
- Le workflow **CMake (clang-cl)** et le déploiement du site sont désactivés sur le fork (`if: github.repository_owner == 'gwdevhub'`).
- Journaux d'une compilation : `curl -sL https://api.github.com/repos/MLDesign-Max/GWToolboxpp/actions/jobs/<job_id>/logs` (fonctionne depuis la session Claude une fois le dépôt attaché avec `add_repo`).
- Pas de compilation possible dans l'environnement Claude (pas de SDK Windows) : tout passe par GitHub Actions.

### Tester (côté Maxime)
1. Fermer la Toolbox en jeu (croix de la fenêtre « Toolbox »).
2. Télécharger `GWToolboxdll.dll` de la dernière release et le mettre dans `Bureau\GWToolboxLite` (avec `GWToolbox.exe`).
3. Dans ce dossier, clic droit, *Ouvrir dans le Terminal*, puis `.\GWToolbox.exe /localdll`.
4. Après un changement du thème par défaut : Settings, Theme, **Restore Default** (sinon `Theme.json` garde l'ancien).

Notes sur sa machine :
- Guild Wars est lancé via GWMultiLaunch, avec 2 installations (dont `Z:\Games\Gw1 Copy\Gw.exe`) pour 2 comptes.
- `-image` a été lancé sur l'installation Z. Reste à le faire sur la deuxième installation.
- Ses anciens réglages GWToolbox sont dans `Documents\GWToolboxpp_ancien`.

### Où est le code
- `GWToolboxdll/Modules/ToolboxSettings.cpp` : `IsLiteAllowed`, la liste blanche des modules chargés. Ajouter ici tout nouveau module ou widget, en plus de `optional_modules`.
- `GWToolboxdll/Modules/ToolboxTheme.cpp` : `DefaultTheme()`, les couleurs du thème Guild Wars. Les couleurs sont en `0xAARRGGBB` (`IMGUI_USE_BGRA_PACKED_COLOR`).
- `GWToolboxdll/GWToolbox.cpp` : bordure bronze d'1 px poussée pour les fenêtres (`IsWindow()`), pas pour les widgets.
- `GWToolboxdll/Widgets/LiteWidgets.h/.cpp` : `QuickBarWidget` et `TodayWidget`, avec les styles partagés (`PushPanelStyle`, `PushActionButtonStyle`).
- `resources/lite/items/<clé>.png` : 137 icônes des objets de Nicholas, plus `goldzaishencoin.png`. Clé = nom anglais en minuscules, lettres seulement, sans le `s` final (`ItemImageKey`). Les icônes sont téléchargées depuis `raw.githubusercontent.com/MLDesign-Max/GWToolboxpp/master/...`, parce que la recherche d'images sur le wiki échoue depuis le jeu.
- API utile : `DailyQuests::GetZaishenMission/Bounty/Combat/Vanquish/GetNicholasTheTraveller(time)`, `QuestData::GetQuestName/GetMapName/GetQuestGiverOutpost/map_id`, `NicholasCycleData::GetCollectedQuantity`, `TravelWindow::Instance().Travel(map, district)` et `TravelNearest(map)`.
- Règles du dépôt (`AGENTS.md`) : pas de commentaires dans le code (sauf un « pourquoi » d'une ou deux lignes), `auto`, pas de petite fonction utilisée une seule fois, casse exacte des chemins.

### Récupérer les mises à jour officielles
Le fork garde le code des modules retirés : le diff avec l'original reste petit (`ToolboxSettings`, `ToolboxTheme`, `GWToolbox.cpp`, `Updater`/`Download` (URL des releases), `CMakeLists.txt`, workflows, `Widgets/LiteWidgets.*`, `resources/lite`).
Pour intégrer une nouvelle version officielle : ajouter `gwdevhub/GWToolboxpp` comme remote `upstream`, faire `git fetch upstream master` (avec une profondeur limitée), fusionner dans `master`, résoudre les conflits dans les fichiers ci-dessus, incrémenter la version, pousser.

## 5. Données utiles
- Les Zaishen changent chaque jour à 16 h UTC (17 h à Paris), et Nicholas le lundi à la même heure.
- Les noms viennent du jeu, en français : « Passage de Borlis », « Fioles de verre trempé », « Chutes du Deuil »…

## 6. Plan (une conversation par étape)

Pour chaque étape : 1) maquette ou ajustement sur le canevas, validée par Maxime ; 2) code ; 3) release ; 4) test en jeu ; 5) mise à jour de ce document.

1. **Finitions des widgets existants**
   - Cadre bronze plus visible (épaisseur, dégradé du fond, coins), d'après une capture comparée à la maquette.
   - Bouton « Semaines » : maquette d'une version sur une ligne, ou suppression.
   - Titres dorés : choisir une police libre à distribuer (type Cinzel) et l'intégrer au chargeur de polices, ou garder la police actuelle.
   - Infobulles et positions par défaut.
2. **Voyager façon recherche** (Ctrl+T) : champ de recherche, suggestions du jour (zone de Nicholas, avant-postes des Zaishen), favoris, choix du district (Europe · Français par défaut). Remplace la grille de boutons actuelle.
3. **Changer de personnage** : menu déroulant sous la barre rapide (icône de profession, nom, lieu). S'appuie sur `RerollWindow`.
4. **Nicholas détaillé** : fiche avec portrait, image de la zone, objet, Farmer, semaines suivantes. Maquette existante à revalider, en lien avec la décision sur « Semaines ».
5. **En jeu** : suivi de Vanquish (tués/restants, chrono) sous la cible, et alerte quand on ramasse un objet de Nicholas. S'appuie sur `VanquishWidget` et `ItemDrops`.
6. **Coffre** : recherche, et « prêt pour Nicholas » (stock comparé à la demande). S'appuie sur `AccountInventoryWindow`.
7. **Armurerie** restylée (aperçu sur le personnage en jeu, pas sur une image).
8. **Réglages regroupés** : une fenêtre avec onglets Raccourcis, Filtre du chat, Minicarte, Widgets.
9. **La semaine** : vue calendrier des Zaishen et du bonus hebdomadaire (optionnelle, à confirmer).
10. **Entretien** : intégrer les mises à jour officielles, `-image` sur la deuxième installation, nettoyage.

## 7. Message pour démarrer une nouvelle conversation

> On continue mon projet GWToolbox Lite. Attache le dépôt `MLDesign-Max/GWToolboxpp` et lis `LITE.md` à la racine : il contient les décisions, l'état, le fonctionnement technique et le plan. On attaque l'étape N du plan. Commence par la maquette (canevas https://claude.ai/artifact/K4EQQspCFQGnf6JBPCsi8w, ligne « Fidèle à Guild Wars ») et attends ma validation avant de coder.
