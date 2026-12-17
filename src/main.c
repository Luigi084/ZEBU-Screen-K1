/* ZEBU Screen K1 - point d'entrée : écran, tactile, boucle principale.
 *
 *   zebu-screen [--config fichier.json] [--host 192.168.1.50[:7125]]
 *   Sur PC (version de test) : --size 800x480, --shot capture.ppm --wait 4, --page heat, --settings theme, --sleep, --tap x,y,…
 *
 * Copyright (C) 2026 Luigi Laplace
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General
 * Public License as published by the Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version. See LICENSE. */
#include "config.h"
#include "fonts.h"
#include "http.h"
#include "i18n.h"
#include "printer.h"
#include "settings.h"
#include "theme.h"
#include "ui.h"
#include "updater.h"
#include "util.h"
#include "version.h"

#include <fcntl.h>
#include <libgen.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#ifdef ZEBU_K1
#include <linux/fb.h>
#include <linux/input.h>
#endif

static volatile sig_atomic_t quit;
static void on_signal(int s) { (void)s; quit = 1; }

/* dossier du programme : celui qui contient assets/ (le binaire peut être dans build/) */
static void find_here(char *out, size_t n)
{
    char exe[PATH_MAX];
    ssize_t l = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (l <= 0) { scopy(out, ".", n); return; }
    exe[l] = 0;
    char *dir = dirname(exe);
    char test[PATH_MAX + 16];
    snprintf(test, sizeof test, "%s/assets", dir);
    if (dir_exists(test)) { scopy(out, dir, n); return; }
    char *up = dirname(dir);
    scopy(out, up, n);
}

#ifdef ZEBU_K1
/* ------------------------------------------------------------ tactile (evdev), coordonnées de la dalle */
static struct {
    int fd;
    int minx, maxx, miny, maxy;
    int rawx, rawy;
    bool down;
    int w, h;                   /* taille physique de l'écran */
    bool swap, invx, invy;
} T = { .fd = -1 };

static void touch_open(const char *dev, int w, int h)
{
    T.fd = open(dev, O_RDONLY | O_NONBLOCK);
    T.w = w;
    T.h = h;
    if (T.fd < 0) { fprintf(stderr, "Tactile introuvable : %s\n", dev); return; }
    struct input_absinfo a;
    T.minx = 0; T.maxx = w - 1; T.miny = 0; T.maxy = h - 1;
    if (ioctl(T.fd, EVIOCGABS(ABS_MT_POSITION_X), &a) == 0 && a.maximum > a.minimum) { T.minx = a.minimum; T.maxx = a.maximum; }
    else if (ioctl(T.fd, EVIOCGABS(ABS_X), &a) == 0 && a.maximum > a.minimum) { T.minx = a.minimum; T.maxx = a.maximum; }
    if (ioctl(T.fd, EVIOCGABS(ABS_MT_POSITION_Y), &a) == 0 && a.maximum > a.minimum) { T.miny = a.minimum; T.maxy = a.maximum; }
    else if (ioctl(T.fd, EVIOCGABS(ABS_Y), &a) == 0 && a.maximum > a.minimum) { T.miny = a.minimum; T.maxy = a.maximum; }
    cJSON *t = config_get("touch");
    T.swap = jbool(t, "swap_xy", false);
    T.invx = jbool(t, "invert_x", false);
    T.invy = jbool(t, "invert_y", false);
    printf("Tactile %s : x %d..%d, y %d..%d\n", dev, T.minx, T.maxx, T.miny, T.maxy);
}

static void touch_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    struct input_event ev;
    while (T.fd >= 0 && read(T.fd, &ev, sizeof ev) == (ssize_t)sizeof ev) {
        if (ev.type == EV_ABS) {
            if (ev.code == ABS_MT_POSITION_X || ev.code == ABS_X) T.rawx = ev.value;
            else if (ev.code == ABS_MT_POSITION_Y || ev.code == ABS_Y) T.rawy = ev.value;
            else if (ev.code == ABS_MT_TRACKING_ID) T.down = ev.value >= 0;
        } else if (ev.type == EV_KEY && ev.code == BTN_TOUCH) T.down = ev.value != 0;
    }
    int x = T.rawx, y = T.rawy;
    if (T.swap) { int t = x; x = y; y = t; }
    int rx = T.swap ? T.miny : T.minx, Rx = T.swap ? T.maxy : T.maxx;
    int ry = T.swap ? T.minx : T.miny, Ry = T.swap ? T.maxx : T.maxy;
    long px = (long)(x - rx) * (T.w - 1) / (Rx - rx ? Rx - rx : 1);
    long py = (long)(y - ry) * (T.h - 1) / (Ry - ry ? Ry - ry : 1);
    if (T.invx) px = T.w - 1 - px;
    if (T.invy) py = T.h - 1 - py;
    data->point.x = (int32_t)CLAMP(px, 0, T.w - 1);
    data->point.y = (int32_t)CLAMP(py, 0, T.h - 1);
    data->state = T.down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    if (T.down) upd_touched();
}

