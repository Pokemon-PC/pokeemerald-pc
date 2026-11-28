# Sources de sprites (Gen 6-9, style Gen 5)

> Recherche effectuée le **2026-11-28**. Les conditions d'utilisation des projets communautaires changent
> (et certaines sont « en cours de définition ») : **elles doivent être revérifiées avant toute release**,
> en relisant les pages citées ci-dessous.

## Contexte

Les sprites de combat 2D animés officiels s'arrêtent à la Gen 5 (Noir 2 / Blanc 2, 649 espèces).
Pour les Pokémon Gen 6-9, le port PC de pokeemerald (graphismes « modernes ») a besoin de sprites
**dans le style Gen 5** : pixel art ~96x96, idéalement animés, face + dos + chromatique.
Le projet ne redistribue aucune donnée de ROM Nintendo ; il s'agit de savoir quelles collections
communautaires peuvent être (a) téléchargées par le joueur, ou (b) incluses dans le dépôt si les
conditions le permettent, et comment les créditer.

Rappel général : toutes ces collections représentent des personnages appartenant à
Nintendo / Game Freak / The Pokémon Company. Aucune ne peut donner une vraie licence libre
sur ces personnages ; les « conditions » ci-dessous ne concernent que le travail des artistes.

## Tableau récapitulatif

