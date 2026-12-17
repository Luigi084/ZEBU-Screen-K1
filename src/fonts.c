/* ZEBU Screen K1 - polices Barlow et icônes Material Design, à toutes les tailles.
 * Les fichiers TTF sont lus une fois ; chaque taille est créée à la demande (tiny_ttf, glyphes en cache).
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "fonts.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *FILES[F_COUNT] = {"barlow-500.ttf", "barlow-700.ttf", "barlow-condensed-600.ttf", "icons.ttf"};
static char *data[F_COUNT];
static size_t len[F_COUNT];

#define MAX_SIZES 48
static struct { fam_t f; int size; lv_font_t *font; } made[F_COUNT * MAX_SIZES];
static int nmade;

bool fonts_init(const char *here)
{
    bool ok = true;
    for (int i = 0; i < F_COUNT; i++) {
        char p[600];
        snprintf(p, sizeof p, "%s/assets/%s", here, FILES[i]);
        data[i] = read_file(p, &len[i]);
        if (!data[i]) { fprintf(stderr, "Police introuvable : %s\n", p); ok = false; }
    }
    return ok;
}

const lv_font_t *font(fam_t f, int size)
{
    for (int i = 0; i < nmade; i++)
        if (made[i].f == f && made[i].size == size) return made[i].font;
    if (!data[f] || nmade == COUNT(made)) return LV_FONT_DEFAULT;
    /* les grands chiffres n'ont que quelques glyphes : petit cache ; le texte courant en a plus */
    int cache = size >= 60 ? 24 : f == F_ICON ? 48 : 160;
    lv_font_t *ft = lv_tiny_ttf_create_data_ex(data[f], len[f], size, LV_FONT_KERNING_NORMAL, cache);
    if (!ft) return LV_FONT_DEFAULT;
    if (f != F_ICON) ft->fallback = NULL;
    made[nmade].f = f;
    made[nmade].size = size;
    made[nmade].font = ft;
    nmade++;
    return ft;
}

/* Icônes Material Design (Pictogrammers) : nom -> caractère, comme zscreen/icons.py */
static const struct { const char *name; const char *utf8; } ICONS[] = {
    {"home", "\U000f02dc"}, {"thermometer", "\U000f050f"}, {"arrow-all", "\U000f0041"},
    {"folder-outline", "\U000f0256"}, {"cog", "\U000f0493"}, {"play-box-multiple", "\U000f0d19"},
    {"printer-3d", "\U000f042b"}, {"printer-3d-nozzle", "\U000f0e5b"}, {"radiator", "\U000f0438"},
    {"fan", "\U000f0210"}, {"pause", "\U000f03e4"}, {"play", "\U000f040a"}, {"stop", "\U000f04db"},
    {"close", "\U000f0156"}, {"check", "\U000f012c"}, {"chevron-left", "\U000f0141"},
    {"chevron-right", "\U000f0142"}, {"chevron-up", "\U000f0143"}, {"chevron-down", "\U000f0140"},
    {"arrow-up", "\U000f005d"}, {"arrow-down", "\U000f0045"}, {"home-outline", "\U000f06a1"},
    {"alert-octagon", "\U000f0029"}, {"alert", "\U000f0026"}, {"power", "\U000f0425"},
    {"restart", "\U000f0709"}, {"speedometer", "\U000f04c5"}, {"water-percent", "\U000f058e"},
    {"arrow-expand-vertical", "\U000f084f"}, {"backspace-outline", "\U000f0b5c"},
    {"clock-outline", "\U000f0150"}, {"flag-checkered", "\U000f023c"}, {"layers-outline", "\U000f09fe"},
    {"palette-outline", "\U000f0e0c"}, {"weather-night", "\U000f0594"}, {"snowflake", "\U000f0717"},
    {"tray-arrow-up", "\U000f011d"}, {"tray-arrow-down", "\U000f0120"}, {"folder", "\U000f024b"},
    {"tune-variant", "\U000f1542"}, {"printer-3d-off", "\U000f1b0e"}, {"engine-off", "\U000f0a46"},
    {"fire", "\U000f0238"}, {"grid", "\U000f02c1"}, {"flash", "\U000f0241"}, {"console", "\U000f018d"},
    {"brightness-6", "\U000f00df"}, {"thermometer-lines", "\U000f0510"}, {"swap-horizontal", "\U000f04e1"},
    {"video", "\U000f0567"}, {"lightbulb", "\U000f0335"}, {"lightbulb-on", "\U000f06e8"}, {"file-outline", "\U000f0224"},
    {"refresh", "\U000f0450"}, {"cloud-download-outline", "\U000f0b7d"}, {"delete-outline", "\U000f09e7"}, {"translate", "\U000f05ca"}, {"wifi", "\U000f05a9"},
    {"wifi-strength-1", "\U000f091f"}, {"wifi-strength-2", "\U000f0922"}, {"wifi-strength-3", "\U000f0925"},
    {"wifi-strength-4", "\U000f0928"}, {"lock", "\U000f033e"}, {"eye", "\U000f0208"}, {"eye-off", "\U000f0209"},
    {"arrow-up-bold", "\U000f0737"},
};

const char *icon(const char *name)
{
    if (!name || !name[0]) return "";
    for (int i = 0; i < COUNT(ICONS); i++)
        if (!strcmp(ICONS[i].name, name)) return ICONS[i].utf8;
    return "";
}
