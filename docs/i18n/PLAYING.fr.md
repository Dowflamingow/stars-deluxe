Translated from PLAYING.md at commit e265eca27fce1cf2b09bacfa80de3f9ff433f378

# Jouer à Pokémon Stars Deluxe

Stars Deluxe, c'est Pokémon Ultra Sun sur un seul écran 16:9, avec les menus redessinés en HD. C'est
un projet de fan non officiel qui ne contient aucun fichier de jeu : il vous faut votre propre exemplaire du jeu.

## Ce qu'il vous faut

- Un téléphone ou une console portable Android (Android 10 ou plus récent), un Mac à puce Apple, ou un PC
  Windows 10/11 64 bits (version communautaire par HXW : voir plus bas). Sur un téléphone, les boutons à
  l'écran remplacent une manette (voir l'étape 6 de l'installation Android) ; sur un Mac ou un PC, utilisez
  une manette ou le clavier. Conçu et testé sur l'AYN Thor et sur les Mac à puce M ; d'autres appareils
  peuvent fonctionner, mais ont été moins testés.
- Votre propre exemplaire de **Pokémon Ultra Sun (USA)**, extrait de votre propre cartouche ou de votre
  propre achat numérique, et sa **mise à jour v1.2**, tous deux déchiffrés. Ils ne sont pas inclus et ne
  doivent jamais être partagés : Stars Deluxe ne fournit aucun fichier de jeu et ne renvoie vers aucun.
  Si l'installation affiche "CIA is encrypted" (le CIA est chiffré), ou si le lancement affiche "Encrypted
  applications are not supported" (les applications chiffrées ne sont pas prises en charge), ce fichier est
  encore chiffré : déchiffrez-le sur votre propre 3DS moddée avec GodMode9 (appuyez sur A sur le fichier,
  puis "Decrypt file (SD output)" ; la copie va dans `/gm9/out`), ou extrayez-le de nouveau en suivant le
  guide d'extraction (dumping) de 3ds.hacks.guide. Pourquoi : l'article
  [game loading changes](https://azahar-emu.org/blog/game-loading-changes/) d'Azahar.
- Le téléchargement de Stars Deluxe pour votre appareil, uniquement depuis la page des releases du projet.

## Installation sur Android

1. Téléchargez `StarsDeluxe-<version>.apk` depuis la page des releases. Autorisez votre gestionnaire de
   fichiers ou votre navigateur à "install unknown apps" (installer des applications inconnues),
   installez l'APK, puis vous pouvez de nouveau désactiver cette autorisation.
2. Ouvrez Stars Deluxe : Get started (Commencer), autorisez l'accès aux fichiers, puis **Select User
   Folder** (Sélectionner le dossier utilisateur). Dans le sélecteur, allez à la racine de votre stockage,
   créez un nouveau dossier nommé `StarsDeluxe` et utilisez-le. (Le sélecteur peut s'ouvrir dans le
   dossier d'une autre appli, comme le dossier `3ds` d'Azahar : ne l'utilisez pas, sinon les deux applis
   partageraient sauvegardes et paramètres.) Ensuite **Applications** (Applications) : le dossier qui
   contient votre fichier de jeu Ultra Sun.
3. Installez la mise à jour v1.2 : sur l'écran d'accueil de l'appli, **Options (…) > Install CIA file**
   (Options (…) > Installer un fichier CIA), et choisissez votre fichier de mise à jour v1.2. Gardez
   environ 1 GB libre et attendez le message de réussite. Tant que la mise à jour n'est pas entièrement
   installée, l'appli reste sur son écran d'accueil au lieu de lancer le jeu (si une installation a été
   interrompue, réinstallez-la simplement) ; une fois qu'elle l'est, Stars Deluxe lance Ultra Sun tout
   seul.
4. Rien d'autre à copier : l'appli met elle-même le plugin Stars Deluxe en place, et le met à jour quand
   vous installez une version plus récente de l'appli. (Si vous avez remplacé le plugin par votre propre
   build, l'appli n'y touche pas.)
