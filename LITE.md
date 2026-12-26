# GWToolbox Lite — dossier de projet

Fork personnel de GWToolbox++ pour Maxime (compte GitHub `MLDesign-Max`), joueur francophone de Guild Wars 1.
Ce document permet de reprendre le projet dans une nouvelle conversation. Le tenir à jour à la fin de chaque étape.

## 1. Décisions validées

- **But** : garder seulement ce que Maxime utilise, avec une interface plus belle et mieux rangée que GWToolbox.
- **Forme** : des **petits widgets en overlay**, posés dans les zones libres de l'interface du jeu (pas un grand panneau central). Les outils ponctuels (Voyager, Réglages…) s'ouvrent par raccourci ou bouton, puis se referment.
- **Style** : **« Fidèle à Guild Wars »**, choisi parmi 4 styles comparés : fonds bruns sombres, cadres bronze, titres dorés, boutons d'action rouges, barres rouges et dorées, ombre sous le texte.
- **Langue** : interface en français. Les noms de lieux, de quêtes et d'objets viennent du jeu, donc dans la langue du client.
- **Sans cadre** (validé le 10 décembre) : plus de cadre bronze sur les widgets. Fond `rgba(10,8,6)` à **80 %**, coins arrondis de **8 px**, bords fondus à 40 % (Aujourd'hui, gauche et droite) ou 20 % (alerte, gauche). Voyager : barre et bloc pleins à 80 %. Barre rapide : fond à 40 %.
- **Barre rapide** : icônes de Maxime en 24 px (coffre Xunlai, portail asura pour Voyager, pièce Zaishen pour Aujourd'hui, casque pour l'Armurerie, sac pour les Réglages), 8 px d'écart, filets dorés autour du choix du personnage. Survol : icône éclaircie de 20 % sans halo. Fenêtre ouverte : trait doré sous l'icône. Fichiers dans `resources/lite/quickbar/`.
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

## 3. État actuel (version 8.34.18, 11 décembre 2026)

Testé en jeu par Maxime :
- Seuls ses modules sont chargés : Travel, Daily Quests, Reroll, Armory, Hotkeys, Info, Chat Filter, Minimap et cercles de portée, Timer, Party Damage, Vanquish, Account Inventory, Item Drops, Toasts, correctifs souris/clavier/FPS, Login.
- **Barre rapide** sans cadre avec les icônes de Maxime (8.34.14).
- **Aujourd'hui** sans cadre : 4 Zaishen avec boutons carrés façon jeu (drapeau brun = prendre la quête, flèche rouge = y aller), Nicholas (libellé, objet, zone et stock, Farmer), pastille « Ensuite » avec infobulle des 3 semaines suivantes. Replier et fermer en petits carrés gris.
- **Voyager** sans cadre : barre de recherche en haut au centre, suggestions du jour, favoris, résultats, district et région dans la barre.
- **Alerte Nicholas** quand on ramasse l'objet de la semaine (vérifie l'inventaire toutes les 500 ms), avec un trait doré qui se retire.
- **Dégâts** : style Lite (pourcentage à côté de la fenêtre du groupe, trait doré sous chaque barre de vie), case « Lite style » dans les réglages du widget.
- **Suivi de Vanquish** sans cadre.

