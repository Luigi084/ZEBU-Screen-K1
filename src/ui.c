/* ZEBU Screen K1 - cadre de l'interface : bandeau, navigation, pages, fenêtres, messages, veille.
 * Même organisation que qml/Main.qml de ZEBU Screen.
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "ui.h"
#include "patterns.h"
#include "config.h"
#include "settings.h"
#include "updater.h"
#include "util.h"
#include "version.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

ui_t U;

typedef struct { const char *id, *label, *icon; const page_t *page; } page_def_t;
static const page_def_t PAGES[] = {
    {"home", "Home", "printer-3d", &PAGE_HOME},       {"heat", "Heat", "thermometer", &PAGE_HEAT},
    {"move", "Move", "arrow-all", &PAGE_MOVE},        {"files", "Files", "folder-outline", &PAGE_FILES},
    {"macros", "Macros", "play-box-multiple", &PAGE_MACROS}, {"settings", "Settings", "cog", &PAGE_SETTINGS},
};

static struct {
    lv_display_t *disp;
    lv_obj_t *scr, *bg, *bar, *name, *dot, *state, *clock_l, *estop, *rail, *body;
    lv_obj_t *bulb, *bulb_bar;  /* lumière : ampoule et trait d'intensité */
    int name_w, bulb_w;
    lv_obj_t *navs[8];
    int pages[8], npages;
    const page_t *shown;            /* page affichée (peut être la page hors ligne) */
    int shown_view;                 /* vue de l'accueil affichée */
    lv_obj_t *veil, *window, *toast, *toast_msg, *toast_ico, *night, *sleep, *sky, *big, *big_sub;
    lv_timer_t *toast_timer;
    int window_kind;                /* fenêtre affichée */
    /* demandes de fenêtres */
    int keypad;                     /* chauffe, -1 aucune */
    int wifi_net;                   /* réseau Wi-Fi choisi, -1 aucun */
    bool ask;
    char ask_title[160], ask_text[600], ask_yes[64];
    bool ask_danger;
    act_cb ask_action;
    void *ask_ud;
    char last_state_label[64];
    char clock[8];
    int age;                        /* dérive de l'heure en veille, pour ne rien marquer sur la dalle */
    double next_sec;
    bool night_on;
    char typed[4];                  /* pavé numérique */
    lv_obj_t *kp_value, *kp_hint, *kp_heat;
} S;

enum { W_NONE, W_LANG, W_KEYPAD, W_WIFI, W_ASK, W_PROMPT };

/* ------------------------------------------------------------ état */
bool ui_usable(void)
{
    const char *s = P.s.state;
    return s[0] && strcmp(s, "offline") && strcmp(s, "error") && strcmp(s, "starting");
}

const char *state_label(void)
{
    const char *s = P.s.state;
    if (!strcmp(s, "offline")) return tr("Offline");
    if (!strcmp(s, "starting")) return tr("Klipper is starting");
    if (!strcmp(s, "error")) return tr("Klipper stopped");
    if (!strcmp(s, "standby")) return P.s.busy ? tr("Busy") : tr("Ready");
    if (!strcmp(s, "printing")) return tr("Printing");
    if (!strcmp(s, "paused")) return tr("Paused");
    if (!strcmp(s, "complete")) return tr("Print finished");
    if (!strcmp(s, "cancelled")) return tr("Print cancelled");
    if (!strcmp(s, "failed")) return tr("Print failed");
    return "";
}

rgb_t state_color(void)
{
    const char *s = P.s.state;
    if (!strcmp(s, "offline")) return TH->muted;
    if (!strcmp(s, "starting") || !strcmp(s, "paused")) return TH->warn;
    if (!strcmp(s, "error") || !strcmp(s, "failed")) return TH->err;
    if (!strcmp(s, "printing")) return TH->accent;
    return TH->ok;
}

const char *clock_text(void) { return S.clock; }

static void update_clock(void)
{
    time_t t = time(NULL);
    struct tm tmv;
    localtime_r(&t, &tmv);
    strftime(S.clock, sizeof S.clock, "%H:%M", &tmv);
}

static bool night_now(void)
{
    cJSON *n = config_get("night");
    if (!jbool(n, "enabled", true)) return false;
    int a = 0, b = 0, h, m;
    if (sscanf(jstr(n, "start", "23:00"), "%d:%d", &h, &m) == 2) a = h * 60 + m;
    if (sscanf(jstr(n, "end", "08:00"), "%d:%d", &h, &m) == 2) b = h * 60 + m;
    time_t t = time(NULL);
    struct tm tmv;
    localtime_r(&t, &tmv);
    int x = tmv.tm_hour * 60 + tmv.tm_min;
    return a < b ? (a <= x && x < b) : (x >= a || x < b);
}

