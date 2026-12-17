/* ZEBU Screen K1 - thèmes : lecture, couleurs déduites (docs/THEMES.md)
 * Même calcul que zscreen/theme.py de ZEBU Screen.
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "theme.h"
#include "patterns.h"
#include "util.h"

#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

theme_t themes[MAX_THEMES];
int theme_count;
const theme_t *TH = &themes[0];

static int ch(rgb_t c, int i) { return (int)((c >> (16 - 8 * i)) & 0xff); }

rgb_t mix(rgb_t a, rgb_t b, double k)
{
    rgb_t out = 0;
    for (int i = 0; i < 3; i++) {
        int x = ch(a, i), y = ch(b, i);
        int v = (int)lround(x + (y - x) * k);
        out = (out << 8) | (rgb_t)CLAMP(v, 0, 255);
    }
    return out;
}

static double luminance(rgb_t c)
{
    double v[3];
    for (int i = 0; i < 3; i++) {
        double x = ch(c, i) / 255.0;
        v[i] = x <= 0.03928 ? x / 12.92 : pow((x + 0.055) / 1.055, 2.4);
    }
    return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2];
}

double contrast(rgb_t a, rgb_t b)
{
    double x = luminance(a), y = luminance(b);
    if (x < y) { double t = x; x = y; y = t; }
    return (x + 0.05) / (y + 0.05);
}

/* comme Qt.darker / Qt.lighter : valeur (HSV) divisée ou multipliée */
static rgb_t scale_value(rgb_t c, double f)
{
    double r = ch(c, 0), g = ch(c, 1), b = ch(c, 2);
    double mx = fmax(r, fmax(g, b));
    if (mx <= 0) return f > 1 ? mix(c, 0xffffff, fmin(1, f - 1)) : c;
    double nmx = fmin(255, mx * f), k = nmx / mx;
    rgb_t out = ((rgb_t)CLAMP((int)lround(r * k), 0, 255) << 16) | ((rgb_t)CLAMP((int)lround(g * k), 0, 255) << 8) |
                (rgb_t)CLAMP((int)lround(b * k), 0, 255);
    if (mx * f > 255) out = mix(out, 0xffffff, fmin(1, (mx * f - 255) / 255));   /* désature au-delà du blanc */
    return out;
}
rgb_t darker(rgb_t c, double f) { return scale_value(c, 1 / f); }
rgb_t lighter(rgb_t c, double f) { return scale_value(c, f); }

static bool parse_color(const cJSON *o, const char *key, rgb_t *out, char *err, int errlen)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    if (!v) return false;
    const char *s = cJSON_IsString(v) ? v->valuestring : "";
    if (strlen(s) != 7 || s[0] != '#' || strspn(s + 1, "0123456789abcdefABCDEF") != 6) {
        snprintf(err, errlen, "« %s » doit être une couleur du type #1a2b3c", key);
        return false;
    }
    *out = (rgb_t)strtoul(s + 1, NULL, 16);
    return true;
}

bool theme_read(const char *path, theme_t *t, char *err, int errlen)
{
    err[0] = 0;
    char *txt = read_file(path, NULL);
    cJSON *raw = txt ? cJSON_Parse(txt) : NULL;
    free(txt);
    if (!cJSON_IsObject(raw)) {
        snprintf(err, errlen, "fichier illisible");
        cJSON_Delete(raw);
        return false;
    }
    char id[48];
    const char *base = strrchr(path, '/');
    scopy(id, base ? base + 1 : path, sizeof id);
    char *dot = strrchr(id, '.');
    if (dot) *dot = 0;
    bool ok = theme_parse(raw, id, path, t, err, errlen);
    cJSON_Delete(raw);
    return ok;
}

