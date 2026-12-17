/* ZEBU Screen K1 - réglages : menu, thème, Wi-Fi, écran, langue, mises à jour, système.
 * Même organisation que PageReglages.qml et ses sous-pages.
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "settings.h"
#include "catalog.h"
#include "config.h"
#include "ui.h"
#include "updater.h"
#include "util.h"
#include "version.h"
#include "wifi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int lh(fam_t f, int size) { return lv_font_get_line_height(font(f, size)); }

typedef struct { const char *id, *icon, *title; } entry_t;
static const entry_t ENTRIES[] = {
    {"theme", "palette-outline", "Theme"},  {"wifi", "wifi", "Wi-Fi"},
    {"display", "brightness-6", "Display"}, {"language", "translate", "Language"},
    {"updates", "tray-arrow-down", "Updates"}, {"system", "power", "System"},
};

static struct {
    lv_obj_t *area;
    /* mises à jour */
    lv_obj_t *upd_text, *upd_btn;
    char upd_shown[300];
    bool upd_avail_shown;
    /* Wi-Fi */
    lv_obj_t *wf_status, *wf_list, *wf_again;
    unsigned wf_serial;
    /* fenêtre Wi-Fi */
    wnet_t wnet;
    char pass[72];
    bool typing, clear, shift;
    int kpage;
    lv_obj_t *pw_label, *pw_box, *kb, *join;
    int kb_w;
    /* catalogue */
    lv_obj_t *cat_list;
    int cat_serial, cat_keep_y;
} G;

static void open_sub(void *ud);
static void settings_create(lv_obj_t *body);

static const char *lang_name(void)
{
    const lang_t *l;
    int n = i18n_languages(&l);
    for (int i = 0; i < n; i++) if (!strcmp(l[i].id, i18n_current())) return l[i].name;
    return "";
}

static void detail_of(const char *id, char *out, size_t n)
{
    out[0] = 0;
    if (!strcmp(id, "theme")) scopy(out, tr(TH->name), n);
    else if (!strcmp(id, "wifi")) scopy(out, wifi_summary(), n);
    else if (!strcmp(id, "display")) scopy(out, tr("Standby, night, rotation"), n);
    else if (!strcmp(id, "language")) scopy(out, lang_name(), n);
    else if (!strcmp(id, "updates")) scopy(out, upd_text(), n);
    else if (!strcmp(id, "system")) scopy(out, tr("Restart, shut down"), n);
}

/* ------------------------------------------------------------ thème */
static void pick_theme(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    config_set("theme", cJSON_CreateString(themes[i].id));
    scopy(U.settings, "theme", sizeof U.settings);
    ui_rebuild();
}

