/* ZEBU Screen K1 - état de l'imprimante, calculé depuis Moonraker.
 * Même logique que zscreen/printer.py de ZEBU Screen.
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#define _GNU_SOURCE
#include "printer.h"
#include "cfs.h"
#include "config.h"
#include "http.h"
#include "i18n.h"
#include "moonraker.h"
#include "util.h"
#include "version.h"

#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

printer_t P;

static const char *LOAD[] = {"LOAD_FILAMENT", "FILAMENT_LOAD", "CHARGER_FILAMENT", "CHARGE_FILAMENT", "M701"};
static const char *UNLOAD[] = {"UNLOAD_FILAMENT", "FILAMENT_UNLOAD", "DECHARGER_FILAMENT", "DECHARGE_FILAMENT",
                               "RETIRER_FILAMENT", "M702"};

static struct {
    char conn[16];              /* offline starting error ready */
    char msg[256];
    cJSON *raw;                 /* état Klipper reçu, mis à jour par les notifications */
    cJSON *meta;                /* métadonnées du fichier en cours */
    char metafn[256];
    bool meta_asked;
    cJSON *objs;                /* liste des objets Klipper */
    cJSON *gcodes;              /* texte des macros, clés en majuscules */
    preset_t web[MAX_PRESETS]; int nweb;
    double step;                /* longueur max d'un mouvement d'extrudeur seul */
    unsigned changes;
    bool dirty;
    double flush_at, sec_at, retry_at, web_at;
    bool retrying;
    char last_err[256]; double last_err_t;
    char toast[512], toast_kind[8]; bool has_toast;
    prompt_t building; bool building_on;
    double fil_restore_temp; int fil_restore_fan; bool fil_restore;
    double fil_since, feed_at, feed_asked;
    unsigned thumb_req;
} X;

static bool fil_flows(double want);
static void feed_tick(double now);

static void compute(void);
static void load_presets(void);
static void apply_presets(void);
static void list_dir_cb(cJSON *res, const char *err, void *ctx);

/* ------------------------------------------------------------ outils */
static void changed(unsigned what) { X.changes |= what; }

void printer_toast(const char *text, const char *kind)
{
    scopy(X.toast, text, sizeof X.toast);
    scopy(X.toast_kind, kind, sizeof X.toast_kind);
    X.has_toast = true;
}

static void error_toast(const char *txt)
{
    double now = now_mono();
    if (txt && txt[0] && (strcmp(txt, X.last_err) || now - X.last_err_t > 3)) {
        scopy(X.last_err, txt, sizeof X.last_err);
        X.last_err_t = now;
        printer_toast(txt, "error");
    }
}

static cJSON *raw(const char *obj)
{
    cJSON *o = jobj(X.raw, obj);
    return o ? o : NULL;
}

static bool has_obj(const char *name)
{
    cJSON *it;
    cJSON_ArrayForEach(it, X.objs) if (cJSON_IsString(it) && !strcmp(it->valuestring, name)) return true;
    return false;
}

/* nom réel d'une macro (casse d'origine), ou NULL */
static const char *macro_named(const char *upper)
{
    cJSON *it;
    cJSON_ArrayForEach(it, X.objs) {
        if (!cJSON_IsString(it) || !starts_with(it->valuestring, "gcode_macro ")) continue;
        if (streq_ci(it->valuestring + 12, upper)) return it->valuestring + 12;
    }
    return NULL;
}

static const char *macro_text(const char *name)
{
    char up[96];
    scopy(up, name, sizeof up);
    str_upper(up);
    return jstr(X.gcodes, up, "");
}

/* vrai si une ligne de la macro commence par l'un des mots donnés (insensible à la casse) */
static bool macro_has_line(const char *text, const char *const *words, int n)
{
    const char *p = text;
    while (p && *p) {
        while (*p == ' ' || *p == '\t') p++;
        for (int i = 0; i < n; i++) {
            size_t l = strlen(words[i]);
            if (!strncasecmp(p, words[i], l) && (p[l] == 0 || isspace((unsigned char)p[l]))) return true;
        }
        p = strchr(p, '\n');
        if (p) p++;
    }
    return false;
}

static const char *label_for(const char *obj, char *out, size_t n)
{
    const char *sp = strchr(obj, ' ');
    const char *s = sp ? sp + 1 : obj;
    static const struct { const char *k, *v; } L[] = {
        {"extruder", "Nozzle"}, {"heater_bed", "Bed"}, {"chamber", "Chamber"}, {"chambre", "Chamber"},
        {"chamber_temp", "Chamber"}, {"mcu_temp", "Mainboard"}};
    for (int i = 0; i < COUNT(L); i++)
        if (streq_ci(s, L[i].k)) { scopy(out, tr(L[i].v), n); return out; }
    if (starts_with(s, "extruder") && isdigit((unsigned char)s[8])) {
        snprintf(out, n, "%s %d", tr("Nozzle"), atoi(s + 8) + 1);
        return out;
    }
    scopy(out, s, n);
    if (out[0]) out[0] = (char)toupper((unsigned char)out[0]);
    for (char *c = out; *c; c++) if (*c == '_') *c = ' ';
    return out;
}

static bool is_chamber(const char *s)
{
    char low[64];
    scopy(low, s, sizeof low);
    for (char *c = low; *c; c++) *c = (char)tolower((unsigned char)*c);
    return strstr(low, "chamb") || strstr(low, "enclosure") || strstr(low, "caisson") || strstr(low, "kammer") ||
           strstr(low, "camara") || strstr(low, "cámara");
}

int heater_index(const char *id)
{
    for (int i = 0; i < P.nheaters; i++) if (!strcmp(P.heaters[i].id, id)) return i;
    return -1;
}

/* ------------------------------------------------------------ connexion */
static void reset(const char *conn, const char *msg)
{
    scopy(X.conn, conn, sizeof X.conn);
    scopy(X.msg, msg, sizeof X.msg);
    cJSON_Delete(X.raw);
    X.raw = cJSON_CreateObject();
    cJSON_Delete(X.meta);
    X.meta = NULL;
    X.metafn[0] = 0;
    X.meta_asked = false;
    memset(P.hist_n, 0, sizeof P.hist_n);
    X.retrying = false;
    if (strcmp(P.fil.stage, "idle")) { scopy(P.fil.stage, "idle", 8); changed(CH_FILAMENT); }
    if (P.prompt.open || X.building_on) { P.prompt.open = false; X.building_on = false; changed(CH_PROMPT); }
    if (!strcmp(conn, "offline")) {
        P.nheaters = P.nmacros = 0;
        changed(CH_STRUCT);
    }
    compute();
}

static void set_conn(const char *conn, const char *msg)
{
    if (strcmp(conn, X.conn) || strcmp(msg ? msg : "", X.msg)) {
        scopy(X.conn, conn, sizeof X.conn);
        scopy(X.msg, msg ? msg : "", sizeof X.msg);
        /* message de Klipper : une ligne vide à la fin en moins */
        size_t l = strlen(X.msg);
        while (l && isspace((unsigned char)X.msg[l - 1])) X.msg[--l] = 0;
        compute();
    }
}

static void got_objects(cJSON *res, const char *err, void *ctx);

static void check_klippy(void);
static void printer_info_cb(cJSON *r, const char *err, void *ctx)
{
    (void)err;
    const char *st = ctx;
    set_conn(!strcmp(st, "startup") ? "starting" : "error", jstr(r, "state_message", ""));
}

static void server_info_cb(cJSON *res, const char *err, void *ctx)
{
    (void)err; (void)ctx;
    const char *st = jstr(res, "klippy_state", "disconnected");
    if (!strcmp(st, "ready")) {
        X.retrying = false;
        mr_call("printer.objects.list", NULL, got_objects, NULL);
        pr_list_dir(P.folder[0] ? P.folder : "gcodes");
        load_presets();
        return;
    }
    X.retrying = true;
    X.retry_at = now_mono() + 2;
    if (!strcmp(st, "disconnected")) { set_conn("starting", tr("Klipper is not running yet.")); return; }
    mr_call("printer.info", NULL, printer_info_cb, (void *)(!strcmp(st, "startup") ? "startup" : "error"));
}

static void check_klippy(void) { mr_call("server.info", NULL, server_info_cb, NULL); }

static void identified(cJSON *res, const char *err, void *ctx)
{
    (void)res; (void)ctx;
    if (err) {
        char m[300];
        snprintf(m, sizeof m, "%s", trf("Moonraker refused the connection: %1", err, NULL));
        reset("error", m);
        return;
    }
    check_klippy();
}