bool theme_parse(const cJSON *raw, const char *id, const char *path, theme_t *t, char *err, int errlen)
{
    err[0] = 0;
    memset(t, 0, sizeof *t);
    scopy(t->id, id, sizeof t->id);
    scopy(t->name, jstr(raw, "name", ""), sizeof t->name);
    bool ok = t->name[0] != 0;
    if (!ok) snprintf(err, errlen, "« name » manquant");
    ok = ok && parse_color(raw, "bg", &t->bg, err, errlen) && parse_color(raw, "text", &t->text, err, errlen) &&
         parse_color(raw, "accent", &t->accent, err, errlen);
    if (!ok) {
        if (!err[0]) snprintf(err, errlen, "« bg », « text » et « accent » sont obligatoires");
        return false;
    }
    /* valeurs déduites, puis remplacées par celles du fichier */
    t->surface = mix(t->bg, t->text, 0.06);
    t->raised = mix(t->bg, t->text, 0.19);
    t->line = mix(t->bg, t->text, 0.26);
    t->muted = mix(t->text, t->bg, 0.32);
    t->onAccent = contrast(0xffffff, t->accent) >= contrast(0x10161a, t->accent) ? 0xffffff : 0x10161a;
    t->hot = 0xff8b3d; t->ok = 0x6fcf7c; t->warn = 0xf2b63c; t->err = 0xf2574d;
    t->radius = 10; t->relief = 4; t->order = 100;
    char e2[2];
    parse_color(raw, "surface", &t->surface, e2, 0);
    parse_color(raw, "raised", &t->raised, e2, 0);
    parse_color(raw, "line", &t->line, e2, 0);
    parse_color(raw, "muted", &t->muted, e2, 0);
    parse_color(raw, "onAccent", &t->onAccent, e2, 0);
    parse_color(raw, "hot", &t->hot, e2, 0);
    parse_color(raw, "ok", &t->ok, e2, 0);
    parse_color(raw, "warn", &t->warn, e2, 0);
    parse_color(raw, "err", &t->err, e2, 0);
    t->radius = CLAMP((int)jnum(raw, "radius", 10), 0, 26);
    t->relief = CLAMP((int)jnum(raw, "relief", 4), 0, 6);
    t->order = (int)jnum(raw, "order", 100);
    t->carbon = strcmp(jstr(raw, "background", "plain"), "carbon") == 0;
    /* motif : un nom inconnu est ignoré (l'image de fond, prévue pour les versions plus anciennes, n'est pas prise ici) */
    cJSON *pat = jobj(raw, "pattern");
    if (pat && !cJSON_IsString(pat)) { snprintf(err, errlen, "« pattern » doit être un nom de motif"); return false; }
    scopy(t->pattern, jstr(raw, "pattern", ""), sizeof t->pattern);
    if (t->pattern[0] && !pattern_known(t->pattern)) t->pattern[0] = 0;
    t->pattern_relief = CLAMP((int)jnum(raw, "pattern_relief", 50), 0, 100);
    t->pattern_scale = CLAMP((int)jnum(raw, "pattern_scale", 100), 50, 200);
    const char *img = jstr(raw, "background_image", "");
    if (img[0] && path) {
        if (img[0] == '/') scopy(t->background_image, img, sizeof t->background_image);
        else {
            char dir[512];
            scopy(dir, path, sizeof dir);
            char *s = strrchr(dir, '/');
            if (s) *s = 0;
            snprintf(t->background_image, sizeof t->background_image, "%s/%s", dir, img);
        }
        if (!file_exists(t->background_image)) t->background_image[0] = 0;
    }

    t->edge = mix(t->raised, 0x000000, 0.42);
    t->accentEdge = mix(t->accent, 0x000000, 0.45);
    t->danger = mix(t->err, 0xb80000, 0.6);
    t->errEdge = mix(t->danger, 0x000000, 0.45);
    t->onErr = 0xffffff;
    t->dark = luminance(t->bg) < 0.2;
    rgb_t ink = t->accent;
    for (double k = 0; contrast(ink, t->bg) < 4.5 && k < 0.9;) {
        k += 0.04;
        ink = mix(t->accent, t->dark ? 0xffffff : 0x000000, k);
    }
    t->accentInk = ink;
    static const rgb_t dark_s[5] = {0x4aa8e8, 0xb48cf2, 0x3fc1a5, 0xd9c24a, 0x9aa5aa};
    static const rgb_t light_s[5] = {0x1769aa, 0x7b45b8, 0x0d7f6a, 0x7d6a00, 0x5a666d};
    t->series[0] = t->hot;
    for (int i = 0; i < 5; i++) t->series[i + 1] = t->dark ? dark_s[i] : light_s[i];
    return true;
}