/* ------------------------------------------------------------ rotation */
int ui_rotation(void) { return ((int)config_num("rotation", 0) % 360 + 360) % 360; }

static void apply_rotation(void)
{
#ifdef ZEBU_K1
    int r = ui_rotation();
    lv_display_set_rotation(S.disp, r == 90 ? LV_DISPLAY_ROTATION_90 : r == 180 ? LV_DISPLAY_ROTATION_180
                                    : r == 270 ? LV_DISPLAY_ROTATION_270 : LV_DISPLAY_ROTATION_0);
#endif
}

void ui_set_rotation(int r)
{
    config_set("rotation", cJSON_CreateNumber(r % 360));
    apply_rotation();
    ui_rebuild();
}

/* ------------------------------------------------------------ pages */
static void page_btn(void *ud);

static int page_index(const char *id)
{
    for (int i = 0; i < S.npages; i++) if (!strcmp(PAGES[S.pages[i]].id, id)) return i;
    return -1;
}

void ui_go(const char *id)
{
    int i = page_index(id);
    if (i >= 0 && i != U.page) { U.page = i; U.settings[0] = 0; ui_reload_page(); }
}

void ui_reload_page(void)
{
    lv_obj_clean(S.body);
    const page_def_t *d = &PAGES[S.pages[U.page]];
    /* sans Klipper, seuls les réglages restent accessibles */
    S.shown = ui_usable() || d->page == &PAGE_SETTINGS ? d->page : &PAGE_OFFLINE;
    S.shown_view = home_view();
    S.shown->create(S.body);
    for (int i = 0; i < S.npages; i++) btn_set_on(S.navs[i], i == U.page);
}

static void page_btn(void *ud)
{
    int i = (int)(intptr_t)ud;
    if (strcmp(P.fil.stage, "move")) { pr_cancel_filament(); U.filament = false; }
    U.settings[0] = 0;
    U.page = i;
    ui_reload_page();
}

/* ------------------------------------------------------------ messages */
static void toast_hide(lv_timer_t *t)
{
    (void)t;
    lv_obj_fade_out(S.toast, 180, 0);
    lv_timer_pause(S.toast_timer);
}

static void toast_click(lv_event_t *e)
{
    (void)e;
    lv_obj_add_flag(S.toast, LV_OBJ_FLAG_HIDDEN);
}