static void on_open(void)
{
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "client_name", APP_NAME);
    cJSON_AddStringToObject(p, "version", APP_VERSION);
    cJSON_AddStringToObject(p, "type", "display");
    cJSON_AddStringToObject(p, "url", APP_URL);
    mr_forget_callbacks();
    mr_call("server.connection.identify", p, identified, NULL);
}

static void on_close(void) { reset("offline", ""); }

/* ------------------------------------------------------------ préchauffages */
static void preset_add_heater(preset_t *p, const char *h, double v)
{
    for (int i = 0; i < p->n; i++)
        if (!strcmp(p->heater[i], h)) { p->value[i] = v; return; }
    if (p->n < 6) { scopy(p->heater[p->n], h, 48); p->value[p->n++] = v; }
}

/* préréglages de Fluidd (liste, « active ») ou de Mainsail (dictionnaire, « bool ») */
static int web_presets(cJSON *rawp, const char *flag, preset_t *out)
{
    int n = 0;
    cJSON *it;
    cJSON_ArrayForEach(it, rawp) {
        if (n == MAX_PRESETS) break;
        const char *name = jstr(it, "name", "");
        if (!cJSON_IsObject(it) || !name[0]) continue;
        preset_t p;
        memset(&p, 0, sizeof p);
        scopy(p.name, name, sizeof p.name);
        cJSON *v;
        cJSON_ArrayForEach(v, jobj(it, "values")) {
            double val = jnum(v, "value", -1);
            if (!jbool(v, flag, false) || val < 0) continue;
            const char *key = v->string, *sp = strchr(key, ' ');
            const char *s = sp ? sp + 1 : key;
            if (!strcmp(jstr(v, "type", ""), "heater")) preset_add_heater(&p, s, val);
            else if (p.nfans < 4) { scopy(p.fan[p.nfans], s, 48); p.fanval[p.nfans++] = val; }
        }
        scopy(p.gcode, jstr(it, "gcode", ""), sizeof p.gcode);
        if (p.n || p.nfans || p.gcode[0]) out[n++] = p;
    }
    return n;
}

static void mainsail_cb(cJSON *res, const char *err, void *ctx)
{
    (void)err; (void)ctx;
    X.nweb = web_presets(jobj(res, "value"), "bool", X.web);
    apply_presets();
}

static void fluidd_cb(cJSON *res, const char *err, void *ctx)
{
    (void)err; (void)ctx;
    X.nweb = web_presets(jobj(res, "value"), "active", X.web);
    if (X.nweb) { apply_presets(); return; }
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "namespace", "mainsail");
    cJSON_AddStringToObject(p, "key", "presets.presets");
    mr_call("server.database.get_item", p, mainsail_cb, NULL);
}

static void load_presets(void)
{
    if (config_user_has("presets") || !mr_is_open()) return;
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "namespace", "fluidd");
    cJSON_AddStringToObject(p, "key", "uiSettings.dashboard.tempPresets");
    mr_call("server.database.get_item", p, fluidd_cb, NULL);
}

/* température écrite en clair dans une macro : « M104 S210 », « SET_HEATER_TEMPERATURE HEATER=x TARGET=60 » */
static void scan_macro_temps(const char *text, preset_t *p)
{
    const char *line = text;
    while (line && *line) {
        const char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        char word[32] = "";
        int i = 0;
        while (s[i] && !isspace((unsigned char)s[i]) && i < 31) { word[i] = (char)toupper((unsigned char)s[i]); i++; }
        word[i] = 0;
        const char *rest = s + i;
        if (!strcmp(word, "M104") || !strcmp(word, "M109") || !strcmp(word, "M140") || !strcmp(word, "M190")) {
            const char *sv = strcasestr(rest, " S");
            const char *nl = strchr(rest, '\n');
            if (sv && (!nl || sv < nl)) {
                double v = atof(sv + 2);
                if (v > 0) preset_add_heater(p, word[1] == '1' && word[2] == '0' ? "extruder" : "heater_bed", v);
            }
        } else if (!strcmp(word, "SET_HEATER_TEMPERATURE")) {
            const char *h = strcasestr(rest, "HEATER="), *t = strcasestr(rest, "TARGET=");
            const char *nl = strchr(rest, '\n');
            if (h && t && (!nl || (h < nl && t < nl))) {
                char name[48];
                h += 7;
                if (*h == '"') h++;
                int k = 0;
                while (h[k] && (isalnum((unsigned char)h[k]) || h[k] == '_' || h[k] == '-') && k < 47) { name[k] = h[k]; k++; }
                name[k] = 0;
                double v = atof(t + 7);
                if (v > 0 && name[0]) preset_add_heater(p, name, v);
            }
        }
        line = strchr(line, '\n');
        if (line) line++;
    }
}

/* macros Klipper PREHEAT_PLA, PRECHAUFFE_PETG… : le bouton « PLA » lance la macro */
static int macro_presets(preset_t *out)
{
    int n = 0;
    cJSON *it;
    cJSON_ArrayForEach(it, X.objs) {
        if (n == MAX_PRESETS) break;
        if (!cJSON_IsString(it) || !starts_with(it->valuestring, "gcode_macro ")) continue;
        const char *m = it->valuestring + 12;
        const char *pre[] = {"PREHEAT_", "PRECHAUFFE_", "PRECHAUFFAGE_"};
        for (int k = 0; k < 3; k++) {
            size_t l = strlen(pre[k]);
            if (strncasecmp(m, pre[k], l) || !m[l]) continue;
            bool word = true;
            for (const char *c = m + l; *c; c++) if (!isalnum((unsigned char)*c) && *c != '_') word = false;
            if (!word) continue;
            preset_t p;
            memset(&p, 0, sizeof p);
            scopy(p.name, m + l, sizeof p.name);
            for (char *c = p.name; *c; c++) *c = *c == '_' ? ' ' : (char)toupper((unsigned char)*c);
            scopy(p.macro, m, sizeof p.macro);
            scan_macro_temps(macro_text(m), &p);
            out[n++] = p;
            break;
        }
    }
    return n;
}

static void materials(void)
{
    cJSON *temps = jobj(jobj(cfg.data, "filament"), "temps");
    P.nmaterials = 0;
    for (int i = 0; i < P.npresets && P.nmaterials < 4; i++) {
        const preset_t *p = &P.presets[i];
        double t = 0;
        for (int k = 0; k < p->n; k++) if (!strcmp(p->heater[k], "extruder")) t = p->value[k];
        if (t < P.min_extrude) {        /* nom de matière dans le préréglage : température de la table */
            char up[40];
            scopy(up, p->name, sizeof up);
            str_upper(up);
            cJSON *m;
            t = 0;
            cJSON_ArrayForEach(m, temps) {
                char key[40];
                scopy(key, m->string, sizeof key);
                str_upper(key);
                char *hit = strstr(up, key);
                size_t kl = strlen(key);
                if (hit && (hit == up || !isalnum((unsigned char)hit[-1])) && !isalnum((unsigned char)hit[kl])) {
                    t = jnum(m, NULL, 0);
                    break;
                }
            }
        }
        if (t >= P.min_extrude) {
            scopy(P.materials[P.nmaterials].name, p->name, 32);
            P.materials[P.nmaterials++].temp = (int)lround(t);
        }
    }
    if (!P.nmaterials) {
        cJSON *m;
        cJSON_ArrayForEach(m, temps) {
            if (P.nmaterials == 3) break;
            double t = jnum(m, NULL, 0);
            if (t >= P.min_extrude) {
                scopy(P.materials[P.nmaterials].name, m->string, 32);
                P.materials[P.nmaterials++].temp = (int)t;
            }
        }
    }
}

static const char *fil_macro(const char *action)
{
    const char *own = jstr(jobj(cfg.data, "filament"), !strcmp(action, "load") ? "load_macro" : "unload_macro", "");
    if (own[0]) return own;
    const char **list = !strcmp(action, "load") ? LOAD : UNLOAD;
    int n = !strcmp(action, "load") ? COUNT(LOAD) : COUNT(UNLOAD);
    for (int i = 0; i < n; i++) {
        const char *m = macro_named(list[i]);
        if (m) return m;
    }
    return "";
}

/* vrai si la macro règle elle-même la température de la buse */
static bool fil_heats(const char *action)
{
    static const char *const W[] = {"M109", "M104", "TEMPERATURE_WAIT", "SET_HEATER_TEMPERATURE"};
    const char *m = fil_macro(action);
    return m[0] && macro_has_line(macro_text(m), W, COUNT(W));
}

