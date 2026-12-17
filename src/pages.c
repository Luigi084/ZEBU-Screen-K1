/* ZEBU Screen K1 - pages : accueil (prête, impression, filament), chauffe, déplacer, fichiers, macros,
 * hors ligne. Même disposition que les pages QML de ZEBU Screen, en paysage et en portrait.
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "ui.h"
#include "config.h"
#include "http.h"
#include "util.h"

#include <math.h>
#include <stdarg.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int lh(fam_t f, int size) { return lv_font_get_line_height(font(f, size)); }
static char *fmt(char *buf, size_t n, const char *f, ...) __attribute__((format(printf, 3, 4)));
static char *fmt(char *buf, size_t n, const char *f, ...)
{
    va_list ap;
    va_start(ap, f);
    vsnprintf(buf, n, f, ap);
    va_end(ap);
    return buf;
}
static void show(lv_obj_t *o, bool on)
{
    if (!o) return;
    if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

/* ============================================================ CFS : pastilles */
/* rangée de 4 pastilles ; d : diamètre, gap : écart */
static void cfs_row(lv_obj_t *parent, int x, int y, int d, int gap, lv_obj_t **sw)
{
    for (int i = 0; i < 4; i++) sw[i] = swatch(parent, x + i * (d + gap), y, d);
}
static void cfs_row_set(lv_obj_t **sw)
{
    for (int i = 0; i < 4; i++) if (sw[i]) swatch_set(sw[i], &P.cfs.slot[i], P.cfs.active == i);
}

/* ============================================================ accueil */
enum { V_READY, V_PRINT, V_FILAMENT };

int home_view(void)
{
    const char *st = P.s.state;
    if (U.filament && strcmp(st, "printing")) return V_FILAMENT;
    bool job = !strcmp(st, "printing") || !strcmp(st, "paused") || !strcmp(st, "complete") ||
               !strcmp(st, "cancelled") || !strcmp(st, "failed");
    return job && P.s.file[0] ? V_PRINT : V_READY;
}

/* ---------------------------------------------------------------- vue prête : chauffer, puis agir */
static struct {
    heater_row_t rows[4];
    int nrows;
    lv_obj_t *graph;
    lv_obj_t *sw[4];
    bool cfs;
} R;

static void act_print(void *ud) { (void)ud; ui_go("files"); }
static void act_filament(void *ud) { (void)ud; U.filament = true; ui_reload_page(); }
static void act_preset(void *ud) { pr_preset(&P.presets[(int)(intptr_t)ud]); }
static void act_cooldown(void *ud) { (void)ud; pr_cooldown(); }

static void quick_run(void *ud)
{
    cJSON *q = ud;
    pr_gcode(jstr(q, "gcode", ""));
}

static void act_quick(void *ud)
{
    cJSON *q = ud;
    if (jbool(q, "confirm", false)) ui_confirm(tr(jstr(q, "label", "")), "", tr("Run"), false, quick_run, q);
    else quick_run(q);
}

static void ready_create(lv_obj_t *body)
{
    bool p = U.portrait;
    int W = U.bw, H = U.bh;
    int main_idx[4], n = 0;
    for (int i = 0; i < P.nheaters && n < (p ? 4 : 3); i++)
        if (P.heaters[i].heater || i < 3) main_idx[n++] = i;
    int aw = p ? W : (int)(W * 0.54);
    int ah = p ? n * 66 + 16 + 100 : H;
    lv_obj_t *pan = panel(body, 0, 0, aw, ah - 100);
    int rh = n ? (ah - 100 - 16) / n : 0;
    R.nrows = n;
    for (int i = 0; i < n; i++) heater_row(&R.rows[i], pan, 12, 8 + i * rh, aw - 24, rh, main_idx[i], false);
    /* préchauffages */
    int np = P.npresets < 4 ? P.npresets : 4, nk = np + 1;
    lv_obj_t *l = txt(body, tr("Preheat"), 17, TH->muted);
    lv_obj_set_pos(l, 0, ah - 60 - 5 - lh(F_TXT, 17));
    for (int i = 0; i < nk; i++) {
        int x0 = (aw + 8) * i / nk, x1 = (aw + 8) * (i + 1) / nk - 8;
        if (i < np) btn(body, x0, ah - 60, x1 - x0, 60, (btn_opt_t){ .label = P.presets[i].name, .cb = act_preset, .ud = (void *)(intptr_t)i });
        else btn(body, x0, ah - 60, x1 - x0, 60, (btn_opt_t){ .label = tr("Off"), .cb = act_cooldown });
    }
    /* grandes touches */
    int qx = p ? 0 : aw + 16, qy = p ? ah + 16 : 0, qw = W - qx;
    int qh = p ? (H - qy < 560 ? H - qy : 560) : H;
    cJSON *quick = config_get("quick");
    int nq = cJSON_GetArraySize(quick);
    if (nq > 6) nq = 6;
    int rows = (nq + 1) / 2;
    int kh = (qh - 10 * rows) / (1 + rows);
    if (kh > 190) kh = 190;
    int cw = (qw - 10) / 2;
    bool vert = kh > 84;
    btn(body, qx, qy, cw, kh, (btn_opt_t){ .label = tr("Print"), .icon = "printer-3d-nozzle", .kind = K_ACCENT, .vertical = vert,
                                           .size = 22, .icon_size = 50, .cb = act_print });
    lv_obj_t *fb = btn(body, qx + cw + 10, qy, cw, kh, (btn_opt_t){ .label = tr("Filament"), .icon = "swap-horizontal", .vertical = vert,
                                                                    .size = 22, .icon_size = 50, .cb = act_filament });
    /* CFS : les 4 bobines en bas de la touche Filament */
    memset(R.sw, 0, sizeof R.sw);
    R.cfs = P.cfs.present;
    if (R.cfs) {
        int ch = kh - TH->relief, d = vert ? 16 : 12, gap = vert ? 8 : 5, rw = 4 * d + 3 * gap;
        cfs_row(btn_cap(fb), vert ? (cw - rw) / 2 : cw - rw - 12, vert ? ch - d - 10 : (ch - d) / 2, d, gap, R.sw);
        cfs_row_set(R.sw);
    }
    for (int i = 0; i < nq; i++) {
        cJSON *q = cJSON_GetArrayItem(quick, i);
        bool alone = i == nq - 1 && i % 2 == 0;   /* une touche seule sur sa ligne prend toute la largeur */
        int x = qx + (i % 2) * (cw + 10), y = qy + (1 + i / 2) * (kh + 10);
        const char *ic = jstr(q, "icon", "flash");
        btn(body, x, y, alone ? qw : cw, kh, (btn_opt_t){ .label = tr(jstr(q, "label", "")), .icon = icon(ic)[0] ? ic : "flash",
                                                          .vertical = vert, .size = 17, .icon_size = 32, .cb = act_quick, .ud = q });
    }
    R.graph = NULL;
    int gy = qy + (1 + rows) * (kh + 10);
    if (p && H - gy > 240) {
        int ids[4];
        for (int i = 0; i < n; i++) ids[i] = main_idx[i];
        R.graph = graph(body, 0, gy, W, H - gy < 420 ? H - gy : 420, ids, n);
    }
}

static void ready_refresh(unsigned ch)
{
    if (ch & CH_CFS) {
        if (R.cfs != P.cfs.present) { ui_reload_page(); return; }
        cfs_row_set(R.sw);
    }
    if (ch & CH_STATE)
        for (int i = 0; i < R.nrows; i++) heater_row_refresh(&R.rows[i]);
    if ((ch & CH_HISTORY) && R.graph) lv_obj_invalidate(R.graph);
}

/* ---------------------------------------------------------------- vue impression */
static struct {
    stage_t *stage;
    bool tuning;
    char sig[64];
    lv_obj_t *pct, *pct_sign, *rem, *eta, *took, *bar, *bar_fill, *msg;
    lv_obj_t *tval[3], *ttgt[3];
    int temps[3], ntemps;
    lv_obj_t *stats[3];
    stepper_t st_z, st_speed, st_flow, st_fan;
    lv_obj_t *k_pause, *k_adjust;
    int info_w;
    lv_obj_t *sw[4];
} V;