| Source | Couverture | Style | Animation | Format | Licence/crédits | Utilisable ? |
|---|---|---|---|---|---|---|
| 1. Smogon Sprite Projects (X/Y, Sun/Moon, Sword/Shield + Gen 9) via Pokémon Showdown `gen5*` | Gen 1-9 complet en statique (≈1675 fichiers face, ≈1667 dos, ≈1653 shiny, formes incluses) | BW (Gen 5), 96x96, 15 couleurs | Partielle : ≈1257 GIF face, ≈1139 dos ; Gen 6-8 en partie, Gen 9 très lacunaire | PNG + GIF dans des dossiers web ; dépôt GitHub `smogon/sprites` | Gratuit pour usage non lucratif avec crédit ; X/Y interdit la redistribution ; README GitHub : licence « encore à déterminer », demander d'abord | **Oui pour usage non lucratif avec crédit, téléchargement par le joueur recommandé ; inclusion dans le dépôt seulement après accord écrit** |
| 2. PokéCommunity « DS-style 64x64 » (Gen VI ; Gen VII and Beyond ; Sugimori Palettes) | Gen 1-9 (selon les fils), face + dos, shiny en partie | Style DS/GBA **64x64** (pas BW 96x96) | Non (statique) | PNG en planches/zip via le forum | « Autorisé pour votre hack », créditer le fil (extrait non vérifié directement, page bloquée) | Oui pour un look GBA/DS, **pas pour le look Gen 5 animé** |
| 3a. Radical Red | Gen 1-8(+), 64x64 GBA | DS-style 64x64 (dérivé des ressources PokéCommunity) | Non | Patch ROM (pas de pack de sprites) | Crédits introuvables ; rien n'autorise l'extraction | **Non** (passer par les sources d'origine) |
| 3b. Pokémon Unbound | Gen 1-8, 64x64 | DS-style 64x64 (crédite les fils PokéCommunity) | Non | Patch ROM | Crédits sur le fil PokéCommunity (non lu directement) | **Non** (passer par les sources d'origine) |
| 3c. Elite Redux | Gen 1-9, 64x64 | Probablement ceux de pokeemerald-expansion (non vérifié) | Non | Patch ROM / dépôt | Crédits de sprites non trouvés | **Non** (passer par les sources d'origine) |
| 3d. pokeemerald-expansion (RHH) | Gen 1-9, face/dos/shiny, 64x64 | DS-style 64x64 | Non (quelques animations GBA de « bond ») | Dépôt GitHub | Pas de fichier LICENSE ; demande de créditer RHH ; ressources = fils DS-style PokéCommunity | Oui comme **repli 64x64** (même famille que 2) |
| 4a. Eevee Expo / PokéCommunity « Generation 9 Resource Pack » (Essentials v21.1, Caruban) | Gen 1-9 + Légendes Arceus + Légendes Z-A, face/dos/shiny/icônes | BW 96x96 agrandis x2 (192 px face, 288 px dos) ; option « vanilla » 160 px | Non (PNG statiques) | Zip sur MediaFire (taille non indiquée) | Aucune licence ; « please give the properly credit » ; Gen 6-8 = projets Smogon | Oui pour usage non lucratif avec crédit (mêmes artistes que Smogon) ; **intéressant pour combler la Gen 9 statique** |
| 4b. PokéAPI `sprites` (GitHub) | Gen 1-5 BW (statique + animé face/dos/shiny) ; dossier `other/showdown` (GIF Smogon) | BW officiels + reprises Showdown | Oui (GIF) | Dépôt GitHub | Dépôt sous CC0, mais « images Copyright The Pokémon Company » | Le CC0 ne couvre pas les images ; Gen 1-5 = données Nintendo → **ne pas embarquer** |
| 4c. Showdown `ani` / `ani-back` / `home` | Gen 1-9 | Rendus 3D animés (pas BW) / artwork HOME | Oui (GIF) | Dossiers web | Rips officiels → données Nintendo | **Non** (pas le bon style, et ce sont des rips) |

---

## 1. Smogon / Pokémon Showdown — projets de sprites « style BW »

**URLs**
- Projet X/Y (Gen 6) : <https://www.smogon.com/forums/threads/x-y-sprite-project.3486712/>
- Projet Sun/Moon (Gen 7) : fil épinglé Smogon « Sun/Moon Sprite Project » (page non lue, voir plus bas)
- Projet Gen 8 « et au-delà » (inclut la Gen 9 et désormais la Gen 6) : <https://www.smogon.com/forums/threads/smogon-sprite-project.3647722/>
- Dossiers servis : <https://play.pokemonshowdown.com/sprites/> (`gen5`, `gen5-back`, `gen5-shiny`, `gen5-back-shiny`, `gen5ani`, `gen5ani-back`, `gen5ani-shiny`, `gen5ani-back-shiny`)
- Dépôt de build : <https://github.com/smogon/sprites>
- Crédits Showdown : <https://pokemonshowdown.com/credits>

**Couverture** (comptage des index de dossiers le 2026-11-28, formes et méga incluses) :
- `gen5` ≈ 1675 PNG, `gen5-back` ≈ 1667, `gen5-shiny` ≈ 1653 → **toutes les espèces Gen 6-9 en statique**,
  y compris les plus récentes (Archaludon, Terapagos, Pecharunt, Ogerpon testés : présents).
- `gen5ani` ≈ 1257 GIF, `gen5ani-back` ≈ 1139, `gen5ani-shiny` ≈ 1254, `gen5ani-back-shiny` ≈ 1137.
  Les 649 espèces officielles Gen 1-5 y sont (rips officiels), donc seules quelques centaines d'animations
  Gen 6+ existent. Échantillon : Talonflame, Aegislash, Sylveon, Incineroar, Mimikyu, Toxapex, Corviknight,
  Calyrex animés face+dos ; Greninja, Goodra, Gholdengo, Miraidon face seulement ; Chespin, Decidueye,
  Cinderace, Urshifu, Koraidon, Sprigatito, Fuecoco, Kingambit, Tinkaton… **pas animés**.

**Style** : BW. Règles du projet X/Y : « 96*96 with a transparent background », 15 couleurs,
« In the gen 5 style » ; face et dos statiques obligatoires, shiny puis animation ensuite.
Vérifié : `gen5/sprigatito.png` fait 96x96.

**Animation** : GIF (une image par fichier, pas de planche). Statut : beaucoup de sprites Gen 6
attendent encore le contrôle qualité avant animation ; les animateurs se concentrent sur les générations récentes.

**Format / livraison** : fichiers individuels sur le serveur Showdown (un lien « sprites.zip » prépackagé
est proposé sur l'index, taille non indiquée) ; le dépôt `smogon/sprites` contient les sources et l'outillage.

**Conditions (citations courtes)**
- Fil Gen 8+ (premier message, G.E.Z., 28/02/2019) : « free for use as long as the spriter or the project itself is credited » ;
  « these sprites are free for non-profit use ».
- Fil X/Y (premier message) : « free to use this in any project that is not a for-profit product » ;
  il faut « make a credit page and link back to this thread » ;
  « Please do not redistribute these sprites » ; « not open source » ; pour un usage du projet entier,
  « contact Layell ».
- README `smogon/sprites` : code sous MIT ; les sprites communautaires BW ont une licence « still being determined »
  et il faut contacter l'équipe avant usage (« talk to use first »).
- Page de crédits Showdown : projets X/Y et Sun/Moon menés par Ian Clail [Layell] (et leParagon pour Sun/Moon),
  Sword/Shield mené par leParagon ; crédits individuels par sprite dans les tableurs des fils.
- Fil Sun/Moon : **conditions non lues** (page non récupérée) — supposer les mêmes que X/Y, à vérifier.

**Redistribution dans un projet libre ?** Usage non lucratif avec crédit : **oui**. Redistribuer le lot
complet dans notre dépôt : **non sans accord** (interdit explicitement par le fil X/Y, et le README GitHub
demande de prendre contact). Pas d'usage commercial.

## 2. PokéCommunity — ressources « DS-style 64x64 »

**URLs**
- Gen VI : <https://www.pokecommunity.com/threads/gen-vi-ds-style-64x64-pokemon-sprite-resource.314422/>
- Gen VII and Beyond : <https://www.pokecommunity.com/threads/ds-style-gen-vii-and-beyond-pok%C3%A9mon-sprite-repository-in-64x64.368703/>
- Sugimori Palettes : <https://www.pokecommunity.com/threads/sugimori-palettes-the-ds-style-64x64-pok%C3%A9mon-sprite-resource.336945/>
- Ressource d'origine (Chaos Rush, complétée) : <https://www.pokecommunity.com/threads/the-ds-style-64x64-pok%C3%A9mon-sprite-resource-completed.267728/>

**Couverture** : Gen 1-9 au fil des contributions, face + dos, shiny selon les fils (non vérifié en détail).
**Style** : sprites DS réduits/redessinés au format **GBA 64x64** — ce n'est pas le rendu BW 96x96.
**Animation** : non (statique ; animations GBA « de bond » gérées par le moteur).
**Format** : planches PNG / archives postées dans les fils.

**Conditions** : PokéCommunity bloque les lecteurs automatiques (vérification anti-bot, non contournée).
D'après l'extrait indexé par le moteur de recherche du fil Gen VI : « you ARE allowed to use these for your hack »,
à condition de créditer le fil. **À vérifier en ouvrant les fils à la main.**

**Utilisable ?** Oui en repli « look GBA amélioré », pas pour l'objectif Gen 5 animé.

## 3. Sprites des hacks Radical Red, Unbound, Elite Redux (et pokeemerald-expansion)

- **Radical Red** (FireRed) : sprites 64x64 de style DS jusqu'à la Gen 8+. Aucune page de crédits de sprites trouvée ;
  le jeu est distribué sous forme de patch. Rien n'autorise l'extraction de ses graphismes.
  **Crédits introuvables.**
- **Pokémon Unbound** (FireRed, Skeli) : la section crédits du fil (<https://www.pokecommunity.com/threads/pokemon-unbound-completed.382178/>)
  cite les ressources « DS-style 64x64 » (Gen VI, Sugimori Palettes, etc.) d'après les extraits du moteur de recherche ;
  page non lue directement.
- **Elite Redux** (Emerald) : **crédits de sprites introuvables** ; il dérive d'Inclement Emerald et probablement
  des sprites de pokeemerald-expansion (non vérifié).
- **pokeemerald-expansion** (RHH) — <https://github.com/rh-hideout/pokeemerald-expansion> :
  `CREDITS.md`, section « Resources », cite les fils PokéCommunity Sugimori Palettes (t=336945),
  DS Style Gen VI (t=314422) et Gen VII and Beyond (t=368703). Pas de fichier LICENSE. Le README demande :
  « please credit RHH (Rom Hacking Hideout) ». Sprites 64x64 face/dos/shiny pour Gen 1-9.

**Conclusion** : ces hacks ne sont pas des sources en soi ; leurs sprites Gen 6-9 viennent des ressources
communautaires DS-style 64x64 (section 2). Ne rien extraire des ROM patchées ; si on veut ce style, prendre
les sources d'origine (ou pokeemerald-expansion, qui est déjà au format pokeemerald) avec leurs crédits.

## 4. Autres projets

### 4a. « Generation 9 Resource Pack » pour Pokémon Essentials v21.1 (Caruban)
- URLs : <https://eeveeexpo.com/resources/1101> ; <https://www.pokecommunity.com/threads/generation-9-resource-pack-v21-1.527398/> (bloqué en lecture automatique).
- Couverture : sprites Gen 1-9 redimensionnés + Légendes Arceus + Légendes Z-A (Méga Dimension) ; dossiers Back, Back shiny, Icons, Icons shiny.
- Style : BW 96x96 agrandis x2 (« 192px for the front sprites », « 288px for the back sprites ») ; option « vanilla style » 160 px.
- Animation : non indiquée → PNG statiques.
- Format : zip sur MediaFire, taille non indiquée.
- Crédits : Gen 6/7/8 = « All Contributors To Smogon » X/Y, Sun/Moon, Sword/Shield ; Gen 9 = KingOfThe-X-Roads, Mak, Caruban, jinxed,
  leParagon, Sopita_Yorita, Azria, Mashirosakura, JordanosArt, Abnayami, OldSoulja, Katten, Divaruta 666, Clara, Skyflyer,
  AshnixsLaw, ace_stryfe ; tableur de crédits par sprite lié depuis la page.
- Conditions : **aucune licence** ; seulement « please give the properly credit ». À traiter comme les projets Smogon
  (non lucratif, crédit), redistribution du lot non explicitement autorisée.

### 4b. PokéAPI `sprites` — <https://github.com/PokeAPI/sprites>
- Contient les sprites BW officiels Gen 1-5 (statiques et animés, face/dos/shiny/femelle), les sprites 3DS/Switch
  officiels, et `other/showdown` (GIF repris de Showdown, « designed by the Smogon community »).
- `LICENCE.txt` : dépôt sous CC0 1.0 mais « All image contents within are Copyright The Pokémon Company ».
  Le CC0 ne vaut donc pas pour les images. Les dossiers Gen 1-5 sont des **données officielles** : ne pas les embarquer.

### 4c. Showdown `ani`, `ani-back`, `dex`, `home`
- Rendus 3D animés des modèles officiels (`ani*`) et artworks HOME : rips officiels, et **pas** le style Gen 5. Exclus.

### Non retenus / non trouvés
- « Pokemon Sprite Archive », ressources Reborn/Insurgence : aucune collection Gen 6-9 BW animée avec conditions claires trouvée.
- Pokémon Infinite Fusion : hors sujet.

---

## Recommandation

1. **Source principale : projets Smogon (Showdown `gen5*`)**. C'est la seule collection **complète Gen 6-9** dans le vrai style BW 96x96,
   avec face, dos et shiny, et la seule qui a des **animations** BW pour une partie des Gen 6-9.
2. **Mode de livraison : téléchargement par le joueur** (comme pour la ROM). Le jeu (ou le launcher) propose de récupérer
   les sprites depuis `play.pokemonshowdown.com/sprites/gen5*` (ou une copie de `smogon/sprites`) et les met en cache localement.
   Ne pas inclure le lot dans le dépôt : le fil X/Y interdit la redistribution et le README GitHub dit que la licence est
   en cours de définition.
3. **Ordre de priorité par espèce** : `gen5ani*` (GIF animé) → sinon `gen5*` (PNG statique, avec une légère animation
   procédurale de « respiration » côté moteur) → sinon repli 64x64 (pokeemerald-expansion / DS-style) agrandi.
4. **Avant toute release** : écrire à l'équipe Smogon (fil du Sprite Project ou Discord, contact Layell / leParagon)
   pour (a) confirmer l'usage dans un port libre non commercial, (b) demander si l'inclusion dans le dépôt est permise.
   Sans réponse écrite, rester sur le téléchargement par le joueur.
5. Gen 9 statique manquante dans un cas particulier : le Generation 9 Resource Pack (mêmes artistes) peut servir de
   référence, avec ses crédits, après réduction x0,5.
6. Ne jamais extraire de sprites de Radical Red, Unbound ou Elite Redux, ni des rips officiels (`ani`, `home`, PokéAPI Gen 1-5).

## Comment créditer

Écran de crédits du jeu + fichier `CREDITS` / README, avec lien vers les fils :

```
Sprites de combat Gen 6-9 au style Noir/Blanc :
  Smogon X/Y Sprite Project, Sun/Moon Sprite Project et Smogon Sprite Project
  (Gen 8-9), menés par Layell (Ian Clail) et leParagon, et tous leurs contributeurs.
  https://www.smogon.com/forums/threads/x-y-sprite-project.3486712/
  https://www.smogon.com/forums/threads/smogon-sprite-project.3647722/
  Distribués via Pokémon Showdown (play.pokemonshowdown.com).
  Crédits individuels : voir les tableurs liés dans ces fils.

Battle sprites for Gen 6-9 in Black/White style:
  Smogon X/Y Sprite Project, Sun/Moon Sprite Project and Smogon Sprite Project
  (Gen 8-9), led by Layell (Ian Clail) and leParagon, and all their contributors.
  Used for non-profit purposes only.

Pokémon © Nintendo / Creatures Inc. / GAME FREAK inc. / The Pokémon Company.
Projet de fan non officiel et non commercial.
```

Si le repli 64x64 est utilisé, ajouter :

```
Sprites 64x64 de style DS : DS-Style 64x64 Pokémon Sprite Resource (Chaos Rush et contributeurs),
Gen VI DS-Style 64x64 Sprite Resource, DS-style Gen VII and Beyond Sprite Repository,
Sugimori Palettes (PokéCommunity), via pokeemerald-expansion de RHH (Rom Hacking Hideout).
```

Si des sprites du Generation 9 Resource Pack sont utilisés : citer Caruban et la liste d'artistes Gen 9 de la section 4a.

## Conditions non trouvées ou non vérifiées

- Fil Smogon **Sun/Moon Sprite Project** : premier message non lu.
- Fils **PokéCommunity** (DS-style Gen VI, Gen VII and Beyond, Sugimori Palettes, Gen 9 pack, Unbound) : pages bloquées par
  la vérification anti-bot ; seules des citations indexées par le moteur de recherche sont rapportées.
- **Radical Red** et **Elite Redux** : aucun crédit de sprites trouvé.
- **smogon/sprites** : licence des sprites communautaires officiellement « en cours de définition ».