static void move_macros(void)
{
    P.nmove_macros = 0;
    cJSON *it;
    cJSON_ArrayForEach(it, jobj(cfg.data, "move_macros")) {
        if (P.nmove_macros == 2 || !cJSON_IsString(it)) continue;
        const char *m = macro_named(it->valuestring);
        if (!m) continue;
        macro_t *d = &P.move_macros[P.nmove_macros];
        scopy(d->name, m, sizeof d->name);
        char lab[64];
        scopy(lab, m, sizeof lab);
        for (char *c = lab; *c; c++) *c = *c == '_' ? ' ' : (char)tolower((unsigned char)*c);
        lab[0] = (char)toupper((unsigned char)lab[0]);
        char *pei = strstr(lab, " pei");
        if (pei) memcpy(pei, " PEI", 4);
        scopy(d->label, lab, sizeof d->label);
        /* une macro qui pose elle-même ses questions à l'écran n'est pas confirmée deux fois */
        P.move_macro_ask[P.nmove_macros] = !strstr(macro_text(m), "action:prompt");
        P.nmove_macros++;
    }
}

/* BOX_QUIT_MATERIAL et BOX_INFO_REFRESH sont des commandes du module « box », pas des macros :
 * on les cherche dans la liste de toutes les commandes (printer.gcode.help) */
static void gcode_help_cb(cJSON *r, const char *err, void *ctx)
{
    (void)ctx;
    if (err || !cJSON_IsObject(r)) return;
    bool u = jobj(r, "BOX_QUIT_MATERIAL") || macro_named("BOX_QUIT_MATERIAL");
    bool f = jobj(r, "BOX_INFO_REFRESH") || macro_named("BOX_INFO_REFRESH");
    if (u != P.cfs_unload_macro || f != P.cfs_refresh_macro) {
        P.cfs_unload_macro = u;
        P.cfs_refresh_macro = f;
        changed(CH_CFS);
    }
}

/* ------------------------------------------------------------ lumière */
static struct {
    char macro[96];             /* macro qui s'en charge, sinon vide */
    char src[96];               /* objet Klipper qui dit l'intensité */
    char pin[64];               /* output_pin piloté directement, sans macro */
    double scale;               /* « scale » de cet output_pin */
    bool pwm;
} L;

static const char *obj_ci(const char *kinds, const char *name)
{
    /* objet « <genre> <nom> » de Klipper, sans tenir compte de la casse ; kinds : genres séparés par | */
    cJSON *it;
    cJSON_ArrayForEach(it, X.objs) {
        if (!cJSON_IsString(it)) continue;
        const char *o = it->valuestring, *sp = strchr(o, ' ');
        if (!sp || strcasecmp(sp + 1, name)) continue;
        size_t kl = (size_t)(sp - o);
        for (const char *k = kinds; *k;) {
            const char *e = strchr(k, '|');
            size_t n = e ? (size_t)(e - k) : strlen(k);
            if (n == kl && !strncasecmp(o, k, n)) return o;
            if (n > 1 && k[n - 1] == '*' && kl >= n - 1 && !strncasecmp(o, k, n - 1)) return o;
            k += n + (e ? 1 : 0);
        }
    }
    return NULL;
}

/* nom après « KEY= » sur une ligne qui commence par cmd */
static bool line_arg(const char *text, const char *cmd, const char *key, char *out, size_t n)
{
    for (const char *l = text; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
        while (*l == ' ' || *l == '\t') l++;
        size_t cl = strlen(cmd);
        if (strncasecmp(l, cmd, cl) || (l[cl] != ' ' && l[cl] != '\t')) continue;
        const char *e = strchr(l, '\n');
        size_t ll = e ? (size_t)(e - l) : strlen(l);
        char line[256];
        if (ll >= sizeof line) ll = sizeof line - 1;
        memcpy(line, l, ll);
        line[ll] = 0;
        char *k = strcasestr(line, key);
        while (k && k > line && k[-1] != ' ' && k[-1] != '\t') k = strcasestr(k + 1, key);
        if (!k) continue;
        k += strlen(key);
        size_t i = 0;
        while ((isalnum((unsigned char)k[i]) || k[i] == '_') && i + 1 < n) { out[i] = k[i]; i++; }
        out[i] = 0;
        if (i) return true;
    }
    return false;
}

static void light_setup(cJSON *sub, cJSON *st)
{
    memset(&L, 0, sizeof L);
    P.light = false;
    if (!config_bool("light", true)) return;
    cJSON *it;
    cJSON_ArrayForEach(it, jobj(cfg.data, "light_macros")) {
        if (!cJSON_IsString(it)) continue;
        const char *m = macro_named(it->valuestring);
        if (m) { scopy(L.macro, m, sizeof L.macro); break; }
    }
    char name[64];
    const char *o = NULL;
    if (L.macro[0]) {
        const char *text = macro_text(L.macro);
        if (line_arg(text, "SET_PIN", "PIN=", name, sizeof name)) o = obj_ci("output_pin|pwm_tool", name);
        else if (line_arg(text, "SET_LED", "LED=", name, sizeof name)) o = obj_ci("neopixel|dotstar|led|pca*", name);
    } else {
        /* sans macro : l'output_pin de la lumière (LED sur les K1), piloté par l'écran */
        o = obj_ci("output_pin", config_str("light_pin", "LED"));
        if (!o) return;
        char low[96];
        scopy(low, o, sizeof low);
        for (char *c = low; *c; c++) *c = (char)tolower((unsigned char)*c);
        cJSON *s = jobj(st, low);
        L.scale = jnum(s, "scale", 1);
        if (L.scale <= 0) L.scale = 1;
        L.pwm = jbool(s, "pwm", false);
        scopy(L.pin, o + 11, sizeof L.pin);
    }
    if (o) {
        scopy(L.src, o, sizeof L.src);
        if (!jobj(sub, o)) cJSON_AddNullToObject(sub, o);
    }
    P.light = true;
}

static double light_level(void)
{
    if (!L.src[0]) return -1;
    cJSON *s = raw(L.src);
    cJSON *v = jobj(s, "value");
    if (cJSON_IsNumber(v)) return CLAMP(v->valuedouble, 0, 1);
    cJSON *cd = jobj(s, "color_data"), *led, *x;
    if (!cJSON_IsArray(cd) || !cJSON_GetArraySize(cd)) return -1;
    double m = 0;
    cJSON_ArrayForEach(led, cd) cJSON_ArrayForEach(x, led) if (cJSON_IsNumber(x) && x->valuedouble > m) m = x->valuedouble;
    return CLAMP(m, 0, 1);
}

void pr_light_toggle(void)
{
    if (L.macro[0]) { pr_gcode(L.macro); return; }
    if (!L.pin[0]) return;
    double cur = P.s.light < 0 ? 0 : P.s.light, next = 0;
    if (!L.pwm) next = cur > 0 ? 0 : 1;
    else {
        /* niveau suivant de light_levels, puis éteint */
        cJSON *it;
        cJSON_ArrayForEach(it, jobj(cfg.data, "light_levels")) {
            if (!cJSON_IsNumber(it)) continue;
            double v = CLAMP(it->valuedouble, 0, 1);
            if (v > cur + 0.02) { next = v; break; }
        }
    }
    char g[128];
    snprintf(g, sizeof g, "SET_PIN PIN=%s VALUE=%.3f", L.pin, next * L.scale);
    pr_gcode(g);
}

static void cfs_macros(void)
{
    P.cfs_unload_macro = macro_named("BOX_QUIT_MATERIAL") != NULL;
    P.cfs_refresh_macro = macro_named("BOX_INFO_REFRESH") != NULL;
    if (has_obj("box")) mr_call("printer.gcode.help", NULL, gcode_help_cb, NULL);
}

static void apply_presets(void)
{
    preset_t tmp[MAX_PRESETS];
    int n = 0;
    if (!config_user_has("presets")) {
        n = macro_presets(tmp);
        if (!n && X.nweb) { memcpy(tmp, X.web, sizeof(preset_t) * X.nweb); n = X.nweb; }
    }
    if (!n) {                           /* ceux de config.json */
        cJSON *it;
        cJSON_ArrayForEach(it, config_get("presets")) {
            if (n == MAX_PRESETS) break;
            preset_t p;
            memset(&p, 0, sizeof p);
            scopy(p.name, jstr(it, "name", "?"), sizeof p.name);
            scopy(p.macro, jstr(it, "macro", ""), sizeof p.macro);
            scopy(p.gcode, jstr(it, "gcode", ""), sizeof p.gcode);
            cJSON *v;
            cJSON_ArrayForEach(v, it) if (cJSON_IsNumber(v)) preset_add_heater(&p, v->string, v->valuedouble);
            tmp[n++] = p;
        }
    }
    memcpy(P.presets, tmp, sizeof(preset_t) * n);
    P.npresets = n;
    materials();
    move_macros();
    cfs_macros();
    P.macros_heat = fil_heats("load") && fil_heats("unload");
    changed(CH_PRESETS);
}

