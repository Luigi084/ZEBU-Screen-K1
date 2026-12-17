# Créer un thème : cahier des charges

Un thème est **un seul fichier JSON**. Quatre lignes suffisent, tout le reste est déduit.

```json
{
  "name": "Mon thème",
  "bg": "#101012",
  "text": "#f5f3f2",
  "accent": "#e0252d"
}
```

1. Enregistrer le fichier dans `/usr/data/printer_data/config/zebu-screen/themes/mon-theme.json`
   (minuscules, sans espace ni accent dans le nom du fichier).
2. Le vérifier sur un PC, depuis le dossier de [ZEBU Screen](https://github.com/Luigi084/ZEBU-Screen) : `python3 -m zscreen.theme mon-theme.json` (mêmes règles sur les deux écrans). Un thème refusé est écarté et signalé dans `zebu-screen journal`.
3. Relancer avec `zebu-screen relancer`, puis le choisir dans Réglages.

D'autres thèmes se téléchargent depuis l'écran : Réglages → Thème → Plus de thèmes. Ils sont rangés dans `zebu-screen/themes-depot` ; les vôtres, dans `themes`, passent avant. Pour partager le vôtre avec tout le monde : [ZEBU-Screen-themes](https://github.com/Luigi084/ZEBU-Screen-themes).

## Obligatoire

| Clé | Rôle |
|---|---|
| `name` | Nom affiché dans Réglages |
| `bg` | Fond de l'écran |
| `text` | Textes et chiffres |
| `accent` | Couleur de la machine : bouton principal, choix actif, progression |

## Facultatif

| Clé | Rôle | Si absent |
|---|---|---|
| `surface` | Fond des panneaux | entre `bg` et `text` (6 %) |
| `raised` | Dessus des boutons | entre `bg` et `text` (19 %) |
| `line` | Traits, plateau | entre `bg` et `text` (26 %) |
| `muted` | Textes secondaires | `text` adouci |
| `onAccent` | Texte posé sur `accent` | blanc ou noir, le plus lisible |
| `hot` | Chauffe en cours | `#ff8b3d` |
| `ok`, `warn`, `err` | Prêt, attention, erreur | vert, jaune, rouge |
| `radius` | Arrondi des boutons, 0 à 26 | 10 |
| `relief` | Épaisseur des boutons, 0 (plat) à 6 | 4 |
| `background` | `plain` (uni) ou `carbon` (fibre) | `plain` |
| `background_image` | Image de fond, chemin relatif au fichier | aucune |
| `pattern` | Motif dessiné par l'écran : `gradient`, `honeycomb`, `treadplate` ou `carbon3d` ; il remplace l'image | aucun |
| `pattern_relief`, `pattern_scale` | Relief du motif, 0 à 100 ; taille, 50 à 200 | 50, 100 |
| `order` | Place dans la liste des thèmes | à la fin |
| `font`, `font_display` | Polices des textes et des chiffres | Barlow, Barlow Condensed |

Toutes les couleurs s'écrivent `#rrggbb`.

Sur la K1 : `font`, `font_display` et `background_image` sont ignorés (polices Barlow intégrées, pas d'image de fond). Les motifs (`pattern`), eux, sont dessinés : c'est la façon d'avoir un fond travaillé sur la K1.

## Règles à respecter

Le vérificateur les contrôle. Une **erreur** écarte le thème, une **attention** le laisse utilisable.

- `text` sur `bg` : contraste d'au moins 7, pour rester lisible à un mètre.
- `text` sur les boutons, `muted` sur le fond, texte sur `accent` : au moins 4,5.
- `hot`, `ok`, `warn`, `err` sur `bg` : au moins 3. `accent` peut être vif même sur fond clair : ses textes sont assombris tout seuls.
- `hot` et `accent` doivent se distinguer : la chauffe ne doit pas ressembler à un bouton.
- Avec une image de fond, la choisir sombre et peu contrastée (ou claire pour un thème clair).
- Le bouton Urgence reste rouge dans tous les thèmes ; seule sa nuance suit `err`.

## Demander un thème à quelqu'un

Il suffit de donner : le nom, la couleur du fond, la couleur de la machine, boutons plats ou en
relief, arrondis ou carrés, fond uni, carbone ou image.
Exemple : « Carbone vert, fond noir carbone, vert vif, boutons en relief presque carrés ».
