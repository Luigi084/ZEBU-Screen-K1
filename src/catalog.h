/* ZEBU Screen K1 - catalogue de thèmes à télécharger (ZEBU-Screen-themes)
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#ifndef ZEBU_CATALOG_H
#define ZEBU_CATALOG_H

#include "theme.h"
#include <stdbool.h>
#include <stddef.h>

#define CAT_URL "https://raw.githubusercontent.com/Luigi084/ZEBU-Screen-themes/main"
#define CAT_MAX 64

typedef struct {
    char id[48];
    char author[48];
    int version;
    theme_t look;
} cat_row_t;

enum { CAT_NEW, CAT_UPDATE, CAT_HAVE };
typedef struct { const cat_row_t *row; int state; } cat_item_t;

void cat_load(void);                    /* relit le catalogue en arrière-plan */
void cat_tick(void);                    /* à appeler dans la boucle */
int cat_serial(void);                   /* change à chaque nouvel état */
bool cat_loading(void);
const char *cat_message(void);          /* vide quand la liste est là */
int cat_items(cat_item_t *out, int max);
bool cat_get(const char *id, char *err, size_t errlen);     /* écrit le thème dans themes-depot */
void cat_remove(const char *id);

#endif