const preset_t *preset_for_heater(int i, const char *shortname, double *value)
{
    if (i < 0 || i >= P.npresets) return NULL;
    const preset_t *p = &P.presets[i];
    for (int k = 0; k < p->n; k++)
        if (!strcmp(p->heater[k], shortname)) { *value = p->value[k]; return p; }
    return NULL;
}

/* ------------------------------------------------------------ structure */
static int heater_rank(const heater_t *h)
{
    if (starts_with(h->id, "extruder")) return 0;
    if (!strcmp(h->id, "heater_bed")) return 1;
    if (is_chamber(h->shortname)) return h->heater ? 2 : 3;
    return h->heater ? 4 : 5;
}

static int cmp_macro(const void *a, const void *b) { return strcmp(((const macro_t *)a)->name, ((const macro_t *)b)->name); }

static void build_structure(cJSON *sub, cJSON *st)
{
    cJSON *ex = jobj(st, "extruder");
    X.step = CLAMP(jnum(ex, "max_extrude_only_distance", 50), 1.0, 50.0);
    P.min_extrude = jnum(ex, "min_extrude_temp", 170);
    /* texte des macros, tel que Klipper l'a lu, quel que soit le fichier d'origine */
    cJSON_Delete(X.gcodes);
    X.gcodes = cJSON_CreateObject();
    cJSON *it;
    cJSON_ArrayForEach(it, X.objs) {
        if (!cJSON_IsString(it) || !starts_with(it->valuestring, "gcode_macro ")) continue;
        char low[128], up[96];
        scopy(low, it->valuestring, sizeof low);
        for (char *c = low; *c; c++) *c = (char)tolower((unsigned char)*c);
        cJSON *c = jobj(st, low);
        if (!c) c = jobj(st, it->valuestring);
        scopy(up, it->valuestring + 12, sizeof up);
        str_upper(up);
        cJSON_AddStringToObject(X.gcodes, up, jstr(c, "gcode", ""));
    }
    apply_presets();
    light_setup(sub, st);

    heater_t hs[MAX_HEATERS];
    int n = 0;
    cJSON_ArrayForEach(it, sub) {
        const char *o = it->string;
        bool is_heater = starts_with(o, "extruder") || !strcmp(o, "heater_bed") || starts_with(o, "heater_generic ");
        if (!is_heater && !starts_with(o, "temperature_sensor ") && !starts_with(o, "temperature_fan ")) continue;
        if (n == MAX_HEATERS) break;
        heater_t *h = &hs[n++];
        memset(h, 0, sizeof *h);
        scopy(h->id, o, sizeof h->id);
        const char *sp = strchr(o, ' ');
        scopy(h->shortname, sp ? sp + 1 : o, sizeof h->shortname);
        h->heater = is_heater;
        h->icon = starts_with(o, "extruder") ? "printer-3d-nozzle" : !strcmp(o, "heater_bed") ? "radiator" : "thermometer";
        char low[96];
        scopy(low, o, sizeof low);
        for (char *c = low; *c; c++) *c = (char)tolower((unsigned char)*c);
        cJSON *c = jobj(st, low);
        if (!c) c = jobj(st, o);
        h->max = (int)jnum(c, "max_temp", 0);
        label_for(o, h->label, sizeof h->label);
    }
    /* buse, plateau, chambre (chauffée ou simple sonde), autres chauffes, puis cartes et autres sondes */
    for (int i = 0; i < n; i++)
        for (int j = i + 1; j < n; j++)
            if (heater_rank(&hs[j]) < heater_rank(&hs[i])) { heater_t t = hs[i]; hs[i] = hs[j]; hs[j] = t; }
    memcpy(P.heaters, hs, sizeof(heater_t) * n);
    P.nheaters = n;

    cJSON *hidden = config_get("hidden_macros");
    int nm = 0;
    cJSON_ArrayForEach(it, X.objs) {
        if (!cJSON_IsString(it) || !starts_with(it->valuestring, "gcode_macro ") || nm == MAX_MACROS) continue;
        const char *name = it->valuestring + 12;
        char low[128];
        scopy(low, it->valuestring, sizeof low);
        for (char *c = low; *c; c++) *c = (char)tolower((unsigned char)*c);
        cJSON *c = jobj(st, low);
        if (!c) c = jobj(st, it->valuestring);
        if (name[0] == '_' || jstr(c, "rename_existing", NULL)) continue;
        bool hide = false;
        cJSON *h;
        cJSON_ArrayForEach(h, hidden) if (cJSON_IsString(h) && streq_ci(h->valuestring, name)) hide = true;
        if (hide) continue;
        macro_t *m = &P.macros[nm++];
        scopy(m->name, name, sizeof m->name);
        scopy(m->label, name, sizeof m->label);
        for (char *k = m->label; *k; k++) if (*k == '_') *k = ' ';
        const char *d = jstr(c, "description", "");
        scopy(m->desc, strcmp(d, "G-Code macro") ? d : "", sizeof m->desc);
    }
    qsort(P.macros, nm, sizeof(macro_t), cmp_macro);
    P.nmacros = nm;
    changed(CH_STRUCT);
}

static void stored_cb(cJSON *r, const char *err, void *ctx)
{
    (void)err; (void)ctx;
    for (int i = 0; i < P.nheaters; i++) {          /* courbe déjà remplie au démarrage */
        cJSON *d = jobj(r, P.heaters[i].id);
        cJSON *t = jobj(d, "temperatures"), *g = jobj(d, "targets");
        int n = cJSON_GetArraySize(t), k = 0;
        int from = n > HIST ? n - HIST : 0;
        for (int j = from; j < n; j++) {
            cJSON *tv = cJSON_GetArrayItem(t, j);
            if (!cJSON_IsNumber(tv)) continue;
            P.hist_t[i][k] = (float)tv->valuedouble;
            P.hist_g[i][k] = (float)jnum(cJSON_GetArrayItem(g, j), NULL, 0);
            k++;
        }
        P.hist_n[i] = k;
    }
    changed(CH_HISTORY);
}

static void subscribed_cb(cJSON *r, const char *err, void *ctx)
{
    (void)ctx;
    if (err) { set_conn("error", err); return; }
    cJSON_Delete(X.raw);
    X.raw = cJSON_Duplicate(jobj(r, "status"), 1);
    if (!X.raw) X.raw = cJSON_CreateObject();
    scopy(X.conn, "ready", sizeof X.conn);
    X.msg[0] = 0;
    compute();
    cJSON *p = cJSON_CreateObject();
    cJSON_AddFalseToObject(p, "include_monitors");
    mr_call("server.temperature_store", p, stored_cb, NULL);
}

static void settings_cb(cJSON *r, const char *err, void *ctx)
{
    (void)err;
    cJSON *sub = ctx;
    cJSON *st = jobj(jobj(jobj(r, "status"), "configfile"), "settings");
    build_structure(sub, st);
    cJSON *p = cJSON_CreateObject();
    cJSON_AddItemToObject(p, "objects", sub);
    mr_call("printer.objects.subscribe", p, subscribed_cb, NULL);
}

static void got_objects(cJSON *res, const char *err, void *ctx)
{
    (void)ctx;
    if (err) return;
    cJSON_Delete(X.objs);
    X.objs = cJSON_Duplicate(jobj(res, "objects"), 1);
    static const char *want[] = {"webhooks", "print_stats", "virtual_sdcard", "display_status", "gcode_move",
                                 "toolhead", "heaters", "fan", "pause_resume", "idle_timeout", "exclude_object",
                                 "output_pin fan0", "box"};
    cJSON *sub = cJSON_CreateObject();
    for (int i = 0; i < COUNT(want); i++) if (has_obj(want[i])) cJSON_AddNullToObject(sub, want[i]);
    cJSON *it;
    cJSON_ArrayForEach(it, X.objs) {
        if (!cJSON_IsString(it)) continue;
        const char *o = it->valuestring;
        bool ext = starts_with(o, "extruder") && (o[8] == 0 || isdigit((unsigned char)o[8]));
        if (ext || !strcmp(o, "heater_bed") || starts_with(o, "heater_generic ") ||
            starts_with(o, "temperature_sensor ") || starts_with(o, "temperature_fan "))
            if (!jobj(sub, o)) cJSON_AddNullToObject(sub, o);
    }
    cJSON *q = cJSON_CreateObject(), *objs = cJSON_AddObjectToObject(q, "objects");
    cJSON *keys = cJSON_AddArrayToObject(objs, "configfile");
    cJSON_AddItemToArray(keys, cJSON_CreateString("settings"));
    mr_call("printer.objects.query", q, settings_cb, sub);
}