/* l'écran d'origine a pu laisser l'image sur la deuxième page, ou éteinte */
static void fb_prepare(const char *dev)
{
    int fd = open(dev, O_RDWR);
    if (fd < 0) return;
    struct fb_var_screeninfo v;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0) {
        v.xoffset = 0;
        v.yoffset = 0;
        ioctl(fd, FBIOPAN_DISPLAY, &v);
    }
    ioctl(fd, FBIOBLANK, FB_BLANK_UNBLANK);
    close(fd);
}
#endif

/* ------------------------------------------------------------ version de test : écran en mémoire */
static uint8_t *shot_buf;
static int shot_w, shot_h;

static void mem_flush(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    /* même rotation logicielle que le pilote framebuffer de la K1 : sert à la vérifier sur PC */
    static uint8_t *rot;
    static size_t rot_size;
    lv_area_t ra;
    lv_display_rotation_t r = lv_display_get_rotation(d);
    if (r != LV_DISPLAY_ROTATION_0) {
        int w = lv_area_get_width(a), h = lv_area_get_height(a);
        size_t need = (size_t)w * h * 4;
        if (rot_size < need) { rot = realloc(rot, need); rot_size = need; }
        lv_draw_sw_rotate(px, rot, w, h, w * 4, r == LV_DISPLAY_ROTATION_180 ? w * 4 : h * 4, r, LV_COLOR_FORMAT_ARGB8888);
        px = rot;
        ra = *a;
        lv_display_rotate_area(d, &ra);
        a = &ra;
    }
    int w = lv_area_get_width(a);
    for (int y = a->y1; y <= a->y2; y++)
        memcpy(shot_buf + ((size_t)y * shot_w + a->x1) * 4, px + (size_t)(y - a->y1) * w * 4, (size_t)w * 4);
    lv_display_flush_ready(d);
}

static void save_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", shot_w, shot_h);
    for (int i = 0; i < shot_w * shot_h; i++) {
        uint8_t *p = shot_buf + (size_t)i * 4;
        fputc(p[2], f); fputc(p[1], f); fputc(p[0], f);
    }
    fclose(f);
}

/* tests sur PC : touches simulées (--tap x,y,x,y…), une toutes les 0,8 s */
static int taps[32], ntaps, tap_i;
static const char *feed_demo;
static double taps_from = -1;
static void tap_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    data->state = LV_INDEV_STATE_RELEASED;
    if (taps_from < 0 || tap_i >= ntaps) return;
    double t = now_mono() - taps_from - (tap_i / 2) * 0.8;
    data->point.x = taps[tap_i];
    data->point.y = taps[tap_i + 1];
    if (t >= 0 && t < 0.12) data->state = LV_INDEV_STATE_PRESSED;
    else if (t >= 0.12) tap_i += 2;
}

static uint32_t tick_ms(void) { return (uint32_t)(now_mono() * 1000); }

int main(int argc, char **argv)
{
    const char *config_path = NULL, *host = NULL, *size = NULL, *shot = NULL, *page = NULL, *sub = NULL, *theme = NULL;
    double wait = 4;
    bool sleep_now = false, filament = false;
    int keypad = -1, wnet = -1;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "--config") && v) { config_path = v; i++; }
        else if (!strcmp(a, "--host") && v) { host = v; i++; }
        else if (!strcmp(a, "--size") && v) { size = v; i++; }
        else if (!strcmp(a, "--shot") && v) { shot = v; i++; }
        else if (!strcmp(a, "--wait") && v) { wait = atof(v); i++; }
        else if (!strcmp(a, "--page") && v) { page = v; i++; }
        else if (!strcmp(a, "--settings") && v) { sub = v; i++; }
        else if (!strcmp(a, "--theme") && v) { theme = v; i++; }
        else if (!strcmp(a, "--sleep")) sleep_now = true;
        else if (!strcmp(a, "--keypad") && v) { keypad = atoi(v); i++; }
        else if (!strcmp(a, "--wifi-net") && v) { wnet = atoi(v); i++; }
        else if (!strcmp(a, "--filament")) filament = true;
        else if (!strcmp(a, "--feed") && v) { feed_demo = v; filament = true; i++; }   /* captures : extrudeur en mouvement */
        else if (!strcmp(a, "--tap") && v) {
            for (char *t = strtok(strdup(v), ","); t && ntaps < 32; t = strtok(NULL, ",")) taps[ntaps++] = atoi(t);
            ntaps &= ~1;
            i++;
        }
        else if (!strcmp(a, "--version")) { printf("%s %s\n", APP_NAME, APP_VERSION); return 0; }
        else { fprintf(stderr, "%s %s\nOption inconnue : %s\n", APP_NAME, APP_VERSION, a); return 2; }
    }
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGPIPE, SIG_IGN);
    setvbuf(stdout, NULL, _IOLBF, 0);

    char here[PATH_MAX], user_dir[PATH_MAX], cpath[PATH_MAX + 16];
    find_here(here, sizeof here);
