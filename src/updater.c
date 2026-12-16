/* ZEBU Screen K1 - mises à jour automatiques depuis les versions publiées sur GitHub.
 * Le travail est fait par scripts/zebu-update (téléchargement, contrôle, mise en place) ;
 * ici on décide quand : jamais pendant une impression, et seulement après 5 minutes sans toucher l'écran.
 * Si la nouvelle version ne tient pas 30 secondes, scripts/run.sh remet la précédente.
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "updater.h"
#include "config.h"
#include "i18n.h"
#include "printer.h"
#include "util.h"
#include "version.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define OUT "/tmp/zebu-update.out"
#define PENDING "/usr/data/zebu-screen-state/maj-en-cours"

static struct {
    char state[16];         /* off idle checking current available installing restart error blocked */
    char version[32], msg[200];
    pid_t child;
    char job[16];
    double last_touch, next_check, started;
    bool confirmed, restart;
    char script[600];
} UP;

static void set_state(const char *s) { scopy(UP.state, s, sizeof UP.state); }

void upd_init(void)
{
    snprintf(UP.script, sizeof UP.script, "%s/scripts/zebu-update", cfg.here);
    UP.last_touch = UP.started = now_mono();
    UP.next_check = UP.started + 30;
#ifdef ZEBU_K1
    if (!file_exists(UP.script)) set_state("off");
    else set_state("idle");
#else
    set_state("off");
#endif
    if (!strcmp(UP.state, "off")) scopy(UP.msg, "No automatic updates on this computer.", sizeof UP.msg);
}

static void run(const char *job)
{
    if (UP.child > 0) return;
    scopy(UP.job, job, sizeof UP.job);
    unlink(OUT);
    pid_t p = fork();
    if (p == 0) {
        setsid();
        execl("/bin/sh", "sh", UP.script, job, (char *)NULL);
        _exit(127);
    }
    UP.child = p;
}

static void read_result(void)
{
    char *txt = read_file(OUT, NULL);
    char state[16] = "error", ver[32] = "", msg[200] = "";
    if (txt) {
        for (char *l = strtok(txt, "\n"); l; l = strtok(NULL, "\n")) {
            if (starts_with(l, "state=")) scopy(state, l + 6, sizeof state);
            else if (starts_with(l, "version=")) scopy(ver, l + 8, sizeof ver);
            else if (starts_with(l, "msg=")) scopy(msg, l + 4, sizeof msg);
        }
        free(txt);
    } else scopy(msg, "Update script gave no answer.", sizeof msg);
    set_state(state);
    scopy(UP.version, ver, sizeof UP.version);
    scopy(UP.msg, msg, sizeof UP.msg);
    if (!strcmp(state, "restart")) UP.restart = true;
}

static bool printer_free(void) { return !P.s.active && !P.s.busy; }

void upd_check(void)
{
    if (!strcmp(UP.state, "off") || UP.child > 0) return;
    set_state("checking");
    run("check");
}

void upd_install(void)
{
    if (strcmp(UP.state, "available") || UP.child > 0 || !printer_free()) return;
    set_state("installing");
    run("install");
}

void upd_tick(void)
{
    double now = now_mono();
    if (!UP.confirmed && now - UP.started > 30) {   /* l'interface tient depuis 30 s : version validée */
        UP.confirmed = true;
        unlink(PENDING);
    }
    if (UP.child > 0) {
        int st;
        if (waitpid(UP.child, &st, WNOHANG) == UP.child) { UP.child = 0; read_result(); }
        return;
    }
    if (!strcmp(UP.state, "off")) return;
    if (now >= UP.next_check) { UP.next_check = now + 6 * 3600; upd_check(); }
    if (upd_auto() && !strcmp(UP.state, "available") && printer_free() && now - UP.last_touch > 300) upd_install();
}

void upd_touched(void) { UP.last_touch = now_mono(); }
bool upd_available(void) { return !strcmp(UP.state, "available"); }
bool upd_enabled(void) { return strcmp(UP.state, "off") != 0; }
bool upd_auto(void) { return config_bool("auto_update", true); }
void upd_set_auto(bool on) { config_set("auto_update", cJSON_CreateBool(on)); }
bool upd_restart_wanted(void) { return UP.restart; }

const char *upd_text(void)
{
    static char t[300];
    const char *s = UP.state;
    if (!strcmp(s, "available")) scopy(t, trf("Version %1 available (current: %2)", UP.version, APP_VERSION, NULL), sizeof t);
    else if (!strcmp(s, "restart")) scopy(t, tr("Installed, restarting the screen"), sizeof t);
    else if (!strcmp(s, "installing")) scopy(t, tr("Installing…"), sizeof t);
    else if (!strcmp(s, "checking")) scopy(t, trf("Version %1, checking", APP_VERSION, NULL), sizeof t);
    else if (!strcmp(s, "current")) scopy(t, trf("Version %1, up to date", APP_VERSION, NULL), sizeof t);
    else {
        scopy(t, trf("Version %1", APP_VERSION, NULL), sizeof t);
        if (UP.msg[0]) { strncat(t, ". ", sizeof t - strlen(t) - 1); strncat(t, tr(UP.msg), sizeof t - strlen(t) - 1); }
    }
    return t;
}