/* ------------------------------------------------------------ notifications */
static void close_prompt(void)
{
    if (P.prompt.open || X.building_on) {
        P.prompt.open = false;
        X.building_on = false;
        changed(CH_PROMPT);
    }
}

/* fenêtres demandées par une macro : protocole « action:prompt_* » de KlipperScreen, Mainsail et Fluidd */
static void action(const char *a)
{
    if (!starts_with(a, "prompt_")) return;
    char cmd[32];
    const char *sp = strchr(a, ' ');
    size_t l = sp ? (size_t)(sp - a) : strlen(a);
    if (l >= sizeof cmd) return;
    memcpy(cmd, a, l);
    cmd[l] = 0;
    const char *arg = sp ? sp + 1 : "";
    prompt_t *b = &X.building;
    if (!strcmp(cmd, "prompt_begin")) {
        memset(b, 0, sizeof *b);
        scopy(b->title, arg, sizeof b->title);
        X.building_on = true;
    } else if (!strcmp(cmd, "prompt_text") && X.building_on) {
        if (b->text[0]) strncat(b->text, "\n", sizeof b->text - strlen(b->text) - 1);
        strncat(b->text, arg, sizeof b->text - strlen(b->text) - 1);
    } else if ((!strcmp(cmd, "prompt_button") || !strcmp(cmd, "prompt_footer_button")) && X.building_on) {
        bool foot = strstr(cmd, "footer") != NULL;
        int *n = foot ? &b->nfoot : &b->nbtn;
        int max = foot ? 4 : 10;
        if (*n >= max) return;
        char parts[3][192] = {"", "", ""};
        int k = 0;
        const char *p = arg;
        while (k < 3) {
            const char *bar = strchr(p, '|');
            size_t pl = bar && k < 2 ? (size_t)(bar - p) : strlen(p);
            if (pl > 191) pl = 191;
            memcpy(parts[k], p, pl);
            parts[k][pl] = 0;
            k++;
            if (!bar || k == 3) break;
            p = bar + 1;
        }
        if (foot) {
            scopy(b->foot[*n].label, parts[0], 64);
            scopy(b->foot[*n].gcode, parts[1][0] ? parts[1] : parts[0], 192);
            scopy(b->foot[*n].style, parts[2], 16);
        } else {
            scopy(b->btn[*n].label, parts[0], 64);
            scopy(b->btn[*n].gcode, parts[1][0] ? parts[1] : parts[0], 192);
            scopy(b->btn[*n].style, parts[2], 16);
        }
        (*n)++;
    } else if (!strcmp(cmd, "prompt_show") && X.building_on) {
        P.prompt = *b;
        P.prompt.open = true;
        changed(CH_PROMPT);
    } else if (!strcmp(cmd, "prompt_end")) close_prompt();
}

static void log_line(const char *t, bool err)
{
    if (P.nlog == MAX_LOG) { memmove(P.log, P.log + 1, sizeof(logline_t) * (MAX_LOG - 1)); P.nlog--; }
    scopy(P.log[P.nlog].t, t, sizeof P.log[0].t);
    P.log[P.nlog].err = err;
    P.nlog++;
    changed(CH_LOG);
}

static void gcode_response(const char *text)
{
    const char *p = text;
    while (p && *p) {
        const char *nl = strchr(p, '\n');
        size_t l = nl ? (size_t)(nl - p) : strlen(p);
        char line[600];
        if (l >= sizeof line) l = sizeof line - 1;
        memcpy(line, p, l);
        line[l] = 0;
        p = nl ? nl + 1 : NULL;
        if (starts_with(line, "// action:")) {
            char *a = line + 10;
            while (*a == ' ') a++;
            size_t al = strlen(a);
            while (al && isspace((unsigned char)a[al - 1])) a[--al] = 0;
            action(a);
            continue;
        }
        if (starts_with(line, "!!")) {
            char *e = line + 2;
            while (*e == ' ') e++;
            error_toast(e);
        }
        if (starts_with(line, "ok") || starts_with(line, "B:") ||
            (line[0] == 'T' && (line[1] == ':' || (isdigit((unsigned char)line[1]) && strchr(line, ':')))))
            continue;
        bool err = starts_with(line, "!!");
        log_line(starts_with(line, "// ") || starts_with(line, "!! ") ? line + 3 : line, err);
    }
}

static void *sync_thread(void *arg)
{
    bool tell = arg != NULL;
    sync();
    if (tell) printer_toast(tr("Saved and written to disk."), "info");
    return NULL;
}

/* Klipper remplace printer.cfg sans forcer l'écriture : courant coupé trop tôt, le fichier est vide */
static void to_disk(void)
{
    if (strcmp(mr_host(), "127.0.0.1") && strcmp(mr_host(), "localhost")) return;
    pthread_t t;
    if (pthread_create(&t, NULL, sync_thread, NULL) == 0) pthread_detach(t);
}

static void on_notify(const char *method, cJSON *params)
{
    if (!strcmp(method, "notify_status_update")) {
        cJSON *upd = cJSON_GetArrayItem(params, 0);
        cJSON *o;
        cJSON_ArrayForEach(o, upd) {
            cJSON *cur = jobj(X.raw, o->string);
            if (!cur) cJSON_AddItemToObject(X.raw, o->string, cJSON_Duplicate(o, 1));
            else json_update(cur, o);
        }
        X.dirty = true;
    } else if (!strcmp(method, "notify_gcode_response")) {
        cJSON *l = cJSON_GetArrayItem(params, 0);
        if (cJSON_IsString(l)) gcode_response(l->valuestring);
    } else if (!strcmp(method, "notify_klippy_ready")) {
        check_klippy();
        to_disk();
    } else if (!strcmp(method, "notify_klippy_shutdown") || !strcmp(method, "notify_klippy_disconnected")) {
        close_prompt();
        check_klippy();
        to_disk();
    } else if (!strcmp(method, "notify_filelist_changed")) {
        X.metafn[0] = 0;
        X.meta_asked = false;
        pr_list_dir(P.folder);
    }
}

/* ------------------------------------------------------------ calculs */
static void thumb_cb(uint8_t *pix, int w, int h, void *ctx)
{
    unsigned req = (unsigned)(uintptr_t)ctx;
    if (req != X.thumb_req || !pix) { free(pix); return; }
    free(P.thumb);
    P.thumb = pix;
    P.thumb_w = w;
    P.thumb_h = h;
    P.thumb_serial++;
    changed(CH_THUMB);
}

/* adresse de l'aperçu : le plus grand (want=0) ou le plus petit suffisant */
static void thumb_url(const char *folder, cJSON *thumbs, int want, char *out, size_t n)
{
    out[0] = 0;
    cJSON *best = NULL, *it;
    int bw = 0;
    cJSON_ArrayForEach(it, thumbs) {
        if (!jstr(it, "relative_path", NULL)) continue;
        int w = (int)jnum(it, "width", 0);
        if (!best) { best = it; bw = w; continue; }
        if (!want) { if (w > bw) { best = it; bw = w; } }
        else if ((bw < want && w > bw) || (w >= want && w < bw)) { best = it; bw = w; }
    }
    if (!best) return;
    char rel[512], q[600];
    if (folder[0]) snprintf(rel, sizeof rel, "%s/%s", folder, jstr(best, "relative_path", ""));
    else scopy(rel, jstr(best, "relative_path", ""), sizeof rel);
    url_quote(rel, q, sizeof q);
    snprintf(out, n, "http://%s:%d/server/files/gcodes/%s", mr_host(), mr_port(), q);
}

static void meta_cb(cJSON *res, const char *err, void *ctx)
{
    (void)err;
    char *fn = ctx;
    if (strcmp(fn, X.metafn)) { free(fn); return; }
    cJSON_Delete(X.meta);
    X.meta = cJSON_Duplicate(res, 1);
    char folder[256];
    scopy(folder, fn, sizeof folder);
    char *s = strrchr(folder, '/');
    if (s) *s = 0; else folder[0] = 0;
    char url[700];
    thumb_url(folder, jobj(X.meta, "thumbnails"), 0, url, sizeof url);
    if (url[0]) http_get_image(url, true, thumb_cb, (void *)(uintptr_t)X.thumb_req);
    free(fn);
    compute();
}

