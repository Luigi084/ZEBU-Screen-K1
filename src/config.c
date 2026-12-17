/* ZEBU Screen K1 - réglages (config.json)
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "config.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

config_t cfg;

/* Mêmes clés que ZEBU Screen ; seules les valeurs propres à la K1 changent. */
static const char *DEFAULTS =
"{"
"\"printers\":[{\"name\":\"Creality K1\",\"host\":\"127.0.0.1\",\"port\":7125}],"
"\"language\":\"\","
"\"theme\":\"gris-sombre\","
#ifdef ZEBU_K1
"\"rotation\":270,"
#else
"\"rotation\":0,"
#endif
"\"pages\":[\"home\",\"heat\",\"move\",\"files\",\"macros\",\"settings\"],"
"\"presets\":[{\"name\":\"PLA\",\"extruder\":200,\"heater_bed\":60},"
"{\"name\":\"PETG\",\"extruder\":230,\"heater_bed\":70},"
"{\"name\":\"ABS\",\"extruder\":245,\"heater_bed\":100}],"
"\"quick\":[{\"label\":\"Home all\",\"icon\":\"home\",\"gcode\":\"G28\"},"
"{\"label\":\"Motors off\",\"icon\":\"engine-off\",\"gcode\":\"M84\"}],"
"\"filament\":{\"load_macro\":\"\",\"unload_macro\":\"\",\"load_mm\":60,\"purge_mm\":30,\"unload_mm\":80,"
"\"speed\":5,\"purge_speed\":3,\"temps\":{\"PLA\":210,\"PETG\":230,\"ABS\":245,\"ASA\":250,\"TPU\":225}},"
"\"themes_url\":\"https://raw.githubusercontent.com/Luigi084/ZEBU-Screen-themes/main\","
"\"light\":true,"
"\"light_macros\":[\"TOGGLE_LED\",\"LED_TOGGLE\",\"TOGGLE_LIGHT\",\"LIGHT_TOGGLE\",\"TOGGLE_CASELIGHT\",\"TOGGLE_LED2\"],"
"\"light_pin\":\"LED\","
"\"light_levels\":[0.3,0.6,1.0],"
"\"move_macros\":[\"CHANGEMENT_PEI\",\"CHANGER_PEI\",\"CHANGE_PEI\",\"PEI_CHANGE\"],"
"\"hidden_macros\":[],"
"\"extrude_speed\":5,"
"\"move_speed\":100,"
"\"move_speed_z\":10,"
"\"auto_update\":true,"
"\"standby_printing\":true,"
"\"standby_min\":10,"
"\"standby_stars\":true,"
"\"night\":{\"enabled\":true,\"start\":\"23:00\",\"end\":\"08:00\",\"level\":0.4}"
"}";

void config_load(const char *path, const char *user_dir, const char *here)
{
    scopy(cfg.path, path, sizeof cfg.path);
    scopy(cfg.user_dir, user_dir, sizeof cfg.user_dir);
    scopy(cfg.here, here, sizeof cfg.here);
    cfg.error[0] = 0;
    cJSON *def = cJSON_Parse(DEFAULTS);
    size_t len = 0;
    char *txt = read_file(cfg.path, &len);
    cJSON *user = NULL;
    if (txt && len) {
        user = cJSON_Parse(txt);
        if (!cJSON_IsObject(user)) {
            cJSON_Delete(user);
            user = NULL;
            const char *e = cJSON_GetErrorPtr();
            snprintf(cfg.error, sizeof cfg.error, "%.40s", e ? e : "?");
        }
    }
    free(txt);
    cfg.user = user ? user : cJSON_CreateObject();
    cfg.data = json_merge(def, cfg.user);
    cJSON_Delete(def);
}

bool config_set(const char *key, cJSON *value)
{
    if (cJSON_GetObjectItemCaseSensitive(cfg.user, key))
        cJSON_ReplaceItemInObjectCaseSensitive(cfg.user, key, cJSON_Duplicate(value, 1));
    else
        cJSON_AddItemToObject(cfg.user, key, cJSON_Duplicate(value, 1));
    if (cJSON_GetObjectItemCaseSensitive(cfg.data, key))
        cJSON_ReplaceItemInObjectCaseSensitive(cfg.data, key, value);
    else
        cJSON_AddItemToObject(cfg.data, key, value);
    if (cfg.error[0]) return false;     /* ne jamais écraser un fichier que l'on n'a pas su lire */
    char dir[512];
    scopy(dir, cfg.path, sizeof dir);
    char *slash = strrchr(dir, '/');
    if (slash) { *slash = 0; mkdirs(dir); }
    char *txt = cJSON_Print(cfg.user);
    bool ok = write_file_atomic(cfg.path, txt, strlen(txt));
    free(txt);
    return ok;
}

cJSON *config_get(const char *key) { return cJSON_GetObjectItemCaseSensitive(cfg.data, key); }
double config_num(const char *key, double def) { return jnum(cfg.data, key, def); }
const char *config_str(const char *key, const char *def) { return jstr(cfg.data, key, def); }
bool config_bool(const char *key, bool def) { return jbool(cfg.data, key, def); }
bool config_user_has(const char *key) { return cJSON_GetObjectItemCaseSensitive(cfg.user, key) != NULL; }