static void act_pause(void *ud) { (void)ud; if (!strcmp(P.s.state, "paused")) pr_resume(); else pr_pause(); }
static void act_adjust(void *ud)
{
    (void)ud;
    if (!strcmp(P.s.state, "paused")) { U.filament = true; ui_reload_page(); return; }
    V.tuning = !V.tuning;
    ui_reload_page();
}
static void do_cancel(void *ud) { (void)ud; pr_cancel(); }
static void act_cancel(void *ud)
{
    (void)ud;
    char pct[8];
    snprintf(pct, sizeof pct, "%ld", (long)floor(P.s.progress * 100));
    ui_confirm(tr("Cancel the print?"), trf("%1 will stop at %2 %. It cannot be resumed.", P.s.file, pct, NULL),
               tr("Cancel the print"), true, do_cancel, NULL);
}
static void act_done(void *ud) { (void)ud; pr_clear_job(); }
static char again_path[256];
static void do_again(void *ud) { (void)ud; pr_start(again_path); }
static void act_again(void *ud)
{
    (void)ud;
    scopy(again_path, P.s.path, sizeof again_path);
    char t[400];
    snprintf(t, sizeof t, "%s\n%s", P.s.file, tr("Make sure the bed is clear."));
    ui_confirm(tr("Print again?"), t, tr("Print"), false, do_again, NULL);
}
static void act_temp(lv_event_t *e) { ui_keypad((int)(intptr_t)lv_event_get_user_data(e)); }
static void z_minus(void *u) { (void)u; pr_babystep(-0.01); }
static void z_plus(void *u) { (void)u; pr_babystep(0.01); }
static void sp_minus(void *u) { (void)u; pr_set_speed(P.s.speed - 5); }
static void sp_plus(void *u) { (void)u; pr_set_speed(P.s.speed + 5); }
static void sp_reset(void *u) { (void)u; pr_set_speed(100); }
static void fl_minus(void *u) { (void)u; pr_set_flow(P.s.flow - 1); }
static void fl_plus(void *u) { (void)u; pr_set_flow(P.s.flow + 1); }
static void fl_reset(void *u) { (void)u; pr_set_flow(100); }
static void fan_minus(void *u) { (void)u; pr_set_fan(P.s.fan - 10); }
static void fan_plus(void *u) { (void)u; pr_set_fan(P.s.fan + 10); }

/* ce qui change la disposition : la vue est refaite quand cela bouge */
static void print_sig(char *out, size_t n)
{
    bool failed = !strcmp(P.s.state, "failed") && P.s.msg[0];
    snprintf(out, n, "%d%d%d%d%d%d", P.s.active, V.tuning, failed, !strcmp(P.s.state, "paused"), P.s.has_fan, P.cfs.present);
}

