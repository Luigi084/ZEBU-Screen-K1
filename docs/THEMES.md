# Making a theme

A theme is **one JSON file**. Four lines are enough; everything else is derived.

```json
{
  "name": "My theme",
  "bg": "#101012",
  "text": "#f5f3f2",
  "accent": "#e0252d"
}
```

1. Save it as `/usr/data/printer_data/config/zebu-screen/themes/my-theme.json` (lowercase, no spaces).
2. Check it on a PC, from the [ZEBU Screen](https://github.com/Luigi084/ZEBU-Screen) folder: `python3 -m zscreen.theme my-theme.json` (same rules on both screens). A refused theme is skipped and noted in `zebu-screen log`.
3. Run `zebu-screen restart`, then pick it in Settings.

More themes can be downloaded from the screen: Settings → Theme → More themes. They are kept in `zebu-screen/themes-depot`; yours, in `themes`, come first. To share yours with everyone: [ZEBU-Screen-themes](https://github.com/Luigi084/ZEBU-Screen-themes).

| Key | Role | Default |
|---|---|---|
| `name`, `bg`, `text`, `accent` | name, background, text, machine colour | required |
| `surface`, `raised`, `line` | panels, button faces, lines | mixed from `bg` and `text` |
| `muted`, `onAccent` | secondary text, text on `accent` | derived |
| `hot`, `ok`, `warn`, `err` | heating, ready, warning, error | orange, green, yellow, red |
| `radius` | button corners, 0 to 26 | 10 |
| `relief` | button depth, 0 (flat) to 6 | 4 |
| `background` | `plain` or `carbon` | `plain` |
| `background_image` | picture, path relative to the file | none |
| `pattern` | pattern drawn by the screen: `gradient`, `honeycomb`, `treadplate` or `carbon3d`; replaces the picture | none |
| `pattern_relief`, `pattern_scale` | pattern relief, 0 to 100; size, 50 to 200 | 50, 100 |
| `order` | place in the theme list | last |
| `font`, `font_display` | text and number fonts | Barlow, Barlow Condensed |

Colours are written `#rrggbb`. The checker wants a contrast of 7 for `text` on `bg`, 4.5 for text on
buttons and secondary text, 3 for status colours. The emergency button stays red in every theme.

On the K1: `font`, `font_display` and `background_image` are ignored (built-in Barlow fonts, no background picture). Patterns (`pattern`) are drawn, though: that is how to get a textured background on the K1.
