/* ZEBU Screen K1 - polices Barlow et icônes Material Design, à toutes les tailles
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#ifndef ZEBU_FONTS_H
#define ZEBU_FONTS_H

#include "lvgl.h"

typedef enum { F_TXT, F_BOLD, F_NUM, F_ICON, F_COUNT } fam_t;

bool fonts_init(const char *here);
const lv_font_t *font(fam_t f, int size);
/* caractère UTF-8 d'une icône ("" si inconnue) */
const char *icon(const char *name);

#endif
