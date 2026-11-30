# Graphismes « Moderne » du port PC d'Émeraude

Tout est optionnel et ne change que l'affichage, jamais le jeu : la ROM GBA se
construit toujours à l'identique (`check_gba_sources.py`), le code PC est dans
`src/platform_pc/` ou sous `#ifdef PLATFORM_PC`. Chaque amélioration revient
d'elle-même aux graphismes GBA quand ce dont elle a besoin manque.

## Réglages (`config.ini`)

```ini
[graphics]
style = modern          ; original = exactement la cartouche
battle_sprites = 1      ; sprites de combat animés de Noir 2 / Blanc 2
gen5_rom =              ; ROM Noir 2 / Blanc 2 si elle n'est ni à côté du jeu ni dans rom_dir
hd_text = 1             ; texte net à la résolution de la fenêtre (police TrueType)
hd_text_font =          ; police .ttf/.otf (défaut : celle du système, Segoe UI sous Windows)
day_night = 1           ; dehors, la lumière suit l'horloge du jeu (aube, crépuscule, nuit)
hd_dir = mods/hd        ; packs HD (hd_index.tsv fusionné par le gestionnaire de mods)

[video]
renderer = opengl       ; opengl (shaders) ou sdl
shader = sharp          ; sharp (pixels nets et réguliers), lcd (écran GBA), crt, smooth, nearest
filter = none           ; none, smooth (bilinéaire), scale2x ou xbr
smooth = 1              ; en phase avec un écran 60 Hz (120, 240…) : ni saccade ni déchirure
widescreen = 0          ; 1 = 16:9 sur la carte (menus et combats restent en 3:2)
```

