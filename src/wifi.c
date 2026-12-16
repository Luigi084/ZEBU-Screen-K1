/* ZEBU Screen K1 - Wi-Fi par wpa_supplicant : on parle directement à son socket de contrôle
 * (/var/run/wpa_supplicant/wlan0 sur la K1), sans programme extérieur.
 * Un nouveau réseau n'est enregistré qu'une fois la connexion réussie : un mauvais mot de passe
 * ne fait jamais perdre le réseau qui marchait.
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "wifi.h"
#include "config.h"
#include "i18n.h"
#include "printer.h"
#include "util.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

wifi_t WF;

static struct {
    int fd;
    char sock[320], local[108];
    bool watching;
    int scan_wait;              /* secondes avant de lire les résultats */
    int tick;
    /* connexion en cours */
    int conn_left, new_id, prev_id;
    char conn_ssid[64];
} W = { .fd = -1, .new_id = -1, .prev_id = -1 };

static const char *sock_dir(void) { return config_str("wpa_supplicant", "/var/run/wpa_supplicant"); }

static bool open_ctrl(void)
{
    if (W.fd >= 0) return true;
    const char *dir = sock_dir();
    DIR *d = opendir(dir);
    if (!d) return false;
    struct dirent *e;
    W.sock[0] = 0;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.' || strstr(e->d_name, "p2p")) continue;
        char p[320];
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        struct stat st;
        if (stat(p, &st) == 0 && S_ISSOCK(st.st_mode)) {
            scopy(W.sock, p, sizeof W.sock);
            scopy(WF.iface, e->d_name, sizeof WF.iface);
            break;
        }
    }
    closedir(d);
    if (!W.sock[0]) return false;
    int fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (fd < 0) return false;
    struct sockaddr_un lo = { .sun_family = AF_UNIX };
    snprintf(W.local, sizeof W.local, "/tmp/zebu_wpa_%d", (int)getpid());
    unlink(W.local);
    scopy(lo.sun_path, W.local, sizeof lo.sun_path);
    struct sockaddr_un to = { .sun_family = AF_UNIX };
    scopy(to.sun_path, W.sock, sizeof to.sun_path);
    if (bind(fd, (struct sockaddr *)&lo, sizeof lo) < 0 || connect(fd, (struct sockaddr *)&to, sizeof to) < 0) {
        close(fd);
        unlink(W.local);
        return false;
    }
    W.fd = fd;
    return true;
}

static void close_ctrl(void)
{
    if (W.fd >= 0) { close(W.fd); unlink(W.local); }
    W.fd = -1;
}

/* une commande, une réponse (2 s au plus) ; renvoie false si wpa_supplicant ne répond pas */
static bool cmd(const char *c, char *out, size_t n)
{
    if (!open_ctrl()) return false;
    if (send(W.fd, c, strlen(c), 0) < 0) { close_ctrl(); return false; }
    struct pollfd p = { .fd = W.fd, .events = POLLIN };
    for (;;) {
        if (poll(&p, 1, 2000) <= 0) { close_ctrl(); return false; }
        ssize_t r = recv(W.fd, out, n - 1, 0);
        if (r < 0) { close_ctrl(); return false; }
        out[r] = 0;
        if (out[0] == '<') continue;          /* message spontané : on attend la vraie réponse */
        return true;
    }
}

static bool ok_cmd(const char *c)
{
    char r[64];
    return cmd(c, r, sizeof r) && starts_with(r, "OK");
}

/* « \xc3\xa9 » et « \\ » des SSID renvoyés par wpa_supplicant */
static void unescape(const char *in, char *out, size_t n)
{
    size_t o = 0;
    for (; *in && o + 1 < n; in++) {
        if (in[0] == '\\' && in[1] == 'x' && isxdigit((unsigned char)in[2]) && isxdigit((unsigned char)in[3])) {
            char h[3] = { in[2], in[3], 0 };
            out[o++] = (char)strtol(h, NULL, 16);
            in += 3;
        } else if (in[0] == '\\' && in[1]) { out[o++] = in[1]; in++; }
        else out[o++] = *in;
    }
    out[o] = 0;
}

static void read_ip(void)
{
    WF.ip[0] = 0;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return;
    struct ifreq ifr;
    memset(&ifr, 0, sizeof ifr);
    scopy(ifr.ifr_name, WF.iface, sizeof ifr.ifr_name);
    if (ioctl(fd, SIOCGIFADDR, &ifr) == 0)
        inet_ntop(AF_INET, &((struct sockaddr_in *)&ifr.ifr_addr)->sin_addr, WF.ip, sizeof WF.ip);
    close(fd);
}

static void read_status(void)
{
    char r[2048];
    WF.ok = cmd("STATUS", r, sizeof r);
    WF.connected = false;
    WF.ssid[0] = 0;
    if (!WF.ok) return;
    for (char *l = strtok(r, "\n"); l; l = strtok(NULL, "\n")) {
        if (starts_with(l, "wpa_state=")) WF.connected = !strcmp(l + 10, "COMPLETED");
        else if (starts_with(l, "ssid=")) unescape(l + 5, WF.ssid, sizeof WF.ssid);
    }
    if (!WF.connected) WF.ssid[0] = 0;
    read_ip();
}