static void print_create(lv_obj_t *body)
{
    bool p = U.portrait;
    int W = U.bw, H = U.bh;
    const pstate_t *s = &P.s;
    if (strcmp(s->state, "printing")) V.tuning = V.tuning && s->active;
    print_sig(V.sig, sizeof V.sig);
    int side = p ? W : (int)(W * 0.42);
    int info_h = p ? (V.tuning ? 410 : 330) : H;
    int stage_h = p ? LV_MIN(H - info_h - 12, (int)(W * 1.15)) : H;
    V.stage = stage_create(body, 0, 0, side, stage_h);
    /* CFS : bandeau des bobines en bas de l'aperçu, la bobine en cours entourée */
    memset(V.sw, 0, sizeof V.sw);
    if (P.cfs.present) {
        int d = 22, gap = 9, pad = 8, bw = 4 * d + 3 * gap + 2 * pad, bh = d + 2 * pad;
        lv_obj_t *strip = rect(body, 10, stage_h - bh - 10, bw, bh, TH->bg, bh / 2);
        lv_obj_set_style_bg_opa(strip, 200, 0);
        lv_obj_add_flag(strip, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
        cfs_row(strip, pad, pad, d, gap, V.sw);
        cfs_row_set(V.sw);
    }
    int ix = p ? 0 : side + 18, iy = p ? stage_h + 12 : 0, iw = W - ix;
    V.info_w = iw;
    lv_obj_t *info = box(body, ix, iy, iw, info_h);
    lv_obj_add_flag(info, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    memset(V.tval, 0, sizeof V.tval);
    V.pct = NULL;
    if (!V.tuning) {
        int sp = p ? 4 : LV_MAX(4, LV_MIN(14, (H - 330) / 6));
        int y = 0;
        lv_obj_t *fn = txt_in(info, s->file, 20, TH->text, true, 0, 0, iw, lh(F_BOLD, 20), LV_TEXT_ALIGN_LEFT);
        lv_label_set_long_mode(fn, LV_LABEL_LONG_DOT);
        y += lh(F_BOLD, 20) + sp;
        /* pourcentage et temps restant */
        V.pct = num(info, "0", 104, TH->text);
        int ph = lh(F_NUM, 104);
        lv_obj_set_pos(V.pct, 0, y + (92 - ph) / 2);
        V.pct_sign = num(info, "%", 44, TH->muted);
        V.rem = num(info, "", 34, TH->text);
        V.eta = txt(info, "", 18, TH->muted);
        V.took = txt(info, "", 22, TH->muted);
        lv_obj_set_style_text_align(V.rem, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_width(V.rem, iw / 2);
        lv_obj_set_width(V.eta, iw / 2 + 40);
        lv_obj_set_style_text_align(V.eta, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_width(V.took, iw / 2 + 40);
        lv_obj_set_style_text_align(V.took, LV_TEXT_ALIGN_RIGHT, 0);
        int rh = lh(F_NUM, 34), eh = lh(F_TXT, 18);
        lv_obj_set_pos(V.rem, iw - iw / 2, y + (92 - rh - eh) / 2);
        lv_obj_set_pos(V.eta, iw - iw / 2 - 40, y + (92 - rh - eh) / 2 + rh);
        lv_obj_set_pos(V.took, iw - iw / 2 - 40, y + (92 - lh(F_TXT, 22)) / 2);
        lv_obj_set_user_data(V.pct_sign, (void *)(intptr_t)y);
        y += 92 + sp;
        V.bar = rect(info, 0, y, iw, 12, TH->raised, 6);
        V.bar_fill = rect(V.bar, 0, 0, 12, 12, state_color(), 6);
        y += 12 + sp;
        V.msg = NULL;
        if (!strcmp(s->state, "failed") && s->msg[0]) {
            V.msg = txt_wrap(info, s->msg, 16, TH->err, 0, y, iw, 2);
            y += 2 * lh(F_TXT, 16) + sp;
        }
        y += 4 + sp;
        /* températures (3 au plus) */
        V.ntemps = P.nheaters < 3 ? P.nheaters : 3;
        for (int i = 0; i < V.ntemps; i++) {
            int cw = iw / V.ntemps;
            lv_obj_t *c = box(info, i * cw, y, cw, 66);
            if (P.heaters[i].heater) {
                lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
                lv_obj_add_event_cb(c, act_temp, LV_EVENT_CLICKED, (void *)(intptr_t)i);
            }
            txt_in(c, P.heaters[i].label, 16, TH->muted, false, 0, 0, cw - 4, lh(F_TXT, 16), LV_TEXT_ALIGN_LEFT);
            V.tval[i] = num(c, "—", 34, TH->text);
            lv_obj_set_pos(V.tval[i], 0, 22);
            V.ttgt[i] = num(c, "", 20, TH->muted);
            V.temps[i] = i;
        }
        y += 66 + sp;
        if (p || H > 330) {             /* couches, vitesse, ventilateur */
            static const char *ic[3] = {"layers-outline", "speedometer", "fan"};
            int x = 0;
            for (int i = 0; i < 3; i++) {
                int bw = (iw - 36) / 3 + (i == 0 ? 30 : -15);
                lv_obj_t *c = box(info, x, y, bw, 26);
                lv_obj_t *icn = ico(c, ic[i], 20, TH->muted);
                lv_obj_set_pos(icn, 0, 2);
                V.stats[i] = txt(c, "", 18, TH->text);
                lv_obj_set_pos(V.stats[i], 26, 0);
                x += bw + 18;
            }
        } else V.stats[0] = V.stats[1] = V.stats[2] = NULL;
    } else {                            /* réglages pendant l'impression */
        int y = 0;
        V.st_z = stepper(info, 0, y, iw, tr("Z height"), z_minus, z_plus, NULL, NULL); y += 70;
        V.st_speed = stepper(info, 0, y, iw, tr("Speed"), sp_minus, sp_plus, sp_reset, NULL); y += 70;
        V.st_flow = stepper(info, 0, y, iw, tr("Flow"), fl_minus, fl_plus, fl_reset, NULL); y += 70;
        V.st_fan.root = NULL;
        if (s->has_fan) V.st_fan = stepper(info, 0, y, iw, tr("Fan"), fan_minus, fan_plus, NULL, NULL);
    }
    /* touches du bas */
    int ky = info_h - 64;
    V.k_pause = V.k_adjust = NULL;
    if (s->active) {
        int kw = (iw - 20) / 3, fs = kw < 135 ? 16 : 18;
        bool paused = !strcmp(s->state, "paused");
        V.k_pause = btn(info, 0, ky, kw, 64, (btn_opt_t){ .label = paused ? tr("Resume") : tr("Pause"), .icon = paused ? "play" : "pause",
                                                         .kind = K_ACCENT, .size = fs, .icon_size = 22, .cb = act_pause });
        V.k_adjust = btn(info, kw + 10, ky, kw, 64, (btn_opt_t){ .label = paused ? tr("Filament") : tr("Adjust"),
                                                                .icon = paused ? "swap-horizontal" : "tune-variant",
                                                                .on = V.tuning && !paused, .size = fs, .icon_size = 22,
                                                                .cb = act_adjust });
        btn(info, 2 * (kw + 10), ky, kw, 64, (btn_opt_t){ .label = tr("Cancel"), .icon = "stop", .size = fs, .icon_size = 22,
                                                         .cb = act_cancel });
    } else {
        int kw = (iw - 10) / 2;
        btn(info, 0, ky, kw, 64, (btn_opt_t){ .label = tr("Done"), .icon = "check", .kind = K_ACCENT, .cb = act_done });
        btn(info, kw + 10, ky, kw, 64, (btn_opt_t){ .label = tr("Print again"), .icon = "restart", .cb = act_again });
    }
}

static void print_refresh(unsigned ch)
{
    const pstate_t *s = &P.s;
    char sig[64];
    print_sig(sig, sizeof sig);
    if (strcmp(sig, V.sig)) { ui_reload_page(); return; }
    if (V.stage) stage_update(V.stage);
    if (ch & CH_CFS) cfs_row_set(V.sw);
    if (!(ch & CH_STATE)) return;
    char b[64];
    if (V.pct) {
        set_text(V.pct, fmt(b, sizeof b, "%ld", (long)floor(s->progress * 100)));
        lv_obj_update_layout(V.pct);
        int y0 = (int)(intptr_t)lv_obj_get_user_data(V.pct_sign);
        int ph = lh(F_NUM, 104), sh = lh(F_NUM, 44);
        /* « % » posé sur la ligne de base des grands chiffres */
        lv_obj_set_pos(V.pct_sign, lv_obj_get_width(V.pct) + 4,
                       y0 + (92 - ph) / 2 + font(F_NUM, 104)->line_height - font(F_NUM, 104)->base_line -
                       (font(F_NUM, 44)->line_height - font(F_NUM, 44)->base_line) + (ph - sh) * 0);
        show(V.rem, s->active);
        show(V.eta, s->active);
        show(V.took, !s->active);
        set_text(V.rem, s->remaining);
        set_text(V.eta, trf("done around %1", s->eta, NULL));
        set_text(V.took, trf("took %1", s->elapsed, NULL));
        int w = (int)(V.info_w * s->progress);
        lv_obj_set_width(V.bar_fill, w < 12 ? 12 : w);
        lv_obj_set_style_bg_color(V.bar_fill, C(state_color()), 0);
        for (int i = 0; i < V.ntemps; i++) {
            const temp_t *t = &s->temps[V.temps[i]];
            set_text(V.tval[i], t->has ? fmt(b, sizeof b, "%ld°", lround(t->t)) : "—");
            lv_obj_update_layout(V.tval[i]);
            bool tg = t->target > 0 && V.ntemps < 4;
            show(V.ttgt[i], tg);
            if (tg) {
                set_text(V.ttgt[i], fmt(b, sizeof b, "/ %ld", lround(t->target)));
                int bl = font(F_NUM, 34)->line_height - font(F_NUM, 34)->base_line;
                int bl2 = font(F_NUM, 20)->line_height - font(F_NUM, 20)->base_line;
                lv_obj_set_pos(V.ttgt[i], lv_obj_get_width(V.tval[i]) + 5, 22 + bl - bl2);
            }
        }
        if (V.stats[0]) {
            if (s->layers > 0) {
                char a[12], c[12];
                snprintf(a, sizeof a, "%d", s->layer);
                snprintf(c, sizeof c, "%d", s->layers);
                set_text(V.stats[0], trf("%1 of %2", a, c, NULL));
            } else set_text(V.stats[0], "—");
            set_text(V.stats[1], fmt(b, sizeof b, "%d %%", s->speed));
            set_text(V.stats[2], fmt(b, sizeof b, "%d %%", s->fan));
        }
    } else {
        set_text(V.st_z.value, fmt(b, sizeof b, "%s%.3f mm", s->zoff > 0 ? "+" : "", s->zoff));
        set_text(V.st_speed.value, fmt(b, sizeof b, "%d %%", s->speed));
        set_color(V.st_speed.value, s->speed != 100 ? TH->accentInk : TH->text);
        set_text(V.st_flow.value, fmt(b, sizeof b, "%d %%", s->flow));
        set_color(V.st_flow.value, s->flow != 100 ? TH->accentInk : TH->text);
        if (V.st_fan.root) set_text(V.st_fan.value, fmt(b, sizeof b, "%d %%", s->fan));
    }
}

/* ---------------------------------------------------------------- vue filament */
static struct {
    int mats[5]; char matlab[5][48]; int nmats;
    int temp;
    double start;
    lv_obj_t *deg, *pick, *work, *foot_txt, *more, *w_feed, *w_text, *w_bar, *w_fill, *w_cancel;
    char sig[48];
    int tab;                    /* 0 : CFS, 1 : extrudeur (chargement à la main) */
    lv_obj_t *cfs_unload, *cfs_refresh;
} F;

static void fil_back(void *ud) { (void)ud; pr_cancel_filament(); pr_filament_seen(); U.filament = false; ui_reload_page(); }
static void fil_mat(int i, void *ud) { (void)ud; F.temp = F.mats[i]; }
static void fil_load(void *ud) { (void)ud; pr_start_filament("load", F.temp); }
static void fil_unload(void *ud) { (void)ud; pr_start_filament("unload", F.temp); }
static void fil_cancel(void *ud) { (void)ud; pr_cancel_filament(); }
static void fil_more(void *ud) { (void)ud; pr_extrude(20); }
/* la buse chauffe encore : par l'écran (étape heat), ou par la macro de chargement elle-même */
static bool fil_heating(void) { return !strcmp(P.fil.stage, "heat") || (!strcmp(P.fil.stage, "move") && !P.fil.hot); }
static double fil_goal(void)
{
    if (P.fil.target > 0) return P.fil.target;
    int ex = heater_index("extruder");
    return ex >= 0 ? P.s.temps[ex].target : 0;
}
static void fil_tab(int i, void *ud) { (void)ud; F.tab = i; ui_reload_page(); }

/* ---------- CFS */
static int cfs_pick;
static const char *slot_letter(int i) { static const char *L[4] = {"A", "B", "C", "D"}; return L[i & 3]; }
static bool cfs_busy(void) { return !strcmp(P.s.state, "printing"); }
static void slot_title(const cfs_slot_t *s, char *out, size_t n)
{
    if (s->kind == SLOT_EMPTY) snprintf(out, n, "%s", tr("Empty"));
    else if (s->kind == SLOT_UNSET) snprintf(out, n, "%s", tr("Unknown spool"));
    else snprintf(out, n, "%s", s->name[0] ? s->name : s->material);
}
static void do_cfs_load(void *ud) { (void)ud; pr_cfs_load(cfs_pick); ui_toast(tr("Command sent to the CFS."), "info"); }
static void cfs_slot_tap(void *ud)
{
    int i = (int)(intptr_t)ud;
    const cfs_slot_t *s = &P.cfs.slot[i];
    if (!cfs_actions_allowed()) { ui_toast(tr("Read only: loading is turned off (cfs_actions)."), "info"); return; }
    if (cfs_busy()) { ui_toast(tr("Not available while printing."), "info"); return; }
    if (s->kind == SLOT_EMPTY) { ui_toast(tr("This slot is empty."), "info"); return; }
    cfs_pick = i;
    char t[96], body[160];
    slot_title(s, t, sizeof t);
    snprintf(body, sizeof body, "%s\n%s", t, tr("The CFS unloads the current filament, then feeds this one to the nozzle."));
    ui_confirm(trf("Load slot %1?", slot_letter(i), NULL), body, tr("Load"), false, do_cfs_load, NULL);
}
static void do_cfs_unload(void *ud) { (void)ud; pr_cfs_unload(); ui_toast(tr("Command sent to the CFS."), "info"); }
static void cfs_unload_tap(void *ud)
{
    (void)ud;
    ui_confirm(tr("Unload the filament?"), tr("The CFS pulls the filament back out of the nozzle into its slot."), tr("Unload"), false,
               do_cfs_unload, NULL);
}
static void cfs_refresh_tap(void *ud) { (void)ud; pr_cfs_refresh(); ui_toast(tr("Reading the spools…"), "info"); }

static void cfs_create(lv_obj_t *area, int W, int H)
{
    bool p = U.portrait;
    int footh = 58, gap = 12;
    int cols = p ? 2 : 4, rows = p ? 2 : 1;
    int cw = (W - (cols - 1) * gap) / cols;
    int ch = (H - footh - gap - (rows - 1) * gap) / rows;
    if (ch > 300) ch = 300;
    bool can = cfs_actions_allowed() && !cfs_busy();
    for (int i = 0; i < 4; i++) {
        const cfs_slot_t *s = &P.cfs.slot[i];
        int x = (i % cols) * (cw + gap), y = (i / cols) * (ch + gap);
        lv_obj_t *b = btn(area, x, y, cw, ch, (btn_opt_t){ .cb = cfs_slot_tap, .ud = (void *)(intptr_t)i });
        if (!can || s->kind == SLOT_EMPTY) lv_obj_set_style_opa(b, s->kind == SLOT_EMPTY ? 150 : LV_OPA_COVER, 0);
        lv_obj_t *c = btn_cap(b);
        int inner = ch - TH->relief;
        bool act = P.cfs.active == i;
        if (act) {          /* cadre de la bobine en cours */
            lv_obj_t *fr = box(c, 0, 0, cw, inner);
            lv_obj_set_style_border_width(fr, 3, 0);
            lv_obj_set_style_border_color(fr, C(TH->accentInk), 0);
            lv_obj_set_style_radius(fr, TH->radius, 0);
        }
        int lhb = lh(F_BOLD, 22);
        txt_in(c, slot_letter(i), 22, act ? TH->accentInk : TH->muted, true, 12, 8, 30, lhb, LV_TEXT_ALIGN_LEFT);
        if (act) txt_in(c, tr("In use"), 15, TH->accentInk, false, 40, 8, cw - 52, lhb, LV_TEXT_ALIGN_RIGHT);
        int d = LV_MIN(cw - 40, inner - 8 - lhb - 3 * lh(F_TXT, 16) - 30);
        if (d > 76) d = 76;
        if (d < 28) d = 28;
        /* pastille et textes centrés sous la lettre */
        int nl = 1 + (s->kind != SLOT_EMPTY) + (s->kind == SLOT_DEFINED && s->remain > 0);
        int body_h = d + 10 + lh(F_BOLD, 19) + 2 + (nl - 1) * lh(F_TXT, 15);
        int top = 8 + lhb + 4;
        int sy = top + LV_MAX(0, (inner - top - 8 - body_h) / 2);
        lv_obj_t *sw = swatch(c, (cw - d) / 2, sy, d);
        swatch_set(sw, s, false);
        int ty = sy + d + 10;
        char t[96], sub[96], rem[48];
        slot_title(s, t, sizeof t);
        sub[0] = rem[0] = 0;
        if (s->kind == SLOT_DEFINED) {
            if (s->material[0] && s->brand[0] && strcasecmp(s->material, t)) snprintf(sub, sizeof sub, "%s · %s", s->brand, s->material);
            else if (s->brand[0]) snprintf(sub, sizeof sub, "%s", s->brand);
            else if (s->material[0] && strcasecmp(s->material, t)) snprintf(sub, sizeof sub, "%s", s->material);
        } else if (s->kind == SLOT_UNSET) snprintf(sub, sizeof sub, "%s", tr("No RFID tag"));
        if (s->kind != SLOT_EMPTY && s->remain > 0) {
            char m[16];
            snprintf(m, sizeof m, "%d", s->remain);
            snprintf(rem, sizeof rem, "%s", trf("about %1 m left", m, NULL));
        }
        lv_obj_t *l = txt_in(c, t, 19, s->kind == SLOT_EMPTY ? TH->muted : TH->text, true, 8, ty, cw - 16, lh(F_BOLD, 19),
                             LV_TEXT_ALIGN_CENTER);
        (void)l;
        ty += lh(F_BOLD, 19) + 2;
        if (sub[0]) { txt_in(c, sub, 15, TH->muted, false, 8, ty, cw - 16, lh(F_TXT, 15), LV_TEXT_ALIGN_CENTER); ty += lh(F_TXT, 15); }
        if (rem[0] && ty + lh(F_TXT, 15) <= inner - 4)
            txt_in(c, rem, 15, TH->muted, false, 8, ty, cw - 16, lh(F_TXT, 15), LV_TEXT_ALIGN_CENTER);
    }
    /* pied : explication et touches */
    int fy = rows * ch + (rows - 1) * gap + gap;
    int bw = 0;
    F.cfs_unload = F.cfs_refresh = NULL;
    int nb = (P.cfs_refresh_macro ? 1 : 0) + (cfs_actions_allowed() && P.cfs_unload_macro ? 1 : 0);
    int kw = p ? (W - 12) / 2 : 190;
    if (cfs_actions_allowed() && P.cfs_unload_macro) {
        bw += kw + 12;
        F.cfs_unload = btn(area, W - bw + 12, fy, kw, 56, (btn_opt_t){ .label = tr("Unload"), .icon = "tray-arrow-up",
                                                                      .cb = cfs_unload_tap });
        btn_set_enabled(F.cfs_unload, !cfs_busy());
    }
    if (P.cfs_refresh_macro) {
        bw += kw + 12;
        F.cfs_refresh = btn(area, W - bw + 12, fy, kw, 56, (btn_opt_t){ .label = tr("Read spools"), .icon = "refresh",
                                                                       .cb = cfs_refresh_tap });
        btn_set_enabled(F.cfs_refresh, !P.s.active);
    }
    const char *msg = !cfs_actions_allowed() ? tr("Read only: loading is turned off (cfs_actions).")
                      : cfs_busy() ? tr("Not available while printing.")
                                   : tr("Tap a slot to load it.");
    if (p && nb == 2) txt_wrap(area, msg, 17, TH->muted, 0, fy + 56 + 10, W, 2);
    else txt_wrap(area, msg, 17, TH->muted, 0, fy + 4, W - bw - (bw ? 0 : 0), 2);
}

static void fil_sig(char *out, size_t n)
{
    bool working = !strcmp(P.fil.stage, "heat") || !strcmp(P.fil.stage, "move");
    snprintf(out, n, "%d%s%s%d%d%d%d", working, P.fil.stage, P.fil.action, P.macros_heat, P.cfs.present, F.tab, P.fil.hot);
}

static void filament_create(lv_obj_t *body)
{
    bool p = U.portrait;
    int W = U.bw, H = U.bh;
    int ex = heater_index("extruder");
    /* consigne à l'ouverture : celle de l'impression en pause */
    if (!F.sig[0]) {
        F.start = ex >= 0 ? P.s.temps[ex].target : 0;
        F.tab = 0;                      /* avec un CFS, on ouvre sur ses bobines */
    }
    if (!P.cfs.present) F.tab = 1;
    fil_sig(F.sig, sizeof F.sig);
    bool working = !strcmp(P.fil.stage, "heat") || !strcmp(P.fil.stage, "move");
    lv_obj_t *back = btn(body, 0, 1, 130, 50, (btn_opt_t){ .label = tr("Back"), .icon = "chevron-left", .cb = fil_back });
    btn_set_enabled(back, strcmp(P.fil.stage, "move") != 0);
    if (P.cfs.present && !working) {
        const char *tabs[2] = { "CFS", tr("Extruder") };
        int tw = LV_MIN(W - 144 - 110 - 12, 380);
        choice(body, 144, 1, tw, 50, 18, tabs, 2, F.tab, fil_tab, NULL);
    } else txt_in(body, tr("Filament"), 24, TH->text, true, 144, 0, W - 144 - 110, 52, LV_TEXT_ALIGN_LEFT);
    F.deg = num(body, "", 38, TH->text);
    lv_obj_set_width(F.deg, 110);
    lv_obj_set_style_text_align(F.deg, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(F.deg, W - 110, (52 - lh(F_NUM, 38)) / 2);
    F.pick = F.work = NULL;
    F.cfs_unload = F.cfs_refresh = NULL;
    if (!working && F.tab == 0) {
        lv_obj_t *a = box(body, 0, 64, W, H - 64);
        lv_obj_add_flag(a, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
        cfs_create(a, W, H - 64);
    } else if (!working) {
        F.pick = box(body, 0, 64, W, H - 64);
        lv_obj_add_flag(F.pick, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
        int y = 0;
        if (P.macros_heat) {
            txt_wrap(F.pick, tr("Your Klipper macros set the temperature themselves."), 18, TH->muted, 0, 0, W, 2);
        } else {
            F.nmats = 0;
            int now = (int)lround(F.start);
            if (now >= P.min_extrude) {
                F.mats[F.nmats] = now;
                snprintf(F.matlab[F.nmats++], 48, "%s %d°", tr("Current"), now);
            }
            for (int i = 0; i < P.nmaterials && F.nmats < 4; i++) {
                if (P.materials[i].temp == now) continue;
                F.mats[F.nmats] = P.materials[i].temp;
                snprintf(F.matlab[F.nmats++], 48, "%s %d°", P.materials[i].name, P.materials[i].temp);
            }
            bool known = false;
            for (int i = 0; i < F.nmats; i++) if (F.mats[i] == F.temp) known = true;
            if (!known) F.temp = F.nmats ? F.mats[0] : 200;
            const char *labs[5];
            int cur = 0;
            for (int i = 0; i < F.nmats; i++) { labs[i] = F.matlab[i]; if (F.mats[i] == F.temp) cur = i; }
            if (F.nmats) choice(F.pick, 0, 0, W, 62, p && F.nmats > 3 ? 15 : 18, labs, F.nmats, cur, fil_mat, NULL);
        }
        y = 62 + 12;
        int footh = 58;
        int kh = p ? 130 : LV_MAX(110, H - 64 - 62 - 12 - 12 - footh - 12);
        if (p) {
            btn(F.pick, 0, y, W, kh, (btn_opt_t){ .label = tr("Load"), .icon = "tray-arrow-down", .kind = K_ACCENT, .size = 26,
                                                  .icon_size = 56, .cb = fil_load });
            btn(F.pick, 0, y + kh + 12, W, kh, (btn_opt_t){ .label = tr("Unload"), .icon = "tray-arrow-up", .size = 26,
                                                            .icon_size = 56, .cb = fil_unload });
            y += 2 * kh + 24;
        } else {
            int cw = (W - 12) / 2;
            btn(F.pick, 0, y, cw, kh, (btn_opt_t){ .label = tr("Load"), .icon = "tray-arrow-down", .kind = K_ACCENT, .vertical = true,
                                                   .size = 26, .icon_size = 56, .cb = fil_load });
            btn(F.pick, cw + 12, y, cw, kh, (btn_opt_t){ .label = tr("Unload"), .icon = "tray-arrow-up", .vertical = true,
                                                         .size = 26, .icon_size = 56, .cb = fil_unload });
            y += kh + 12;
        }
        bool loaded = !strcmp(P.fil.stage, "done") && !strcmp(P.fil.action, "load");
        int tw = loaded ? W - 190 - 12 : W;
        F.foot_txt = txt_wrap(F.pick, "", 18, TH->muted, 0, y + 4, tw, 2);
        F.more = NULL;
        if (loaded)
            F.more = btn(F.pick, W - 190, y, 190, 56, (btn_opt_t){ .label = tr("Purge more"), .icon = "water-percent", .cb = fil_more });
    } else {
        /* en cours : l'extrudeur à gauche (en haut en portrait), l'étape à côté */
        bool p = U.portrait;
        int top = 64, AH = H - top;
        F.work = box(body, 0, top, W, AH);
        lv_obj_add_flag(F.work, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
        int fw = p ? W : (int)(W * 0.45), fh = p ? (int)(AH * 0.62) : AH;
        F.w_feed = feed_create(F.work, 0, 0, fw, fh);
        bool heating = fil_heating(), cancel = !strcmp(P.fil.stage, "heat");
        int cx = p ? 0 : fw + 18, cw = W - cx;
        int total = 2 * lh(F_BOLD, 26) + (heating ? 16 + 14 : 0) + (cancel ? 16 + 60 : 0);
        int y = p ? fh + 14 : LV_MAX(0, (AH - total) / 2);
        F.w_text = txt_wrap(F.work, "", 26, TH->text, cx, y, cw, 2);
        lv_obj_set_style_text_font(F.w_text, font(F_BOLD, 26), 0);
        lv_obj_set_style_text_align(F.w_text, p ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT, 0);
        y += 2 * lh(F_BOLD, 26) + 16;
        F.w_bar = F.w_fill = F.w_cancel = NULL;
        if (heating) {
            F.w_bar = rect(F.work, cx, y, cw, 14, TH->raised, 7);
            F.w_fill = rect(F.w_bar, 0, 0, 14, 14, TH->hot, 7);
            y += 14 + 16;
        }
        if (cancel) {
            int bw = LV_MIN(cw, 220);
            F.w_cancel = btn(F.work, p ? cx + (cw - bw) / 2 : cx, y, bw, 60, (btn_opt_t){ .label = tr("Cancel"), .icon = "close", .cb = fil_cancel });
        }
    }
}

static void filament_refresh(unsigned ch)
{
    char sig[48];
    fil_sig(sig, sizeof sig);
    if (strcmp(sig, F.sig)) { ui_reload_page(); return; }
    if ((ch & CH_CFS) && F.tab == 0 && P.cfs.present) { ui_reload_page(); return; }
    if (F.tab == 0 && (ch & CH_STATE)) {
        bool busy = cfs_busy();
        if (F.cfs_unload) btn_set_enabled(F.cfs_unload, !busy);
        if (F.cfs_refresh) btn_set_enabled(F.cfs_refresh, !P.s.active);
    }
    int ex = heater_index("extruder");
    const temp_t *t = ex >= 0 ? &P.s.temps[ex] : NULL;
    char b[48];
    set_text(F.deg, fmt(b, sizeof b, "%ld°", t ? lround(t->t) : 0));
    set_color(F.deg, t && t->target > 0 ? TH->hot : TH->text);
    if (F.pick) {
        bool low = (strchr(P.s.homed, 'z') != NULL) && P.s.pos[2] < 10;
        bool loaded = !strcmp(P.fil.stage, "done") && !strcmp(P.fil.action, "load");
        const char *msg = loaded ? tr("Filament loaded.") : !strcmp(P.fil.stage, "done") ? tr("Filament released: pull it out.")
                          : low ? tr("The nozzle is close to the bed: raise it first.")
                                : tr("To load, push the filament into the extruder first.");
        set_text(F.foot_txt, msg);
        set_color(F.foot_txt, !strcmp(P.fil.stage, "done") ? TH->ok : low ? TH->hot : TH->muted);
        if (F.more) btn_set_enabled(F.more, P.s.can_extrude);
    }
    if (F.work) {
        bool heating = fil_heating();
        double goal = fil_goal();
        char tg[12];
        snprintf(tg, sizeof tg, "%ld", lround(goal));
        /* la buse a sa température, la macro attend encore qu'elle se stabilise */
        bool settling = !strcmp(P.fil.stage, "move") && !P.fil.hot && goal > 0 && t && t->t >= goal - 2;
        set_text(F.w_text, settling ? tr("Temperature settling")
                           : !heating ? (!strcmp(P.fil.action, "load") ? tr("Loading filament") : tr("Unloading filament"))
                           : goal > 0 ? trf("Nozzle heating to %1°", tg, NULL) : tr("Nozzle heating"));
        double now_t = t ? t->t : 0;
        feed_set(F.w_feed, strcmp(P.fil.action, "unload") != 0, true, P.fil.feed, P.fil.feed != 0 && !U.asleep,
                 heating ? CLAMP((now_t - 30) / LV_MAX(1.0, (goal > 0 ? goal : 200) - 30), 0.0, 1.0) : 1.0);
        if (F.w_bar) lv_obj_set_style_opa(F.w_bar, goal > 0 ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        if (F.w_fill && t) {
            double k = goal > 0 ? t->t / goal : 0;
            int w = (int)(lv_obj_get_width(F.w_bar) * CLAMP(k, 0.0, 1.0));
            lv_obj_set_width(F.w_fill, w < 14 ? 14 : w);
        }
    }
}

/* ---------------------------------------------------------------- accueil : choix de la vue */
static int home_shown = -1;
static void home_deleted(lv_event_t *e)
{
    (void)e;
    if (V.stage) { stage_delete(V.stage); V.stage = NULL; }
    if (home_shown == V_FILAMENT && !U.filament) pr_filament_seen();
    home_shown = -1;
}

static void home_create(lv_obj_t *body)
{
    lv_obj_t *root = box(body, 0, 0, U.bw, U.bh);
    lv_obj_add_flag(root, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_add_event_cb(root, home_deleted, LV_EVENT_DELETE, NULL);
    int v = home_view();
    if (v != V_FILAMENT) F.sig[0] = 0;          /* la page Filament reprendra la consigne actuelle */
    if (v != V_PRINT) V.tuning = false;
    home_shown = v;
    if (v == V_FILAMENT) filament_create(root);
    else if (v == V_PRINT) print_create(root);
    else ready_create(root);
    if (v == V_READY) ready_refresh(CH_STATE);
    else if (v == V_PRINT) print_refresh(CH_STATE);
    else filament_refresh(CH_STATE);
}

static void home_refresh(unsigned ch)
{
    if (home_shown == V_FILAMENT) filament_refresh(ch);
    else if (home_shown == V_PRINT) print_refresh(ch);
    else ready_refresh(ch);
}

const page_t PAGE_HOME = { home_create, home_refresh };

/* ============================================================ chauffe */
static struct { heater_row_t rows[MAX_HEATERS]; int n; lv_obj_t *graph; } T;

static void heat_create(lv_obj_t *body)
{
    bool p = U.portrait;
    int W = U.bw, H = U.bh;
    int gw = p ? W : W / 2, gh = p ? (int)(H * 0.36) : H - 68;
    int ids[6], n = P.nheaters < 6 ? P.nheaters : 6;
    for (int i = 0; i < n; i++) ids[i] = i;
    T.graph = graph(body, 0, 0, gw, gh, ids, n);
    int py = p ? H - 58 : gh + 10;
    int np = P.npresets < 3 ? P.npresets : 3, nk = np + 1;
    for (int i = 0; i < nk; i++) {
        int x0 = (gw + 8) * i / nk, x1 = (gw + 8) * (i + 1) / nk - 8;
        if (i < np) btn(body, x0, py, x1 - x0, 58, (btn_opt_t){ .label = P.presets[i].name, .cb = act_preset, .ud = (void *)(intptr_t)i });
        else btn(body, x0, py, x1 - x0, 58, (btn_opt_t){ .label = tr("Off"), .cb = act_cooldown });
    }
    int lx = p ? 0 : gw + 14, ly = p ? gh + 10 : 0;
    lv_obj_t *list = scroller(body, lx, ly, W - lx, p ? py - ly - 8 : H);
    int y = 0;
    T.n = P.nheaters;
    for (int i = 0; i < P.nheaters; i++) {
        bool compact = !P.heaters[i].heater;
        int rh = compact ? 52 : 66;
        lv_obj_t *pn = panel(list, 0, y, W - lx, rh + 8);
        lv_obj_add_flag(pn, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
        rect(pn, 0, 12, 4, rh + 8 - 24, TH->series[i % 6], 2);
        heater_row(&T.rows[i], pn, 12, 4, W - lx - 20, rh, i, compact);
        y += rh + 8 + 8;
    }
}

static void heat_refresh(unsigned ch)
{
    if (ch & CH_STATE) for (int i = 0; i < T.n; i++) heater_row_refresh(&T.rows[i]);
    if (ch & CH_HISTORY) lv_obj_invalidate(T.graph);
}

const page_t PAGE_HEAT = { heat_create, heat_refresh };

/* ============================================================ déplacer */
static struct {
    double step, len;
    lv_obj_t *keys[12], *pos[3], *ext, *ret, *cold, *own[2], *home_all, *release;
    char sig[16];
} M = { .step = 10, .len = 10 };

static bool has_axis(char a) { return strcmp(P.s.state, "printing") && strchr(P.s.homed, a); }
static void mv(void *ud)
{
    int k = (int)(intptr_t)ud;
    double s = M.step;
    switch (k) {
    case 0: pr_move('Y', s); break;
    case 1: pr_move('Z', s > 25 ? 25 : s); break;
    case 2: pr_move('X', -s); break;
    case 3: pr_gcode("G28"); break;
    case 4: pr_move('X', s); break;
    case 5: pr_gcode("G28 Z"); break;
    case 6: pr_gcode("G28 X Y"); break;
    case 7: pr_move('Y', -s); break;
    case 8: pr_gcode("M84"); break;
    case 9: pr_move('Z', s > 25 ? -25 : -s); break;
    }
}
static const double STEPS[5] = {0.1, 1, 10, 25, 50};
static const double LENS[4] = {5, 10, 25, 50};
static void set_step(int i, void *ud) { (void)ud; M.step = STEPS[i]; }
static void set_len(int i, void *ud) { (void)ud; M.len = LENS[i]; }
static void ext(void *ud) { pr_extrude(ud ? -M.len : M.len); }
static void own_macro_run(void *ud) { pr_gcode(P.move_macros[(int)(intptr_t)ud].name); }
static void own_macro(void *ud)
{
    int i = (int)(intptr_t)ud;
    if (P.move_macro_ask[i]) ui_confirm(P.move_macros[i].label, "", tr("Run"), false, own_macro_run, ud);
    else own_macro_run(ud);
}

static void move_create(lv_obj_t *body)
{
    bool p = U.portrait;
    int W = U.bw, H = U.bh;
    memset(M.keys, 0, sizeof M.keys);
    M.ext = NULL;
    snprintf(M.sig, sizeof M.sig, "%d", !strcmp(P.s.state, "printing"));
    if (!strcmp(P.s.state, "printing")) {
        lv_obj_t *l = txt_wrap(body, tr("Printing. Pause to move the head or the filament."), 20, TH->text, 20, 0, W - 40, 0);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(l, LV_ALIGN_CENTER, 0, 0);
        return;
    }
    int k = p ? (W - 24) / 4 : LV_MIN((int)(W * 0.6 - 24) / 4, (H - 62 - 16) / 3);
    int kh = p ? 84 : k;
    /* -1 : case vide */
    static const struct { int code; const char *icon, *label; } PAD[12] = {
        {-1, 0, 0}, {0, "chevron-up", "Y+"}, {-1, 0, 0}, {1, "arrow-up", "Z+"},
        {2, "chevron-left", "X−"}, {3, "home", NULL}, {4, "chevron-right", "X+"}, {5, "home-outline", "Z"},
        {6, "home-outline", "X Y"}, {7, "chevron-down", "Y−"}, {8, "engine-off", NULL}, {9, "arrow-down", "Z−"}};
    for (int i = 0; i < 12; i++) {
        if (PAD[i].code < 0) continue;
        const char *lab = PAD[i].label ? PAD[i].label : PAD[i].code == 3 ? tr("All") : tr("Release");
        M.keys[i] = btn(body, (i % 4) * (k + 8), (i / 4) * (kh + 8), k, kh,
                        (btn_opt_t){ .label = lab, .icon = PAD[i].icon, .vertical = true, .size = PAD[i].code == 8 ? 14 : 16,
                                     .cb = mv, .ud = (void *)(intptr_t)PAD[i].code });
    }
    M.home_all = M.keys[5];
    M.release = M.keys[10];
    int padw = 4 * k + 24, padh = 3 * kh + 16;
    const char *sl[5] = {"0.1", "1", "10", "25", "50"};
    int si = 2;
    for (int i = 0; i < 5; i++) if (STEPS[i] == M.step) si = i;
    choice(body, 0, padh + 12, padw, 50, 17, sl, 5, si, set_step, NULL);
    int capy = padh + 12 + 50 + 2;
    if (p) txt_in(body, tr("Steps in millimetres, limited to 25 on Z"), 15, TH->muted, false, 0, capy, padw, 22, LV_TEXT_ALIGN_LEFT);
    int sx = p ? 0 : padw + 18, sy = p ? capy + 26 : 0, sw = W - sx;
    int y = sy;
    static const char *ax[3] = {"X", "Y", "Z"};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *l = txt(body, ax[i], 15, TH->muted);
        lv_obj_set_pos(l, sx + i * sw / 3, y);
        M.pos[i] = num(body, "?", 27, TH->text);
        lv_obj_set_pos(M.pos[i], sx + i * sw / 3, y + lh(F_TXT, 15));
    }
    y += lh(F_TXT, 15) + lh(F_NUM, 27) + 8;
    lv_obj_t *fl = txt(body, tr("Filament (mm)"), 17, TH->muted);
    lv_obj_set_pos(fl, sx, y);
    y += lh(F_TXT, 17) + 8;
    const char *ll[4] = {"5", "10", "25", "50"};
    int li = 1;
    for (int i = 0; i < 4; i++) if (LENS[i] == M.len) li = i;
    choice(body, sx, y, sw, 50, 17, ll, 4, li, set_len, NULL);
    y += 50 + 8;
    int hw = (sw - 8) / 2;
    M.ext = btn(body, sx, y, hw, 66, (btn_opt_t){ .label = tr("Extrude"), .icon = "tray-arrow-down", .size = 16, .cb = ext });
    M.ret = btn(body, sx + hw + 8, y, hw, 66, (btn_opt_t){ .label = tr("Retract"), .icon = "tray-arrow-up", .size = 16, .cb = ext, .ud = (void *)1 });
    y += 66 + 8;
    M.cold = txt_wrap(body, tr("Nozzle too cold: heat it to move the filament."), 16, TH->hot, sx, y, sw, 2);
    int cold_h = 2 * lh(F_TXT, 16) + 8;
    /* macros de la machine, par exemple CHANGEMENT_PEI */
    int oy = y + cold_h;
    int cols = p ? LV_MAX(1, P.nmove_macros) : 1;
    M.own[0] = M.own[1] = NULL;
    for (int i = 0; i < P.nmove_macros; i++) {
        int cw = (sw - 8 * (cols - 1)) / cols;
        M.own[i] = btn(body, sx + (i % cols) * (cw + 8), oy + (i / cols) * 68, cw, 60,
                       (btn_opt_t){ .label = P.move_macros[i].label, .icon = "swap-horizontal", .size = 18, .cb = own_macro,
                                    .ud = (void *)(intptr_t)i });
    }
}

static void move_refresh(unsigned ch)
{
    if (!(ch & CH_STATE)) return;
    char sig[16];
    snprintf(sig, sizeof sig, "%d", !strcmp(P.s.state, "printing"));
    if (strcmp(sig, M.sig)) { ui_reload_page(); return; }
    if (!M.ext) return;
    static const int AX[12] = {0, 'y', 0, 'z', 'x', 0, 'x', 'Z', 0, 'y', 0, 'z'};
    for (int i = 0; i < 12; i++) {
        if (!M.keys[i] || !AX[i]) continue;
        bool en = AX[i] == 'Z' ? has_axis('x') && has_axis('y') : has_axis((char)AX[i]);
        btn_set_enabled(M.keys[i], en);
    }
    btn_set_kind(M.home_all, P.s.all_homed ? K_NORMAL : K_ACCENT);
    btn_set_enabled(M.release, strcmp(P.s.state, "paused") != 0);
    static const char axn[3] = {'x', 'y', 'z'};
    char b[24];
    for (int i = 0; i < 3; i++) set_text(M.pos[i], has_axis(axn[i]) ? fmt(b, sizeof b, "%.1f", P.s.pos[i]) : "?");
    btn_set_enabled(M.ext, P.s.can_extrude);
    btn_set_enabled(M.ret, P.s.can_extrude);
    show(M.cold, !P.s.can_extrude);
    for (int i = 0; i < P.nmove_macros; i++)
        if (M.own[i]) btn_set_enabled(M.own[i], !P.s.busy && strcmp(P.s.state, "paused"));
}

const page_t PAGE_MOVE = { move_create, move_refresh };

/* ============================================================ fichiers */
typedef struct {
    lv_obj_t *card, *img, *ph;
    uint8_t *pix;
    lv_image_dsc_t dsc;
    int pw, ph_h;
    bool asked;
} fcard_t;

static struct {
    lv_obj_t *grid;
    fcard_t cards[MAX_FILES + MAX_DIRS];
    int n, ndirs;
    int cell_h;
    char path[256];
} FL;

static void card_img(uint8_t *pix, int w, int h, void *ctx)
{
    fcard_t *c = ctx;
    if (!pix) return;
    double r = fmin((double)c->pw / w, (double)c->ph_h / h);
    int dw = LV_MAX(1, (int)(w * r)), dh = LV_MAX(1, (int)(h * r));
    c->pix = scale_bgra(pix, w, h, dw, dh);
    free(pix);
    memset(&c->dsc, 0, sizeof c->dsc);
    c->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    c->dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
    c->dsc.header.w = dw;
    c->dsc.header.h = dh;
    c->dsc.header.stride = dw * 4;
    c->dsc.data = c->pix;
    c->dsc.data_size = (uint32_t)(dw * dh * 4);
    c->img = lv_image_create(c->card);
    lv_image_set_src(c->img, &c->dsc);
    lv_obj_set_pos(c->img, 10 + (c->pw - dw) / 2, 8 + (c->ph_h - dh) / 2);
    lv_obj_add_flag(c->img, LV_OBJ_FLAG_EVENT_BUBBLE);
    if (c->ph) lv_obj_add_flag(c->ph, LV_OBJ_FLAG_HIDDEN);
}

/* aperçus demandés seulement pour les fiches visibles */
static void files_load_visible(void)
{
    if (!FL.grid) return;
    int top = lv_obj_get_scroll_y(FL.grid), bottom = top + lv_obj_get_height(FL.grid);
    for (int i = FL.ndirs; i < FL.n; i++) {
        fcard_t *c = &FL.cards[i];
        if (c->asked) continue;
        int y = lv_obj_get_y(c->card);
        if (y + FL.cell_h < top - FL.cell_h || y > bottom + FL.cell_h) continue;
        const file_t *f = &P.files[i - FL.ndirs];
        c->asked = true;
        if (f->thumb[0]) http_get_image(f->thumb, false, card_img, c);
    }
}

static void files_scrolled(lv_event_t *e) { (void)e; files_load_visible(); }

static void files_free(lv_event_t *e)
{
    (void)e;
    for (int i = 0; i < FL.n; i++) http_cancel(&FL.cards[i]);
    for (int i = 0; i < FL.n; i++) {
        if (FL.cards[i].pix) { lv_image_cache_drop(&FL.cards[i].dsc); free(FL.cards[i].pix); }
        FL.cards[i].pix = NULL;
    }
    FL.n = 0;
    FL.grid = NULL;
}

static char print_path[256];
static void do_print(void *ud) { (void)ud; pr_start(print_path); ui_go("home"); }

static void card_click(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (i < FL.ndirs) {
        char p[300];
        snprintf(p, sizeof p, "%s/%s", P.folder, P.dirs[i]);
        pr_list_dir(p);
        return;
    }
    const file_t *f = &P.files[i - FL.ndirs];
    if (P.s.active) { ui_toast(tr("A print is already running."), "info"); return; }
    scopy(print_path, f->path, sizeof print_path);
    char t[300];
    snprintf(t, sizeof t, "%s%s%s", f->time[0] ? trf("Estimated time: %1.", f->time, NULL) : "", f->time[0] ? " " : "",
             tr("Make sure the bed is clear."));
    ui_confirm(trf("Print %1?", f->name, NULL), t, tr("Print"), false, do_print, NULL);
}

static void card_press(lv_event_t *e)
{
    lv_obj_t *cap = lv_event_get_user_data(e);
    lv_event_code_t c = lv_event_get_code(e);
    bool down = c == LV_EVENT_PRESSED;
    lv_obj_set_y(cap, down ? TH->relief : 0);
    lv_obj_set_style_bg_color(cap, C(down ? TH->line : TH->raised), 0);
}

static void up_dir(void *ud)
{
    (void)ud;
    char p[256];
    scopy(p, P.folder, sizeof p);
    char *s = strrchr(p, '/');
    if (s) *s = 0;
    pr_list_dir(p);
}

static void files_create(lv_obj_t *body)
{
    bool p = U.portrait;
    int W = U.bw, H = U.bh;
    bool sub = strcmp(P.folder, "gcodes") != 0;
    scopy(FL.path, P.folder, sizeof FL.path);
    lv_obj_t *root = box(body, 0, 0, W, H);
    lv_obj_add_flag(root, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_add_event_cb(root, files_free, LV_EVENT_DELETE, NULL);
    int hy = 0;
    if (sub) {
        btn(root, 0, 0, 120, 48, (btn_opt_t){ .label = tr("Back"), .icon = "chevron-left", .cb = up_dir });
        txt_in(root, P.folder + 7, 19, TH->text, false, 132, 0, W - 132, 48, LV_TEXT_ALIGN_LEFT);
        hy = 54;
    }
    FL.ndirs = P.ndirs;
    FL.n = P.ndirs + P.nfiles;
    if (!FL.n) {
        lv_obj_t *i = ico(root, "folder-outline", 72, TH->line);
        lv_obj_align(i, LV_ALIGN_CENTER, 0, -30);
        lv_obj_t *l = txt(root, tr("No files here. Send a G-code from your slicer."), 18, TH->muted);
        lv_obj_align(l, LV_ALIGN_CENTER, 0, 30);
        return;
    }
    int gw = W + 10, gh = H - hy;
    FL.grid = scroller(root, 0, hy, gw, gh);
    lv_obj_add_event_cb(FL.grid, files_scrolled, LV_EVENT_SCROLL_END, NULL);
    lv_obj_set_style_pad_right(FL.grid, -2, LV_PART_SCROLLBAR);
    /* peu de fichiers à la fois, mais gros : environ 4 par écran */
    int cols = p ? 1 : LV_MAX(2, gw / 420);
    int per = LV_MAX(1, (int)lround((double)gh / (p ? 160 : 200)));
    int cw = gw / cols, ch = gh / per;
    FL.cell_h = ch;
    for (int i = 0; i < FL.n; i++) {
        fcard_t *c = &FL.cards[i];
        memset(c, 0, sizeof *c);
        bool dir = i < FL.ndirs;
        const file_t *f = dir ? NULL : &P.files[i - FL.ndirs];
        int x = (i % cols) * cw, y = (i / cols) * ch, w = cw - 10, h = ch - 10 - TH->relief;
        lv_obj_t *cell = box(FL.grid, x, y, cw - 10, ch - 10);
        lv_obj_add_flag(cell, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(cell, LV_OBJ_FLAG_EVENT_BUBBLE);
        lv_obj_add_flag(cell, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
        rect(cell, 0, TH->relief, w, h, TH->edge, TH->radius);
        lv_obj_t *cap = rect(cell, 0, 0, w, h, TH->raised, TH->radius);
        c->card = cap;
        lv_obj_add_event_cb(cell, card_click, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_add_event_cb(cell, card_press, LV_EVENT_PRESSED, cap);
        lv_obj_add_event_cb(cell, card_press, LV_EVENT_RELEASED, cap);
        lv_obj_add_event_cb(cell, card_press, LV_EVENT_PRESS_LOST, cap);
        int pich = h - 16, picw = LV_MIN(pich, (int)(w * 0.44));
        c->pw = picw;
        c->ph_h = pich;
        c->ph = ico(cap, dir ? "folder" : "file-outline", 80, dir ? TH->accent : TH->muted);
        lv_obj_set_pos(c->ph, 10 + (picw - text_width(lv_label_get_text(c->ph), font(F_ICON, 80))) / 2,
                       8 + (pich - lh(F_ICON, 80)) / 2);
        int tx = 10 + picw + 14, tw = w - tx - 10;
        /* coupe les noms longs après _ . - pour qu'ils passent à la ligne */
        char name[256];
        const char *src = dir ? P.dirs[i] : f->name;
        int k = 0;
        for (const char *s = src; *s && k < 250; s++) {
            name[k++] = *s;
            if ((*s == '_' || *s == '.' || *s == '-') && k < 247) { name[k++] = (char)0xE2; name[k++] = (char)0x80; name[k++] = (char)0x8B; }
        }
        name[k] = 0;
        int nh = 3 * lh(F_BOLD, 21);
        lv_obj_t *nl = txt_wrap(cap, name, 21, TH->text, tx, 0, tw, 3);
        lv_obj_set_style_text_font(nl, font(F_BOLD, 21), 0);
        lv_obj_set_style_max_height(nl, nh, 0);
        lv_obj_update_layout(nl);
        int th = lv_obj_get_height(nl);
        char sub2[80] = "";
        if (f) {
            if (f->weight[0] && f->filament[0]) snprintf(sub2, sizeof sub2, "%s, %s", f->weight, f->filament);
            else scopy(sub2, f->weight[0] ? f->weight : f->filament[0] ? f->filament : f->date, sizeof sub2);
        }
        int total = th + (f && f->time[0] ? 3 + lh(F_NUM, 27) : 0) + (f ? 3 + lh(F_TXT, 17) : 0);
        int ty = (h - total) / 2;
        lv_obj_set_y(nl, ty);
        ty += th + 3;
        if (f && f->time[0]) {
            lv_obj_t *tl = num(cap, f->time, 27, TH->accentInk);
            lv_obj_set_pos(tl, tx, ty);
            ty += lh(F_NUM, 27) + 3;
        }
        if (f) txt_in(cap, sub2, 17, TH->muted, false, tx, ty, tw, lh(F_TXT, 17), LV_TEXT_ALIGN_LEFT);
    }
    lv_obj_update_layout(FL.grid);
    files_load_visible();
}

static void files_refresh(unsigned ch)
{
    if (ch & CH_FILES) ui_reload_page();
}

const page_t PAGE_FILES = { files_create, files_refresh };

/* ============================================================ macros */
static struct { lv_obj_t *log; int nlog; } MA;

static char macro_name[64];
static void macro_run(void *ud) { (void)ud; pr_gcode(macro_name); }
static void macro_click(void *ud)
{
    const macro_t *m = &P.macros[(int)(intptr_t)ud];
    scopy(macro_name, m->name, sizeof macro_name);
    bool printing = !strcmp(P.s.state, "printing");
    char t[400];
    snprintf(t, sizeof t, "%s%s%s", m->desc, m->desc[0] && printing ? "\n" : "", printing ? tr("Careful, a print is running.") : "");
    ui_confirm(m->label, t, tr("Run"), printing, macro_run, NULL);
}

static void log_fill(void)
{
    lv_obj_clean(MA.log);
    int y = 0, w = lv_obj_get_width(MA.log);
    for (int i = 0; i < P.nlog; i++) {
        lv_obj_t *l = txt_wrap(MA.log, P.log[i].t, 15, P.log[i].err ? TH->err : TH->text, 0, y, w, 0);
        lv_obj_update_layout(l);
        y += lv_obj_get_height(l) + 3;
    }
    MA.nlog = P.nlog;
    lv_obj_update_layout(MA.log);
    lv_obj_scroll_to_y(MA.log, LV_COORD_MAX, LV_ANIM_OFF);
}

static void macros_create(lv_obj_t *body)
{
    bool p = U.portrait;
    int W = U.bw, H = U.bh;
    int gw = p ? W + 8 : (int)(W * 0.58), gh = p ? (int)(H * 0.66) : H;
    if (!P.nmacros) txt_wrap(body, tr("No visible macros. Those starting with _ stay hidden."), 17, TH->muted, 0, 0, gw, 0);
    else {
        lv_obj_t *g = scroller(body, 0, 0, gw, gh);
        int cw = gw / 2;
        for (int i = 0; i < P.nmacros; i++)
            btn(g, (i % 2) * cw, (i / 2) * 70, cw - 8, 62,
                (btn_opt_t){ .label = P.macros[i].label, .size = 16, .cb = macro_click, .ud = (void *)(intptr_t)i });
    }
    int px = p ? 0 : gw + 8, py = p ? gh + 8 : 0;
    lv_obj_t *pn = panel(body, px, py, W - px, H - py);
    lv_obj_t *t = txt(pn, tr("Klipper messages"), 15, TH->muted);
    lv_obj_set_pos(t, 12, 8);
    MA.log = scroller(pn, 12, 34, W - px - 24, H - py - 34 - 12);
    lv_obj_update_layout(MA.log);
    log_fill();
}

static void macros_refresh(unsigned ch)
{
    if (ch & CH_LOG) log_fill();
}

const page_t PAGE_MACROS = { macros_create, macros_refresh };

/* ============================================================ hors ligne */
static struct { lv_obj_t *icon, *title, *text, *row; char st[16]; } O;
static void off_fw(void *ud) { (void)ud; pr_restart_firmware(); }
static void off_kl(void *ud) { (void)ud; pr_restart_klipper(); }

static void offline_create(lv_obj_t *body)
{
    int W = U.bw, H = U.bh;
    int cw = W < 560 ? W : 560;
    const char *st = P.s.state[0] ? P.s.state : "offline";
    scopy(O.st, st, sizeof O.st);
    bool err = !strcmp(st, "error");
    int y = H / 2 - 150;
    O.icon = ico(body, err ? "alert-octagon" : "printer-3d-off", 84, err ? TH->err : TH->muted);
    lv_obj_set_pos(O.icon, (W - text_width(lv_label_get_text(O.icon), font(F_ICON, 84))) / 2, y);
    y += lh(F_ICON, 84) + 14;
    O.title = txt_wrap(body, "", 28, TH->text, (W - cw) / 2, y, cw, 0);
    lv_obj_set_style_text_font(O.title, font(F_BOLD, 28), 0);
    lv_obj_set_style_text_align(O.title, LV_TEXT_ALIGN_CENTER, 0);
    y += lh(F_BOLD, 28) + 14;
    O.text = txt_wrap(body, "", 17, TH->muted, (W - cw) / 2, y, cw, 6);
    lv_obj_set_style_text_align(O.text, LV_TEXT_ALIGN_CENTER, 0);
    O.row = NULL;
    if (err) {
        O.row = box(body, (W - 460) / 2, H - 70, 460, 56);
        lv_obj_add_flag(O.row, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
        btn(O.row, 0, 0, 250, 54, (btn_opt_t){ .label = tr("Restart firmware"), .icon = "restart", .kind = K_ACCENT, .cb = off_fw });
        btn(O.row, 260, 0, 200, 54, (btn_opt_t){ .label = tr("Restart Klipper"), .cb = off_kl });
    }
}

static void offline_refresh(unsigned ch)
{
    if (!(ch & CH_STATE)) return;
    const char *st = P.s.state[0] ? P.s.state : "offline";
    if (strcmp(st, O.st)) { ui_reload_page(); return; }
    set_text(O.title, !strcmp(st, "offline") ? tr("Printer is off") : !strcmp(st, "starting") ? tr("Klipper is starting")
                                                                      : tr("Klipper has stopped"));
    char host[160];
    snprintf(host, sizeof host, "%s", jstr(cJSON_GetArrayItem(config_get("printers"), 0), "host", "127.0.0.1"));
    set_text(O.text, !strcmp(st, "offline") ? trf("No answer from Moonraker at %1. Retrying every 2 seconds.", host, NULL) : P.s.msg);
}

static void offline_create_full(lv_obj_t *body)
{
    offline_create(body);
    offline_refresh(CH_STATE);
}

const page_t PAGE_OFFLINE = { offline_create_full, offline_refresh };
