/* ZEBU Screen K1 - réglages : thème, Wi-Fi, écran, langue, mises à jour, système
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#ifndef ZEBU_SETTINGS_H
#define ZEBU_SETTINGS_H

#include "lvgl.h"

void settings_tick(void);
lv_obj_t *wifi_window_build(lv_obj_t *veil, int net);
void ui_wifi_closed(void);
void wifi_open(int net);      /* fenêtre d'un réseau de la liste */

#endif