Idées notées :
- Dégâts : la barre du meilleur joueur est toujours pleine (calcul relatif au meilleur). À revoir plus tard.
- Flou derrière les fonds : faisable (copie de l'image du jeu + shader), mis de côté.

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

Fait : finitions des widgets, Voyager façon recherche, Vanquish, alerte Nicholas, sans cadre, barre rapide.

Validé le 11 décembre (rangée y=6960 du canevas). 1 à 4 publiés en 8.34.15, 5 en 8.34.16 :
1. **Coffre** : le bouton ouvre seulement la fenêtre du coffre (déjà le cas en 8.34.14). Pas de panneau de recherche.
2. **Changer de personnage en cartes** : contour 1 px dessiné à l'intérieur, doré pour le perso actuel, image du lieu en fondu à droite (`TravelWindow::PlaceImage`, `Lite::FadedImage`). Un clic sur une carte joue le personnage.
3. **Prêt pour Nicholas** : compté sur les 5 cadeaux de la semaine (5 points dorés, `stock / quantité × 5`). « ✓ 5 / 5 » seulement quand les 5 sont couverts, sinon « manque N ». Même règle dans l'alerte. Le stock vient de l'inventaire et du coffre (`InventoryManager::CountItemsByName`).
4. **Armurerie** : une ligne par pièce (icône recolorée par le jeu, nom, 4 emplacements de teinture), palette des 12 teintures en popup, clic droit pour vider, « Même teinture partout », bandeau des armures (tenue complète d'un clic), « Revenir à mon armure ». Pas de « = résultat » : le jeu mélange les teintures lui-même.
5. **Réglages à gauche** : validé (Raccourcis, Filtre du chat, Minicarte sur 2 colonnes avec aperçu des cercles, Widgets avec cadenas, Avancé). Codé : `SettingsWindow::DrawLite`, raccourcis de la barre rapide (Ctrl+T Voyager, Ctrl+J Aujourd'hui, Ctrl+B coffre, Ctrl+R personnage, à changer dans l'onglet), `DrawLiteSettings` dans ChatFilter, Minimap et RangeRenderer. Une recherche ou « Ouvrir les réglages complets » bascule vers les réglages d'origine. Pas encore de curseurs Taille/Zoom pour la minicarte.

Validé le 11 décembre (rangée y=7830 du canevas), codé en 8.34.17 :
6. **Armurerie à onglets** : Armure, Armes (main principale et secondaire, grille avec recherche et filtres par type d'arme, « Retirer »), Costume (costume et couvre-chef). « Même teinture partout » ne touche que l'armure. Bouton « Revenir à mon équipement ».
7. **Minicarte ronde** : réglage « Style Lite » (activé par défaut) qui force la forme ronde, le terrain brun pierre, un anneau doré et les lettres N E S O, sans toucher aux couleurs enregistrées. La fenêtre reste carrée quand on l'agrandit, et un curseur Taille dans Réglages › Minicarte.
8. **Fenêtre Toolbox** : cachée une fois à la mise à jour (`lite_hidden_once`), rouverte par l'icône Toolbox en bout de barre rapide. Sa croix la cache au lieu de quitter. « Quitter la Toolbox » est dans Réglages › Avancé, avec confirmation. `/tb` reste.
9. **8.34.18** : la fenêtre Toolbox prend le design Lite de la maquette A (`QuickBarWidget::DrawToolboxMenu` : icônes, noms en français, raccourcis, ligne dorée pour ce qui est ouvert ; case « Lite menu » dans les réglages complets pour l'ancienne liste). Traits dorés en bas à droite de la minicarte pour l'agrandir (visibles seulement si son cadenas est ouvert).

10. **8.34.26, héros et pcons** : anneau de bulles autour de la minicarte (`Widgets/LiteHeroes.cpp` : cinq points pour les formations, un drapeau pour tout le groupe, une bulle par héros, ✕ tout enlever ; clic puis clic sur la minicarte, clic droit pour enlever). Formations : une touche pose les 7 drapeaux une seule fois, par rapport à la direction du joueur (ou la cible), rappuyer les enlève ; jamais de recalcul en continu. Réglages › Raccourcis : touches par héros (Alt+0 à Alt+7), formations éditables (schéma, renommer, « Copier mes drapeaux »), détection des doublons avec Remplacer / Annuler, Alt+P pour les pcons. Barre de pcons légère (`Widgets/LitePcons.cpp`) et onglet Réglages › Pcons. Builds : ligne Pcons, crayon pour la modifier, « Charger aussi ses pcons » et message « Build X chargé · N pcons activés ».
11. **8.34.29, pcons dans la barre rapide** : icône Pcons juste après Armurerie (`resources/lite/quickbar/pcons.png`). Clic : afficher / masquer la barre de pcons ; clic droit : allumer / couper. Point doré quand les pcons tournent, orange si un pcon maintenu passe sous le seuil d'alerte. Ligne « Pcons » dans le menu Toolbox avec son état et Alt+P.

Testé en 8.34.17 : armurerie (armes, armure, costumes) OK, fenêtre Toolbox cachée et icône OK.
Prochaine maquette : le chrono (TimerWidget), encore à l'ancien style.

Idée notée : passer les icônes d'armes en HD (voir la réponse du 11 décembre dans la conversation).

**Complétion**, validée le 14 décembre et codée sur la branche (`CompletionWindowLite.inl`, l'ancienne fenêtre reste dans `DrawLegacy`). Maquettes rangée y=11310 du canevas :
- Noms des missions, zones et avant-postes en français (en jeu ils viennent du jeu, donc dans sa langue). « Masquer ce qui est fait » allumé par défaut.
- Icône Complétion dans la barre rapide, après Pcons : l'icône « mission » du jeu (bouclier et épées), validée le 14 décembre. Toute icône de la barre rapide doit venir du jeu.
- Barre de gauche : une icône du jeu par rubrique (élite anniversaire de la profession pour Élites, un héros pour Héros) et une jauge verticale de progression par ligne, validée.
- Onglets de campagne : juste le chiffre, sans barre, illustrés avec le personnage de chaque boîte (Prophéties, Factions, Nightfall, EotN), bords en biais.
- Donjons : pas d'onglet à part. Ils sont rangés dans l'onglet EotN (4 onglets au lieu de 5), avec un choix Missions · Donjons dans la ligne d'outils. Validé le 14 décembre.
- Vainqueur : 4 onglets (Prophéties, Factions, Nightfall, EotN). Les zones d'EotN se vainquent en mode difficile : pas de titre Vainqueur, elles comptent pour Maître du Nord.
- Titres d'élites : on garde les noms du jeu (Tyrien, Canthien, Élonien, Légendaire), chaque carte illustrée par le personnage de sa campagne, Légendaire réunit les trois.
- Icônes EotN (mission, donjon, versions difficiles) : floues en maquette faute de source. Au prochain push sur master, rendre visible dans la Lite la section « Loaded Textures by GW File » de la fenêtre Info (aujourd'hui sous `#ifdef _DEBUG`), pour que Max exporte les vraies textures en DDS et les retravaille.
- État d'une mission : l'icône de la carte du monde de sa campagne (0 à 3 épées, casque en difficile ; bannière pour les missions EotN, porte ou coffre pour les donjons), textures du jeu `WorldMapIcon` dans `CompletionWindow_Constants.h`. Au survol de la ligne, l'icône laisse la place à Voyager.
- Élites : s'ouvre sur la profession du perso. En haut, les titres Chasseur de compétences élites tyrien (/90), canthien (/120), élonien (/140) et Légendaire (/3). Les élites communes comptent pour les 3. Icônes à prendre dans le jeu (`GW::Skill::icon_file_id_hi_res` via `GwDatModule::LoadTextureFromFileId`), pas de téléchargement.
- Choix de la profession (Élites) : un bouton menu déroulant sur la profession courante, à côté du titre de section. Le menu liste « Toutes » en tête puis les 10 professions, chacune avec sa jauge et son chiffre, lignes de 30 px.
- Clic sur un héros ou une élite : petite bulle « Ouvrir la page wiki ? » accrochée au portrait, avec « Ne plus demander », gardé.
- Icônes de mode : bouclier « Prophéties pas faite » pour le normal, casque rouge « mode difficile pas faite » pour le difficile (`mission_prophecies_none.png`, `mission_hardmode_none.png`).
- Plus tard : Hall des Monuments, couvre-chefs, améliorations d'armes.
- Dossier d'icônes HD (élites, héros, modes, original et x4) dans les fichiers du projet, `assets-hd/`.

**Bulle des objets** (14 décembre, maquettes rangée y=12180) : on rallume les modules d'origine `ItemTooltipModule` et `PriceCheckerModule`, en français. Lignes ajoutées à la bulle du jeu : Recyclage / Rare, Prix marchand (doré au-delà du seuil, 1 000 or par défaut), « Nicholas en prend N dans 3 semaines ». Réglages › Objets (entre Pcons et Avancé) : 4 interrupteurs (prix, recyclage, prix des matériaux coupé, Nicholas), horizon Nicholas 1 mois / **2 mois** / 6 mois / Toujours (au-delà, pas de ligne), afficher en avant-poste / en zone.

**Carte du monde** (16 décembre, maquettes rangée y=13050, codée en 8.34.37) : barre de calques à gauche (`WorldMapWidget`, `settings.lite_layers`, « Ancien panneau » pour revenir) : Exploration (Cartographe), Zones (toutes les zones, lignes de la minicarte), Quêtes (active ou toutes, couleur par quête), Élites (Signet of Capture : professions du perso ou toutes, capturées masquées, la campagne suit le continent), casque du mode difficile en avant-poste. Triangle doré ou clic droit : options du calque. Bandeau en haut pour le calque actif. Survol d'un boss : bulle en français ; clic : voyager au plus près. Icônes dans `resources/lite/worldmap/`.
- Élites par profession (17 décembre, maquette validée) : raccourcis Mon perso / Toutes / Aucune, puis les 10 professions en icônes à cocher une par une, avec sous chacune le nombre d'élites restantes sur le continent affiché (un tiret s'il n'y en a pas). Mon perso suit le perso joué et s'allume aussi quand la sélection correspond à ses 2 professions. Texte d'aide court : « Ajouter ou retirer une profession · compétences restantes à capturer ». Pas de filtre par compétence : « Voir sur la carte » de la Complétion fait déjà ce travail.
- Complétion › Élites : clic sur une élite pas capturée = bulle « Voir sur la carte » / « Page wiki » (`WorldMapWidget::FocusEliteSkill`). La carte s'ouvre, le boss pulse, les autres s'estompent, flèche au bord s'il est hors écran. Autre continent : « Voyager au plus près », la carte s'ouvre à l'arrivée. Le jeu n'affiche que le continent où l'on est, la Toolbox ne peut pas en changer.
- Icônes de mission (8.34.36) : Prophéties, Factions, Nightfall et mode difficile viennent de `resources/lite/completion/mission_*.png` ; EotN, Vainqueur et Avant-postes gardent les textures du jeu. Logo Toolbox détouré : `quickbar/toolbox_logo.png` (un fichier change de nom quand son image change : le cache local ne se met pas à jour).
- Devona (38) et le fantôme d'Althea (39) : portraits ajoutés dans `resources/heros/` (8.34.43), les portraits viennent maintenant du dépôt Lite et plus de gwdevhub. Versions originale et x4 dans `assets-hd/`.
- À faire : portraits des héros en HD dans la Toolbox, inventaire du compte (pas prioritaire).
- Titres (18 décembre, maquette rangée y=12180, codé en 8.34.45) : onglet Titres dans la Complétion. Protecteur, Gardien et Vainqueur restent dans Missions et Vainqueur (le titre est nommé dans l'onglet de campagne), les Chasseurs d'élites dans Élites. L'onglet garde le reste, rangé par façon de les gagner (Réputation, Exploration, Consommables, Chance et coffres, Exploits ; JcJ à part derrière JcE · JcJ). Une ligne : nom du rang en tête, jauge à un segment par rang, points restants sous la jauge. Titre de la zone en doré et en tête. Faction Kurzick/Luxon pleine : petit triangle rouge, l'explication dans la bulle. Clic : page wiki (pas de Voyager). Le jeu ne donne les titres que du perso connecté.
- Titres, lisibilité (19 décembre, planche « titres, lisibilité » du canevas, codé en 8.34.46) : une seule ligne de texte, le nom du rang (celui à gagner si pas commencé). À droite, empilés et alignés à droite : « Prochain rang : rang N » (numéro en doré), la jauge à un cran par rang (crans acquis en doré éteint, cran en cours lumineux, suivants presque invisibles), « encore X points » (chiffre crème, plus gros ; pourcentage pour l'exploration). Au max : coche et « Au max » en doré éteint, vignette cerclée d'or. Pas commencé : nom et vignette en retrait. Une ligne sur deux teintée, lignes de 48 px, en-têtes de groupe dorés avec un filet.
- Suivi des titres en jeu (21 décembre, planche « Suivi des titres · en jeu », codé en 8.34.55) : style Lite (cadre et typo de « Aujourd'hui »), largeur fixe. En-tête « Titres · N suivis ». Le titre de la zone en tête, repère et liseré doré. Par ligne : nom (coupé avec « … », jamais sous les chiffres), « encore X » à droite, jauge du rang en dessous avec « → rang N ». Plus de cadre vide quand rien n'est à suivre. Le choix des titres suivis depuis la Complétion (punaises) est maquetté mais pas codé, à la demande de Max.
- Titre de la zone (24 décembre, planche « Titre de la zone · refait », codé en 8.34.58) : remplace le suivi des titres de la 8.34.55. Bande sans cadre dans le style du Vanquish, fenêtre à part et déplaçable, placée par défaut sous le Vanquish. Ligne 1 : médaille, « Titre · <nom du rang> », « rang N / M ». Ligne 2 : un losange par rang (pas de barre, pour ne pas ressembler au Vanquish fini qui passe doré à 10 crans), un fil qui avance vers le rang suivant. Ligne 3 : « vers <rang suivant> » et « encore X ». Un titre au max ne s'affiche pas. Montée de rang : losanges illuminés 4 s et « Rang N atteint ». Interrupteur « Titre de la zone » dans Réglages › Widgets.
- Élites sur la carte (24 décembre, codé en 8.34.59) : « Voir sur la carte » depuis la Complétion dézoome la carte du monde pour montrer toutes les zones de l'élite qui clignotent, au lieu de l'ouvrir là où on est. Le choix au hasard d'une zone a été écarté (imprévisible). Le jeu n'a pas de fonction de zoom : on lui envoie un cran de molette, à valider en jeu.
- Bouger et fermer (24 décembre, planche « Bouger et fermer », codé en 8.34.59) : le titre de la zone ne montre rien au repos. Au survol, un voile et un liseré doré montrent la fenêtre, et « rang N / M » laisse la place au cadenas et à une croix « Masquer dans cette zone » (le titre revient à la zone suivante). Barre Pcons repliée : plus d'espace entre « Pcons coupés » et les deux boutons pour pouvoir l'attraper. La poignée à six points a été écartée par Max (pas de cohérence avec les autres fenêtres).
- Épingle au lieu du cadenas (25 décembre, 8.34.60) : comme dans Guild Wars, une fenêtre se fixe avec une épingle. Bouton `Lite::PinButton` (punaise dorée quand épinglée, pâle sinon) dans Réglages › Widgets et au survol du titre de la zone. Une fenêtre non épinglée se déplace en l'attrapant n'importe où, comme les autres.
- Versions de test (25 décembre, 8.34.60) : la branche `dev` sert aux essais. Chaque envoi sur `dev` avec `GWTOOLBOXDLL_VERSION_BETA` rempli (Beta1, Beta2…) crée une préversion GitHub `8.34.N_BetaX`. `master` ne reçoit que les versions validées par Max, qui deviennent `8.34.N_Release`. Le lanceur ignore les préversions et ne remplace jamais une dll plus récente que la version officielle. Interrupteur « Versions de test » dans Réglages › Avancé (mise à jour Beta du module Updater).
- Moins de texte (25 décembre, 8.34.61 Beta1) : onglets de campagne de la Complétion au modèle des Élites (nom de campagne, chiffre, petite jauge), sans « Protecteur · » ni « Vainqueur · ». Cartes Élites nommées Prophéties, Factions, Nightfall. En-têtes de liste « 53 zones encore à vaincre » sans la campagne. Revue des textes en trop (sous-agent Sonnet) : modes d'emploi « Clic : … », aides qui répètent le libellé et parenthèses « comment rouvrir » retirés ou raccourcis.
- Titres de campagne (25 décembre, 8.34.61 Beta1, choix par défaut en attendant Max) : groupe « CAMPAGNES » dans l'onglet Titres avec Protecteur, Gardien, Vainqueur et Chasseur d'élites des 3 campagnes et les 3 légendaires. Un clic ouvre l'onglet Missions, Vainqueur ou Élites sur la bonne campagne et le bon mode. Le total passe de 29 à 44. Commandant (Batailles de héros) laissé de côté : plus obtenable.
- Anneau des héros (26 décembre, demande de Max) : les bulles sont centrées sur le bas à gauche de la minicarte, quel que soit le nombre de héros, au lieu de partir du haut. T et F remplacés par un drapeau (toute l'équipe) et cinq points placés (formations), choix A de la maquette `maquettes/10-anneau-heros-position-symboles.png`.
- Retours Beta1 (26 décembre, 8.34.61 Beta2) : casque de l'onglet Vainqueur agrandi pour avoir la taille des icônes Missions. Pcons maintenus : léger fond or sous l'icône en plus du cadre doré (barre et choix des pcons). La fenêtre Pcons garde sa barre de titre en place quand on plie ou déplie (elle ne grandit plus vers le haut). Achat en lot : champ de quantité à la hauteur du texte, total collé au bouton Acheter (replié sous la fenêtre s'il ne tient pas), ligne d'estimation sous la fenêtre du marchand au lieu de recouvrir la description.
- Icônes Avant-postes (26 décembre, 8.34.61 Beta8) : dans l'onglet Avant-postes, l'icône des lieux de mission (Le Grand Rempart nord, Les Contrées sauvages…) est agrandie comme le casque Vainqueur, à la taille des vrais avant-postes. Cadenas des avant-postes fermés agrandi et centré sur la même colonne.
- Trajet de quête sous terre (26 décembre, 8.34.61 Beta3) : dans un donjon, une zone d'élite ou un souterrain (`GW::Map::IsEnclosedMap`), le trajet suit l'étoile du jeu, même à plus de 5000 unités, et ne passe plus par la carte du monde (les étages s'y superposent avec la surface, d'où un trajet vers la sortie). Sans étoile et si le but est un autre étage : pas de tracé plutôt qu'un faux. En mission, pas de tracé vers une quête ailleurs. `GoalScope` dans `QuestModule.cpp`. Une nouvelle zone souterraine que le jeu ne déclare pas comme donjon s'ajoute à la liste `underground_ids`.
- Guide lumineux (26 décembre, 8.34.61 Beta7) : les « lucioles » s'appellent « guide lumineux » dans l'interface (nom choisi par Max). Réglages › En jeu : l'intensité devient Quantité (Peu, Normale, Beaucoup), et deux réglages s'ajoutent, Taille (Fine 0,5, Moyenne 0,75, Grande 1) et Hauteur (Au ras du sol 0,35, Basse 0,6, Haute 1). Grande + Haute redonne l'ancien rendu. Par défaut Moyenne + Basse : un quart plus petit et 40 % plus près du sol. `GameWorldRenderer::QuestTrailStyle`.
- Redémarrer la Toolbox (26 décembre, 8.34.61 Beta6) : après le téléchargement d'une mise à jour, la fenêtre propose « Redémarrer la Toolbox » ou « Plus tard ». Même bouton dans Réglages › Avancé, à côté de Quitter. La dll se décharge puis se recharge depuis le même chemin, sans passer par `GWToolbox.exe` (`GWToolbox::SignalRestart`, `ReloadDllAfterUnload` dans `main.cpp`). Avec deux jeux ouverts, l'ancienne dll encore utilisée par l'autre compte ne bloque plus la mise à jour (`.old2`, `.old3`…). Fenêtre de mise à jour en français, sans notes de version.
- Quête de donjon sans étoile (26 décembre, 8.34.61 Beta7) : « La rêveuse et le zélote » n'a pas d'étoile au 1er étage des Tunnels des oubliés, donc plus aucun trajet. Quand le jeu ne donne pas d'étoile et que le but est plus bas dans le même donjon, le trajet mène au passage vers l'étage suivant (`PathfindingWindow::GetNextDungeonLevelExit`) : liaison connue dans `portal_connections.json`, sinon le seul portail de l'étage qui n'est relié à rien. S'il y a un doute, pas de tracé. Les quêtes qui descendent sans que le jeu indique l'étage sont dans `dungeon_descent_quests`.
- Versions de test (26 décembre, 8.34.62 Beta1) : GitHub range les versions par nom (« Beta10 » passe après « Beta9 »). La Toolbox compare donc toute la liste au lieu de prendre la première (`GetLatestRelease`). Les versions installées jusqu'à la 8.34.61 Beta10 prennent encore la première : ne pas leur envoyer de Beta10 ou plus. Une bêta ne sort que pour un lot complet ; sinon, fusionner dans dev sans changer `GWTOOLBOXDLL_VERSION_BETA`.
- Barre rapide pliable (26 décembre, planches « Barre rapide · flèche et choix des icônes » et « Barre rapide · dépliée et repliée », rangée y=16660, codé en 8.34.61 Beta9) : une flèche tout à gauche replie la barre, il ne reste que la flèche et le logo Toolbox. L'état est gardé d'un lancement à l'autre. Réglages › Widgets, sous « Barre rapide » : une rangée de 9 icônes à allumer ou éteindre (Coffre, Voyager, Aujourd'hui, Armurerie, Pcons, Complétion, Builds éteint par défaut, Personnage, Réglages). La flèche et le logo restent toujours. Une icône masquée garde son raccourci et sa ligne dans le menu Toolbox. Le point des Pcons (doré ou orange) passe sur le logo quand l'icône Pcons n'est pas visible. `QuickBarWidget::Bar`, `DrawIconSettings`.
- Moins de texte, deuxième passage (26 décembre, 8.34.61 Beta8) : « Quitter la Toolbox ? » sans phrase sous la question. Sous-titres qui répètent le libellé retirés des Réglages, des calques de la carte, des Pcons, des Héros, de la Minicarte, de l'Armurerie et des bulles d'objets ; info-bulles, messages vides et confirmations de changement de personnage raccourcis. La règle : pas de phrase quand le libellé suffit.
- Secondes sur les effets (24 décembre, planche « Pcons · le temps exact qui reste », option A choisie, codé en 8.34.56) : le temps exact qui reste s'écrit sur chaque icône d'effet du jeu qui a une durée (pcons, enchantements, sorts reçus), dans le même badge sombre que la recharge des compétences, en bas à droite de l'icône. Au-delà de 10 minutes « 28 min » (arrondi au-dessus, « 1 h 05 » après une heure), puis « 8:41 » jusqu'à une minute, puis « 27 s ». Les secondes ne défilent que quand elles comptent. Crème, orange sous 30 s, rouge sous 10 s (planche « quatre styles », badge recommandé). Module à part (`LiteEffectTimers`), pas l'Effects Monitor d'origine. Interrupteur « Secondes sur les effets » dans Réglages › En jeu, allumé par défaut. La barre Pcons garde son petit trait (option B écartée).

- Quête active (19 décembre, maquettes rangée y=13920) : le calcul de chemin (`PathfindingWindow`) est rallumé dans la Lite. Mini-carte : étoile et chemin en trait plein lissé (Catmull-Rom), en vert quête par défaut. Au sol : des lucioles (`GameWorldRenderer::SetQuestTrail`) ancrées dans le monde là où elles naissent (un recalcul du chemin ne les déplace pas), avec une durée de vie et un fondu à tes pieds et avant la quête. Plus de filet au sol depuis la 8.34.50. Réglages › Minicarte › Chemin de la quête (minicarte, carte de mission). Les lucioles, leur couleur (Vert, Bleu, Blanc, Choisir…) et leur intensité (Discrètes, Normales, Denses) sont dans Réglages › En jeu depuis la 8.34.52. L'or est réservé aux lucioles de destination : une quête enregistrée en or repasse au vert.
- Achat en lot (19 décembre, maquettes v3 rangée y=14790) : plus de Ctrl + clic ni de pop-up. Un contrôle « − N + Max » vit dans la fenêtre du négociant, à gauche de « Acheter » (« Tout » en vente). Après « Estimation », total estimé et pastille ×N sur le bouton du jeu ; « Acheter » lance les N lots, barre de progression et « Arrêter », résumé à la fin. Réglages › Objets › Négociants. `MaterialsWindow` (achat des consommables d'artisanat) : gardé pour plus tard, quand des guildes le demanderont.
- Effets en jeu (21 décembre, maquettes rangée y=15660) : une forme, un sens. Au sol et en mouvement, c'est où aller : les lucioles, un seul fil à la fois. Vertical, c'est où chercher : une colonne rouille par groupe d'ennemis restants d'un vanquish (`VanquishWidget`, à partir de 10 restants par défaut, Réglages › En jeu › Vanquish). Au sol et immobile, c'est quoi ramasser : un halo sous les objets dorés et l'objet de Nicholas de la semaine (`LootBeaconsModule` en style Lite, sans colonne, Réglages › En jeu › Butin). « Y aller » et « Farmer » dans Aujourd'hui lancent des lucioles or (blanches si la quête est en or) jusqu'à la zone (`QuestModule::SetGuideDestination`). La quête garde son trait sur la minicarte, une bande « Lucioles vers … · Revenir à la quête » s'affiche sous le widget. Arrivé sur la carte visée, plus aucune luciole (bande « Arrivé · … ») jusqu'à la sortie de la zone ou un clic sur ✕. Réglage « Vers une destination d'Aujourd'hui » dans Réglages › En jeu. Après « Farmer » (Nicholas), une fois dans la zone, les lucioles or vont seulement vers les monstres qui lâchent l'objet de la semaine, et ne changent de cible que quand ce groupe est mort (`QuestModule::UpdateGuideHunt`). La liste vient du wiki (`tools/generate_nicholas_drops.py` génère `Windows/NicholasDrops.h`, noms anglais comparés au nom anglais décodé de chaque monstre, pour un objet fabriqué ce sont les monstres des ingrédients). S'il n'y en a aucun à portée du radar, pas de lucioles : le bandeau dit « aucun monstre qui le lâche en vue ». En secours, quand l'objet tombe sur une espèce absente de la liste, elle est retenue (`nicholas_drop_models`, réglages de la Toolbox, communs à tous les personnages). Depuis la 8.34.54, « Farmer » vise le premier lieu de farm du wiki (section Farming de l'objet) et part de l'avant-poste que le wiki conseille, au lieu de la carte où se tient Nicholas. Sans section Farming, retour à la carte de Nicholas.

« Mes actions » (hotkeys perso) : dans Réglages › Raccourcis, validé.

Idée mise de côté : changer l'ordre des icônes de la barre rapide (un ordre fixe se retient mieux).

Ensuite : **La semaine** (calendrier des Zaishen et du bonus hebdomadaire, optionnel), puis **Entretien** (mises à jour officielles, nettoyage).

## 7. Message pour démarrer une nouvelle conversation

> On continue mon projet GWToolbox Lite. Attache le dépôt `MLDesign-Max/GWToolboxpp` et lis `LITE.md` à la racine : il contient les décisions, l'état, le fonctionnement technique et le plan. On attaque l'étape N du plan. Commence par la maquette (canevas https://claude.ai/artifact/K4EQQspCFQGnf6JBPCsi8w, ligne « Fidèle à Guild Wars ») et attends ma validation avant de coder.