static int net_cmp(const void *a, const void *b)
{
    const wnet_t *x = a, *y = b;
    if (x->current != y->current) return y->current - x->current;
    if (x->saved != y->saved) return y->saved - x->saved;
    return y->signal - x->signal;
}

static void read_networks(void)
{
    char r[8192], saved[4096];
    /* réseaux enregistrés : numéro, ssid */
    struct { int id; char ssid[64]; bool cur; } known[32];
    int nk = 0;
    if (cmd("LIST_NETWORKS", saved, sizeof saved)) {
        char *save;
        for (char *l = strtok_r(saved, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
            if (!isdigit((unsigned char)l[0]) || nk == 32) continue;
            char *t1 = strchr(l, '\t');
            if (!t1) continue;
            char *t2 = strchr(t1 + 1, '\t');
            if (t2) *t2 = 0;
            known[nk].id = atoi(l);
            unescape(t1 + 1, known[nk].ssid, sizeof known[nk].ssid);
            known[nk].cur = t2 && strstr(t2 + 1, "[CURRENT]");
            nk++;
        }
    }
    WF.n = 0;
    if (cmd("SCAN_RESULTS", r, sizeof r)) {
        char *save;
        for (char *l = strtok_r(r, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
            if (starts_with(l, "bssid")) continue;
            /* bssid  fréquence  signal  options  ssid */
            char *f[5] = {0};
            int k = 0;
            f[k++] = l;
            for (char *c = l; *c && k < 5; c++) if (*c == '\t') { *c = 0; f[k++] = c + 1; }
            if (k < 5 || !f[4][0]) continue;
            char ssid[64];
            unescape(f[4], ssid, sizeof ssid);
            int dbm = atoi(f[2]);
            int sig = CLAMP(2 * (dbm + 100), 0, 100);
            wnet_t *dup = NULL;
            for (int i = 0; i < WF.n; i++) if (!strcmp(WF.nets[i].ssid, ssid)) dup = &WF.nets[i];
            if (dup) { if (sig > dup->signal) dup->signal = sig; continue; }
            if (WF.n == MAX_NETS) continue;
            wnet_t *n = &WF.nets[WF.n++];
            memset(n, 0, sizeof *n);
            scopy(n->ssid, ssid, sizeof n->ssid);
            n->signal = sig;
            n->secure = strstr(f[3], "WPA") || strstr(f[3], "WEP") || strstr(f[3], "RSN");
            n->enterprise = strstr(f[3], "EAP") != NULL;
            n->id = -1;
        }
    }
    for (int i = 0; i < WF.n; i++)
        for (int k = 0; k < nk; k++)
            if (!strcmp(WF.nets[i].ssid, known[k].ssid)) {
                WF.nets[i].saved = true;
                WF.nets[i].id = known[k].id;
                WF.nets[i].current = WF.connected && !strcmp(WF.ssid, known[k].ssid);
            }
    /* le réseau actuel reste en tête même s'il n'apparaît pas dans la recherche */
    if (WF.connected && WF.n < MAX_NETS) {
        bool seen = false;
        for (int i = 0; i < WF.n; i++) if (WF.nets[i].current) seen = true;
        if (!seen)
            for (int k = 0; k < nk; k++)
                if (!strcmp(known[k].ssid, WF.ssid)) {
                    wnet_t *n = &WF.nets[WF.n++];
                    memset(n, 0, sizeof *n);
                    scopy(n->ssid, WF.ssid, sizeof n->ssid);
                    n->signal = 60; n->saved = n->current = n->secure = true; n->id = known[k].id;
                }
    }
    qsort(WF.nets, WF.n, sizeof(wnet_t), net_cmp);
}

void wifi_scan(void)
{
    if (WF.busy[0] && strcmp(WF.busy, "scan")) return;
    if (ok_cmd("SCAN") || WF.ok) {
        scopy(WF.busy, "scan", sizeof WF.busy);
        W.scan_wait = 4;
    }
    WF.serial++;
}

void wifi_watch(bool on)
{
    W.watching = on;
    if (on) {
        read_status();
        if (WF.ok) { read_networks(); wifi_scan(); }
        WF.serial++;
    }
}

const char *wifi_summary(void)
{
    if (!WF.ok) read_status();
    if (!WF.ok) return tr("Not available");
    if (WF.connected) return WF.ssid;
    return tr("Not connected");
}

bool wifi_valid_password(const char *p)
{
    size_t l = strlen(p);
    if (l < 8 || l > 63) return false;
    for (const char *c = p; *c; c++) if ((unsigned char)*c < 32 || (unsigned char)*c > 126) return false;
    return true;
}

static void finish_connect(bool ok)
{
    char r[64];
    if (ok) {
        cmd("ENABLE_NETWORK all", r, sizeof r);
        bool saved = cmd("SAVE_CONFIG", r, sizeof r) && starts_with(r, "OK");
        printer_toast(saved ? trf("Connected to %1.", W.conn_ssid, NULL)
                            : tr("Connected, but the network could not be saved for the next start."),
                      saved ? "info" : "error");
    } else {
        if (W.new_id >= 0) {                /* on retire le réseau ajouté, on revient au précédent */
            char c[48];
            snprintf(c, sizeof c, "REMOVE_NETWORK %d", W.new_id);
            cmd(c, r, sizeof r);
        }
        if (W.prev_id >= 0) {
            char c[48];
            snprintf(c, sizeof c, "SELECT_NETWORK %d", W.prev_id);
            cmd(c, r, sizeof r);
        }
        cmd("ENABLE_NETWORK all", r, sizeof r);
        printer_toast(trf("Could not connect to %1. Check the password.", W.conn_ssid, NULL), "error");
    }
    W.new_id = W.prev_id = -1;
    W.conn_left = 0;
    WF.busy[0] = 0;
    read_status();
    read_networks();
    WF.serial++;
}

void wifi_connect(const char *ssid, const char *password)
{
    if (WF.busy[0] && strcmp(WF.busy, "scan")) return;
    read_status();
    read_networks();
    W.prev_id = -1;
    int id = -1;
    for (int i = 0; i < WF.n; i++) {
        if (WF.nets[i].current) W.prev_id = WF.nets[i].id;
        if (!strcmp(WF.nets[i].ssid, ssid)) id = WF.nets[i].id;
    }
    char r[128], c[300];
    W.new_id = -1;
    if (password && password[0]) {
        if (id >= 0) {                      /* nouveau mot de passe d'un réseau connu */
            snprintf(c, sizeof c, "SET_NETWORK %d psk \"%s\"", id, password);
            if (!ok_cmd(c)) { printer_toast(tr("Wi-Fi refused this password."), "error"); return; }
        } else {
            if (!cmd("ADD_NETWORK", r, sizeof r) || !isdigit((unsigned char)r[0])) {
                printer_toast(tr("Wi-Fi did not answer."), "error");
                return;
            }
            id = W.new_id = atoi(r);
            char hex[140] = "";
            for (const char *s = ssid; *s && strlen(hex) < 130; s++) snprintf(hex + strlen(hex), 3, "%02x", (unsigned char)*s);
            snprintf(c, sizeof c, "SET_NETWORK %d ssid %s", id, hex);
            ok_cmd(c);
            snprintf(c, sizeof c, "SET_NETWORK %d psk \"%s\"", id, password);
            if (!ok_cmd(c)) { finish_connect(false); return; }
        }
    } else if (id < 0) {                    /* réseau ouvert */
        if (!cmd("ADD_NETWORK", r, sizeof r) || !isdigit((unsigned char)r[0])) return;
        id = W.new_id = atoi(r);
        char hex[140] = "";
        for (const char *s = ssid; *s && strlen(hex) < 130; s++) snprintf(hex + strlen(hex), 3, "%02x", (unsigned char)*s);
        snprintf(c, sizeof c, "SET_NETWORK %d ssid %s", id, hex);
        ok_cmd(c);
        snprintf(c, sizeof c, "SET_NETWORK %d key_mgmt NONE", id);
        ok_cmd(c);
    }
    snprintf(c, sizeof c, "ENABLE_NETWORK %d", id);
    ok_cmd(c);
    snprintf(c, sizeof c, "SELECT_NETWORK %d", id);
    ok_cmd(c);
    scopy(W.conn_ssid, ssid, sizeof W.conn_ssid);
    scopy(WF.busy, ssid, sizeof WF.busy);
    W.conn_left = 30;
    WF.serial++;
}

void wifi_forget(const char *ssid)
{
    read_networks();
    for (int i = 0; i < WF.n; i++) {
        if (strcmp(WF.nets[i].ssid, ssid) || WF.nets[i].id < 0) continue;
        char c[48], r[64];
        snprintf(c, sizeof c, "REMOVE_NETWORK %d", WF.nets[i].id);
        cmd(c, r, sizeof r);
        cmd("SAVE_CONFIG", r, sizeof r);
    }
    read_status();
    read_networks();
    WF.serial++;
}

void wifi_tick(void)
{
    if (W.conn_left > 0) {
        W.conn_left--;
        read_status();
        if (WF.connected && !strcmp(WF.ssid, W.conn_ssid)) finish_connect(true);
        else if (!W.conn_left) finish_connect(false);
        return;
    }
    if (!W.watching) return;
    if (W.scan_wait > 0 && --W.scan_wait == 0) {
        WF.busy[0] = 0;
        read_status();
        read_networks();
        WF.serial++;
        return;
    }
    if (++W.tick % 5 == 0) {            /* état et liste rafraîchis toutes les 5 secondes */
        char ssid[64];
        bool was = WF.connected;
        scopy(ssid, WF.ssid, sizeof ssid);
        read_status();
        if (was != WF.connected || strcmp(ssid, WF.ssid)) { read_networks(); WF.serial++; }
    }
}
