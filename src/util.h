/* ZEBU Screen K1 - petits outils communs.
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#ifndef ZEBU_UTIL_H
#define ZEBU_UTIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))

/* copie bornée, toujours terminée */
void scopy(char *dst, const char *src, size_t n);
/* lit un fichier entier ; renvoie NULL si absent. *len reçoit la taille */
char *read_file(const char *path, size_t *len);
/* écrit un fichier d'un coup, sûr face à une coupure de courant (fichier temporaire + fsync + rename) */
bool write_file_atomic(const char *path, const char *data, size_t len);
bool file_exists(const char *path);
bool dir_exists(const char *path);
void mkdirs(const char *path);
/* durée lisible : « 2 h 05 », « 12 min », « 4 min 08 », « 9 s » */
void fmt_dur(double sec, char *out, size_t n);
double now_mono(void);          /* secondes, horloge monotone */
bool starts_with(const char *s, const char *p);
bool ends_with_ci(const char *s, const char *suffix);
void str_upper(char *s);
bool streq_ci(const char *a, const char *b);
/* remplace toutes les occurrences de « from » par « to » ; résultat alloué */
char *str_replace(const char *s, const char *from, const char *to);

/* accès JSON tolérants */
double jnum(const cJSON *o, const char *key, double def);
const char *jstr(const cJSON *o, const char *key, const char *def);
bool jbool(const cJSON *o, const char *key, bool def);
cJSON *jobj(const cJSON *o, const char *key);
/* fusion profonde : les clés de « over » remplacent celles de « base » (copie renvoyée) */
cJSON *json_merge(const cJSON *base, const cJSON *over);
/* met à jour « dst » avec les clés de « src » (objets fusionnés récursivement) */
void json_update(cJSON *dst, const cJSON *src);

#endif