5. Ça marche ? Vous verrez l'écran titre de Stars Deluxe avec son ciel nocturne et sa propre musique.
   Si c'est le jeu normal qui se lance à la place, Stars Deluxe vous explique pourquoi à l'écran (en
   général, la mise à jour v1.2 manque : toucher le jeu dans la liste le lance même sans la mise à jour).
6. Sur un téléphone, les boutons à l'écran s'affichent d'eux-mêmes quand aucune manette n'est connectée.
   Sinon (certains téléphones signalent une manette intégrée), appuyez sur **Back** (Retour) (ou faites le
   geste retour depuis le bord de l'écran) pendant que vous jouez pour ouvrir le menu latéral, puis
   **Overlay Options > Show Controller Overlay** (Options de superposition > Afficher la superposition de
   la manette). Le réglage reste ensuite activé ; le même interrupteur les masque de nouveau.

**Mise à jour :** installez le nouvel APK par-dessus l'ancien. Ne désinstallez pas d'abord. Vos
sauvegardes sont dans le dossier `StarsDeluxe` ; faites-en une copie avant chaque mise à jour (voir plus bas).

## Installation sur macOS (puce Apple)

Nécessite un Mac à puce Apple (M1 ou plus récent) et macOS 13.4 (Ventura) ou ultérieur ; les Mac Intel
ne peuvent pas faire tourner cette build.

1. Décompressez `StarsDeluxe-<version>-macOS.zip` et déplacez `Stars Deluxe.app` dans Applications.
2. L'appli n'est pas signée par un compte développeur Apple, donc le premier lancement est bloqué :
   ouvrez System Settings > Privacy & Security (Réglages Système > Confidentialité et sécurité) et cliquez
   sur "Open Anyway" (Ouvrir quand même) sous le message concernant Stars Deluxe. À faire une seule fois.
   (Si macOS indique que l'appli "is damaged" (est endommagée), exécutez
   `xattr -dr com.apple.quarantine "/Applications/Stars Deluxe.app"` dans Terminal.)
3. Installez la mise à jour v1.2 : **File > Install Game Update...** (Fichier > Installer une mise à jour
   du jeu...) et choisissez le `.cia` de la mise à jour (ou faites glisser le `.cia` sur la fenêtre).
   Ajoutez ensuite votre jeu et lancez-le. Le plugin est mis en place automatiquement, comme sur Android.
4. Vos données (sauvegardes, paramètres) se trouvent dans `~/Library/Application Support/Stars Deluxe`,
   séparément de tout Azahar que vous auriez déjà.

**Mise à jour (Mac) :** quittez Stars Deluxe, remplacez `Stars Deluxe.app` dans Applications par la
nouvelle version, et lancez-la (macOS peut redemander "Open Anyway" une fois). Vos sauvegardes et
paramètres sont conservés ; le nouveau plugin est mis en place au premier lancement.

Si l'appli ne s'ouvre toujours pas après "Open Anyway", vérifiez la puce et la version de macOS dans
Apple menu > About This Mac (menu Pomme > À propos de ce Mac). Si tout est bon et que l'appli se ferme
toute seule, les Crash Reports (Rapports de plantage) de l'app Console (l'entrée "azahar" la plus récente)
et `azahar_log.txt` dans `~/Library/Application Support/Stars Deluxe/log/` nous disent pourquoi :
joignez les deux à votre rapport.

## Installation sur Windows (version communautaire)

> **Version communautaire par HXW.** Stars Deluxe pour Windows est un portage communautaire de HXW
> (Waysel07 sur GitHub), pas quelque chose que nous avions prévu de faire. HXW a réalisé le portage et a
> fait l'essentiel du travail sur Windows depuis : tout garder dans une seule fenêtre, la correction du
> plein écran, l'affichage de l'interface HD en capture de fenêtre (OBS, streams Discord) et la prise en
> charge de l'ultra-large 21:9. Elle a été moins testée que les versions Android et Mac, donc elle n'est
> pas parfaite : si quelque chose semble anormal, postez dans #bug-reports avec "Windows" dans le titre et
> joignez `azahar_log.txt` (voir plus bas).

Nécessite Windows 10 ou 11 64 bits et un GPU compatible OpenGL 4.3 ou Vulkan.

