/* ZEBU Screen K1 - réglages (config.json)
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#ifndef ZEBU_CONFIG_H
#define ZEBU_CONFIG_H

#include <stdbool.h>
#include "cJSON.h"

typedef struct {
    char path[512];         /* config.json */
    char user_dir[512];     /* dossier personnel : thèmes et langues ajoutés */
    char here[512];         /* dossier du programme : assets, lang, themes */
    char error[256];        /* fichier illisible : on ne l'écrase jamais */
    cJSON *user;            /* ce que l'utilisateur a écrit */
    cJSON *data;            /* valeurs par défaut + user */
} config_t;

extern config_t cfg;

void config_load(const char *path, const char *user_dir, const char *here);
/* change un réglage (la valeur est reprise) et enregistre le fichier, sans toucher au reste */
bool config_set(const char *key, cJSON *value);
cJSON *config_get(const char *key);
double config_num(const char *key, double def);
const char *config_str(const char *key, const char *def);
bool config_bool(const char *key, bool def);
bool config_user_has(const char *key);

#endif