static void compute(void)
{
    cJSON *ps = raw("print_stats"), *vs = raw("virtual_sdcard"), *gm = raw("gcode_move"), *th = raw("toolhead");
    pstate_t *s = &P.s;
    bool ready = !strcmp(X.conn, "ready");
    char state[16];
    scopy(state, ready ? jstr(ps, "state", "standby") : X.conn, sizeof state);
    char msg[256];
    scopy(msg, X.msg, sizeof msg);
    cJSON *wh = raw("webhooks");
    if (ready && strcmp(jstr(wh, "state", "ready"), "ready")) {
        scopy(state, "error", sizeof state);
        scopy(msg, jstr(wh, "state_message", ""), sizeof msg);
    } else if (ready && !strcmp(state, "error")) {
        scopy(state, "failed", sizeof state);     /* impression arrêtée sur erreur, Klipper reste prêt */
        scopy(msg, jstr(ps, "message", ""), sizeof msg);
    }
    const char *fn = jstr(ps, "filename", "");
    if (!fn) fn = "";
    if (ready && strcmp(fn, X.metafn)) {
        scopy(X.metafn, fn, sizeof X.metafn);
        cJSON_Delete(X.meta);
        X.meta = NULL;
        X.thumb_req++;
        if (P.thumb) { free(P.thumb); P.thumb = NULL; P.thumb_w = P.thumb_h = 0; P.thumb_serial++; changed(CH_THUMB); }
        if (fn[0]) {
            cJSON *p = cJSON_CreateObject();
            cJSON_AddStringToObject(p, "filename", fn);
            mr_call("server.files.metadata", p, meta_cb, strdup(fn));
        }
    }
    cJSON *m = X.meta;
    bool active = !strcmp(state, "printing") || !strcmp(state, "paused");

    double prog = jnum(vs, "progress", 0);
    double fp = jnum(vs, "file_position", 0), gs = jnum(m, "gcode_start_byte", 0), ge = jnum(m, "gcode_end_byte", 0);
    if (fp > 0 && gs > 0 && ge > gs) prog = CLAMP((fp - gs) / (ge - gs), 0.0, 1.0);
    if (!strcmp(state, "complete")) prog = 1.0;
    double pd = jnum(ps, "print_duration", 0);
    double rem = -1;
    if (active) {
        if (prog > 0.02 && pd > 0) rem = pd / prog - pd;
        else if (jnum(m, "estimated_time", 0) > 0) rem = fmax(0, jnum(m, "estimated_time", 0) - pd);
    }
    cJSON *inf = jobj(ps, "info");
    double cl = jnum(inf, "current_layer", 0), tl = jnum(inf, "total_layer", 0);
    if (tl <= 0) tl = jnum(m, "layer_count", 0);
    cJSON *gp = jobj(gm, "gcode_position");
    double z = jnum(cJSON_GetArrayItem(gp, 2), NULL, 0);
    if (cl <= 0 && active && pd > 0) {
        double lh = jnum(m, "layer_height", 0), flh = jnum(m, "first_layer_height", 0);
        if (lh > 0 && flh > 0 && z > 0) cl = fmax(1, lround((z - flh) / lh) + 1);
    }
    if (cl > 0 && tl > 0 && cl > tl) cl = tl;
    if (!strcmp(state, "complete")) cl = tl;

    scopy(s->state, state, sizeof s->state);
    scopy(s->msg, msg, sizeof s->msg);
    s->active = active;
    const char *base = strrchr(fn, '/');
    scopy(s->file, base ? base + 1 : fn, sizeof s->file);
    char *dot = strrchr(s->file, '.');
    if (dot) *dot = 0;
    scopy(s->path, fn, sizeof s->path);
    s->progress = prog;
    s->layer = (int)cl;
    s->layers = (int)tl;
    fmt_dur(jnum(ps, "total_duration", 0), s->elapsed, sizeof s->elapsed);
    fmt_dur(rem, s->remaining, sizeof s->remaining);
    if (rem >= 0) {
        time_t t = time(NULL) + (time_t)rem;
        struct tm tmv;
        localtime_r(&t, &tmv);
        strftime(s->eta, sizeof s->eta, "%H:%M", &tmv);
    } else scopy(s->eta, "—", sizeof s->eta);
    s->speed = (int)lround(jnum(gm, "speed_factor", 1) * 100);
    s->flow = (int)lround(jnum(gm, "extrude_factor", 1) * 100);
    cJSON *fan = raw("fan");
    if (fan) { s->fan = (int)lround(jnum(fan, "speed", 0) * 100); s->has_fan = true; }
    else if ((fan = raw("output_pin fan0"))) {     /* K1 : ventilateur de pièce sur output_pin fan0 */
        s->fan = (int)lround(jnum(fan, "value", 0) * 100);
        s->has_fan = true;
    } else { s->fan = 0; s->has_fan = false; }
    double lv = light_level();
    if (lv != s->light) { s->light = lv; changed(CH_LIGHT); }
    s->zoff = jnum(cJSON_GetArrayItem(jobj(gm, "homing_origin"), 2), NULL, 0);
    for (int i = 0; i < 3; i++) s->pos[i] = jnum(cJSON_GetArrayItem(gp, i), NULL, 0);
    scopy(s->homed, jstr(th, "homed_axes", ""), sizeof s->homed);
    s->all_homed = strchr(s->homed, 'x') && strchr(s->homed, 'y') && strchr(s->homed, 'z');
    s->can_extrude = jbool(raw("extruder"), "can_extrude", false);
    for (int i = 0; i < P.nheaters; i++) {
        cJSON *o = raw(P.heaters[i].id);
        cJSON *t = jobj(o, "temperature");
        s->temps[i].has = cJSON_IsNumber(t);
        s->temps[i].t = s->temps[i].has ? t->valuedouble : 0;
        s->temps[i].target = jnum(o, "target", 0);
        s->temps[i].power = jnum(o, "power", 0);
    }
    s->busy = !strcmp(jstr(raw("idle_timeout"), "state", ""), "Printing") && !active;
    changed(CH_STATE);

    cfs_t c;
    cfs_parse(ready ? raw("box") : NULL, &c);
    if (memcmp(&c, &P.cfs, sizeof c)) { P.cfs = c; changed(CH_CFS); }

    /* filament : la buse a-t-elle atteint sa température ? */
    filament_t *f = &P.fil;
    if (!strcmp(f->stage, "heat") || !strcmp(f->stage, "move")) {
        if (!strcmp(state, "printing") || !strcmp(state, "error") || !strcmp(state, "offline") ||
            !strcmp(state, "starting")) {
            scopy(f->stage, "idle", 8);
            changed(CH_FILAMENT);
        } else if (!strcmp(f->stage, "heat")) {
            cJSON *e = raw("extruder");
            if (jnum(e, "temperature", 0) >= f->target - 2 && jbool(e, "can_extrude", false) &&
                jnum(e, "target", 0) >= f->target - 2) {   /* consigne baissée entre-temps : on attend */
                extern void fil_run(const char *action, double target);
                fil_run(f->action, f->target);
            }
        }
    }
}

/* ------------------------------------------------------------ boucle */
void printer_init(void)
{
    memset(&P, 0, sizeof P);
    scopy(P.folder, "gcodes", sizeof P.folder);
    scopy(P.fil.stage, "idle", 8);
    P.min_extrude = 170;
    X.step = 50;
    X.raw = cJSON_CreateObject();
    X.objs = cJSON_CreateArray();
    X.gcodes = cJSON_CreateObject();
    apply_presets();
    reset("offline", "");
}

void printer_connect(const char *host, int port)
{
    static const mr_events_t ev = { on_open, on_close, on_notify };
    X.nweb = 0;
    P.nlog = 0;
    P.nfiles = P.ndirs = 0;
    scopy(P.folder, "gcodes", sizeof P.folder);
    changed(CH_FILES | CH_LOG);
    reset("offline", "");
    mr_start(host, port, &ev);
}

void printer_poll(int timeout_ms)
{
    mr_poll(timeout_ms);
    http_poll();
    double now = now_mono();
    if (now >= X.flush_at) {                /* regroupe les mises à jour : ménage le processeur */
        X.flush_at = now + 0.4;
        if (X.dirty) { X.dirty = false; compute(); }
    }
    if (X.retrying && now >= X.retry_at) { X.retrying = false; check_klippy(); }
    feed_tick(now);
    if (now >= X.web_at) {                  /* un préréglage modifié dans Fluidd arrive ici en moins d'une minute */
        X.web_at = now + 60;
        if (!strcmp(X.conn, "ready")) load_presets();
    }
    if (now >= X.sec_at) {
        X.sec_at = now + 1;
        if (!strcmp(X.conn, "ready")) {
            for (int i = 0; i < P.nheaters; i++) {
                if (!P.s.temps[i].has) continue;
                if (P.hist_n[i] == HIST) {
                    memmove(P.hist_t[i], P.hist_t[i] + 1, sizeof(float) * (HIST - 1));
                    memmove(P.hist_g[i], P.hist_g[i] + 1, sizeof(float) * (HIST - 1));
                    P.hist_n[i]--;
                }
                P.hist_t[i][P.hist_n[i]] = (float)P.s.temps[i].t;
                P.hist_g[i][P.hist_n[i]] = (float)P.s.temps[i].target;
                P.hist_n[i]++;
            }
            changed(CH_HISTORY);
        }
    }
}

