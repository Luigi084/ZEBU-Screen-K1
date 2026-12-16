/* ZEBU Screen K1 - traductions
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "i18n.h"
#include "util.h"

#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LANG 16
static lang_t langs[MAX_LANG];
static cJSON *words[MAX_LANG];
static int nlang, cur = -1;

static void load_dir(const char *dir)
{
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!ends_with_ci(e->d_name, ".json") || strlen(e->d_name) > 12) continue;
        char path[800], id[8];
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        scopy(id, e->d_name, sizeof id);
        char *dot = strchr(id, '.');
        if (dot) *dot = 0;
        char *txt = read_file(path, NULL);
        cJSON *j = txt ? cJSON_Parse(txt) : NULL;
        free(txt);
        if (!cJSON_IsObject(j)) {
            fprintf(stderr, "%s : illisible\n", e->d_name);
            cJSON_Delete(j);
            continue;
        }
        int slot = -1;
        for (int i = 0; i < nlang; i++)
            if (!strcmp(langs[i].id, id)) slot = i;
        if (slot < 0) {                 /* langue nouvelle */
            if (nlang == MAX_LANG) { cJSON_Delete(j); continue; }
            slot = nlang++;
            scopy(langs[slot].id, id, sizeof langs[slot].id);
            words[slot] = j;
        } else {                        /* complète une langue fournie */
            json_update(words[slot], j);
            cJSON_Delete(j);
        }
        scopy(langs[slot].name, jstr(words[slot], "_name", id), sizeof langs[slot].name);
    }
    closedir(d);
}

void i18n_load(const char *here, const char *user_dir)
{
    char p[600];
    snprintf(p, sizeof p, "%s/lang", here);
    load_dir(p);
    snprintf(p, sizeof p, "%s/lang", user_dir);
    load_dir(p);
    /* tri par nom affiché */
    for (int i = 0; i < nlang; i++)
        for (int j = i + 1; j < nlang; j++)
            if (strcmp(langs[j].name, langs[i].name) < 0) {
                lang_t t = langs[i]; langs[i] = langs[j]; langs[j] = t;
                cJSON *w = words[i]; words[i] = words[j]; words[j] = w;
            }
}

void i18n_use(const char *lang)
{
    char want[8] = "";
    if (lang && lang[0]) scopy(want, lang, 3);
    else {
        const char *env = getenv("LANG");
        if (env) scopy(want, env, 3);
    }
    cur = -1;
    for (int i = 0; i < nlang; i++)
        if (!strcmp(langs[i].id, want)) cur = i;
    if (cur < 0)
        for (int i = 0; i < nlang; i++)
            if (!strcmp(langs[i].id, "en")) cur = i;
}

const char *i18n_current(void) { return cur >= 0 ? langs[cur].id : "en"; }

int i18n_languages(const lang_t **out)
{
    *out = langs;
    return nlang;
}

const char *tr(const char *key)
{
    if (cur < 0 || !key) return key ? key : "";
    const char *v = jstr(words[cur], key, NULL);
    return v && v[0] ? v : key;
}

const char *trf(const char *key, ...)
{
    static char ring[16][512];
    static int pos;
    char *out = ring[pos++ & 15];
    scopy(out, tr(key), 512);
    va_list ap;
    va_start(ap, key);
    for (int i = 1; i <= 9; i++) {
        const char *a = va_arg(ap, const char *);
        if (!a) break;
        char mark[4];
        snprintf(mark, sizeof mark, "%%%d", i);
        char *r = str_replace(out, mark, a);
        scopy(out, r, 512);
        free(r);
    }
    va_end(ap);
    return out;
}
