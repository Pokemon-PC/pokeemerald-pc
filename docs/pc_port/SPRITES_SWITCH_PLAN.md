# Sprites des Pokémon de la 6e à la 9e génération rendus depuis les jeux Switch du joueur

Plan (pas encore codé). Étapes 1 à 3 de la modernisation d'abord.
Rédigé le 2026-11-28.

## But

Les sprites 2D officiels s'arrêtent à Noir 2 / Blanc 2 (649 espèces + formes,
déjà pris dans la ROM du joueur, voir `src/platform_pc/hd/gen5_pc.c`). Pour les
Pokémon des générations 6 à 9, il n'existe que des modèles 3D. Le plan : **rendre
ces modèles 3D en sprites animés dans le style de la 5e génération**, sur la
machine du joueur, à partir de **ses propres** jeux Switch :

- **Pokémon Épée / Bouclier** (+ DLC) : environ 660 espèces dans l'archive
  `romfs/bin/archive/pokemon/` (875 fichiers `pmNNNN_FF.gfpak` dans la RomFS
  extraite d'Épée sur ce PC) ;
- **Pokémon Écarlate / Violet** (plus tard, l'utilisateur fournira les données) :
  complète les espèces de la 9e génération et celles absentes d'Épée.

Le résultat a le même format que les sprites de Noir 2 (image 96×96 environ,
16 couleurs, face, dos, chromatique, animation en boucle) et passe par le même
chemin d'affichage en combat : le jeu ne voit aucune différence.

## Règles (non négociables)

1. **Seulement les jeux du joueur, extraits par lui.** Le joueur fournit la RomFS
   qu'il a extraite lui-même (par exemple « Extract Data » d'un émulateur, avec
   ses propres clés). Le port ne déchiffre aucun NSP/XCI et ne contient aucune clé.
2. **Rien ne part de la machine.** Les sprites rendus sont un cache local
   (`pc_data/switch_sprites/`), jamais dans le dépôt, le paquet ou une sauvegarde
   partagée. Le dépôt ne contient que le code du rendu.
3. **Optionnel.** Réglage `[graphics]` du `config.ini` ; sans RomFS, le jeu garde
   les sprites Noir 2 / GBA.

## Entrées

| Jeu | Où (dans la RomFS du joueur) | Conteneur | Compression | Modèle | Textures | Animations |
|---|---|---|---|---|---|---|
| Épée / Bouclier | `bin/archive/pokemon/pmNNNN_FF.gfpak` (NNNN = n° national, FF = forme) | GFLXPACK (vérifié : version 0x1000, table de fichiers à 0x40, entrées de 0x18 octets) | **LZ4** (type 2, vérifié sur `pm0006_00.gfpak`) : format ouvert (BSD) | GFBMDL (FlatBuffers) | BNTX (BC1/BC3/BC4/BC5/BC7, swizzle bloc linéaire Tegra) | GFBANM (FlatBuffers), dont l'attente en combat (« wait ») |
| Écarlate / Violet | `pokemon/data/pmNNNN/pmNNNN_FF_GG/*` dans le TRPFS (`arc/data.trpfs` + `data.trpfd`) | TRPFS/TRPAK (FlatBuffers, noms hachés FNV-1a 64) | **Oodle Kraken** : à résoudre (voir Risques) | TRMDL + TRMSH + TRMBF + TRMTR | BNTX | TRANM / TRACM |

Les formats FlatBuffers ont des schémas publics (projets de la communauté de
modding : Switch Toolbox, pkNX, SV-Research, Trinity) : à relire pour les
licences avant de reprendre quoi que ce soit ; l'implémentation sera écrite
dans le projet (C ou Rust, voir « Où mettre le code »).

## Chaîne de rendu (par espèce, forme, sexe, chromatique)

1. **Lire** : trouver le `.gfpak` de l'espèce (n° national + forme), décompresser
   (LZ4), extraire GFBMDL, BNTX (normal et `_rare` pour le chromatique), GFBANM.
2. **Décoder** : maillages (positions, normales, UV, poids/os), squelette, textures
   (déswizzle + décodage BCn → RGBA), matériaux (texture d'albédo, éventuellement
   masques de couleur).
3. **Poser** : animation d'attente en combat (« battle wait » / « idle ») échantillonnée
   à 30 images/s ; boucle complète (souvent 1 à 3 s).
4. **Rendre** chaque image hors écran :
   - caméra orthographique, deux vues : **face** (3/4 avant, comme Noir 2) et **dos**
     (3/4 arrière) ; cadrage calculé une fois pour toute l'animation (boîte
     englobante de toutes les poses) ;
   - éclairage plat de style « cel-shading » : 2 ou 3 niveaux de lumière, sans
     ombre portée ;
   - rendu en 4× (384×384) avec anticrénelage, puis
