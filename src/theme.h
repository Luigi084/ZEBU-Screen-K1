/* ZEBU Screen K1 - thèmes : lecture, couleurs déduites (docs/THEMES.md)
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#ifndef ZEBU_THEME_H
#define ZEBU_THEME_H

#include <stdbool.h>
#include <stdint.h>

typedef uint32_t rgb_t;     /* 0xRRGGBB */

typedef struct {
    char id[48];
    char name[48];
    int order;
    rgb_t bg, surface, raised, line, text, muted, accent, onAccent, hot, ok, warn, err;
    rgb_t edge, accentEdge, danger, errEdge, onErr, accentInk;
    rgb_t series[6];
    int radius, relief;
    bool dark;
    bool carbon;            /* fond « fibre de carbone » */
    char pattern[16];       /* motif dessiné : gradient, honeycomb, treadplate, carbon3d ; vide : aucun */
    int pattern_relief, pattern_scale;
    char background_image[512];
} theme_t;

#define MAX_THEMES 64
extern theme_t themes[MAX_THEMES];
extern int theme_count;
extern const theme_t *TH;   /* thème courant */

/* lit les thèmes fournis puis les thèmes personnels ; triés par « order » puis nom */
void themes_load(const char *here, const char *user_dir);
bool theme_select(const char *id);
/* lit un fichier ; renvoie false et remplit err si le thème est refusé */
bool theme_read(const char *path, theme_t *t, char *err, int errlen);
/* même chose depuis un JSON déjà lu ; path (peut être NULL) sert à trouver l'image de fond */
typedef struct cJSON cJSON;
bool theme_parse(const cJSON *raw, const char *id, const char *path, theme_t *t, char *err, int errlen);

rgb_t mix(rgb_t a, rgb_t b, double k);
double contrast(rgb_t a, rgb_t b);
rgb_t darker(rgb_t c, double f);
rgb_t lighter(rgb_t c, double f);

#endif