unsigned printer_take_changes(void)
{
    unsigned c = X.changes;
    X.changes = 0;
    return c;
}

bool printer_take_toast(char *text, int n, char *kind)
{
    if (!X.has_toast) return false;
    X.has_toast = false;
    scopy(text, X.toast, (size_t)n);
    scopy(kind, X.toast_kind, 8);
    return true;
}

/* ------------------------------------------------------------ commandes */
static void send_cb(cJSON *res, const char *err, void *ctx)
{
    (void)res; (void)ctx;
    if (err) error_toast(err);
}

static void send(const char *method, cJSON *params)
{
    if (!mr_call(method, params, send_cb, NULL)) printer_toast(tr("Printer not connected: command not sent."), "error");
}

void pr_gcode(const char *script)
{
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "script", script);
    send("printer.gcode.script", p);
}

void pr_set_temp(const char *shortname, double target)
{
    char g[160];
    snprintf(g, sizeof g, "SET_HEATER_TEMPERATURE HEATER=%s TARGET=%.0f", shortname, target);
    pr_gcode(g);
}

void pr_preset(const preset_t *p)
{
    if (p->macro[0]) { pr_gcode(p->macro); return; }
    for (int k = 0; k < p->n; k++) {
        int i = -1;
        for (int j = 0; j < P.nheaters; j++)
            if (P.heaters[j].heater && !strcmp(P.heaters[j].shortname, p->heater[k])) i = j;
        if (i >= 0) pr_set_temp(p->heater[k], p->value[k]);
    }
    for (int k = 0; k < p->nfans; k++) {
        char g[160];
        snprintf(g, sizeof g, "SET_TEMPERATURE_FAN_TARGET TEMPERATURE_FAN=%s TARGET=%g", p->fan[k], p->fanval[k]);
        pr_gcode(g);
    }
    if (p->gcode[0]) pr_gcode(p->gcode);
}

void pr_cooldown(void) { pr_gcode("TURN_OFF_HEATERS"); }

static void relative(const char *move)
{
    char g[300];
    snprintf(g, sizeof g, "SAVE_GCODE_STATE NAME=_zebu_screen\n%s\nRESTORE_GCODE_STATE NAME=_zebu_screen", move);
    pr_gcode(g);
}

void pr_move(char axis, double dist)
{
    double f = config_num(axis == 'Z' ? "move_speed_z" : "move_speed", axis == 'Z' ? 10 : 100) * 60;
    char m[120];
    snprintf(m, sizeof m, "G91\nG1 %c%g F%g", axis, dist, f);
    relative(m);
}

void pr_extrude(double dist)
{
    char m[120];
    snprintf(m, sizeof m, "M83\nG1 E%g F%g", dist, config_num("extrude_speed", 5) * 60);
    relative(m);
}

void pr_babystep(double d)
{
    char g[120];
    snprintf(g, sizeof g, "SET_GCODE_OFFSET Z_ADJUST=%+g%s", d, P.s.all_homed ? " MOVE=1" : "");
    pr_gcode(g);
}

void pr_set_speed(int v) { char g[40]; snprintf(g, sizeof g, "M220 S%d", CLAMP(v, 10, 300)); pr_gcode(g); }
void pr_set_flow(int v) { char g[40]; snprintf(g, sizeof g, "M221 S%d", CLAMP(v, 50, 150)); pr_gcode(g); }
void pr_set_fan(int v) { char g[40]; snprintf(g, sizeof g, "M106 S%ld", lround(CLAMP(v, 0, 100) * 2.55)); pr_gcode(g); }
void pr_pause(void) { send("printer.print.pause", NULL); }
void pr_resume(void) { send("printer.print.resume", NULL); }
void pr_cancel(void) { send("printer.print.cancel", NULL); }
void pr_clear_job(void) { pr_gcode("SDCARD_RESET_FILE"); }
void pr_emergency_stop(void) { send("printer.emergency_stop", NULL); }
void pr_restart_klipper(void) { send("printer.restart", NULL); }
void pr_restart_firmware(void) { send("printer.firmware_restart", NULL); }
void pr_reboot(void) { send("machine.reboot", NULL); }
void pr_shutdown(void) { send("machine.shutdown", NULL); }

void pr_start(const char *path)
{
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "filename", path);
    send("printer.print.start", p);
}

void pr_dismiss_prompt(void)
{
    close_prompt();
    pr_gcode("RESPOND type=\"command\" msg=\"action:prompt_end\"");
}

static int cmp_file(const void *a, const void *b)
{
    double x = ((const file_t *)a)->modified, y = ((const file_t *)b)->modified;
    return x < y ? 1 : x > y ? -1 : 0;
}

static int cmp_dir(const void *a, const void *b) { return strcmp(a, b); }

static void list_dir_cb(cJSON *res, const char *err, void *ctx)
{
    char *path = ctx;
    if (err) {
        if (strcmp(path, "gcodes")) pr_list_dir("gcodes");   /* dossier supprimé : retour à la racine */
        free(path);
        return;
    }
    const char *folder = path + 6;
    while (*folder == '/') folder++;
    int n = 0;
    cJSON *f;
    cJSON_ArrayForEach(f, jobj(res, "files")) {
        const char *name = jstr(f, "filename", "");
        if (!ends_with_ci(name, ".gcode") && !ends_with_ci(name, ".g") && !ends_with_ci(name, ".gco")) continue;
        if (n == MAX_FILES) break;
        file_t *d = &P.files[n++];
        memset(d, 0, sizeof *d);
        scopy(d->name, name, sizeof d->name);
        char *dot = strrchr(d->name, '.');
        if (dot) *dot = 0;
        if (folder[0]) snprintf(d->path, sizeof d->path, "%s/%s", folder, name);
        else scopy(d->path, name, sizeof d->path);
        d->modified = jnum(f, "modified", 0);
        time_t t = (time_t)d->modified;
        struct tm tmv;
        localtime_r(&t, &tmv);
        strftime(d->date, sizeof d->date, "%d/%m %H:%M", &tmv);
        double est = jnum(f, "estimated_time", 0);
        if (est > 0) fmt_dur(est, d->time, sizeof d->time);
        double w = jnum(f, "filament_weight_total", 0);
        if (w > 0) snprintf(d->weight, sizeof d->weight, "%.0f g", w);
        scopy(d->filament, jstr(f, "filament_type", ""), sizeof d->filament);
        char *semi = strchr(d->filament, ';');
        if (semi) *semi = 0;
        thumb_url(folder, jobj(f, "thumbnails"), 160, d->thumb, sizeof d->thumb);
    }
    qsort(P.files, n, sizeof(file_t), cmp_file);
    P.nfiles = n;
    int nd = 0;
    cJSON_ArrayForEach(f, jobj(res, "dirs")) {
        const char *d = jstr(f, "dirname", "");
        if (d[0] == '.' || !d[0] || nd == MAX_DIRS) continue;
        scopy(P.dirs[nd++], d, sizeof P.dirs[0]);
    }
    qsort(P.dirs, nd, sizeof P.dirs[0], cmp_dir);
    P.ndirs = nd;
    scopy(P.folder, path, sizeof P.folder);
    free(path);
    changed(CH_FILES);
}

void pr_list_dir(const char *path)
{
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "path", path);
    cJSON_AddTrueToObject(p, "extended");
    char *copy = strdup(path);
    if (!mr_call("server.files.get_directory", p, list_dir_cb, copy)) free(copy);
}

/* ---- charger et décharger : on chauffe, on attend la température, puis on bouge le filament */
/* buse assez chaude pour que le filament bouge vraiment : avant, la macro ne fait que chauffer */
static bool fil_flows(double want)
{
    cJSON *o = raw("extruder");
    double t = jnum(o, "temperature", 0), target = jnum(o, "target", 0);
    if (!jbool(o, "can_extrude", false)) return false;
    if (want > 0 || target > 0) return t >= (want > 0 ? want : target) - 4;
    return now_mono() - X.fil_since > 2;
}

