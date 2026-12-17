/* ZEBU Screen K1 - interface : éléments communs, cadre, pages
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#ifndef ZEBU_UI_H
#define ZEBU_UI_H

#include <stdbool.h>
#include "fonts.h"
#include "i18n.h"
#include "lvgl.h"
#include "printer.h"
#include "theme.h"

/* ------------------------------------------------------------ éléments (widgets.c) */
typedef void (*act_cb)(void *ud);

enum { K_NORMAL, K_ACCENT, K_DANGER };

lv_color_t C(rgb_t c);
lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h);
lv_obj_t *rect(lv_obj_t *parent, int x, int y, int w, int h, rgb_t color, int radius);
lv_obj_t *panel(lv_obj_t *parent, int x, int y, int w, int h);
/* textes : courant (Barlow), gras, chiffres (Barlow Condensed) et icônes */
lv_obj_t *txt(lv_obj_t *parent, const char *s, int size, rgb_t color);
lv_obj_t *txtb(lv_obj_t *parent, const char *s, int size, rgb_t color);
lv_obj_t *num(lv_obj_t *parent, const char *s, int size, rgb_t color);
lv_obj_t *ico(lv_obj_t *parent, const char *name, int size, rgb_t color);
/* texte posé dans un cadre : largeur fixe, coupé par « … », aligné (LV_TEXT_ALIGN_x) */
lv_obj_t *txt_in(lv_obj_t *parent, const char *s, int size, rgb_t color, bool bold, int x, int y, int w, int h,
                 lv_text_align_t align);
lv_obj_t *txt_wrap(lv_obj_t *parent, const char *s, int size, rgb_t color, int x, int y, int w, int max_lines);
void set_text(lv_obj_t *label, const char *s);
void set_color(lv_obj_t *label, rgb_t c);
int text_width(const char *s, const lv_font_t *f);
/* touche en relief, qui s'enfonce */
typedef struct {
    const char *label, *icon;
    int size, icon_size;
    int kind;
    bool vertical, repeat, on;
    act_cb cb;
    void *ud;
} btn_opt_t;
lv_obj_t *btn(lv_obj_t *parent, int x, int y, int w, int h, btn_opt_t o);
void btn_set_on(lv_obj_t *b, bool on);
void btn_set_enabled(lv_obj_t *b, bool en);
void btn_set_label(lv_obj_t *b, const char *label);
void btn_set_icon(lv_obj_t *b, const char *icon);
void btn_set_kind(lv_obj_t *b, int kind);
/* grande touche de menu : icône, titre et valeur actuelle */
lv_obj_t *tile(lv_obj_t *parent, int x, int y, int w, int h, const char *icon, const char *title, const char *detail,
               act_cb cb, void *ud);
/* rangée de touches à choix unique ; cb reçoit l'indice choisi */
typedef void (*choice_cb)(int index, void *ud);
lv_obj_t *choice(lv_obj_t *parent, int x, int y, int w, int h, int size, const char *const *labels, int n, int cur,
                 choice_cb cb, void *ud);
void choice_set(lv_obj_t *c, int cur);
/* réglage par − et + avec la valeur au centre */
typedef struct { lv_obj_t *root, *value; } stepper_t;
stepper_t stepper(lv_obj_t *parent, int x, int y, int w, const char *title, act_cb minus, act_cb plus, act_cb reset,
                  void *ud);
/* chauffe ou capteur ; appuyer sur une chauffe ouvre le pavé numérique */
typedef struct { lv_obj_t *root, *icon, *value, *key; int idx; } heater_row_t;
void heater_row(heater_row_t *r, lv_obj_t *parent, int x, int y, int w, int h, int idx, bool compact);
void heater_row_refresh(heater_row_t *r);
/* historique de 5 minutes ; la consigne en pointillés */
lv_obj_t *graph(lv_obj_t *parent, int x, int y, int w, int h, const int *idx, int n);
/* liste qui défile : contenu de hauteur libre */
lv_obj_t *scroller(lv_obj_t *parent, int x, int y, int w, int h);

/* dessus d'une touche, pour y poser d'autres éléments */
lv_obj_t *btn_cap(lv_obj_t *b);
/* couleur de l'icône d'une touche, quel que soit son état */
void btn_set_tint(lv_obj_t *b, rgb_t c);
/* pastille ronde d'un emplacement du CFS : couleur, vide en pointillé, « ? » sans couleur */
lv_obj_t *swatch(lv_obj_t *parent, int x, int y, int d);
void swatch_set(lv_obj_t *o, const cfs_slot_t *s, bool active);

/* ------------------------------------------------------------ cadre (ui.c) */
typedef struct {
    int W, H;               /* taille logique de l'écran (après rotation) */
    bool portrait;
    int bw, bh;             /* zone des pages */
    int page;               /* indice dans la liste des pages */
    bool filament;          /* page Filament ouverte depuis l'accueil */
    char settings[24];      /* sous-page des réglages ouverte */
    bool asleep;
} ui_t;
extern ui_t U;

void ui_init(lv_display_t *disp);
void ui_rebuild(void);                  /* thème, langue ou rotation changés */
void ui_tick(void);                     /* appelé souvent par la boucle principale */
void ui_go(const char *page_id);
void ui_reload_page(void);
void ui_toast(const char *text, const char *kind);
void ui_confirm(const char *title, const char *text, const char *yes, bool danger, act_cb action, void *ud);
void ui_keypad(int heater);
void ui_wifi_window(int net);
void ui_touched(void);
bool ui_usable(void);
const char *state_label(void);
rgb_t state_color(void);
int ui_rotation(void);
void ui_set_rotation(int r);
const char *clock_text(void);

/* ------------------------------------------------------------ pages */
typedef struct {
    void (*create)(lv_obj_t *body);
    void (*refresh)(unsigned changes);
} page_t;
extern const page_t PAGE_HOME, PAGE_HEAT, PAGE_MOVE, PAGE_FILES, PAGE_MACROS, PAGE_SETTINGS, PAGE_OFFLINE;
/* vue de l'accueil choisie selon l'état (prête, impression, filament) */
int home_view(void);

/* ------------------------------------------------------------ décors animés (scenery.c) */
lv_obj_t *sky_create(lv_obj_t *parent, int w, int h);
void sky_run(lv_obj_t *sky, bool on, float level);
typedef struct stage stage_t;
stage_t *stage_create(lv_obj_t *parent, int x, int y, int w, int h);
void stage_update(stage_t *s);          /* progression, couche, état */
void stage_thumb(stage_t *s);           /* nouvel aperçu */
void stage_delete(stage_t *s);
/* extrudeur en coupe : chargement (load) ou déchargement ; heat : 0 froid, 1 chaud */
lv_obj_t *feed_create(lv_obj_t *parent, int x, int y, int w, int h);
/* active : un chargement est en cours (repart de zéro quand il commence) ; speed : vitesse réelle de
 * l'extrudeur en mm/s, négative au déchargement ; running : l'animation avance */
void feed_set(lv_obj_t *feed, bool load, bool active, double speed, bool running, double heat);
/* image BGRA mise à l'échelle (moyenne des pixels, alpha prémultiplié) */
uint8_t *scale_bgra(const uint8_t *src, int sw, int sh, int dw, int dh);

#endif