#ifdef ZEBU_K1
    scopy(user_dir, "/usr/data/printer_data/config/zebu-screen", sizeof user_dir);
#else
    snprintf(user_dir, sizeof user_dir, "%s/.config/zebu-screen-k1", getenv("HOME") ? getenv("HOME") : ".");
#endif
    snprintf(cpath, sizeof cpath, "%s/config.json", user_dir);
    config_load(config_path ? config_path : cpath, user_dir, here);
    if (theme) cJSON_ReplaceItemInObject(cfg.data, "theme", cJSON_CreateString(theme));
    /* fuseau horaire de l'écran, si celui du système ne convient pas (règle POSIX, ex. CET-1CEST,M3.5.0,M10.5.0/3) */
    const char *tz = config_str("timezone", "");
    if (tz[0]) { setenv("TZ", tz, 1); tzset(); }
    i18n_load(here, user_dir);
    i18n_use(config_str("language", ""));
    themes_load(here, user_dir);
    printf("%s %s\n", APP_NAME, APP_VERSION);

    lv_init();
    lv_tick_set_cb(tick_ms);
    if (!fonts_init(here)) fprintf(stderr, "Polices manquantes dans %s/assets\n", here);

    lv_display_t *disp = NULL;
#ifdef ZEBU_K1
    if (!size) {
        fb_prepare("/dev/fb0");
        disp = lv_linux_fbdev_create();
        lv_linux_fbdev_set_file(disp, "/dev/fb0");
        int pw = lv_display_get_physical_horizontal_resolution(disp), ph = lv_display_get_physical_vertical_resolution(disp);
        lv_indev_t *in = lv_indev_create();
        lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(in, touch_read);
        lv_indev_set_display(in, disp);
        touch_open(config_str("touch_device", "/dev/input/event0"), pw, ph);
    }
#endif
    if (!disp) {
        int w = 800, h = 480;
        if (size) sscanf(size, "%dx%d", &w, &h);
#if ZEBU_SDL
        if (!shot) {
            disp = lv_sdl_window_create(w, h);
            lv_sdl_mouse_create();
        }
#endif
        if (!disp) {
            shot_w = w;
            shot_h = h;
            shot_buf = calloc((size_t)w * h, 4);
            disp = lv_display_create(w, h);
            static uint8_t *b1;
            b1 = malloc((size_t)w * 60 * 4);
            lv_display_set_buffers(disp, b1, NULL, (uint32_t)(w * 60 * 4), LV_DISPLAY_RENDER_MODE_PARTIAL);
            lv_display_set_flush_cb(disp, mem_flush);
            if (ntaps) {
                lv_indev_t *in = lv_indev_create();
                lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
                lv_indev_set_read_cb(in, tap_read);
                lv_indev_set_display(in, disp);
            }
        }
    }
    lv_display_set_default(disp);

    http_init();
    printer_init();
    upd_init();
    ui_init(disp);
    if (cfg.error[0]) printer_toast(trf("Unreadable config.json: %1", cfg.error, NULL), "error");

    cJSON *pr0 = cJSON_GetArrayItem(config_get("printers"), 0);
    char h[128];
    scopy(h, jstr(pr0, "host", "127.0.0.1"), sizeof h);
    int port = (int)jnum(pr0, "port", 7125);
    if (host) {
        scopy(h, host, sizeof h);
        char *c = strchr(h, ':');
        if (c) { *c = 0; port = atoi(c + 1); }
    }
    printer_connect(h, port);

    double start = now_mono();
    bool set = false;
    while (!quit) {
        uint32_t next = lv_timer_handler();
        if (next > 20) next = 20;
        printer_poll((int)next);
        ui_tick();
        if (shot && !set && now_mono() - start > wait * 0.5) {
            set = true;                         /* captures : page demandée */
            if (feed_demo) {
                scopy(P.fil.stage, "move", sizeof P.fil.stage);
                scopy(P.fil.action, feed_demo, sizeof P.fil.action);
                P.fil.hot = true;
                P.fil.feed = strcmp(feed_demo, "unload") ? 6 : -10;
            }
            if (filament) { U.filament = true; ui_reload_page(); }
            if (page) ui_go(page);
            if (sub) { scopy(U.settings, sub, sizeof U.settings); ui_reload_page(); }
            if (keypad >= 0) ui_keypad(keypad);
            if (wnet >= 0) wifi_open(wnet);
            taps_from = now_mono() + 0.3;
            if (sleep_now) {
                config_set("standby_min", cJSON_CreateNumber(0.001));
            }
        }
        if (shot && now_mono() - start > wait) {
            lv_refr_now(disp);
            save_ppm(shot);
            break;
        }
        if (upd_restart_wanted()) {             /* nouvelle version en place : run.sh la démarre */
            printf("Mise à jour installée, redémarrage\n");
            break;
        }
    }
    return 0;
}