void ui_toast(const char *text, const char *kind)
{
    bool err = !strcmp(kind, "error");
    lv_obj_set_style_bg_color(S.toast, C(err ? TH->danger : TH->raised), 0);
    set_text(S.toast_msg, text);
    set_color(S.toast_msg, err ? TH->onErr : TH->text);
    set_text(S.toast_ico, icon(err ? "alert" : "check"));
    set_color(S.toast_ico, err ? TH->onErr : TH->text);
    lv_obj_update_layout(S.toast_msg);
    int h = lv_obj_get_height(S.toast_msg) + 10;
    lv_obj_set_height(S.toast, h < 50 ? 50 : h);
    lv_obj_align(S.toast_msg, LV_ALIGN_LEFT_MID, 48, 0);
    lv_obj_align(S.toast_ico, LV_ALIGN_LEFT_MID, 14, 0);
    lv_obj_remove_flag(S.toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_fade_in(S.toast, 180, 0);
    lv_timer_reset(S.toast_timer);
    lv_timer_resume(S.toast_timer);
}

/* ------------------------------------------------------------ fenêtres */
static void overlay_update(void);

static void estop(void *ud) { (void)ud; pr_emergency_stop(); }

/* ------------------------------------------------------------ lumière */
static void light_tap(void *ud) { (void)ud; pr_light_toggle(); }

static void light_update(void)
{
    if (!S.bulb) return;
    bool vis = P.light && ui_usable();
    if (vis) lv_obj_remove_flag(S.bulb, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(S.bulb, LV_OBJ_FLAG_HIDDEN);
    int w = S.name_w - (vis ? S.bulb_w : 0);
    if (S.name) lv_obj_set_width(S.name, w);
    if (S.state) lv_obj_set_width(S.state, w - 17);
    if (!vis) return;
    double lv = P.s.light;
    rgb_t tint = lv > 0 ? (TH->dark ? 0xffc93c : 0xd98200) : lv == 0 ? TH->muted : TH->text;
    btn_set_icon(S.bulb, lv > 0 ? "lightbulb-on" : "lightbulb");
    btn_set_tint(S.bulb, tint);
    if (lv > 0) {
        lv_obj_remove_flag(S.bulb_bar, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_width(S.bulb_bar, LV_MAX(3, (int)lround((56 - 20) * LV_MIN(1.0, lv))));
        lv_obj_set_style_bg_color(S.bulb_bar, C(tint), 0);
    } else lv_obj_add_flag(S.bulb_bar, LV_OBJ_FLAG_HIDDEN);
}

void ui_confirm(const char *title, const char *text, const char *yes, bool danger, act_cb action, void *ud)
{
    S.ask = true;
    scopy(S.ask_title, title, sizeof S.ask_title);
    scopy(S.ask_text, text ? text : "", sizeof S.ask_text);
    scopy(S.ask_yes, yes, sizeof S.ask_yes);
    S.ask_danger = danger;
    S.ask_action = action;
    S.ask_ud = ud;
    overlay_update();
}

void ui_keypad(int heater)
{
    S.keypad = heater;
    S.typed[0] = 0;
    overlay_update();
}

void ui_wifi_window(int net)
{
    S.wifi_net = net;
    overlay_update();
}

static int dialog_kind(const char *style)
{
    return !strcmp(style, "error") ? K_DANGER : !strcmp(style, "primary") || !strcmp(style, "info") ? K_ACCENT : K_NORMAL;
}

/* fenêtre générique : titre, texte, touches, rangée du bas */
typedef struct { const char *label, *style; } dkey_t;
static lv_obj_t *dialog(lv_obj_t *veil, const char *title, const char *text, const dkey_t *keys, int nk,
                        const dkey_t *foot, int nf, bool closable, act_cb close_cb, act_cb key_cb)
{
    int w = U.W - 32 < 520 ? U.W - 32 : 520, iw = w - 36;
    lv_obj_t *p = panel(veil, 0, 0, w, 100);
    lv_obj_t *sc = scroller(p, 18, 18, iw, 64);
    int y = 0;
    int tw = closable ? iw - 58 : iw;
    lv_obj_t *t = txt_wrap(sc, title, 22, TH->text, 0, 0, tw, 0);
    lv_obj_set_style_text_font(t, font(F_BOLD, 22), 0);
    lv_obj_update_layout(t);
    int th = lv_obj_get_height(t);
    if (closable) {
        btn(sc, iw - 50, 0, 50, 46, (btn_opt_t){ .icon = "close", .cb = close_cb });
        if (th < 46) { lv_obj_set_y(t, (46 - th) / 2); th = 46; }
    }
    y = th + 12;
    if (text && text[0]) {
        lv_obj_t *l = txt_wrap(sc, text, 18, TH->muted, 0, y, iw, 0);
        lv_obj_update_layout(l);
        y += lv_obj_get_height(l) + 12;
    }
    for (int i = 0; i < nk; i++) {
        btn(sc, 0, y, iw, 56, (btn_opt_t){ .label = keys[i].label, .kind = dialog_kind(keys[i].style), .cb = key_cb,
                                           .ud = (void *)(intptr_t)i });
        y += 56 + 12;
    }
    if (nf) {
        int gap = 10;
        for (int i = 0; i < nf; i++) {
            int x0 = (iw + gap) * i / nf, x1 = (iw + gap) * (i + 1) / nf - gap;
            btn(sc, x0, y, x1 - x0, 58, (btn_opt_t){ .label = foot[i].label, .kind = dialog_kind(foot[i].style),
                                                     .cb = key_cb, .ud = (void *)(intptr_t)(100 + i) });
        }
        y += 58 + 12;
    }
    y -= 12;
    int maxh = U.H - 24 - 36;
    int ch = y < maxh ? y : maxh;
    lv_obj_set_height(sc, ch + 6);
    lv_obj_set_height(p, ch + 36);
    lv_obj_center(p);
    return p;
}

/* -- confirmation */
static void ask_pick(void *ud)
{
    int i = (int)(intptr_t)ud;
    act_cb a = S.ask_action;
    void *aud = S.ask_ud;
    S.ask = false;
    overlay_update();
    if (i == 101 && a) a(aud);
}

/* -- fenêtre d'une macro (action:prompt) */
static void prompt_pick(void *ud)
{
    int i = (int)(intptr_t)ud;
    const char *g = i >= 100 ? P.prompt.foot[i - 100].gcode : P.prompt.btn[i].gcode;
    char script[200];
    scopy(script, g, sizeof script);
    pr_gcode(script);
}

static void prompt_close(void *ud) { (void)ud; pr_dismiss_prompt(); overlay_update(); }

/* -- langue au premier lancement */
static void pick_lang(void *ud)
{
    const lang_t *langs;
    i18n_languages(&langs);
    const char *id = langs[(int)(intptr_t)ud].id;
    config_set("language", cJSON_CreateString(id));
    i18n_use(id);
    ui_rebuild();
}

/* -- pavé numérique de température */
static void kp_close(void *ud) { (void)ud; S.keypad = -1; overlay_update(); }

static void kp_apply(int t)
{
    if (S.keypad >= 0 && S.keypad < P.nheaters) pr_set_temp(P.heaters[S.keypad].shortname, t);
    S.keypad = -1;
    overlay_update();
}

static void kp_refresh(void)
{
    const heater_t *h = &P.heaters[S.keypad];
    int v = S.typed[0] ? atoi(S.typed) : -1;
    bool hot = h->max > 0 && v > h->max;
    char s[16];
    if (S.typed[0]) snprintf(s, sizeof s, "%s°", S.typed);
    else scopy(s, "—", sizeof s);
    set_text(S.kp_value, s);
    set_color(S.kp_value, hot ? TH->err : TH->accentInk);
    set_color(S.kp_hint, hot ? TH->err : TH->muted);
    btn_set_enabled(S.kp_heat, v > 0 && !hot);
}

static void kp_key(void *ud)
{
    int k = (int)(intptr_t)ud;
    size_t l = strlen(S.typed);
    if (k == 10) { if (l) S.typed[l - 1] = 0; }                    /* effacer */
    else if (k == 11) { kp_apply(0); return; }                      /* arrêt */
    else if (k == 12) { if (S.typed[0]) kp_apply(atoi(S.typed)); return; }
    else if (l < 3) {
        if (!strcmp(S.typed, "0")) l = 0;
        S.typed[l] = (char)('0' + k);
        S.typed[l + 1] = 0;
    }
    kp_refresh();
}

static void kp_preset(void *ud)
{
    double v;
    if (preset_for_heater((int)(intptr_t)ud, P.heaters[S.keypad].shortname, &v)) kp_apply((int)v);
}

static lv_obj_t *keypad_build(lv_obj_t *veil)
{
    const heater_t *h = &P.heaters[S.keypad];
    bool p = U.portrait;
    int w = p ? 400 : 620, hh = p ? 590 : 412;
    lv_obj_t *k = panel(veil, 0, 0, w, hh);
    int sw = p ? w - 36 : 236;
    txt_in(k, h->label, 22, TH->text, true, 18, 16, sw, 30, LV_TEXT_ALIGN_LEFT);
    S.kp_value = num(k, "—", 60, TH->accentInk);
    lv_obj_set_pos(S.kp_value, 18, 50);
    char mx[48] = "";
    if (h->max > 0) { char m[12]; snprintf(m, sizeof m, "%d", h->max); scopy(mx, trf("Maximum %1°", m, NULL), sizeof mx); }
    S.kp_hint = txt(k, mx, 15, TH->muted);
    lv_obj_set_pos(S.kp_hint, 18, 128);
    /* préchauffages de cette chauffe */
    int y = 156, n = 0;
    for (int i = 0; i < P.npresets && n < 3; i++) {
        double v;
        if (!preset_for_heater(i, h->shortname, &v)) continue;
        char lab[64];
        snprintf(lab, sizeof lab, "%s  %ld°", P.presets[i].name, lround(v));
        int bw = p ? (sw - 16) / 3 : sw;
        int bx = p ? 18 + n * (bw + 8) : 18, by = p ? y : y + n * 58;
        btn(k, bx, by, bw, 50, (btn_opt_t){ .label = lab, .size = p ? 16 : 18, .cb = kp_preset, .ud = (void *)(intptr_t)i });
        n++;
    }
    int padw = p ? w - 36 : 340, kw = (padw - 16) / 3, kh = p ? 60 : 66;
    int px = w - 18 - padw, rows_h = 4 * kh + 60 + 4 * 8;
    int py = hh - 16 - rows_h;
    static const char *labels[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "", "0", ""};
    static const int codes[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0, 11};
    for (int i = 0; i < 12; i++) {
        int c = i % 3, r = i / 3;
        btn_opt_t o = { .label = codes[i] == 11 ? tr("Off") : labels[i], .size = codes[i] == 11 ? 17 : 26,
                        .icon = codes[i] == 10 ? "backspace-outline" : NULL, .cb = kp_key, .ud = (void *)(intptr_t)codes[i] };
        btn(k, px + c * (kw + 8), py + r * (kh + 8), kw, kh, o);
    }
    int by = py + 4 * (kh + 8);
    btn(k, px, by, kw, 60, (btn_opt_t){ .label = tr("Back"), .cb = kp_close });
    S.kp_heat = btn(k, px + kw + 8, by, kw * 2 + 8, 60,
                    (btn_opt_t){ .label = tr("Heat up"), .icon = "fire", .kind = K_ACCENT, .cb = kp_key, .ud = (void *)12 });
    kp_refresh();
    /* en paysage, la fenêtre laisse l'arrêt d'urgence visible à droite */
    int x = p ? (U.W - w) / 2 : LV_MIN((U.W - w) / 2, U.W - 108 - w - 20);
    lv_obj_set_pos(k, x, (U.H - hh) / 2);
    return k;
}

static int wanted_window(void)
{
    if (!config_str("language", "")[0]) return W_LANG;
    if (S.keypad >= 0 && S.keypad < P.nheaters && ui_usable()) return W_KEYPAD;
    if (S.wifi_net >= 0) return W_WIFI;
    if (S.ask) return W_ASK;
    if (P.prompt.open) return W_PROMPT;
    return W_NONE;
}

static void overlay_update(void)
{
    int want = wanted_window();
    if (want == S.window_kind && want != W_PROMPT && want != W_ASK) return;
    if (S.window) { lv_obj_delete(S.window); S.window = NULL; }
    S.window_kind = want;
    if (want == W_NONE) { lv_obj_add_flag(S.veil, LV_OBJ_FLAG_HIDDEN); return; }
    lv_obj_remove_flag(S.veil, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *veil = S.veil;
    switch (want) {
    case W_LANG: {
        const lang_t *langs;
        int n = i18n_languages(&langs);
        int w = U.W - 32 < 520 ? U.W - 32 : 520, iw = w - 40, rows = (n + 1) / 2;
        int h = 40 + 46 + 16 + rows * 62 + (rows - 1) * 10;
        S.window = panel(veil, 0, 0, w, h);
        lv_obj_t *i = ico(S.window, "translate", 46, TH->accentInk);
        lv_obj_align(i, LV_ALIGN_TOP_MID, 0, 20);
        for (int k = 0; k < n; k++)
            btn(S.window, 20 + (k % 2) * ((iw - 10) / 2 + 10), 20 + 62 + (k / 2) * 72, (iw - 10) / 2, 62,
                (btn_opt_t){ .label = langs[k].name, .size = 20, .cb = pick_lang, .ud = (void *)(intptr_t)k });
        lv_obj_center(S.window);
        break;
    }
    case W_KEYPAD: S.window = keypad_build(veil); break;
    case W_WIFI: S.window = wifi_window_build(veil, S.wifi_net); break;
    case W_ASK: {
        dkey_t foot[2] = {{tr("Back"), ""}, {S.ask_yes, S.ask_danger ? "error" : "primary"}};
        S.window = dialog(veil, S.ask_title, S.ask_text, NULL, 0, foot, 2, false, NULL, ask_pick);
        break;
    }
    case W_PROMPT: {
        dkey_t keys[10], foot[4];
        for (int i = 0; i < P.prompt.nbtn; i++) keys[i] = (dkey_t){ P.prompt.btn[i].label, P.prompt.btn[i].style };
        for (int i = 0; i < P.prompt.nfoot; i++) foot[i] = (dkey_t){ P.prompt.foot[i].label, P.prompt.foot[i].style };
        S.window = dialog(veil, P.prompt.title, P.prompt.text, keys, P.prompt.nbtn, foot, P.prompt.nfoot, true,
                          prompt_close, prompt_pick);
        break;
    }
    }
}

/* fermée de l'extérieur (Wi-Fi) */
void ui_wifi_closed(void) { S.wifi_net = -1; overlay_update(); }

/* ------------------------------------------------------------ veille et nuit */
static void wake(void)
{
    if (U.asleep) {
        U.asleep = false;
        lv_obj_add_flag(S.sleep, LV_OBJ_FLAG_HIDDEN);
        sky_run(S.sky, false, 1);
        if (S.shown == &PAGE_HOME) S.shown->refresh(CH_STATE);
    }
    lv_display_trigger_activity(S.disp);
}

void ui_touched(void) { lv_display_trigger_activity(S.disp); upd_touched(); }

static void sleep_click(lv_event_t *e) { (void)e; wake(); }

static void sleep_refresh(void)
{
    set_text(S.big, S.clock);
    lv_obj_update_layout(S.big);
    int dx = (int)lround(16 * sin(S.age / 110.0)), dy = (int)lround(-14 + 12 * sin(S.age / 70.0));
    lv_obj_align(S.big, LV_ALIGN_CENTER, dx, dy);
    char sub[160];
    if (P.s.active) {
        char pct[8];
        snprintf(pct, sizeof pct, "%ld", (long)floor(P.s.progress * 100));
        scopy(sub, trf("%1 %, done around %2", pct, P.s.eta, NULL), sizeof sub);
    } else scopy(sub, state_label(), sizeof sub);
    set_text(S.big_sub, sub);
    lv_obj_align_to(S.big_sub, S.big, LV_ALIGN_OUT_BOTTOM_MID, 0, 0);
}

static void check_sleep(void)
{
    double mins = config_num("standby_min", 10);
    bool wanted = mins > 0 && (config_bool("standby_printing", true) || !P.s.active);
    if (!wanted) { if (U.asleep) wake(); return; }
    if (!U.asleep && lv_display_get_inactive_time(S.disp) > mins * 60000) {
        U.asleep = true;
        S.age = 0;
        lv_obj_remove_flag(S.sleep, LV_OBJ_FLAG_HIDDEN);
        bool stars = config_bool("standby_stars", true);
        if (stars) lv_obj_remove_flag(S.sky, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(S.sky, LV_OBJ_FLAG_HIDDEN);
        sky_run(S.sky, stars, S.night_on ? 0.55f : 1.0f);
        sleep_refresh();
        if (S.shown == &PAGE_HOME) S.shown->refresh(CH_STATE);   /* la vague s'arrête */
    }
}

static void night_refresh(void)
{
    S.night_on = night_now();
    double level = jnum(config_get("night"), "level", 0.4);
    if (S.night_on) {
        lv_obj_set_style_bg_opa(S.night, (lv_opa_t)CLAMP(lround((1 - level) * 255), 0, 255), 0);
        lv_obj_remove_flag(S.night, LV_OBJ_FLAG_HIDDEN);
    } else lv_obj_add_flag(S.night, LV_OBJ_FLAG_HIDDEN);
}

/* ------------------------------------------------------------ construction */
/* fond dessiné une fois dans une image de la taille de l'écran : motif du thème, ou fibre de carbone */
static void carbon(lv_obj_t *parent)
{
    static uint8_t *buf;
    static lv_image_dsc_t dsc;
    static char key[96];
    /* un motif se calcule en une seconde environ sur la K1 : on le garde tant que thème et taille ne changent pas */
    char k[96];
    snprintf(k, sizeof k, "%s|%06x|%s|%d|%d|%dx%d", TH->id, (unsigned)TH->bg, TH->pattern, TH->pattern_relief, TH->pattern_scale,
             U.W, U.H);
    if (buf && !strcmp(k, key)) goto show;
    free(buf);
    buf = malloc((size_t)U.W * U.H * 4);
    if (!buf) { key[0] = 0; return; }
    scopy(key, k, sizeof key);
    rgb_t bg = TH->bg;
    rgb_t a = TH->dark ? mix(bg, 0xffffff, 0.035) : mix(bg, 0xffffff, 0.55);
    rgb_t b = TH->dark ? mix(bg, 0x000000, 0.28) : mix(bg, 0x000000, 0.035);
    const int n = 6;
    if (TH->pattern[0]) pattern_render(buf, U.W, U.H, TH);
    else for (int y = 0; y < U.H; y++)
        for (int x = 0; x < U.W; x++) {
            int cx = x / n, cy = y / n;
            bool gap = (x % n) == n - 1 || ((y % n) == n - 1 && (y % 2));
            rgb_t c = gap ? bg : ((cx + cy) % 4 < 2) ? a : b;
            uint8_t *d = buf + ((size_t)y * U.W + x) * 4;
            d[0] = c & 0xff; d[1] = (c >> 8) & 0xff; d[2] = (c >> 16) & 0xff; d[3] = 0xff;
        }
    memset(&dsc, 0, sizeof dsc);
    dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc.header.cf = LV_COLOR_FORMAT_XRGB8888;
    dsc.header.w = U.W;
    dsc.header.h = U.H;
    dsc.header.stride = U.W * 4;
    dsc.data = buf;
    dsc.data_size = (uint32_t)(U.W * U.H * 4);
    lv_image_cache_drop(&dsc);
show:;
    lv_obj_t *img = lv_image_create(parent);
    lv_image_set_src(img, &dsc);
    lv_obj_set_pos(img, 0, 0);
}

static void build(void)
{
    lv_obj_clean(S.scr);
    S.window = NULL;
    S.window_kind = W_NONE;
    S.shown = NULL;
    U.W = lv_display_get_horizontal_resolution(S.disp);
    U.H = lv_display_get_vertical_resolution(S.disp);
    U.portrait = U.H > U.W;
    theme_select(config_str("theme", "gris-sombre"));
    const theme_t *t = TH;
    lv_obj_set_style_bg_color(S.scr, C(t->bg), 0);
    lv_obj_set_style_bg_opa(S.scr, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(S.scr, font(F_TXT, 17), 0);

    S.bg = box(S.scr, 0, 0, U.W, U.H);
    if (t->carbon || t->pattern[0]) carbon(S.bg);      /* background_image n'est pas pris en charge sur la K1 */

    /* pages choisies dans config.json */
    S.npages = 0;
    cJSON *it;
    cJSON_ArrayForEach(it, config_get("pages")) {
        if (!cJSON_IsString(it) || S.npages == 8) continue;
        for (int i = 0; i < COUNT(PAGES); i++)
            if (!strcmp(PAGES[i].id, it->valuestring)) S.pages[S.npages++] = i;
    }
    if (!S.npages) S.pages[S.npages++] = 5;
    if (U.page >= S.npages) U.page = 0;

    /* navigation */
    int rw = U.portrait ? U.W : 92, rh = U.portrait ? 74 : U.H;
    S.rail = rect(S.scr, 0, U.portrait ? U.H - rh : 0, rw, rh, t->surface, 0);
    lv_obj_add_flag(S.rail, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    int gw = rw - 12, gh = rh - 12;
    for (int i = 0; i < S.npages; i++) {
        const page_def_t *d = &PAGES[S.pages[i]];
        int x, y, w, h;
        if (U.portrait) { x = 6 + (gw + 5) * i / S.npages; w = 6 + (gw + 5) * (i + 1) / S.npages - 5 - x; y = 6; h = gh; }
        else { y = 6 + (gh + 5) * i / S.npages; h = 6 + (gh + 5) * (i + 1) / S.npages - 5 - y; x = 6; w = gw; }
        S.navs[i] = btn(S.rail, x, y, w, h, (btn_opt_t){ .label = tr(d->label), .icon = d->icon, .vertical = true,
                                                         .size = 13, .icon_size = 25, .on = i == U.page,
                                                         .cb = page_btn, .ud = (void *)(intptr_t)i });
    }

    /* bandeau */
    int bx = U.portrait ? 0 : rw;
    S.bar = box(S.scr, bx, 0, U.W - bx, 58);
    lv_obj_add_flag(S.bar, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    int bw = U.W - bx;
    S.estop = btn(S.bar, bw - 10 - 108, 6, 108, 46, (btn_opt_t){ .label = tr("Stop"), .icon = "alert-octagon",
                                                                .kind = K_DANGER, .size = 16, .icon_size = 20, .cb = estop });
    update_clock();
    S.clock_l = num(S.bar, S.clock, 28, t->text);
    int cw = text_width("00:00", font(F_NUM, 28));
    lv_obj_set_pos(S.clock_l, bw - 10 - 108 - 14 - cw, (58 - lv_font_get_line_height(font(F_NUM, 28))) / 2);
    int nw = bw - 14 - 108 - 10 - 14 - cw - 8;
    /* lumière, à gauche de l'heure : l'ampoule dit si c'est allumé, le trait à combien */
    int kx = bw - 10 - 108 - 14 - cw - 14 - 56;
    S.bulb = btn(S.bar, kx, 6, 56, 46, (btn_opt_t){ .icon = "lightbulb", .icon_size = 26, .cb = light_tap });
    S.bulb_bar = rect(btn_cap(S.bulb), 10, 46 - t->relief - 7, 1, 3, t->text, 2);
    S.name_w = nw;
    S.bulb_w = 56 + 8;
    const char *pname = jstr(cJSON_GetArrayItem(config_get("printers"), 0), "name", "Creality K1");
    S.name = txt_in(S.bar, pname, 20, t->text, true, 14, 6, nw, 26, LV_TEXT_ALIGN_LEFT);
    S.dot = rect(S.bar, 14, 39, 10, 10, t->ok, 5);
    S.state = txt_in(S.bar, "", 15, t->muted, false, 31, 32, nw - 17, 22, LV_TEXT_ALIGN_LEFT);
    light_update();

    /* zone des pages */
    int x = bx + 12, y = 60;
    U.bw = U.W - x - 12;
    U.bh = U.H - y - (U.portrait ? rh + 8 : 10);
    S.body = box(S.scr, x, y, U.bw, U.bh);
    lv_obj_add_flag(S.body, LV_OBJ_FLAG_OVERFLOW_VISIBLE);

    /* fenêtres : voile, arrêt d'urgence toujours accessible */
    S.veil = rect(S.scr, 0, 0, U.W, U.H, 0x000000, 0);
    lv_obj_set_style_bg_opa(S.veil, 168, 0);
    lv_obj_add_flag(S.veil, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(S.veil, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_t *e2 = btn(S.veil, U.W - 108 - 10, 6, 108, 46, (btn_opt_t){ .label = tr("Stop"), .icon = "alert-octagon",
                                                                       .kind = K_DANGER, .size = 16, .icon_size = 20,
                                                                       .cb = estop });
    (void)e2;

    /* messages, dans le bandeau : ne couvrent ni les touches de la page, ni l'arrêt d'urgence */
    S.toast = rect(S.scr, x, 5, U.W - 108 - 20 - x, 50, t->raised, t->radius);
    lv_obj_add_flag(S.toast, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(S.toast, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(S.toast, toast_click, LV_EVENT_CLICKED, NULL);
    S.toast_ico = ico(S.toast, "check", 24, t->text);
    S.toast_msg = txt(S.toast, "", 16, t->text);
    lv_label_set_long_mode(S.toast_msg, LV_LABEL_LONG_DOT);
    lv_obj_set_width(S.toast_msg, U.W - 108 - 20 - x - 48 - 14);
    lv_obj_set_style_max_height(S.toast_msg, 3 * lv_font_get_line_height(font(F_TXT, 16)), 0);
    if (!S.toast_timer) S.toast_timer = lv_timer_create(toast_hide, 7000, NULL);
    lv_timer_pause(S.toast_timer);

    /* nuit */
    S.night = rect(S.scr, 0, 0, U.W, U.H, 0x000000, 0);
    lv_obj_add_flag(S.night, LV_OBJ_FLAG_HIDDEN);
    night_refresh();

    /* veille : l'heure dérive de quelques pixels, rien ne reste marqué sur la dalle */
    S.sleep = rect(S.scr, 0, 0, U.W, U.H, 0x000000, 0);
    lv_obj_add_flag(S.sleep, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(S.sleep, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(S.sleep, sleep_click, LV_EVENT_CLICKED, NULL);
    S.sky = sky_create(S.sleep, U.W, U.H);
    S.big = num(S.sleep, S.clock, 120, 0x8a8f92);
    S.big_sub = txt(S.sleep, "", 22, 0x6d7376);
    if (U.asleep) {
        lv_obj_remove_flag(S.sleep, LV_OBJ_FLAG_HIDDEN);
        sky_run(S.sky, config_bool("standby_stars", true), S.night_on ? 0.55f : 1.0f);
        sleep_refresh();
    }

    scopy(S.last_state_label, state_label(), sizeof S.last_state_label);
    ui_reload_page();
    overlay_update();
}

void ui_rebuild(void)
{
    themes_load(cfg.here, cfg.user_dir);
    build();
    ui_tick();
}

void ui_init(lv_display_t *disp)
{
    memset(&S, 0, sizeof S);
    S.disp = disp;
    S.keypad = -1;
    S.wifi_net = -1;
    S.scr = lv_screen_active();
    lv_obj_remove_flag(S.scr, LV_OBJ_FLAG_SCROLLABLE);
    apply_rotation();
    build();
}

/* ------------------------------------------------------------ boucle */
static void bar_refresh(void)
{
    light_update();
    set_text(S.state, state_label());
    lv_obj_set_style_bg_color(S.dot, C(state_color()), 0);
    btn_set_enabled(S.estop, ui_usable());
}

void ui_tick(void)
{
    unsigned ch = printer_take_changes();
    char t[512], kind[8];
    while (printer_take_toast(t, sizeof t, kind)) ui_toast(t, kind);

    if (ch & CH_STATE) {
        bar_refresh();
        const char *sl = state_label();
        /* réveil dès que l'état change (fin d'impression, pause, erreur) */
        if (strcmp(sl, S.last_state_label)) {
            scopy(S.last_state_label, sl, sizeof S.last_state_label);
            wake();
            if (!strcmp(P.s.state, "printing")) U.filament = false;
            if (!ui_usable()) { S.keypad = -1; S.ask = false; }
            overlay_update();
        }
    }
    if (ch & CH_PROMPT) { wake(); overlay_update(); }
    if (ch & (CH_STRUCT | CH_PRESETS)) {
        if (S.keypad >= P.nheaters) S.keypad = -1;
        overlay_update();
    }

    /* page à refaire : disponibilité de Klipper, vue de l'accueil, structure */
    const page_def_t *d = &PAGES[S.pages[U.page]];
    const page_t *want = ui_usable() || d->page == &PAGE_SETTINGS ? d->page : &PAGE_OFFLINE;
    bool rebuild = want != S.shown || (want == &PAGE_HOME && home_view() != S.shown_view);
    if (!rebuild && (ch & (CH_STRUCT | CH_PRESETS)) && want != &PAGE_SETTINGS && want != &PAGE_FILES) rebuild = true;
    if (rebuild) ui_reload_page();
    else if (ch && S.shown->refresh && !U.asleep) S.shown->refresh(ch);
    else if (ch && S.shown->refresh && U.asleep && (ch & (CH_FILES | CH_THUMB))) S.shown->refresh(ch);

    double now = now_mono();
    if (now >= S.next_sec) {
        S.next_sec = now + 1;
        char old[8];
        scopy(old, S.clock, sizeof old);
        update_clock();
        if (strcmp(old, S.clock)) {
            set_text(S.clock_l, S.clock);
            bool n = S.night_on;
            night_refresh();
            if (n != S.night_on && U.asleep) sky_run(S.sky, config_bool("standby_stars", true), S.night_on ? 0.55f : 1.0f);
        }
        check_sleep();
        if (U.asleep) { S.age += 1; if (S.age % 2 == 0) sleep_refresh(); }
        settings_tick();
        if (S.shown == &PAGE_SETTINGS && S.shown->refresh) S.shown->refresh(0);
    }
}