/* un thème montré avec ses propres couleurs : touches, chiffres, barre ; mark : icône en haut à droite */
static lv_obj_t *theme_card(lv_obj_t *g, int x, int y, int w, int h, const theme_t *t, const char *title, const char *author,
                            const char *mark, bool cur, lv_event_cb_t cb, void *ud)
{
    lv_obj_t *c = rect(g, x, y, w, h, t->bg, 10);
    lv_obj_set_style_border_width(c, cur ? 4 : 1, 0);
    lv_obj_set_style_border_color(c, C(cur ? t->accent : TH->line), 0);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(c, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
    lv_obj_add_event_cb(c, cb, LV_EVENT_CLICKED, ud);
    {
        int kh = (h - 44) / 3, rr = t->radius < 8 ? t->radius : 8, rl = t->relief < 3 ? t->relief : 3;
        for (int k = 0; k < 3; k++) {                       /* petites touches de navigation */
            int ky = (h - (3 * kh + 12)) / 2 + k * (kh + 6);
            rect(c, 14, ky, 38, kh, k == 0 ? t->accentEdge : t->edge, rr);
            rect(c, 14, ky, 38, kh - rl, k == 0 ? t->accent : t->raised, rr);
        }
        txt_in(c, title, 21, t->text, true, 68, 14, w - 68 - (mark && mark[0] ? 54 : 14), lh(F_BOLD, 21), LV_TEXT_ALIGN_LEFT);
        lv_obj_t *n1 = num(c, "215°", 34, t->hot);
        lv_obj_set_pos(n1, 68, 42);
        lv_obj_t *n2 = num(c, "64 %", 34, t->accentInk);
        lv_obj_set_pos(n2, 140, 42);
        if (author && author[0] && w > 330)
            txt_in(c, author, 15, t->muted, false, 230, 52, w - 230 - 18, lh(F_TXT, 15), LV_TEXT_ALIGN_RIGHT);
        int br = t->radius < 12 ? t->radius : 12;
        rect(c, 68, h - 14 - 34, w - 68 - 18, 34, t->accentEdge, br);
        rect(c, 68, h - 14 - 34, w - 68 - 18, 34 - t->relief, t->accent, br);
        if (mark && mark[0]) {
            lv_obj_t *ok = ico(c, mark, 28, t->accentInk);
            lv_obj_set_pos(ok, w - 16 - 28, 14);
        }
    }
    return c;
}

/* même grille que la liste des fichiers : une colonne en portrait, environ 170 points de haut */
static void card_grid(int W, int H, int *cols, int *cw, int *ch)
{
    *cols = U.portrait ? 1 : LV_MAX(2, (W + 10) / 420);
    int per = LV_MAX(1, (int)((H + 85) / 170));
    *cw = (W + 10) / *cols;
    *ch = LV_MAX(150, H / per);
}

static void theme_page(lv_obj_t *a, int W, int H)
{
    lv_obj_t *g = scroller(a, 0, 0, W + 10, H);
    int cols, cw, ch, cur_row = 0;
    card_grid(W, H, &cols, &cw, &ch);
    for (int i = 0; i < theme_count; i++) {
        const theme_t *t = &themes[i];
        bool cur = t == TH;
        if (cur) cur_row = i / cols;
        theme_card(g, (i % cols) * cw, (i / cols) * ch, cw - 10, ch - 10, t, tr(t->name), NULL, cur ? "check" : "", cur,
                   pick_theme, (void *)(intptr_t)i);
    }
    lv_obj_update_layout(g);
    lv_obj_scroll_to_y(g, cur_row * ch, LV_ANIM_OFF);
}

/* ------------------------------------------------------------ plus de thèmes : le catalogue en ligne */
static cat_item_t CI[CAT_MAX * 2];
static int CN;
static char cat_pick[48];

static void cat_use(const char *id)
{
    config_set("theme", cJSON_CreateString(id));
    scopy(U.settings, "catalog", sizeof U.settings);
    G.cat_keep_y = G.cat_list ? lv_obj_get_scroll_y(G.cat_list) : 0;
    ui_rebuild();
}

static void cat_tap(lv_event_t *e)
{
    const cat_item_t *it = &CI[(int)(intptr_t)lv_event_get_user_data(e)];
    if (it->state == CAT_HAVE) { cat_use(it->row->id); return; }
    char err[120];
    if (!cat_get(it->row->id, err, sizeof err)) { ui_toast(trf("Theme not downloaded: %1", err, NULL), "error"); return; }
    cat_use(it->row->id);
}

static void do_cat_remove(void *ud)
{
    (void)ud;
    if (!strcmp(TH->id, cat_pick)) config_set("theme", cJSON_CreateString("gris-sombre"));
    cat_remove(cat_pick);
    scopy(U.settings, "catalog", sizeof U.settings);
    G.cat_keep_y = G.cat_list ? lv_obj_get_scroll_y(G.cat_list) : 0;
    ui_rebuild();
}

static void cat_del_tap(void *ud)
{
    const cat_item_t *it = &CI[(int)(intptr_t)ud];
    scopy(cat_pick, it->row->id, sizeof cat_pick);
    ui_confirm(trf("Remove %1?", tr(it->row->look.name), NULL), tr("You can download it again later."), tr("Remove"), false,
               do_cat_remove, NULL);
}

static void cat_again(void *ud) { (void)ud; cat_load(); }

static void catalog_page(lv_obj_t *a, int W, int H)
{
    if (!cat_serial()) cat_load();          /* jamais lu depuis le démarrage */
    G.cat_serial = cat_serial();
    G.cat_list = NULL;
    const char *msg = cat_message();
    int y = 0;
    if (msg[0]) {
        lv_obj_t *t = txt_wrap(a, msg, 19, TH->text, 0, 0, W, 3);
        lv_obj_update_layout(t);
        y = lv_obj_get_height(t) + 12;
        if (!cat_loading()) {
            btn(a, 0, y, LV_MIN(W, 300), 58, (btn_opt_t){ .label = tr("Search again"), .icon = "refresh", .cb = cat_again });
            y += 58;
        }
        y += 14;
    }
    CN = cat_items(CI, COUNT(CI));
    if (!CN) return;
    lv_obj_t *g = scroller(a, 0, y, W + 10, H - y);
    G.cat_list = g;
    int cols, cw, ch;
    card_grid(W, H - y, &cols, &cw, &ch);
    for (int i = 0; i < CN; i++) {
        const cat_item_t *it = &CI[i];
        bool mine = it->state != CAT_NEW, cur = mine && !strcmp(TH->id, it->row->id);
        int x = (i % cols) * cw, yy = (i / cols) * ch, w = cw - 10 - (mine ? 66 : 0);
        const char *mark = it->state == CAT_NEW ? "cloud-download-outline" : it->state == CAT_UPDATE ? "refresh" : cur ? "check" : "";
        theme_card(g, x, yy, w, ch - 10, &it->row->look, tr(it->row->look.name), it->row->author, mark, cur, cat_tap,
                   (void *)(intptr_t)i);
        if (mine)
            btn(g, x + w + 8, yy, 58, ch - 10, (btn_opt_t){ .icon = "delete-outline", .cb = cat_del_tap, .ud = (void *)(intptr_t)i });
    }
    lv_obj_update_layout(g);
    lv_obj_scroll_to_y(g, G.cat_keep_y, LV_ANIM_OFF);
    G.cat_keep_y = 0;
}

static void open_catalog(void *ud)
{
    (void)ud;
    scopy(U.settings, "catalog", sizeof U.settings);
    G.cat_keep_y = 0;
    cat_load();
    ui_reload_page();
}

/* ------------------------------------------------------------ écran */
static const int TIMES[6] = {0, 1, 5, 10, 30, 60};
static void set_standby(int i, void *ud)
{
    int *opts = ud;
    config_set("standby_min", cJSON_CreateNumber(opts[i]));
    scopy(U.settings, "display", sizeof U.settings);
    ui_reload_page();
}
static void set_bool(int i, void *ud) { config_set(ud, cJSON_CreateBool(i == 0)); }
static void set_night(int i, void *ud)
{
    (void)ud;
    cJSON *n = cJSON_Duplicate(config_get("night"), 1);
    cJSON_ReplaceItemInObject(n, "enabled", cJSON_CreateBool(i == 0));
    config_set("night", n);
    ui_rebuild();
}
static void set_rot(int i, void *ud) { (void)ud; ui_set_rotation(i * 90); }

static void display_page(lv_obj_t *a, int W, int H)
{
    (void)H;
    lv_obj_t *s = scroller(a, 0, 0, W, H);
    int half = U.portrait ? W : (W - 16) / 2;
    int y = 0, mins = (int)config_num("standby_min", 10);
    static int opts[7];
    static char lab[7][16];
    const char *labs[7];
    int n = 0, cur = 0;
    bool known = false;
    for (int i = 0; i < 6; i++) if (TIMES[i] == mins) known = true;
    for (int i = 0; i < 6 + !known; i++) {
        int v = i < 6 ? TIMES[i] : mins;
        opts[n] = v;
        if (v == 0) scopy(lab[n], tr("Never"), 16);
        else if (v == 60) scopy(lab[n], "1 h", 16);
        else snprintf(lab[n], 16, "%d min", v);
        labs[n] = lab[n];
        if (v == mins) cur = n;
        n++;
    }
    lv_obj_t *t = txt(s, tr("Standby screen after"), 18, TH->text);
    lv_obj_set_pos(t, 0, y);
    y += lh(F_TXT, 18) + 6;
    choice(s, 0, y, W, 60, 17, labs, n, cur, set_standby, opts);
    y += 60 + 16;
    struct { const char *title; const char *a, *b; const char *key; int cur; choice_cb cb; bool dim; } rows[4] = {
        {tr("During a print"), tr("Standby too"), tr("Stay on"), "standby_printing", !config_bool("standby_printing", true), set_bool, mins == 0},
        {tr("On standby"), tr("Starry sky"), tr("Clock only"), "standby_stars", !config_bool("standby_stars", true), set_bool, mins == 0},
        {NULL, tr("Automatic"), tr("Never"), NULL, !jbool(config_get("night"), "enabled", true), set_night, false},
    };
    char night_t[96];
    scopy(night_t, trf("Night mode, %1 to %2", jstr(config_get("night"), "start", "23:00"), jstr(config_get("night"), "end", "08:00"), NULL),
          sizeof night_t);
    rows[2].title = night_t;
    for (int i = 0; i < 3; i++) {
        int x = U.portrait ? 0 : (i % 2) * (half + 16);
        lv_obj_t *col = box(s, x, y, half, lh(F_TXT, 18) + 6 + 60);
        lv_obj_add_flag(col, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
        if (rows[i].dim) lv_obj_set_style_opa(col, 102, 0);
        txt_in(col, rows[i].title, 18, TH->text, false, 0, 0, half, lh(F_TXT, 18), LV_TEXT_ALIGN_LEFT);
        const char *l2[2] = {rows[i].a, rows[i].b};
        lv_obj_t *ch = choice(col, 0, lh(F_TXT, 18) + 6, half, 60, 17, l2, 2, rows[i].cur, rows[i].cb, (void *)rows[i].key);
        if (rows[i].dim) lv_obj_remove_flag(ch, LV_OBJ_FLAG_CLICKABLE), lv_obj_add_state(ch, LV_STATE_DISABLED);
        if (U.portrait || i % 2 == 1) y += lh(F_TXT, 18) + 6 + 60 + 16;
    }
    int x = U.portrait ? 0 : half + 16;
    lv_obj_t *col = box(s, x, y, half, lh(F_TXT, 18) + 6 + 60);
    lv_obj_add_flag(col, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    txt_in(col, tr("Screen rotation"), 18, TH->text, false, 0, 0, half, lh(F_TXT, 18), LV_TEXT_ALIGN_LEFT);
    const char *rl[4] = {"0°", "90°", "180°", "270°"};
    choice(col, 0, lh(F_TXT, 18) + 6, half, 60, 17, rl, 4, ui_rotation() / 90, set_rot, NULL);
}

/* ------------------------------------------------------------ langue */
static void pick_language(void *ud)
{
    const lang_t *l;
    i18n_languages(&l);
    const char *id = l[(int)(intptr_t)ud].id;
    config_set("language", cJSON_CreateString(id));
    i18n_use(id);
    scopy(U.settings, "language", sizeof U.settings);
    ui_rebuild();
}

static void language_page(lv_obj_t *a, int W, int H)
{
    (void)H;
    const lang_t *l;
    int n = i18n_languages(&l), cols = U.portrait ? 1 : 2, cw = (W - 10 * (cols - 1)) / cols;
    for (int i = 0; i < n; i++)
        btn(a, (i % cols) * (cw + 10), (i / cols) * 86, cw, 76,
            (btn_opt_t){ .label = l[i].name, .size = 21, .on = !strcmp(l[i].id, i18n_current()), .cb = pick_language,
                         .ud = (void *)(intptr_t)i });
}

/* ------------------------------------------------------------ mises à jour */
static void upd_go(void *ud) { (void)ud; if (upd_available()) upd_install(); else upd_check(); }
static void upd_mode(int i, void *ud) { (void)ud; upd_set_auto(i == 0); }

static void updates_page(lv_obj_t *a, int W, int H)
{
    (void)H;
    G.upd_text = txt_wrap(a, upd_text(), 20, TH->text, 0, 0, W, 3);
    scopy(G.upd_shown, upd_text(), sizeof G.upd_shown);
    G.upd_btn = NULL;
    if (!upd_enabled()) return;
    int y = 3 * lh(F_TXT, 20) + 14;
    G.upd_avail_shown = upd_available();
    G.upd_btn = btn(a, 0, y, W, 76, (btn_opt_t){ .label = G.upd_avail_shown ? tr("Install now") : tr("Check"),
                                                 .icon = G.upd_avail_shown ? "tray-arrow-down" : "refresh", .size = 21,
                                                 .kind = G.upd_avail_shown ? K_ACCENT : K_NORMAL, .cb = upd_go });
    btn_set_enabled(G.upd_btn, !(G.upd_avail_shown && P.s.active));
    const char *l[2] = {tr("Automatic"), tr("On demand")};
    choice(a, 0, y + 76 + 14, W, 64, 19, l, 2, upd_auto() ? 0 : 1, upd_mode, NULL);
}

/* ------------------------------------------------------------ système */
static void sys_do(void *ud)
{
    switch ((int)(intptr_t)ud) {
    case 0: pr_restart_klipper(); break;
    case 1: pr_restart_firmware(); break;
    case 2: pr_reboot(); break;
    case 3: pr_shutdown(); break;
    }
}

static void sys_ask(void *ud)
{
    static const char *L[4] = {"Restart Klipper", "Restart firmware", "Reboot", "Shut down"};
    int i = (int)(intptr_t)ud;
    ui_confirm(tr(L[i]), P.s.active ? tr("The current print will be lost.") : "", tr(L[i]), P.s.active, sys_do, ud);
}

static void system_page(lv_obj_t *a, int W, int H)
{
    (void)H;
    static const char *L[4] = {"Restart Klipper", "Restart firmware", "Reboot", "Shut down"};
    static const char *I[4] = {"restart", "restart", "refresh", "power"};
    int cw = (W - 10) / 2;
    for (int i = 0; i < 4; i++)
        btn(a, (i % 2) * (cw + 10), (i / 2) * 120, cw, 110, (btn_opt_t){ .label = tr(L[i]), .icon = I[i], .vertical = true,
                                                                          .size = 19, .icon_size = 36, .cb = sys_ask,
                                                                          .ud = (void *)(intptr_t)i });
    char t[700];
    snprintf(t, sizeof t, "%s\nZEBU Screen K1 %s", trf("Settings file: %1", cfg.path, NULL), APP_VERSION);
    txt_wrap(a, t, 15, TH->muted, 0, 240 + 4, W, 0);
}

/* ------------------------------------------------------------ Wi-Fi */
static void wf_again_cb(void *ud) { (void)ud; wifi_scan(); }
static void wf_pick(lv_event_t *e) { wifi_open((int)(intptr_t)lv_event_get_user_data(e)); }

void wifi_open(int i)
{
    if (i >= WF.n || (WF.busy[0] && strcmp(WF.busy, "scan"))) return;
    const wnet_t *n = &WF.nets[i];
    G.typing = !n->saved && n->secure && !n->enterprise;
    memset(G.pass, 0, sizeof G.pass);
    G.clear = G.shift = false;
    G.kpage = 0;
    ui_wifi_window(i);
}

static void wifi_fill(void)
{
    if (!G.wf_list) return;
    lv_obj_clean(G.wf_list);
    int W = lv_obj_get_width(G.wf_list);
    char s[200];
    if (WF.busy[0] && !strcmp(WF.busy, "scan")) scopy(s, tr("Searching…"), sizeof s);
    else if (WF.busy[0]) scopy(s, trf("Connecting to %1…", WF.busy, NULL), sizeof s);
    else if (WF.connected) snprintf(s, sizeof s, "%s%s%s", WF.ssid, WF.ip[0] ? "\n" : "", WF.ip);
    else scopy(s, tr("Not connected"), sizeof s);
    set_text(G.wf_status, s);
    btn_set_enabled(G.wf_again, !WF.busy[0]);
    for (int i = 0; i < WF.n; i++) {
        const wnet_t *n = &WF.nets[i];
        lv_obj_t *cell = box(G.wf_list, 0, i * 76, W, 68);
        lv_obj_add_flag(cell, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(cell, LV_OBJ_FLAG_EVENT_BUBBLE);
        lv_obj_add_flag(cell, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
        lv_obj_add_event_cb(cell, wf_pick, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        int rl = TH->relief;
        rect(cell, 0, rl, W, 68 - rl, n->current ? TH->accentEdge : TH->edge, TH->radius);
        lv_obj_t *cap = rect(cell, 0, 0, W, 68 - rl, n->current ? TH->accent : TH->raised, TH->radius);
        bool dim = WF.busy[0] && strcmp(WF.busy, "scan") && strcmp(WF.busy, n->ssid);
        if (dim) lv_obj_set_style_opa(cap, 128, 0);
        rgb_t ink = n->current ? TH->onAccent : TH->text;
        const char *sig = n->signal > 75 ? "wifi-strength-4" : n->signal > 50 ? "wifi-strength-3" : n->signal > 25 ? "wifi-strength-2" : "wifi-strength-1";
        lv_obj_t *ic = ico(cap, sig, 30, ink);
        lv_obj_set_pos(ic, 14, (68 - rl - lh(F_ICON, 30)) / 2);
        const char *st = n->current ? tr("Connected") : n->saved ? tr("Saved") : "";
        int stw = st[0] ? text_width(st, font(F_TXT, 16)) : 0;
        txt_in(cap, n->ssid, 20, ink, n->current, 58, 0, W - 58 - stw - 60, 68 - rl, LV_TEXT_ALIGN_LEFT);
        if (st[0]) txt_in(cap, st, 16, ink, false, W - 50 - stw - 12, 0, stw + 4, 68 - rl, LV_TEXT_ALIGN_RIGHT);
        if (n->secure) {
            lv_obj_t *lk = ico(cap, "lock", 22, ink);
            lv_obj_set_pos(lk, W - 14 - 24, (68 - rl - lh(F_ICON, 22)) / 2);
        }
    }
    G.wf_serial = WF.serial;
}

static void wifi_page(lv_obj_t *a, int W, int H)
{
    wifi_watch(true);
    if (!WF.ok) {
        txt_wrap(a, tr("Wi-Fi is not available: wpa_supplicant does not answer on this machine."), 20, TH->muted, 0, 0, W, 0);
        G.wf_list = NULL;
        return;
    }
    G.wf_status = txt_wrap(a, "", 18, TH->text, 0, 4, W - 72, 2);
    G.wf_again = btn(a, W - 64, 0, 64, 58, (btn_opt_t){ .icon = "refresh", .cb = wf_again_cb });
    G.wf_list = scroller(a, 0, 72, W, H - 72);
    lv_obj_update_layout(G.wf_list);
    wifi_fill();
}

static void wifi_deleted(lv_event_t *e) { (void)e; wifi_watch(false); G.wf_list = NULL; }

/* -- fenêtre d'un réseau : mot de passe, connexion, oubli */
static void ww_close(void *ud) { (void)ud; ui_wifi_closed(); }
static void ww_join(void *ud)
{
    (void)ud;
    bool need = G.typing;
    if (need && !wifi_valid_password(G.pass)) return;
    char ssid[64], pass[72];
    scopy(ssid, G.wnet.ssid, sizeof ssid);
    scopy(pass, need ? G.pass : "", sizeof pass);
    memset(G.pass, 0, sizeof G.pass);
    ui_wifi_closed();
    wifi_connect(ssid, pass);
    if (G.wf_list) wifi_fill();
}
static char forget_ssid[64];
static void do_forget(void *ud) { (void)ud; wifi_forget(forget_ssid); if (G.wf_list) wifi_fill(); }
static void ww_forget(void *ud)
{
    (void)ud;
    scopy(forget_ssid, G.wnet.ssid, sizeof forget_ssid);
    ui_wifi_closed();
    ui_confirm(trf("Forget %1?", forget_ssid, NULL), tr("Its password will be erased from this machine."), tr("Forget"), true,
               do_forget, NULL);
}
static void ww_typing(void *ud);

static void pw_refresh(void)
{
    if (!G.pw_label) return;
    char shown[80];
    if (!G.pass[0]) scopy(shown, tr("Password, at least 8 characters"), sizeof shown);
    else if (G.clear) scopy(shown, G.pass, sizeof shown);
    else {
        shown[0] = 0;
        for (size_t i = 0; i < strlen(G.pass) && strlen(shown) < 70; i++) strcat(shown, "•");
    }
    set_text(G.pw_label, shown);
    set_color(G.pw_label, G.pass[0] ? TH->text : TH->muted);
    bool ok = wifi_valid_password(G.pass);
    lv_obj_set_style_border_color(G.pw_box, C(ok ? TH->accentInk : TH->line), 0);
    if (G.join) btn_set_enabled(G.join, ok);
}

static void kb_build(void);
static void kb_key(lv_event_t *e)
{
    const char *k = lv_event_get_user_data(e);
    size_t l = strlen(G.pass);
    if (!strcmp(k, "SHIFT")) { G.shift = !G.shift; kb_build(); return; }
    if (!strcmp(k, "BACK")) { if (l) G.pass[l - 1] = 0; pw_refresh(); return; }
    if (!strcmp(k, "PAGE")) { G.kpage = G.kpage == 0 ? 1 : 0; G.shift = false; kb_build(); return; }
    if (!strcmp(k, "MORE")) { G.kpage = 3 - G.kpage; kb_build(); return; }
    if (!strcmp(k, "SPACE")) k = " ";
    if (l + strlen(k) < 64) strcat(G.pass, k);
    if (G.shift) { G.shift = false; kb_build(); }
    pw_refresh();
}

/* clavier : lettres selon la langue, puis tous les signes (mots de passe Wi-Fi) */
static void kb_build(void)
{
    static char keys[48][8];
    int nk = 0;
    lv_obj_clean(G.kb);
    int W = G.kb_w, kh = 52, gap = 6;
    const char *lang = i18n_current();
    const char *letters[3];
    if (!strcmp(lang, "fr")) { letters[0] = "azertyuiop"; letters[1] = "qsdfghjklm"; letters[2] = "wxcvbn"; }
    else if (!strcmp(lang, "de")) { letters[0] = "qwertzuiop"; letters[1] = "asdfghjkl"; letters[2] = "yxcvbnm"; }
    else { letters[0] = "qwertyuiop"; letters[1] = "asdfghjkl"; letters[2] = "zxcvbnm"; }
    const char *rows[3];
    if (G.kpage == 0) { rows[0] = letters[0]; rows[1] = letters[1]; rows[2] = letters[2]; }
    else if (G.kpage == 1) { rows[0] = "1234567890"; rows[1] = "@#&*-_+=()"; rows[2] = "!?.,:;'\""; }
    else { rows[0] = "[]{}<>\\|/~"; rows[1] = "$%^`"; rows[2] = ""; }
    double unit = (W - 9.0 * gap) / 10;
    for (int r = 0; r < 3; r++) {
        int n = (int)strlen(rows[r]);
        double rw = n * unit + (n - 1) * gap + (r == 2 ? 2 * (unit * 1.5 + gap) : 0);
        double x = (W - rw) / 2;
        int y = r * (kh + gap);
        if (r == 2) {
            const char *lab = G.kpage == 0 ? "" : G.kpage == 1 ? "{ } \\" : "1 2 3";
            scopy(keys[nk], G.kpage == 0 ? "SHIFT" : "MORE", 8);
            lv_obj_t *b = btn(G.kb, (int)x, y, (int)(unit * 1.5), kh,
                              (btn_opt_t){ .label = lab, .icon = G.kpage == 0 ? "arrow-up-bold" : NULL, .size = 18,
                                           .on = G.kpage == 0 && G.shift });
            lv_obj_add_event_cb(b, kb_key, LV_EVENT_CLICKED, keys[nk++]);
            x += unit * 1.5 + gap;
        }
        for (int i = 0; i < n; i++) {
            char c = rows[r][i];
            keys[nk][0] = G.shift && c >= 'a' && c <= 'z' ? (char)(c - 32) : c;
            keys[nk][1] = 0;
            lv_obj_t *b = btn(G.kb, (int)x, y, (int)unit, kh, (btn_opt_t){ .label = keys[nk], .size = 23 });
            lv_obj_add_event_cb(b, kb_key, LV_EVENT_CLICKED, keys[nk++]);
            x += unit + gap;
        }
        if (r == 2) {
            scopy(keys[nk], "BACK", 8);
            lv_obj_t *b = btn(G.kb, (int)x, y, (int)(unit * 1.5), kh, (btn_opt_t){ .icon = "backspace-outline" });
            lv_obj_add_event_cb(b, kb_key, LV_EVENT_CLICKED, keys[nk++]);
        }
    }
    int y = 3 * (kh + gap);
    scopy(keys[nk], "PAGE", 8);
    lv_obj_t *b = btn(G.kb, 0, y, (int)(W * 0.2), kh, (btn_opt_t){ .label = G.kpage == 0 ? "1 2 3 @" : "a b c", .size = 19 });
    lv_obj_add_event_cb(b, kb_key, LV_EVENT_CLICKED, keys[nk++]);
    scopy(keys[nk], "SPACE", 8);
    b = btn(G.kb, (int)(W * 0.2) + gap, y, W - (int)(W * 0.2) - gap, kh, (btn_opt_t){ .label = tr("Space"), .size = 17 });
    lv_obj_add_event_cb(b, kb_key, LV_EVENT_CLICKED, keys[nk++]);
}

static void ww_eye(void *ud) { (void)ud; G.clear = !G.clear; pw_refresh(); }

lv_obj_t *wifi_window_build(lv_obj_t *veil, int net)
{
    if (net < WF.n) G.wnet = WF.nets[net];
    const wnet_t *n = &G.wnet;
    int w = U.portrait ? U.W - 20 : 660, iw = w - 28;
    lv_obj_t *p = panel(veil, 0, 0, w, 100);
    int y = 12;
    txt_in(p, n->ssid, 22, TH->text, true, 14, y, iw, lh(F_BOLD, 22), LV_TEXT_ALIGN_LEFT);
    y += lh(F_BOLD, 22) + 8;
    G.pw_label = NULL;
    G.join = NULL;
    if (n->enterprise && !n->saved) {
        lv_obj_t *l = txt_wrap(p, tr("This company network needs a user name: set it up over SSH."), 18, TH->muted, 14, y, iw, 0);
        lv_obj_update_layout(l);
        y += lv_obj_get_height(l) + 8;
    }
    if (G.typing) {
        G.pw_box = rect(p, 14, y, iw - 66, 54, TH->bg, TH->radius);
        lv_obj_set_style_border_width(G.pw_box, 2, 0);
        G.pw_label = txt_in(G.pw_box, "", 22, TH->text, false, 14, 0, iw - 66 - 28, 50, LV_TEXT_ALIGN_LEFT);
        btn(p, 14 + iw - 58, y, 58, 54, (btn_opt_t){ .icon = G.clear ? "eye-off" : "eye", .cb = ww_eye });
        y += 54 + 8;
        G.kb = box(p, 14, y, iw, 4 * 52 + 3 * 6);
        G.kb_w = iw;
        lv_obj_add_flag(G.kb, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
        kb_build();
        y += 4 * 52 + 3 * 6 + 8;
    }
    /* touches du bas */
    bool more = n->saved;
    bool can = (!n->current && (n->saved || !n->enterprise)) || G.typing;
    bool pw = more && !G.typing && n->secure && !n->enterprise;
    int nb = 1 + (more ? 1 : 0) + (pw ? 1 : 0) + (can ? 1 : 0);
    int kw = (iw - 8 * (nb - 1)) / nb, x = 14;
    btn(p, x, y, kw, 58, (btn_opt_t){ .label = tr("Back"), .cb = ww_close });
    x += kw + 8;
    if (more) { btn(p, x, y, kw, 58, (btn_opt_t){ .label = tr("Forget"), .cb = ww_forget }); x += kw + 8; }
    if (pw) { btn(p, x, y, kw, 58, (btn_opt_t){ .label = tr("Password"), .cb = ww_typing }); x += kw + 8; }
    if (can) G.join = btn(p, x, y, kw, 58, (btn_opt_t){ .label = tr("Connect"), .kind = K_ACCENT, .cb = ww_join });
    y += 58 + 12;
    lv_obj_set_height(p, y);
    lv_obj_set_pos(p, (U.W - w) / 2, U.portrait ? (U.H - y) / 2 : U.H - y - 4);
    pw_refresh();
    return p;
}

static void ww_typing(void *ud)
{
    (void)ud;
    G.typing = true;
    /* la fenêtre est refaite avec le clavier */
    int keep = -1;
    for (int i = 0; i < WF.n; i++) if (!strcmp(WF.nets[i].ssid, G.wnet.ssid)) keep = i;
    ui_wifi_closed();
    if (keep >= 0) ui_wifi_window(keep);
}

/* ------------------------------------------------------------ menu */
static void open_sub(void *ud)
{
    scopy(U.settings, ENTRIES[(int)(intptr_t)ud].id, sizeof U.settings);
    ui_reload_page();
}

static void back(void *ud)
{
    (void)ud;
    if (!strcmp(U.settings, "catalog")) scopy(U.settings, "theme", sizeof U.settings);
    else U.settings[0] = 0;
    ui_reload_page();
}

static void settings_create(lv_obj_t *body)
{
    int W = U.bw, H = U.bh;
    G.upd_text = NULL;
    G.wf_list = NULL;
    G.area = NULL;
    if (!U.settings[0]) {
        int n = COUNT(ENTRIES), cols = U.portrait ? 1 : 2, rows = (n + cols - 1) / cols;
        int th = LV_MAX(82, LV_MIN(130, (H - 10 * (rows - 1)) / rows));
        int cw = (W - 10 * (cols - 1)) / cols;
        lv_obj_t *s = scroller(body, 0, 0, W, H);
        for (int i = 0; i < n; i++) {
            char d[300];
            detail_of(ENTRIES[i].id, d, sizeof d);
            tile(s, (i % cols) * (cw + 10), (i / cols) * (th + 10), cw, th, ENTRIES[i].icon, tr(ENTRIES[i].title), d, open_sub,
                 (void *)(intptr_t)i);
        }
        return;
    }
    const char *title = "";
    for (int i = 0; i < COUNT(ENTRIES); i++) if (!strcmp(ENTRIES[i].id, U.settings)) title = tr(ENTRIES[i].title);
    if (!strcmp(U.settings, "catalog")) title = tr("More themes");
    btn(body, 0, 0, 130, 50, (btn_opt_t){ .label = tr("Back"), .icon = "chevron-left", .cb = back });
    bool more = !strcmp(U.settings, "theme");
    int mw = LV_MIN(220, W - 144 - 150);
    txt_in(body, title, 24, TH->text, true, 144, 0, W - 144 - (more ? mw + 10 : 0), 50, LV_TEXT_ALIGN_LEFT);
    if (more)
        btn(body, W - mw, 0, mw, 50, (btn_opt_t){ .label = tr("More themes"), .icon = "cloud-download-outline", .cb = open_catalog });
    G.area = box(body, 0, 62, W, H - 62);
    lv_obj_add_flag(G.area, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    int aw = W, ah = H - 62;
    if (!strcmp(U.settings, "theme")) theme_page(G.area, aw, ah);
    else if (!strcmp(U.settings, "catalog")) catalog_page(G.area, aw, ah);
    else if (!strcmp(U.settings, "display")) display_page(G.area, aw, ah);
    else if (!strcmp(U.settings, "language")) language_page(G.area, aw, ah);
    else if (!strcmp(U.settings, "updates")) updates_page(G.area, aw, ah);
    else if (!strcmp(U.settings, "system")) system_page(G.area, aw, ah);
    else if (!strcmp(U.settings, "wifi")) {
        wifi_page(G.area, aw, ah);
        lv_obj_add_event_cb(G.area, wifi_deleted, LV_EVENT_DELETE, NULL);
    }
}

static void settings_refresh(unsigned ch)
{
    (void)ch;
    if (!strcmp(U.settings, "catalog") && G.cat_serial != cat_serial()) { ui_reload_page(); return; }
    if (G.upd_text && strcmp(G.upd_shown, upd_text())) {
        if (upd_available() != G.upd_avail_shown) { ui_reload_page(); return; }
        scopy(G.upd_shown, upd_text(), sizeof G.upd_shown);
        set_text(G.upd_text, G.upd_shown);
    }
    if (G.upd_btn) btn_set_enabled(G.upd_btn, !(upd_available() && P.s.active));
    if (G.wf_list && G.wf_serial != WF.serial) wifi_fill();
}

void settings_tick(void)
{
    wifi_tick();
    upd_tick();
    cat_tick();
}

const page_t PAGE_SETTINGS = { settings_create, settings_refresh };
