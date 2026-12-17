/* ZEBU Screen K1 - catalogue de thèmes : la liste publiée sur GitHub (ZEBU-Screen-themes), installée d'un appui.
 * Un thème téléchargé n'est que des couleurs : rien n'est exécuté, tout est contrôlé. Sur la K1, les images
 * de fond ne sont pas prises (pas de décodeur JPEG, peu de mémoire) : on garde les couleurs du thème.
 * Même catalogue que zscreen/catalog.py.
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "catalog.h"
#include "config.h"
#include "i18n.h"
#include "util.h"

#include <ctype.h>
#include <dirent.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define FORMAT 1
#define MAX_INDEX (4 * 1024 * 1024)
#define INDEX_TMP "/tmp/zebu-catalogue.json"

static struct {
    cat_row_t rows[CAT_MAX];
    cJSON *raw[CAT_MAX];        /* couleurs publiées, pour écrire le fichier */
    int n;
    char state[12];             /* idle loading ready net empty bad format */
    pid_t child;
    double started;
    int serial;
} K;

static const char *depot(char *out, size_t n)
{
    snprintf(out, n, "%s/themes-depot", cfg.user_dir);
    return out;
}

static bool valid_id(const char *s)
{
    size_t n = strlen(s);
    if (n < 2 || n > 40 || !(islower((unsigned char)s[0]) || isdigit((unsigned char)s[0]))) return false;
    for (size_t i = 0; i < n; i++)
        if (!(islower((unsigned char)s[i]) || isdigit((unsigned char)s[i]) || s[i] == '-')) return false;
    return true;
}

/* thème déjà téléchargé : sa version, ou -1 */
static int have_version(const char *id)
{
    char d[600], p[700];
    snprintf(p, sizeof p, "%s/%s.json", depot(d, sizeof d), id);
    char *txt = read_file(p, NULL);
    if (!txt) return -1;
    cJSON *j = cJSON_Parse(txt);
    free(txt);
    int v = cJSON_IsObject(j) ? (int)jnum(j, "version", 1) : -1;
    cJSON_Delete(j);
    return v;
}

static void clear_rows(void)
{
    for (int i = 0; i < K.n; i++) cJSON_Delete(K.raw[i]);
    K.n = 0;
}

/* une ligne du catalogue, contrôlée ; false si elle est inutilisable */
static bool take(const cJSON *e)
{
    if (K.n >= CAT_MAX) return false;
    const char *id = jstr(e, "id", "");
    cJSON *th = jobj(e, "theme");
    if (!valid_id(id) || !cJSON_IsObject(th)) return false;
    cJSON *raw = cJSON_CreateObject(), *it;
    cJSON_ArrayForEach(it, th) {
        if (!it->string || !(cJSON_IsString(it) || cJSON_IsNumber(it))) { cJSON_Delete(raw); return false; }
        /* l'image (chemin qu'on n'écrit pas soi-même), la place dans la liste et les polices restent les nôtres */
        if (!strcmp(it->string, "background_image") || !strcmp(it->string, "order") || !strcmp(it->string, "font") ||
            !strcmp(it->string, "font_display"))
            continue;
        cJSON_AddItemToObject(raw, it->string, cJSON_Duplicate(it, 0));
    }
    cat_row_t *r = &K.rows[K.n];
    char err[160];
    if (!theme_parse(raw, id, NULL, &r->look, err, sizeof err)) { cJSON_Delete(raw); return false; }
    scopy(r->id, id, sizeof r->id);
    scopy(r->author, jstr(e, "author", ""), sizeof r->author);
    r->version = (int)jnum(e, "version", 1);
    K.raw[K.n++] = raw;
    return true;
}

static void parse_index(void)
{
    struct stat st;
    if (stat(INDEX_TMP, &st) || st.st_size > MAX_INDEX) { scopy(K.state, "bad", sizeof K.state); return; }
    char *txt = read_file(INDEX_TMP, NULL);
    cJSON *d = txt ? cJSON_Parse(txt) : NULL;
    free(txt);
    unlink(INDEX_TMP);
    if (!cJSON_IsObject(d) || !cJSON_IsArray(jobj(d, "themes"))) { scopy(K.state, "bad", sizeof K.state); cJSON_Delete(d); return; }
    if ((int)jnum(d, "format", 0) > FORMAT) { scopy(K.state, "format", sizeof K.state); cJSON_Delete(d); return; }
    clear_rows();
    cJSON *e;
    int seen = 0;
    cJSON_ArrayForEach(e, jobj(d, "themes")) {
        if (++seen > 500) break;
        take(e);
    }
    cJSON_Delete(d);
    scopy(K.state, "ready", sizeof K.state);
}