Variables de test : `PEM_GFX=original|modern`, `PEM_FILTER`, `PEM_WIDE`,
`PEM_SMOOTH`, `PEM_RENDERER=opengl|sdl`, `PEM_SHADER`, `PEM_HIDDEN=1` (fenêtre cachée : tests du vrai rendu sans rien afficher), `PEM_HD_TEXT`, `PEM_DAY_NIGHT`, `PEM_HOUR=h.h` (heure forcée), `PEM_TEXT_FONT`, `PEM_HD_DIR`, `PEM_HD_DUMP=f.tsv`
(relève les tuiles affichées et leurs empreintes), `PEM_SHOT_OUTPUT=1` (capture
de l'image agrandie/filtrée), `PEM_DATA_DIR`, `PEM_GEN5_ROM`,
`PEM_G5_RATE` (images GBA par pas d'animation DS, 2 par défaut),
`PEM_G5_OPP_DX/DY`, `PEM_G5_PLR_DX/DY` (placement), `PEM_TEST_FOE` /
`PEM_TEST_MON` (espèces du combat de test `PEM_TEST=battle@N`).

## Ce que fait chaque partie

| Partie | Fichiers | État |
|---|---|---|
| Sprites de combat Noir 2 / Blanc 2 | `hd/nds_pc.c`, `hd/gen5_pc.c`, `hd/battle_hd_pc.c`, remplacement d'OAM dans `gpu_pc.c` | ✅ testé en jeu |
| Filtres (Scale2x, xBR) | `hd/filter_pc.c` | ✅ (xBR ≈ 6 ms/image) |
| 16:9 | `gpu_pc.c` (côtés), `hd/wide_pc.c`, accesseur dans `field_camera.c` | ✅ sur la carte |
| Fluidité 60 Hz | `video_pc.c` (vsync), `irq_pc.c`, `audio_pc.c` (débit suivi) | 🟡 compilé, à essayer avec une fenêtre |
| Texte HD | `hd/text_hd_pc.c`, crochets dans `text.c` et `window.c`, `third_party/stb_truetype.h` | ✅ dialogues, menus, combat |
| Rendu OpenGL | `hd/gl_pc.c`, `video_pc.c` | ✅ shaders sharp / lcd / crt / smooth / nearest ; repli sur le rendu SDL |
| Jour / nuit | `hd/daynight_pc.c`, teinte dans `gpu_pc.c` | ✅ dehors, sur la carte ; les fenêtres de texte et menus ne changent pas |
| Packs HD | `hd/hdpack_pc.c`, `third_party/stb_image.h`, vecteurs `tests/vecteurs/hd_empreintes.tsv` | ✅ tuiles BG 4bpp et 8bpp (dont fonds affines, sans rotation à l'intérieur de la tuile), sprites non affines ; palettes seules à faire |

### Sprites Noir 2 / Blanc 2

Au premier lancement, l'archive `a/0/0/4` de la ROM du joueur (Noir 2 ou
Blanc 2, toute langue, cherchée à côté du jeu, dans le dossier courant puis
dans `rom_dir`) est décompressée dans `pc_data/gen5/pokegra.bin` (≈ 44 Mo,
4 s). Rien n'est livré ni commité. Le moteur refait l'animation du DS
(planche de morceaux, cellules OAM, animations SRT, multicellules) ; la
première image est identique au pixel près à l'image fixe de la ROM pour
660 vues sur 1298 et à moins de 5 % pour 1198 (le reste : poses différentes).

Le sprite GBA du combattant sert de « marionnette » : position, échelle
(sortie de Poké Ball), rotation, clignotement, fondus et teintes (calculées en
comparant la palette affichée à la palette de base) s'appliquent au sprite
Noir 2. Formes : Zarbi, Morphéo, Deoxys (forme Vitesse, comme Émeraude),
femelles quand Noir 2 en a. Restent en GBA : Spinda (taches), Clone, et tout
ce qui n'est pas dans l'écran de combat.

### Rendu OpenGL

L'image finie (après filtres, packs HD et texte HD) devient une texture
OpenGL 2.1 dessinée par un shader, dans un framebuffer de la taille de la
fenêtre (gardant les proportions, bandes noires sinon), puis copiée à
l'écran. `sharp` (défaut) est la méthode « sharp-bilinear » (Themaister,
domaine public) : les pixels restent nets et de taille égale même quand la
fenêtre n'est pas un multiple entier (plein écran 1080p = ×6,75). `lcd`
imite l'écran de la GBA (grille fine, couleurs un peu adoucies), `crt` un
écran cathodique (lignes de balayage, masque). Les fonctions OpenGL sont
chargées à l'exécution (aucune dépendance de compilation) ; si OpenGL ne
démarre pas, le rendu SDL reprend.

### Jour / nuit

Sur les cartes extérieures (`IsMapTypeOutdoors`), l'image est teintée selon
l'heure du jeu : horloge de la cartouche + décalage de la sauvegarde, lu comme
`RtcCalcLocalTime()` mais dans une variable à part (aucune variable du jeu
n'est modifiée). Aube rosée (vers 6 h), jour identique au GBA (8 h-17 h),
crépuscule orangé (18 h 30), nuit bleutée (21 h 30-4 h 30), avec un passage
progressif. Le fond 0 (fenêtres de texte, menus) n'est pas teinté ; les
pixels des packs HD reçoivent la même teinte. À venir : lumières (fenêtres
éclairées, lampadaires) via les packs HD.

### Texte HD

Chaque lettre dessinée par `RenderText()` est notée (fenêtre, position,
caractère, couleurs, somme de contrôle des pixels). À l'affichage (sortie 4×),
les pixels de cette lettre sont redessinés avec la police TTF tant que la
fenêtre contient encore exactement ces pixels. Sinon (effacée, recouverte,
effets de couleur, symboles sans équivalent Unicode, fond transparent) : les
pixels GBA. Limite connue : l'espacement suit les cases du jeu, une lettre
étroite dans une case large laisse un petit vide (« PARTI E »).

### Packs HD (format convenu avec la plateforme de modding)

`<hd_dir>/hd_index.tsv`, une ligne par remplacement, séparateur tabulation :

```
tile|obj  empreinte  empreinte_palette|*  largeur  hauteur  echelle  fichier.png
```

Empreinte = XXH64 (graine 0, 16 chiffres hexa minuscules) des octets de la
tuile en VRAM (32 en 4bpp) ou de l'image du sprite (tuiles en ordre 1D) ;
palette = XXH64 des 16 couleurs (32 octets BGR555, bit 15 à 0), `*` = toute
palette. Tuile 8bpp (fond texte 8bpp ou fond affine, comme le logo du titre) :
empreinte sur 64 octets, palette = les 256 couleurs de fond (512 octets). PNG RGBA de taille exacte (largeur×échelle, hauteur×échelle) ; alpha
< 128 = rendu d'origine ; chemin du fichier : 199 octets au plus. Relevé
`PEM_HD_DUMP` : lignes `tile` (empreinte, palette, 32 octets, 16 couleurs) et
`obj` (empreinte, palette, largeur, hauteur, octets en ordre 1D, couleurs). Les packs sont des mods (`mod.json` + `hd/`) que le
gestionnaire fusionne en un seul index (voir `docs/modding/15-packs-hd.md` de
la plateforme).

## Voir aussi

- `SPRITES_SOURCES.md` : sprites communautaires des générations 6 à 9 (Smogon), licences et crédits.
- `SPRITES_SWITCH_PLAN.md` : rendu des modèles 3D Switch du joueur en sprites style Gen 5.