Stars Deluxe pour Windows est une appli à part entière (Azahar avec le mod intégré), pas un mod pour un
Azahar que vous avez déjà : ne mettez pas le zip ni ses fichiers dans le dossier `mods` ou `load` d'Azahar.

1. Décompressez `StarsDeluxe-<version>-windows.zip` où vous voulez (par exemple `C:\Games`) et lancez
   `Stars Deluxe.exe`. Il n'est pas signé, donc SmartScreen peut afficher "Windows protected your PC"
   (Windows a protégé votre ordinateur) : cliquez sur **More info > Run anyway** (Informations
   complémentaires > Exécuter quand même). À faire une seule fois.
2. Installez la mise à jour v1.2 : **File > Install Game Update...** et choisissez le `.cia` de la mise à
   jour (ou faites glisser le `.cia` sur la fenêtre). Ajoutez ensuite votre jeu et lancez-le. Le plugin
   est mis en place automatiquement.
3. Vos données (sauvegardes, paramètres) se trouvent dans `%APPDATA%\Stars Deluxe`, séparément de tout
   Azahar que vous auriez déjà. Pour tout garder à côté de l'exe à la place (installation portable),
   créez un dossier nommé `user` à côté de `Stars Deluxe.exe` avant le premier lancement.

**Mise à jour (Windows) :** fermez Stars Deluxe, décompressez la nouvelle version par-dessus l'ancien
dossier (ou dans un nouveau), et lancez-la. Vos sauvegardes et paramètres sont conservés ; le nouveau
plugin est mis en place au premier lancement. Si l'appli se ferme toute seule, joignez `azahar_log.txt`
depuis `%APPDATA%\Stars Deluxe\log\` à votre rapport.

## Les deux légendaires

Dans Stars Deluxe, le Cosmog de l'après-histoire évolue en **Lunala** (Cosmovum au niveau 53), donc une
même sauvegarde d'Ultra Sun peut contenir à la fois Solgaleo et Lunala. Des outils de sauvegarde comme
PKHeX peuvent considérer ce Lunala comme impossible dans Ultra Sun, et Pokémon Bank / HOME peut le
refuser ; dans le jeu, il se comporte comme n'importe quel autre Pokémon.

## Légendaires chromatiques

Les légendaires et les Ultra-Chimères que vous affrontez (Necrozma, Solgaleo, les Tapus...) et les
Pokémon offerts comme Type:0 peuvent être chromatiques dans Stars Deluxe : sauvegardez devant l'un d'eux
et faites des soft resets pour le chasser. Appuyez sur **Select** pour ouvrir le menu Stars Deluxe, où
**Shiny odds** (Probabilité de chromatique) règle la chance par tirage (1 sur 8192, 4096 comme dans le
jeu original, 2048, 1365 comme avec le Charme Chroma, 1024 ou 512) ; le Charme Chroma ajoute toujours ses
tirages supplémentaires en plus. PKHeX peut considérer un légendaire chromatique de l'histoire comme
impossible ; dans le jeu, c'est un Pokémon normal.

## Votre sauvegarde

Le jeu sauvegarde dans le dossier de l'appli, sous
`sdmc/Nintendo 3DS/<zeros>/<zeros>/title/00040000/001b5000/data/00000001/main`.
Gardez une copie de `main` en lieu sûr, surtout avant d'installer une mise à jour.

## Importer votre propre sauvegarde

Vous jouez déjà à Ultra Sun sur une 3DS ? Vous pouvez poursuivre cette aventure dans Stars Deluxe si
vous avez une copie de sauvegarde de **votre propre** partie, faite avec un gestionnaire de sauvegardes
comme Checkpoint ou JKSM. Une copie de sauvegarde d'Ultra Sun est un seul fichier nommé `main`
(445 440 octets). Stars Deluxe utilise le même fichier : rien à convertir. Ne téléchargez et ne
partagez jamais les sauvegardes d'autres personnes.

**Avant de commencer**

- Lancez le jeu une fois dans Stars Deluxe et sauvegardez, pour que le dossier de sauvegarde existe.
- Faites une copie du `main` qui s'y trouve déjà (votre progression dans Stars Deluxe). Copier votre
  sauvegarde 3DS par-dessus le remplace.

**Android (AYN Thor et autres)**

1. Fermez Stars Deluxe.
2. Ouvrez le dossier de sauvegarde : dans l'appli, ouvrez le menu du jeu et choisissez **Open Save Data
   Folder** (Ouvrir le dossier des données de sauvegarde), ou allez dans
   `StarsDeluxe/sdmc/Nintendo 3DS/<long folder>/<long folder>/title/00040000/001b5000/data/00000001/`
   (les deux noms de dossier longs ne contiennent que des zéros).
3. Copiez le `main` de votre copie de sauvegarde dans ce dossier, en remplaçant celui qui s'y trouve.
4. Lancez le jeu. Continue (Continuer) sur l'écran titre charge votre dresseur et votre équipe.

**macOS**

1. Quittez Stars Deluxe.
2. Dans la liste des jeux, faites un clic droit sur Ultra Sun et choisissez **Open > Save Data
   Location** (Ouvrir > Emplacement des données de sauvegarde) (ou utilisez File > Open Stars Deluxe
   Folder > SDMC (Fichier > Ouvrir le dossier Stars Deluxe > SDMC) et allez dans
   `Nintendo 3DS/.../title/00040000/001b5000/data/00000001/`).
3. Copiez le `main` de votre copie de sauvegarde à cet endroit, en remplaçant celui qui s'y trouve, et
   lancez le jeu.

**Windows**

1. Fermez Stars Deluxe.
2. Dans la liste des jeux, faites un clic droit sur Ultra Sun et choisissez **Open > Save Data Location**
   (ou ouvrez `%APPDATA%\Stars Deluxe\sdmc\Nintendo 3DS\` et allez dans
   `.../title/00040000/001b5000/data/00000001/`).
3. Copiez le `main` de votre copie de sauvegarde à cet endroit, en remplaçant celui qui s'y trouve, et
   lancez le jeu.

**La ramener sur votre 3DS.** La sauvegarde reste une sauvegarde normale d'Ultra Sun : le plugin Stars
Deluxe change ce que vous voyez, jamais le fichier de sauvegarde. Copiez `main` depuis ce même dossier et
restaurez-le avec votre gestionnaire de sauvegardes. Gardez votre copie de sauvegarde 3DS d'origine
jusqu'à ce que vous ayez vérifié la partie sur la console.

**Ce qui a été testé** (27 nov. 2026, AYN Thor) : une vraie sauvegarde console d'Ultra Sun (US, jeu
v1.2) copiée comme ci-dessus s'est chargée avec son dresseur, son équipe et son temps de jeu ;
sauvegarder dans Stars Deluxe puis recopier le fichier vers l'extérieur a donné une sauvegarde valide qui
s'est de nouveau chargée. Les sauvegardes passent aussi d'une version à l'autre entre Android et Mac.
Pas encore testé : la restauration sur une vraie 3DS, les sauvegardes de cartouches européennes ou
japonaises, et les sauvegardes de la version 1.0 du jeu. Utilisez une sauvegarde d'Ultra Sun : Ultra Moon
est un jeu différent et n'est pas pris en charge.

## Commandes

Tout ce que le jeu fait sur son écran inférieur (tactile) se trouve sur les boutons et l'écran supérieur.

| Où | Bouton | Ce que ça fait |
|---|---|---|
| Exploration | X | Menu (un dock à droite ; le terrain reste visible) |
| Exploration | Y | Ride Pager |
| Exploration | R + Y | Sauvegarde rapide (une petite note "Saved · time" (Sauvegardé · heure) en haut à droite) |
| Exploration | ZR | Carte (la carte de Motisma du jeu, en grand ; vous pouvez marcher avec la carte ouverte, B la ferme) |
| Exploration | Haut (Mac : aussi un clic sur le jeu) | Parler à Motisma quand "Rotom wants to talk" (Motisma veut parler) s'affiche ; Gauche / Droite choisissent ses réponses |
| Combat | Croix directionnelle | Commandes sur un losange : haut Fight (Attaque), droite Bag (Sac), bas Run (Fuite), gauche Pokémon |
| Combat, capacités | Croix directionnelle, A | Les capacités sur le même losange ; A utilise celle qui est en surbrillance |
| Combat, capacités | L | La description de la capacité |
| Combat, capacités | R | Z-Power ou Méga-Évolution activé/désactivé (le nom de la capacité Z s'affiche au-dessus) |
| Sac | L / R | Poche |
| Équipe, PC | Y | Déplacer un Pokémon / ses détails |
| PC | L / R | Boîte précédente / suivante ; maintenu, continue de tourner (une boîte par animation de changement du jeu) |
| Pokémon Refresh | ZL maintenu + stick C | Caresser : la main frotte le Pokémon |
| Pokémon Refresh | Y | Plateau de Poké Beans ouvert / fermé |
| Pokémon Refresh | Gauche / Droite, A | Avec le plateau ouvert : la main sur un Poké Bean, A le donne à manger |
| Pokémon Refresh | X, puis Gauche / Droite, A | Changer de Pokémon (A sur celui choisi) |
| Pokémon Refresh | B | Fermer le plateau, ou quitter |
| Partout | L + R (clavier Mac : F9) | Afficher l'écran inférieur du jeu lui-même (alterne entre désactivé, petit, grand) ; dans le Poké Finder, l'appareil photo du Photo Club et le Mantine Surf, uniquement F9, car L/R y sont utilisés par le jeu |
| Partout | ZL | Toucher l'écran inférieur à l'endroit du curseur (le stick C le déplace) |

Les quelques écrans du jeu qui n'ont pas encore de version HD affichent d'eux-mêmes l'écran inférieur
dans une fenêtre ; L + R le fait manuellement.

**Sepiatop → Sepiatroce** nécessite de tenir la console à l'envers pendant que Sepiatop monte de niveau
(N. 30+). Sur Android, retournez l'appareil ; il utilise le vrai capteur de mouvement. Sur ordinateur
(Mac ou Windows), maintenez le bouton droit de la souris sur l'image du jeu, faites glisser tout droit
vers le haut d'environ 160 px (un quart de tour ; aller plus loin ne pose pas de problème, l'inclinaison
s'arrête là) et gardez le bouton enfoncé pendant que vous donnez à Sepiatop son Super Bonbon ou gagnez le
combat qui le fait monter de niveau. S'il n'évolue pas, essayez la même chose en faisant glisser tout
droit vers le bas.

## Paramètres (`usum-onescreen.ini`)

Lus au lancement du jeu. Les plus utiles :

- `party_bar = menu` (par défaut, `[battle]`) : la barre d'équipe sous votre Pokémon en combat ne
  s'affiche que pendant que vous choisissez une commande (elle s'écarte aussi pendant les attaques) ;
  `always` la garde affichée, `off` ne l'affiche jamais (la commande Pokémon liste quand même votre équipe).
- `battle_size = medium` (par défaut, `[battle]`) : `small` dessine l'affichage du combat (encarts,
  barre d'équipe, menus des commandes et des capacités, messages) à 80 %, chaque élément vers son propre
  coin. `minimal` dessine une fine barre par Pokémon à la place des encarts : nom, niveau, PV (avec les
  chiffres de votre côté), une pastille de statut et l'étoile chromatique ; pas de types, de changements
  de stats ni de barre d'équipe. Aussi dans les Options du jeu (X menu > Options (menu X > Options)),
  sous la forme "Battle Size" (Medium / Small / Minimal) (Taille du combat (Moyenne / Petite / Minimale)),
  sous les paramètres propres au jeu.
- `fps60 = field` (par défaut) : 60 images par seconde quand vous marchez dans le monde (les combats,
  les menus, les événements et les balades sur un Pokémon du Ride Pager restent à 30, comme le jeu les a
  conçus). Cela fait tourner la logique du jeu deux fois plus souvent, donc il faut que l'horloge CPU
  émulée de l'appli soit à 200% et la résolution à 4x ou moins (ce sont les deux valeurs par défaut de
  l'appli ; à 6x et au-delà, on passe sous les 60 même sur le Thor, et OpenGL y est plus lent que
  Vulkan) ; à 100% le Thor n'atteignait que 35-39 fps. `fps60 = off` pour les 30 d'origine du jeu.
- `edge_blur = on` (par défaut) ou `off` (expérimental) : le flou doux du jeu le long des bords de
  l'écran ; aux résolutions plus élevées de l'émulateur, il apparaît comme une bordure fantôme. `off` le
  désactive (nouveau ; dites-nous si quelque chose semble anormal avec ce réglage).
- `fps60_player = smooth` (par défaut) ou `steady` : avec le 60 fps activé, les membres de votre propre
  personnage bougent aussi à 60 ; `steady` les garde aux 30 d'origine du jeu (la caméra et les
  déplacements restent à 60), si vous préférez ce rendu.
- `instant_text`, `battle_messages`, `battle_bars` : texte et combats plus rapides.
- `glyphs` : les icônes des boutons (3ds, xbox, playstation, nintendo).
- `save_key`, `pc_key`, `map_key`, `panel_key`, `touch_key` : les raccourcis ci-dessus.

Supprimez le fichier pour retrouver les valeurs par défaut.

## Limites connues

- Pas de jeu en ligne (Combat / Échange de la Festi Plaza, Quick Link, QR Scanner).
- Certains écrans rarement utilisés sont encore ceux du jeu, affichés dans une fenêtre : le sélecteur
  de forme de la recherche du Pokédex, les îles de Poké Pelago, le Photo Album (ses menus dans le coin,
  la photo visible), Pokémon Refresh et la carte de Motisma.
- Sur les téléphones, la plupart des écrans HD ne sont pas encore tactiles. Les touchers fonctionnent sur
  les commandes de combat, les capacités, les cibles, la liste des Pokémon et le Sac, le menu X, le Ride
  Pager, les Options, l'apprentissage de capacités, l'Équipe (sa liste et ses options), le Sac (touchez
  un objet, touchez-le de nouveau pour l'ouvrir ; les deux moitiés du nom de la poche changent de poche),
  la boîte de message en exploration (comme A) et les listes de choix, et le clavier HD de saisie des
  noms ; ailleurs en combat et en exploration, un toucher ne fait rien (utilisez les boutons à l'écran,
  voir l'étape 6 de l'installation Android ; quand l'écran inférieur du jeu est affiché avec L + R, les
  touchers fonctionnent dessus). Le jeu se joue uniquement en mode paysage.
- L'écran HD du PC est la vue des Pokémon. Son mode objets et la Battle Box sont ceux du jeu : appuyez
  sur L + R pour afficher l'écran du jeu, puis X passe de l'un à l'autre des trois (Pokémon, objets,
  Battle Box) ; L + R de nouveau quand vous avez fini.
- Le + du Ride Pager (une monture sur la croix directionnelle) se règle aussi sur l'écran du jeu :
  L + R, puis touchez +.
- Ouvrir le Pokédex prend environ 4 secondes ; c'est surtout l'animation d'ouverture du jeu lui-même.
- Les nouveaux menus HD sont uniquement en anglais. Si vous choisissez une autre langue en commençant une
  nouvelle partie, le texte propre au jeu (noms, dialogues, descriptions) la suit, mais nos libellés de
  menu restent en anglais, et certains peuvent sembler incorrects.
- Quand un Pokémon est envoyé, la caméra peut couper alors qu'il est encore en plein saut (un grand
  Pokémon pendant une image) ou après qu'un petit est descendu sous le gros plan. C'est le timing du jeu
  lui-même.
- Les combats ont été vérifiés contre des Pokémon sauvages, en SOS, contre des dresseurs en simple et en
  double, en Battle Royal (dont les quatre petites barres de PV sont celles du jeu) et dans les combats
  Multi de l'Arbre de Combat (où vous choisissez les cibles sur l'écran du jeu, affiché dans le coin).
  Face à deux adversaires, les cartes de cible indiquent l'efficacité de la capacité choisie selon le
  type seulement (un talent comme Lévitation n'est pas pris en compte), et seuls les adversaires peuvent
  être ciblés depuis les cartes HD (l'écran du jeu, L + R, permet de cibler votre partenaire).
- Les écrans qui n'ont pas de version HD affichent l'écran du jeu en grand (la carte de vol) ; Pokémon
  Refresh, le Photo Album, les cartes et la Festi Plaza l'affichent centré.

## Signaler des bugs

Signalez les bugs de Stars Deluxe sur la page GitHub Issues de ce projet (le formulaire "Bug report"
(Rapport de bug)), pas à Azahar ni au plugin USUM One Screen : leurs développeurs ne prennent pas en
charge cette build modifiée. Indiquez l'appareil, la version de l'appli, ce que vous avez fait et ce que
vous avez vu ; une capture d'écran aide. Ajoutez les journaux : sur Android, pendant que le jeu tourne,
appuyez sur Back (ou balayez depuis le bord de l'écran) pour ouvrir le menu en jeu et choisissez
**Export logs** (Exporter les journaux). Cela enregistre un seul zip, nommé `report-<date>-<time>.zip`,
dans le dossier `reports` à l'intérieur du dossier que vous avez choisi comme dossier utilisateur Stars
Deluxe (ouvrez-le avec l'appli Fichiers du téléphone ; il contient les journaux et les paramètres, pas de
sauvegardes). Si l'appli se ferme avant que vous puissiez atteindre ce menu, envoyez les fichiers
eux-mêmes : `log/azahar_log.txt` et `log/azahar_log.old.txt` dans votre dossier utilisateur Stars Deluxe
(chaque lancement déplace le journal de la session précédente vers `.old`, donc récupérez-les juste après
le plantage), plus `sdmc/usum-onescreen.log`. Sur macOS, joignez `usum-onescreen.log` et
`usum-onescreen.ini` depuis `~/Library/Application Support/Stars Deluxe/sdmc/` et `azahar_log.txt`
depuis son dossier `log/`. Vous avez relancé le jeu depuis le bug ? `usum-onescreen.prev.log`, à côté de
`usum-onescreen.log`, est le journal de la session d'avant (depuis beta.10).
Ne joignez et ne mettez jamais en lien de fichiers de jeu, de sauvegardes provenant du jeu de quelqu'un
d'autre, ni de clés.

## Non pris en charge mais signalé comme fonctionnel

- **Steam Deck / PC Linux avec Waydroid** (un testeur, 2 déc.) : ne démarre qu'avec **Settings >
  Graphics > Graphics API: OpenGL ES** (Paramètres > Graphismes > API graphique : OpenGL ES) (Vulkan le
  fait se fermer au démarrage). L'appli Android y tourne via une traduction ARM, donc attendez-vous à ce
  qu'elle soit plus lente que sur un téléphone ou une console portable. Boutons : configurez-les dans
  Settings > Controls (Paramètres > Commandes) (appuyez sur chaque bouton quand c'est demandé ; un
  clavier ou les commandes du Deck, tels que Waydroid les présente, devraient fonctionner de la même
  façon).

## Performances (AYN Thor, résolution 4x)

L'exploration tourne à 60 fps (59.5-59.7 mesurés lors des tests de régression sur le Thor) ; les combats
et les menus tournent aux 30 fps d'origine du jeu. Le premier combat sauvage après le lancement de
l'appli peut saccader brièvement à son début (l'émulateur prépare le code de combat une seule fois) ; les
rencontres suivantes démarrent sans à-coups. Plus de soixante-dix sessions de test de 30 minutes et une
session de 38.8 heures se sont déroulées sans que des ralentissements s'accumulent. Sur les téléphones
dont le GPU est d'une catégorie inférieure à celui du Thor (Adreno en dessous de 730, anciens Mali,
PowerVR), l'appli démarre à la place en 2x sans filtre de textures ; une valeur que vous avez réglée
vous-même est conservée. Si votre appareil a du mal, baissez d'abord la résolution à 1x ou 2x dans les
paramètres de l'appli (une Switch sous Android est passée d'environ 15 à 25-30 fps de cette façon) ;
`fps60 = off` dans `usum-onescreen.ini` donne les 30 fps d'origine du jeu partout.

## Merci aux bêta-testeurs

Merci aux bêta-testeurs du Discord de Stars Deluxe : vos rapports, clips et journaux sont à l'origine de
nombreuses corrections dans chaque version.

- **HXW (Waysel07)**, pour avoir créé la version Windows et chaque correctif Windows depuis.
