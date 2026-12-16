/* ZEBU Screen K1 - CFS de Creality : lecture de l'objet Klipper « box » publié par Moonraker.
 *
 * Creality ne documente pas ce module. Les champs viennent du travail de la communauté, en particulier
 * PowerScreen pour K1C (borferkic/K1C-CFS-POWER-SCREEN, src/cfs_model.cpp, GPL-3.0) :
 *   box.state = "connect"                    CFS présent
 *   box.T1 … box.T4                          boîtiers ; state, version, et pour les 4 emplacements :
 *     vender[], material_type[], color_value[], remain_len[]
 *   box.t_command = "T1A"                    dernier emplacement demandé
 * Les noms des matériaux sont dans la base de Creality, sur l'imprimante :
 *   /usr/data/creality/userdata/box/material_database.json
 *
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "cfs.h"
#include "config.h"
#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char id[16], brand[32], name[48], type[24]; bool has_color; uint32_t color; } material_t2;

static material_t2 *db;
static int ndb;
static bool db_loaded;

static bool parse_color(const char *raw, uint32_t *out)
{
    if (!raw) return false;
    const char *s = raw;
    if (*s == '#') s++;
    else if (strlen(s) == 7 && s[0] == '0') s++;        /* forme « 0RRGGBB » de Creality */
    if (strlen(s) != 6) return false;
    for (int i = 0; i < 6; i++) if (!isxdigit((unsigned char)s[i])) return false;
    *out = (uint32_t)strtoul(s, NULL, 16);
    return true;
}

static void load_db(void)
{
    if (db_loaded) return;
    db_loaded = true;
    const char *path = config_str("cfs_material_db", "/usr/data/creality/userdata/box/material_database.json");
    char *txt = read_file(path, NULL);
#if !ZEBU_TARGET
    if (!txt) {                         /* version de test : la base d'exemple des outils */
        path = "tools/sim-data/material_database.json";
        txt = read_file(path, NULL);
    }
#endif
    cJSON *j = txt ? cJSON_Parse(txt) : NULL;
    free(txt);
    cJSON *res = jobj(j, "result");
    cJSON *list = cJSON_IsObject(res) && jobj(res, "list") ? jobj(res, "list") : res;
    int n = cJSON_GetArraySize(list);
    if (n > 0) db = calloc((size_t)n, sizeof *db);
    cJSON *e;
    cJSON_ArrayForEach(e, list) {
        cJSON *base = jobj(e, "base");
        const char *id = jstr(base, "id", "");
        if (!id[0]) continue;
        material_t2 *m = &db[ndb++];
        scopy(m->id, id, sizeof m->id);
        scopy(m->brand, jstr(base, "brand", ""), sizeof m->brand);
        scopy(m->name, jstr(base, "name", ""), sizeof m->name);
        scopy(m->type, jstr(base, "meterialType", ""), sizeof m->type);    /* sic : clé de Creality */
        m->has_color = parse_color(jstr(jobj(e, "kvParam"), "default_filament_colour", NULL), &m->color);
    }
    cJSON_Delete(j);
    if (ndb) printf("CFS : %d matériaux lus dans %s\n", ndb, path);
}

static const char *str_at(cJSON *arr, int i)
{
    cJSON *v = cJSON_GetArrayItem(arr, i);
    return cJSON_IsString(v) ? v->valuestring : "";
}

static bool is_none(const char *s) { return !s[0] || !strcmp(s, "-1") || streq_ci(s, "none"); }

static void parse_slot(cJSON *b, int i, cfs_slot_t *s)
{
    memset(s, 0, sizeof *s);
    s->remain = -1;
    const char *vender = str_at(jobj(b, "vender"), i);
    const char *mat = str_at(jobj(b, "material_type"), i);
    const char *col = str_at(jobj(b, "color_value"), i);
    const char *len = str_at(jobj(b, "remain_len"), i);
    if (isdigit((unsigned char)len[0])) s->remain = atoi(len);
    s->has_color = parse_color(col, &s->color);
    bool has_mat = !is_none(mat) && strcmp(mat, "unknown");
    bool has_vender = !is_none(vender) && strcmp(vender, "unknown");
    bool any_unknown = !strcmp(vender, "unknown") || !strcmp(mat, "unknown") || !strcmp(col, "unknown");
    if (has_mat) {
        s->kind = SLOT_DEFINED;
        load_db();
        bool found = false;
        for (int k = 0; k < ndb; k++) {
            if (strcmp(db[k].id, mat)) continue;
            scopy(s->name, db[k].name, sizeof s->name);
            scopy(s->material, db[k].type, sizeof s->material);
            scopy(s->brand, db[k].brand, sizeof s->brand);
            if (!s->has_color && db[k].has_color) { s->has_color = true; s->color = db[k].color; }
            found = true;
            break;
        }
        if (!found) snprintf(s->name, sizeof s->name, "%s", mat);
        if (has_vender) scopy(s->brand, vender, sizeof s->brand);
    } else if (s->has_color || any_unknown || has_vender) {
        s->kind = SLOT_UNSET;                   /* bobine en place, sans étiquette RFID ni description */
        if (has_vender) scopy(s->brand, vender, sizeof s->brand);
    } else s->kind = SLOT_EMPTY;
}

void cfs_parse(cJSON *box, cfs_t *out)
{
    memset(out, 0, sizeof *out);
    out->active = -1;
    out->box = 1;
    if (!cJSON_IsObject(box) || strcmp(jstr(box, "state", ""), "connect")) return;
    out->present = true;
    int found = 0;
    for (int n = 1; n <= 4 && !found; n++) {
        char key[4];
        snprintf(key, sizeof key, "T%d", n);
        if (!strcmp(jstr(jobj(box, key), "state", ""), "connect")) found = n;
    }
    out->box = found ? found : 1;
    char key[4];
    snprintf(key, sizeof key, "T%d", out->box);
    cJSON *b = jobj(box, key);
    if (b) {
        scopy(out->version, jstr(b, "version", ""), sizeof out->version);
        if (!strcmp(out->version, "-1")) out->version[0] = 0;
        for (int i = 0; i < 4; i++) parse_slot(b, i, &out->slot[i]);
    }
    const char *t = jstr(box, "t_command", "");
    if (strlen(t) == 3 && t[0] == 'T' && t[1] - '0' == out->box) {
        int l = toupper((unsigned char)t[2]) - 'A';
        if (l >= 0 && l < 4) out->active = l;
    }
}