/* température écrite en clair dans une macro : M104/M109 S…, SET_HEATER_TEMPERATURE HEATER=extruder TARGET=… */
static double macro_temp(const char *text)
{
    double best = 0;
    for (const char *l = text; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
        while (*l == ' ' || *l == '\t') l++;
        const char *e = strchr(l, '\n'), *semi = strchr(l, ';');
        size_t ll = e ? (size_t)(e - l) : strlen(l);
        if (semi && semi < l + ll) ll = (size_t)(semi - l);
        char line[256];
        if (ll >= sizeof line) ll = sizeof line - 1;
        memcpy(line, l, ll);
        line[ll] = 0;
        const char *v = NULL;
        if ((!strncasecmp(line, "M104", 4) || !strncasecmp(line, "M109", 4)) && (line[4] == ' ' || line[4] == '\t')) {
            for (char *p = line + 4; *p; p++)
                if ((*p == 'S' || *p == 's') && (p[-1] == ' ' || p[-1] == '\t') && isdigit((unsigned char)p[1])) { v = p + 1; break; }
        } else if (!strncasecmp(line, "SET_HEATER_TEMPERATURE", 22) && strcasestr(line, "HEATER=extruder ")) {
            char *p = strcasestr(line, "TARGET=");
            if (p && isdigit((unsigned char)p[7])) v = p + 7;
        }
        if (v) best = fmax(best, atof(v));
    }
    return best;
}

static void set_feed(double v)
{
    v = round(v * 10) / 10;
    if (v != P.fil.feed) { P.fil.feed = v; changed(CH_FILAMENT); }
    /* il bouge : la chauffe (par la macro) est finie */
    if (v != 0 && !strcmp(P.fil.stage, "move") && !P.fil.hot) { P.fil.hot = true; changed(CH_FILAMENT); }
}

static void set_fil(const char *stage, const char *act, double target)
{
    if (strcmp(P.fil.stage, stage) || strcmp(P.fil.action, act ? act : P.fil.action) || P.fil.target != target) {
        scopy(P.fil.stage, stage, 8);
        if (act) scopy(P.fil.action, act, 8);
        P.fil.target = target;
        changed(CH_FILAMENT);
    }
    if (strcmp(stage, "move")) set_feed(0);
}

/* vitesse réelle de l'extrudeur (motion_report), demandée seulement pendant un chargement :
 * l'animation suit le filament, pas la consigne */
static void feed_cb(cJSON *res, const char *err, void *ctx)
{
    (void)ctx;
    X.feed_asked = 0;
    if (err || strcmp(P.fil.stage, "move")) return;
    set_feed(jnum(jobj(jobj(res, "status"), "motion_report"), "live_extruder_velocity", 0));
}

static void feed_tick(double now)
{
    if (strcmp(P.fil.stage, "move") || now < X.feed_at) return;
    X.feed_at = now + 0.15;
    if (!has_obj("motion_report")) {        /* Klipper ancien : on se fie à la température */
        if (P.fil.hot || fil_flows(P.fil.target)) set_feed(!strcmp(P.fil.action, "load") ? 6 : -6);
        return;
    }
    if (X.feed_asked > 0 && now - X.feed_asked < 2) return;     /* une question à la fois */
    X.feed_asked = now;
    cJSON *p = cJSON_CreateObject(), *o = cJSON_AddObjectToObject(p, "objects"), *a = cJSON_AddArrayToObject(o, "motion_report");
    cJSON_AddItemToArray(a, cJSON_CreateString("live_extruder_velocity"));
    if (!mr_call("printer.objects.query", p, feed_cb, NULL)) X.feed_asked = 0;
}

static void fil_script(const char *act, char *out, size_t n)
{
    const char *macro = fil_macro(act);
    if (macro[0]) { scopy(out, macro, n); return; }
    cJSON *c = jobj(cfg.data, "filament");
    char *o = out;
    size_t left = n;
    int w = snprintf(o, left, "SAVE_GCODE_STATE NAME=_zebu_filament\nM83");
    o += w; left -= (size_t)w;
    /* Klipper limite la longueur d'un mouvement d'extrudeur seul */
    #define FEED(mm, speed) do { double rest = fabs(mm); while (rest > 0.01 && left > 40) { \
        double d = fmin(rest, X.step); w = snprintf(o, left, "\nG1 E%g F%g", (mm) > 0 ? d : -d, (speed) * 60); \
        o += w; left -= (size_t)w; rest -= d; } } while (0)
    if (!strcmp(act, "load")) {
        FEED(jnum(c, "load_mm", 60), jnum(c, "speed", 5));
        FEED(jnum(c, "purge_mm", 30), jnum(c, "purge_speed", 3));
    } else {
        FEED(8, jnum(c, "purge_speed", 3));                 /* petite purge : évite le bouchon */
        FEED(-jnum(c, "unload_mm", 80), jnum(c, "speed", 5) * 2);
    }
    #undef FEED
    snprintf(o, left, "\nRESTORE_GCODE_STATE NAME=_zebu_filament");
}

static void fil_done_cb(cJSON *res, const char *err, void *ctx)
{
    (void)res;
    const char *act = ctx;
    if (err) error_toast(err);
    if (!strcmp(P.fil.stage, "move")) {
        if (err) set_fil("idle", NULL, 0);
        else set_fil("done", act, P.fil.target);
    }
}

void fil_run(const char *act, double target)
{
    static char action_buf[8];
    scopy(action_buf, act, sizeof action_buf);
    bool heats = fil_heats(action_buf);
    if (heats) target = macro_temp(macro_text(fil_macro(action_buf)));   /* celle de la macro, si elle est écrite */
    X.fil_since = now_mono();
    set_fil("move", action_buf, target);
    P.fil.hot = false;
    char script[2048];
    fil_script(action_buf, script, sizeof script);
    /* M400 : sans lui, Klipper répond « fini » dès que le mouvement est en file, le filament bougeant encore */
    {
        size_t l = strlen(script);
        snprintf(script + l, sizeof script - l, "\nM400");
    }
    if (X.fil_restore && fil_macro(action_buf)[0]) {
        size_t l = strlen(script);
        snprintf(script + l, sizeof script - l, "\nSET_HEATER_TEMPERATURE HEATER=extruder TARGET=%g\nM106 S%ld",
                 X.fil_restore_temp, lround(X.fil_restore_fan * 2.55));
    }
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "script", script);
    if (!mr_call("printer.gcode.script", p, fil_done_cb, action_buf)) set_fil("idle", NULL, 0);
}

void pr_start_filament(const char *act, double target)
{
    if ((strcmp(act, "load") && strcmp(act, "unload")) || target <= 0 || !strcmp(P.fil.stage, "heat") ||
        !strcmp(P.fil.stage, "move") || !strcmp(P.s.state, "printing"))
        return;
    /* pendant une pause, on remettra buse et ventilateur comme avant une fois la macro finie */
    X.fil_restore = !strcmp(P.s.state, "paused");
    X.fil_restore_temp = jnum(raw("extruder"), "target", 0);
    X.fil_restore_fan = P.s.fan;
    if (fil_heats(act)) { fil_run(act, target); return; }
    pr_set_temp("extruder", target);
    set_fil("heat", act, target);
    compute();
}

void pr_cancel_filament(void)
{
    if (!strcmp(P.fil.stage, "heat")) set_fil("idle", NULL, 0);   /* la chauffe reste ; le filament n'a pas bougé */
}

void pr_filament_seen(void)
{
    if (!strcmp(P.fil.stage, "done")) set_fil("idle", NULL, 0);
}

/* ------------------------------------------------------------ CFS */
bool cfs_actions_allowed(void) { return config_bool("cfs_actions", false); }

void pr_cfs_refresh(void)
{
    /* le CFS fait avancer un peu chaque bobine pour la lire : jamais pendant une impression */
    if (!P.cfs.present || P.s.active || !P.cfs_refresh_macro) return;
    char g[80];
    snprintf(g, sizeof g, "BOX_INFO_REFRESH ADDR=%d NUM=15", P.cfs.box);
    pr_gcode(g);
}

void pr_cfs_load(int slot)
{
    if (!P.cfs.present || slot < 0 || slot > 3 || !cfs_actions_allowed() || !strcmp(P.s.state, "printing")) return;
    char g[16];
    snprintf(g, sizeof g, "T%d", (P.cfs.box - 1) * 4 + slot);     /* T0 : boîtier 1, emplacement A */
    pr_gcode(g);
}

void pr_cfs_unload(void)
{
    if (!P.cfs.present || !cfs_actions_allowed() || !P.cfs_unload_macro || !strcmp(P.s.state, "printing")) return;
    pr_gcode("BOX_QUIT_MATERIAL");
}