5. **Pixeliser dans le style Gen 5** :
   - réduction à la taille cible (la taille du sprite suit la taille réelle de
     l'espèce, comme Noir 2 : un Pokémon de 0,3 m occupe ~30 px, un de 2 m ~90 px) ;
   - contour noir/sombre d'1 px autour de la silhouette et sur les grandes ruptures
     de profondeur (tampon de profondeur et de normales) ;
   - **palette de 16 couleurs** (dont la transparence) commune à toutes les images
     de l'animation : quantification (médiane ou k-moyennes dans un espace Lab) puis
     tramage léger ou sans tramage ; la palette chromatique est calculée sur les
     mêmes pixels avec les textures `_rare`, index pour index (le jeu reprend alors
     la même mécanique que pour Noir 2 : mêmes indices, autre palette) ;
   - point d'origine au sol (sous les pieds, ou sous le Pokémon s'il vole) ;
   - nombre d'images réduit : images identiques fusionnées, durées gardées.
6. **Stocker** dans le cache local : `pc_data/switch_sprites/NNNN_FF_{f|b}[_f].pgs`
   (format simple : en-tête, palettes normale/chromatique, images indexées
   compressées, durées, origine). Le rendu est déterministe : un fichier de
   version invalide le cache quand l'algorithme change.

Ordre de priorité des sources pour une espèce : Noir 2 (vrais sprites) → rendu
Épée/Bouclier → rendu Écarlate/Violet → sprites communautaires créditées
(voir `SPRITES_SOURCES.md`) → sprite GBA.

## Où mettre le code

- Un **outil séparé** de rendu (« pkpc-sprite3d »), lancé une fois par le
  lanceur ou au premier démarrage avec une barre de progression : le rendu de
  ~1000 formes × 2 vues × ~60 images prend du temps (estimation : 10 à 30 min sur
  le GPU). Il doit pouvoir reprendre où il s'est arrêté.
- Rendu GPU par OpenGL 3.3 (ou Vulkan) hors écran ; à défaut, rastériseur
  logiciel (plus lent, mais sans dépendance).
- À coordonner avec la plateforme de modding (`plateforme/`, crates `pkpc-3d`,
  `pkpc-formats`, `pkpc-gfx`) : les lecteurs GFPAK/BNTX/GFBMDL y ont leur place,
  partagés avec les autres ports (HGSS, Platine, fangame « Pokémon Coalition »).
- Le port Émeraude ne fait que **lire** le cache (`.pgs`) : aucun code 3D dans le jeu.

## Lien avec Pokémon Émeraude

Émeraude ne contient que les 386 premières espèces : toutes ont un sprite Noir 2.
Le rendu Switch sert donc :
- au fangame « Pokémon Coalition » (pokeemerald-expansion + port PC), qui ajoute
  les générations 6 à 9 ;
- aux autres ports et à la plateforme de mods (Pokémon ajoutés par des mods) ;
- éventuellement à un style « 3D rendu » pour toutes les espèces (option).

## Risques et questions ouvertes

- **Oodle (Écarlate/Violet)** : la décompression Kraken n'a pas d'implémentation
  officielle libre. Pistes : (a) décompresseur libre issu de la rétro-ingénierie
  (« ooz » et dérivés) — vérifier la licence et la fiabilité ; (b) utiliser le
  décompresseur déjà présent dans le code du jeu, recompilé comme pour Let's Go
  (`switch-pokemon-pc-port`) ; (c) demander au joueur une RomFS déjà décompressée
  par ses outils. À trancher avec l'utilisateur.
- **Style** : un rendu 3D réduit ne ressemble pas toujours à du pixel art fait à la
  main. Prévoir un réglage de netteté du contour, de la palette et une échelle par
  espèce (table de corrections), et comparer avec des sprites Noir 2 de Pokémon
  présents dans les deux jeux (par exemple Dracaufeu, Lucario) pour régler l'outil.
- **Animations** : les animations « wait » de combat d'Épée sont assez amples ;
  limiter l'amplitude du mouvement de caméra (cadrage fixe) pour que le sprite ne
  « nage » pas dans son cadre.
- **Temps de rendu** et taille du cache (estimation : 50 à 150 Mo).
- **Formes et sexes** : table de correspondance national/forme entre Émeraude
  (ou pokeemerald-expansion), Noir 2 et Épée à écrire et tester.

## Étapes prévues

1. Lecteur GFPAK + LZ4 + liste des espèces/formes présentes (test sur la RomFS d'Épée).
2. BNTX → PNG (déswizzle Tegra + BCn), vérifié visuellement.
3. GFBMDL → maillage + squelette, affichage d'une pose de repos.
4. GFBANM → animation d'attente, rendu d'une boucle en PNG.
5. Pixelisation Gen 5 (contour, palette, cadrage) ; comparaison avec Noir 2.
6. Cache `.pgs` + lecture dans le port (même chemin que `gen5_pc.c`).
7. Écarlate / Violet quand l'utilisateur fournit les données (après le choix Oodle).