void cat_load(void)
{
    if (K.child > 0) return;
    char url[600];
    snprintf(url, sizeof url, "%s/index.json", config_str("themes_url", CAT_URL));
    unlink(INDEX_TMP);
    pid_t p = fork();
    if (p == 0) {
        setsid();
#ifdef ZEBU_K1
        char fetch[600];
        snprintf(fetch, sizeof fetch, "%s/scripts/zebu-fetch", cfg.here);
        execl("/bin/sh", "sh", fetch, url, INDEX_TMP, (char *)NULL);
#else
        execlp("curl", "curl", "-fsSL", "--max-time", "30", "-o", INDEX_TMP, url, (char *)NULL);
#endif
        _exit(127);
    }
    if (p < 0) { scopy(K.state, "net", sizeof K.state); K.serial++; return; }
    K.child = p;
    K.started = now_mono();
    scopy(K.state, "loading", sizeof K.state);
    K.serial++;
}

void cat_tick(void)
{
    if (K.child <= 0) return;
    int st;
    pid_t r = waitpid(K.child, &st, WNOHANG);
    if (r == 0) {
        if (now_mono() - K.started > 90) { kill(-K.child, SIGKILL); kill(K.child, SIGKILL); }
        return;
    }
    K.child = 0;
    bool ok = r > 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0;
    if (ok) parse_index();
    else {
        /* GitHub répond 404 tant que le catalogue n'est pas publié : curl le dit dans son code de sortie (22) */
        scopy(K.state, r > 0 && WIFEXITED(st) && WEXITSTATUS(st) == 22 ? "empty" : "net", sizeof K.state);
        unlink(INDEX_TMP);
    }
    K.serial++;
}

int cat_serial(void) { return K.serial; }
bool cat_loading(void) { return !strcmp(K.state, "loading"); }

const char *cat_message(void)
{
    if (!strcmp(K.state, "loading")) return tr("Reading the catalogue…");
    if (!strcmp(K.state, "net")) return tr("No Internet connection, or GitHub does not answer.");
    if (!strcmp(K.state, "empty")) return tr("The catalogue is not published yet.");
    if (!strcmp(K.state, "bad")) return tr("The catalogue is unreadable.");
    if (!strcmp(K.state, "format")) return tr("This catalogue needs a newer ZEBU Screen: install the update.");
    return "";
}

/* le catalogue, puis les thèmes téléchargés qui n'y sont plus (ou catalogue injoignable) : toujours supprimables */
int cat_items(cat_item_t *out, int max)
{
    int n = 0;
    for (int i = 0; i < K.n && n < max; i++) {
        int v = have_version(K.rows[i].id);
        out[n].row = &K.rows[i];
        out[n].state = v < 0 ? CAT_NEW : K.rows[i].version > v ? CAT_UPDATE : CAT_HAVE;
        n++;
    }
    char d[600];
    DIR *dir = opendir(depot(d, sizeof d));
    if (!dir) return n;
    static cat_row_t extra[CAT_MAX];
    int ne = 0;
    struct dirent *e;
    while ((e = readdir(dir)) && n < max && ne < CAT_MAX) {
        if (!ends_with_ci(e->d_name, ".json")) continue;
        char id[48];
        scopy(id, e->d_name, sizeof id);
        *strrchr(id, '.') = 0;
        bool listed = false;
        for (int i = 0; i < K.n; i++) if (!strcmp(K.rows[i].id, id)) listed = true;
        if (listed) continue;
        char p[700], err[160];
        snprintf(p, sizeof p, "%s/%s", d, e->d_name);
        cat_row_t *r = &extra[ne];
        if (!theme_read(p, &r->look, err, sizeof err)) continue;
        char *txt = read_file(p, NULL);
        cJSON *j = txt ? cJSON_Parse(txt) : NULL;
        free(txt);
        scopy(r->id, id, sizeof r->id);
        scopy(r->author, jstr(j, "author", ""), sizeof r->author);
        r->version = (int)jnum(j, "version", 1);
        cJSON_Delete(j);
        out[n].row = r;
        out[n].state = CAT_HAVE;
        n++;
        ne++;
    }
    closedir(dir);
    return n;
}

bool cat_get(const char *id, char *err, size_t errlen)
{
    err[0] = 0;
    for (int i = 0; i < K.n; i++) {
        if (strcmp(K.rows[i].id, id)) continue;
        char d[600], p[700];
        depot(d, sizeof d);
        for (char *c = d + 1; *c; c++)          /* comme mkdir -p */
            if (*c == '/') { *c = 0; mkdir(d, 0755); *c = '/'; }
        mkdir(d, 0755);
        cJSON *raw = cJSON_Duplicate(K.raw[i], 1);
        cJSON_AddStringToObject(raw, "author", K.rows[i].author);
        cJSON_AddNumberToObject(raw, "version", K.rows[i].version);
        char *txt = cJSON_Print(raw);
        cJSON_Delete(raw);
        snprintf(p, sizeof p, "%s/%s.json", d, id);
        bool ok = txt && write_file_atomic(p, txt, strlen(txt));
        free(txt);
        if (!ok) snprintf(err, errlen, "%s", "écriture impossible");
        return ok;
    }
    snprintf(err, errlen, "%s", "absent du catalogue");
    return false;
}

void cat_remove(const char *id)
{
    if (!valid_id(id)) return;
    char d[600], p[700];
    snprintf(p, sizeof p, "%s/%s.json", depot(d, sizeof d), id);
    unlink(p);
}