static int cmp_theme(const void *a, const void *b)
{
    const theme_t *x = a, *y = b;
    if (x->order != y->order) return x->order - y->order;
    return strcmp(x->name, y->name);
}

static void load_dir(const char *dir)
{
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    char names[MAX_THEMES][256];
    int n = 0;
    while ((e = readdir(d)) && n < MAX_THEMES)
        if (ends_with_ci(e->d_name, ".json")) scopy(names[n++], e->d_name, 256);
    closedir(d);
    qsort(names, n, 256, (int (*)(const void *, const void *))strcmp);
    for (int i = 0; i < n; i++) {
        char path[800], err[160];
        snprintf(path, sizeof path, "%s/%s", dir, names[i]);
        theme_t t;
        if (!theme_read(path, &t, err, sizeof err)) {
            fprintf(stderr, "Thème ignoré %s : %s\n", names[i], err);
            continue;
        }
        int slot = theme_count;
        for (int j = 0; j < theme_count; j++)
            if (!strcmp(themes[j].id, t.id)) slot = j;   /* un thème personnel remplace celui du même nom */
        if (slot == MAX_THEMES) continue;
        themes[slot] = t;
        if (slot == theme_count) theme_count++;
    }
}

void themes_load(const char *here, const char *user_dir)
{
    char p[600];
    theme_count = 0;
    snprintf(p, sizeof p, "%s/themes", here);
    load_dir(p);
    snprintf(p, sizeof p, "%s/themes-depot", user_dir);     /* téléchargés depuis le catalogue */
    load_dir(p);
    snprintf(p, sizeof p, "%s/themes", user_dir);           /* les vôtres, en dernier : ils l'emportent */
    load_dir(p);
    if (!theme_count) {             /* aucun fichier : un thème de secours pour pouvoir afficher */
        theme_t *t = &themes[0];
        memset(t, 0, sizeof *t);
        strcpy(t->id, "gris-sombre");
        strcpy(t->name, "Dark grey");
        t->bg = 0x141517; t->text = 0xf0f1f2; t->accent = 0xc5cacf; t->onAccent = 0x10161a;
        t->surface = mix(t->bg, t->text, 0.06); t->raised = mix(t->bg, t->text, 0.19);
        t->line = mix(t->bg, t->text, 0.26); t->muted = mix(t->text, t->bg, 0.32);
        t->hot = 0xff8b3d; t->ok = 0x6fcf7c; t->warn = 0xf2b63c; t->err = 0xf2574d;
        t->edge = mix(t->raised, 0, 0.42); t->accentEdge = mix(t->accent, 0, 0.45);
        t->danger = mix(t->err, 0xb80000, 0.6); t->errEdge = mix(t->danger, 0, 0.45); t->onErr = 0xffffff;
        t->accentInk = t->accent; t->radius = 8; t->relief = 4; t->dark = true;
        t->series[0] = t->hot; t->series[1] = 0x4aa8e8; t->series[2] = 0xb48cf2; t->series[3] = 0x3fc1a5;
        t->series[4] = 0xd9c24a; t->series[5] = 0x9aa5aa;
        theme_count = 1;
    }
    qsort(themes, theme_count, sizeof(theme_t), cmp_theme);
    TH = &themes[0];
}

bool theme_select(const char *id)
{
    for (int i = 0; i < theme_count; i++)
        if (!strcmp(themes[i].id, id)) { TH = &themes[i]; return true; }
    for (int i = 0; i < theme_count; i++)
        if (!strcmp(themes[i].id, "gris-sombre")) { TH = &themes[i]; return false; }
    TH = &themes[0];
    return false;
}
