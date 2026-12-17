/* ZEBU Screen K1 - éléments communs : textes, touches en relief, tuiles, choix, courbes.
 * Reprend l'allure des composants QML de ZEBU Screen (qml/Zebu).
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "ui.h"
#include "util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

lv_color_t C(rgb_t c) { return lv_color_hex(c); }

lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_CLICK_FOCUSABLE);
    lv_obj_add_flag(o, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    return o;
}

lv_obj_t *rect(lv_obj_t *parent, int x, int y, int w, int h, rgb_t color, int radius)
{
    lv_obj_t *o = box(parent, x, y, w, h);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(o, C(color), 0);
    lv_obj_set_style_radius(o, radius, 0);
    return o;
}

lv_obj_t *panel(lv_obj_t *parent, int x, int y, int w, int h) { return rect(parent, x, y, w, h, TH->surface, TH->radius + 2); }

static lv_obj_t *label(lv_obj_t *parent, const char *s, const lv_font_t *f, rgb_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(l, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, C(color), 0);
    lv_label_set_text(l, s ? s : "");
    return l;
}

lv_obj_t *txt(lv_obj_t *parent, const char *s, int size, rgb_t color) { return label(parent, s, font(F_TXT, size), color); }
lv_obj_t *txtb(lv_obj_t *parent, const char *s, int size, rgb_t color) { return label(parent, s, font(F_BOLD, size), color); }
lv_obj_t *num(lv_obj_t *parent, const char *s, int size, rgb_t color) { return label(parent, s, font(F_NUM, size), color); }
lv_obj_t *ico(lv_obj_t *parent, const char *name, int size, rgb_t color) { return label(parent, icon(name), font(F_ICON, size), color); }

int text_width(const char *s, const lv_font_t *f)
{
    lv_point_t p;
    lv_text_get_size(&p, s, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return p.x;
}

lv_obj_t *txt_in(lv_obj_t *parent, const char *s, int size, rgb_t color, bool bold, int x, int y, int w, int h,
                 lv_text_align_t align)
{
    const lv_font_t *f = font(bold ? F_BOLD : F_TXT, size);
    lv_obj_t *l = label(parent, s, f, color);
    int lh = lv_font_get_line_height(f);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_width(l, w);
    lv_obj_set_pos(l, x, y + (h - lh) / 2);
    lv_obj_set_style_text_align(l, align, 0);
    return l;
}

lv_obj_t *txt_wrap(lv_obj_t *parent, const char *s, int size, rgb_t color, int x, int y, int w, int max_lines)
{
    const lv_font_t *f = font(F_TXT, size);
    lv_obj_t *l = label(parent, s, f, color);
    lv_label_set_long_mode(l, max_lines > 0 ? LV_LABEL_LONG_DOT : LV_LABEL_LONG_WRAP);
    lv_obj_set_width(l, w);
    if (max_lines > 0) {
        lv_obj_set_style_max_height(l, lv_font_get_line_height(f) * max_lines, 0);
        lv_obj_set_height(l, LV_SIZE_CONTENT);
    }
    lv_obj_set_pos(l, x, y);
    return l;
}

void set_text(lv_obj_t *l, const char *s)
{
    if (!l) return;
    const char *cur = lv_label_get_text(l);
    if (!cur || strcmp(cur, s ? s : "")) lv_label_set_text(l, s ? s : "");
}

void set_color(lv_obj_t *l, rgb_t c)
{
    if (l) lv_obj_set_style_text_color(l, C(c), 0);
}

/* ------------------------------------------------------------ touche en relief */
typedef struct {
    btn_opt_t o;
    char label[128], icon[40];
    lv_obj_t *root, *shadow, *edge, *cap, *hl, *ic, *lab;
    int w, h;
    bool down, enabled;
    bool tinted;                /* couleur d'icône imposée (ampoule) */
    rgb_t tint;
} btn_t;

static void btn_style(btn_t *b)
{
    const theme_t *t = TH;
    int relief = t->relief;
    bool acc = b->o.kind == K_ACCENT || b->o.on;
    rgb_t face = b->o.kind == K_DANGER ? t->danger : acc ? t->accent : t->raised;
    rgb_t ink = b->o.kind == K_DANGER ? t->onErr : acc ? t->onAccent : t->text;
    rgb_t edge = b->o.kind == K_DANGER ? t->errEdge : acc ? t->accentEdge : t->edge;
    rgb_t top, bottom;
    if (b->down) { top = darker(face, 1.28); bottom = darker(face, 1.12); }
    else {
        top = relief > 0 ? lighter(face, face == t->raised && t->dark ? 1.16 : 1.04) : face;
        bottom = relief > 0 && !t->dark ? darker(face, 1.05) : face;
    }
    lv_obj_set_style_bg_color(b->edge, C(edge), 0);
    lv_obj_set_style_bg_color(b->cap, C(top), 0);
    lv_obj_set_style_bg_grad_color(b->cap, C(bottom), 0);
    lv_obj_set_style_bg_grad_dir(b->cap, top == bottom ? LV_GRAD_DIR_NONE : LV_GRAD_DIR_VER, 0);
    int y = b->down ? relief : b->o.on ? (int)lround(relief * 0.6) : 0;
    lv_obj_set_y(b->cap, y);
    if (b->hl) {
        if (relief > 0 && !b->down) lv_obj_remove_flag(b->hl, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(b->hl, LV_OBJ_FLAG_HIDDEN);
    }
    if (b->ic) set_color(b->ic, b->tinted ? b->tint : ink);
    if (b->lab) set_color(b->lab, ink);
}

/* place l'icône et le texte au centre du dessus de la touche */
static void btn_layout(btn_t *b)
{
    int ch = b->h - TH->relief;
    bool has_i = b->icon[0] != 0, has_l = b->label[0] != 0;
    const lv_font_t *fi = font(F_ICON, b->o.icon_size), *fl = font(F_TXT, b->o.size);
    int iw = has_i ? text_width(b->icon, fi) : 0, ih = has_i ? lv_font_get_line_height(fi) : 0;
    int lh = has_l ? lv_font_get_line_height(fl) : 0;
    int lw_full = has_l ? text_width(b->label, fl) : 0;
    if (b->o.vertical || !has_i || !has_l) {
        int maxw = b->w - 8;
        int lw = lw_full < maxw ? lw_full : maxw;
        int gap = has_i && has_l ? 1 : 0;
        int total = ih + gap + lh;
        int y0 = (ch - total) / 2;
        if (has_i) lv_obj_set_pos(b->ic, (b->w - iw) / 2, y0);
        if (has_l) {
            lv_obj_set_width(b->lab, lw + 1);
            lv_obj_set_pos(b->lab, (b->w - lw) / 2, y0 + ih + gap);
        }
    } else {
        int maxw = b->w - 8 - b->o.icon_size - 8;
        int lw = lw_full < maxw ? lw_full : maxw;
        int total = iw + 8 + lw;
        int x0 = (b->w - total) / 2;
        lv_obj_set_pos(b->ic, x0, (ch - ih) / 2);
        lv_obj_set_width(b->lab, lw + 1);
        lv_obj_set_pos(b->lab, x0 + iw + 8, (ch - lh) / 2);
    }
}

static void btn_event(lv_event_t *e)
{
    btn_t *b = lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    switch (code) {
    case LV_EVENT_PRESSED:
        if (!b->enabled) return;
        b->down = true;
        btn_style(b);
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (b->down) { b->down = false; btn_style(b); }
        break;
    case LV_EVENT_SHORT_CLICKED:
        if (b->enabled && b->o.repeat && b->o.cb) b->o.cb(b->o.ud);
        break;
    case LV_EVENT_CLICKED:
        if (b->enabled && !b->o.repeat && b->o.cb) b->o.cb(b->o.ud);
        break;
    case LV_EVENT_LONG_PRESSED_REPEAT:
        if (b->enabled && b->o.repeat && b->o.cb) b->o.cb(b->o.ud);
        break;
    case LV_EVENT_DELETE:
        free(b);
        break;
    default:
        break;
    }
}

lv_obj_t *btn(lv_obj_t *parent, int x, int y, int w, int h, btn_opt_t o)
{
    btn_t *b = calloc(1, sizeof *b);
    b->o = o;
    if (!b->o.size) b->o.size = 18;
    if (!b->o.icon_size) b->o.icon_size = b->o.vertical ? 28 : 24;
    scopy(b->label, o.label, sizeof b->label);
    scopy(b->icon, icon(o.icon), sizeof b->icon);
    b->o.label = b->label;
    b->o.icon = b->icon;
    b->w = w;
    b->h = h;
    b->enabled = true;
    const theme_t *t = TH;
    int relief = t->relief;
    lv_obj_t *r = box(parent, x, y, w, h);
    b->root = r;
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_remove_flag(r, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(r, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_set_ext_click_area(r, 0);
    if (relief > 0) {                       /* ombre portée */
        b->shadow = rect(r, 0, relief, w, h - relief + 2, 0x000000, t->radius);
        lv_obj_set_style_bg_opa(b->shadow, t->dark ? 115 : 41, 0);
    }
    b->edge = rect(r, 0, relief, w, h - relief, t->edge, t->radius);           /* tranche */
    b->cap = rect(r, 0, 0, w, h - relief, t->raised, t->radius);               /* dessus */
    if (relief > 0) {                       /* arête éclairée */
        int hx = t->radius * 0.8 > 2 ? (int)(t->radius * 0.8) : 2;
        b->hl = rect(b->cap, hx, 1, w - 2 * hx, 1, 0xffffff, 0);
        lv_obj_set_style_bg_opa(b->hl, t->dark ? 71 : 230, 0);
    }
    if (b->icon[0]) b->ic = label(b->cap, b->icon, font(F_ICON, b->o.icon_size), t->text);
    if (b->label[0]) {
        b->lab = label(b->cap, b->label, font(F_TXT, b->o.size), t->text);
        lv_label_set_long_mode(b->lab, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(b->lab, LV_TEXT_ALIGN_CENTER, 0);
    }
    btn_layout(b);
    btn_style(b);
    lv_obj_add_event_cb(r, btn_event, LV_EVENT_ALL, b);
    lv_obj_set_user_data(r, b);
    return r;
}

static btn_t *B(lv_obj_t *o) { return o ? lv_obj_get_user_data(o) : NULL; }

void btn_set_on(lv_obj_t *o, bool on)
{
    btn_t *b = B(o);
    if (b && b->o.on != on) { b->o.on = on; btn_style(b); }
}

void btn_set_kind(lv_obj_t *o, int kind)
{
    btn_t *b = B(o);
    if (b && b->o.kind != kind) { b->o.kind = kind; btn_style(b); }
}

void btn_set_enabled(lv_obj_t *o, bool en)
{
    btn_t *b = B(o);
    if (!b || b->enabled == en) return;
    b->enabled = en;
    if (!en && b->down) { b->down = false; btn_style(b); }
    lv_obj_set_style_opa(o, en ? LV_OPA_COVER : 97, 0);
}

void btn_set_label(lv_obj_t *o, const char *s)
{
    btn_t *b = B(o);
    if (!b || !strcmp(b->label, s)) return;
    scopy(b->label, s, sizeof b->label);
    if (!b->lab) {
        b->lab = label(b->cap, "", font(F_TXT, b->o.size), TH->text);
        lv_label_set_long_mode(b->lab, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(b->lab, LV_TEXT_ALIGN_CENTER, 0);
    }
    lv_label_set_text(b->lab, s);
    btn_layout(b);
    btn_style(b);
}

void btn_set_icon(lv_obj_t *o, const char *name)
{
    btn_t *b = B(o);
    const char *g = icon(name);
    if (!b || !strcmp(b->icon, g)) return;
    scopy(b->icon, g, sizeof b->icon);
    if (!b->ic) b->ic = label(b->cap, "", font(F_ICON, b->o.icon_size), TH->text);
    lv_label_set_text(b->ic, g);
    btn_layout(b);
    btn_style(b);
}

/* ------------------------------------------------------------ tuile de menu */
typedef struct { act_cb cb; void *ud; lv_obj_t *cap; } tile_t;

static void tile_event(lv_event_t *e)
{
    tile_t *t = lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        lv_obj_set_y(t->cap, TH->relief);
        lv_obj_set_style_bg_color(t->cap, C(TH->line), 0);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        lv_obj_set_y(t->cap, 0);
        lv_obj_set_style_bg_color(t->cap, C(TH->raised), 0);
    } else if (code == LV_EVENT_CLICKED && t->cb) t->cb(t->ud);
    else if (code == LV_EVENT_DELETE) free(t);
}

lv_obj_t *tile(lv_obj_t *parent, int x, int y, int w, int h, const char *icn, const char *title, const char *detail,
               act_cb cb, void *ud)
{
    tile_t *t = calloc(1, sizeof *t);
    t->cb = cb;
    t->ud = ud;
    int rl = TH->relief, ch = h - rl;
    lv_obj_t *r = box(parent, x, y, w, h);
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(r, LV_OBJ_FLAG_EVENT_BUBBLE);
    rect(r, 0, rl, w, ch, TH->edge, TH->radius);
    t->cap = rect(r, 0, 0, w, ch, TH->raised, TH->radius);
    lv_obj_t *i = ico(t->cap, icn, 38, TH->accentInk);
    lv_obj_set_pos(i, 16 + (44 - text_width(icon(icn), font(F_ICON, 38))) / 2,
                   (ch - lv_font_get_line_height(font(F_ICON, 38))) / 2);
    int tw = w - 76 - 40;
    bool two = detail && detail[0];
    int th1 = lv_font_get_line_height(font(F_BOLD, 20)), th2 = two ? lv_font_get_line_height(font(F_TXT, 16)) + 2 : 0;
    int y0 = (ch - th1 - th2) / 2;
    txt_in(t->cap, title, 20, TH->text, true, 76, y0, tw, th1, LV_TEXT_ALIGN_LEFT);
    if (two) txt_in(t->cap, detail, 16, TH->muted, false, 76, y0 + th1 + 2, tw, th2 - 2, LV_TEXT_ALIGN_LEFT);
    lv_obj_t *go = ico(t->cap, "chevron-right", 26, TH->muted);
    lv_obj_set_pos(go, w - 10 - text_width(icon("chevron-right"), font(F_ICON, 26)),
                   (ch - lv_font_get_line_height(font(F_ICON, 26))) / 2);
    lv_obj_add_event_cb(r, tile_event, LV_EVENT_ALL, t);
    return r;
}

/* ------------------------------------------------------------ choix unique */
typedef struct choice_s choice_s;
typedef struct { choice_s *c; int idx; } choice_key_t;
struct choice_s {
    int n, cur;
    lv_obj_t *btns[8];
    choice_key_t keys[8];
    choice_cb cb;
    void *ud;
};

static void choice_pick(void *ud)
{
    choice_key_t *k = ud;
    choice_s *c = k->c;
    /* la touche choisie s'allume tout de suite, sans attendre que la page soit refaite */
    c->cur = k->idx;
    for (int i = 0; i < c->n; i++) btn_set_on(c->btns[i], i == c->cur);
    if (c->cb) c->cb(k->idx, c->ud);
}

static void choice_del(lv_event_t *e) { free(lv_event_get_user_data(e)); }

lv_obj_t *choice(lv_obj_t *parent, int x, int y, int w, int h, int size, const char *const *labels, int n, int cur,
                 choice_cb cb, void *ud)
{
    choice_s *c = calloc(1, sizeof *c);
    if (n > 8) n = 8;
    c->n = n;
    c->cur = cur;
    c->cb = cb;
    c->ud = ud;
    lv_obj_t *r = box(parent, x, y, w, h);
    lv_obj_add_flag(r, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    int gap = 6;
    for (int i = 0; i < n; i++) {
        int x0 = (int)lround((double)(w + gap) * i / n), x1 = (int)lround((double)(w + gap) * (i + 1) / n) - gap;
        c->keys[i] = (choice_key_t){ c, i };
        c->btns[i] = btn(r, x0, 0, x1 - x0, h,
                         (btn_opt_t){ .label = labels[i], .size = size, .on = i == cur, .cb = choice_pick, .ud = &c->keys[i] });
    }
    lv_obj_set_user_data(r, c);
    lv_obj_add_event_cb(r, choice_del, LV_EVENT_DELETE, c);
    return r;
}

void choice_set(lv_obj_t *r, int cur)
{
    choice_s *c = lv_obj_get_user_data(r);
    if (!c) return;
    c->cur = cur;
    for (int i = 0; i < c->n; i++) btn_set_on(c->btns[i], i == cur);
}

/* ------------------------------------------------------------ réglage − / + */
typedef struct { act_cb reset; void *ud; } step_reset_t;

static void step_reset_ev(lv_event_t *e)
{
    step_reset_t *s = lv_event_get_user_data(e);
    if (lv_event_get_code(e) == LV_EVENT_CLICKED && s->reset) s->reset(s->ud);
    else if (lv_event_get_code(e) == LV_EVENT_DELETE) free(s);
}

stepper_t stepper(lv_obj_t *parent, int x, int y, int w, const char *title, act_cb minus, act_cb plus, act_cb reset,
                  void *ud)
{
    stepper_t s;
    s.root = box(parent, x, y, w, 64);
    lv_obj_add_flag(s.root, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    btn(s.root, 0, 3, 66, 58, (btn_opt_t){ .label = "−", .size = 30, .repeat = true, .cb = minus, .ud = ud });
    btn(s.root, w - 66, 3, 66, 58, (btn_opt_t){ .label = "+", .size = 30, .repeat = true, .cb = plus, .ud = ud });
    int mw = w - 132;
    int th = lv_font_get_line_height(font(F_TXT, 15)), vh = lv_font_get_line_height(font(F_NUM, 28));
    int y0 = (64 - th - vh) / 2;
    txt_in(s.root, title, 15, TH->muted, false, 66, y0, mw, th, LV_TEXT_ALIGN_CENTER);
    s.value = num(s.root, "", 28, TH->text);
    lv_obj_set_width(s.value, mw);
    lv_obj_set_style_text_align(s.value, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s.value, 66, y0 + th);
    if (reset) {
        lv_obj_t *zone = box(s.root, 66, 0, mw, 64);
        lv_obj_add_flag(zone, LV_OBJ_FLAG_CLICKABLE);
        step_reset_t *sr = malloc(sizeof *sr);
        sr->reset = reset;
        sr->ud = ud;
        lv_obj_add_event_cb(zone, step_reset_ev, LV_EVENT_ALL, sr);
    }
    return s;
}

/* ------------------------------------------------------------ ligne de chauffe */
static void heater_edit(void *ud) { ui_keypad((int)(intptr_t)ud); }

void heater_row(heater_row_t *r, lv_obj_t *parent, int x, int y, int w, int h, int idx, bool compact)
{
    const heater_t *ht = &P.heaters[idx];
    r->idx = idx;
    r->root = box(parent, x, y, w, h);
    lv_obj_add_flag(r->root, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    const lv_font_t *fi = font(F_ICON, 26);
    r->icon = ico(r->root, ht->icon, 26, TH->text);
    lv_obj_set_pos(r->icon, (30 - text_width(icon(ht->icon), fi)) / 2, (h - lv_font_get_line_height(fi)) / 2);
    int kw = ht->heater ? 92 : 0, kh = compact ? 46 : 54;
    int vsize = compact ? 32 : 38;
    int vw = 74;
    txt_in(r->root, ht->label, 17, TH->muted, false, 38, 0, w - 38 - kw - 12 - vw - 6, h, LV_TEXT_ALIGN_LEFT);
    r->value = num(r->root, "—", vsize, TH->text);
    lv_obj_set_width(r->value, vw);
    lv_obj_set_style_text_align(r->value, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(r->value, w - kw - (kw ? 12 : 0) - vw, (h - lv_font_get_line_height(font(F_NUM, vsize))) / 2);
    r->key = NULL;
    if (ht->heater)
        r->key = btn(r->root, w - kw, (h - kh) / 2, kw, kh,
                     (btn_opt_t){ .label = tr("Set"), .size = 17, .cb = heater_edit, .ud = (void *)(intptr_t)idx });
    heater_row_refresh(r);
}

void heater_row_refresh(heater_row_t *r)
{
    if (r->idx >= P.nheaters) return;
    const temp_t *t = &P.s.temps[r->idx];
    const heater_t *ht = &P.heaters[r->idx];
    /* froid, en chauffe, à température, encore chaud */
    rgb_t col = t->target > 0 ? (t->has && fabs(t->t - t->target) < 3 ? TH->ok : TH->hot)
                              : (ht->heater && t->has && t->t > 45 ? TH->hot : TH->text);
    char v[16];
    if (t->has) snprintf(v, sizeof v, "%ld°", lround(t->t));
    else scopy(v, "—", sizeof v);
    set_text(r->value, v);
    set_color(r->value, col);
    set_color(r->icon, col);
    if (r->key) {
        char k[16];
        if (t->target > 0) snprintf(k, sizeof k, "%ld°", lround(t->target));
        btn_set_label(r->key, t->target > 0 ? k : tr("Set"));
    }
}

/* ------------------------------------------------------------ courbe des températures */
typedef struct { int idx[6]; int n; } graph_t;

static void graph_draw(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target(e);
    graph_t *g = lv_event_get_user_data(e);
    if (lv_event_get_code(e) == LV_EVENT_DELETE) { free(g); return; }
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    int W = lv_area_get_width(&a), H = lv_area_get_height(&a);
    const int LM = 36, BM = 22;
    int w = W - LM - 6, h = H - BM - 8;
    double mx = 60;
    for (int i = 0; i < g->n; i++) {
        int k = g->idx[i];
        for (int j = 0; j < P.hist_n[k]; j++) {
            if (P.hist_t[k][j] > mx) mx = P.hist_t[k][j];
            if (P.hist_g[k][j] > mx) mx = P.hist_g[k][j];
        }
    }
    int st = mx > 200 ? 100 : mx > 92 ? 50 : 25, nb = (int)ceil((mx + 8) / st);
    mx = nb * st;
    const lv_font_t *f = font(F_TXT, 14);
    int fh = lv_font_get_line_height(f);
    lv_draw_line_dsc_t ld;
    lv_draw_label_dsc_t td;
    lv_draw_label_dsc_init(&td);
    td.font = f;
    td.color = C(TH->muted);
    for (int k = 0; k <= nb; k++) {
        int y = a.y1 + 8 + h * k / nb;
        lv_draw_line_dsc_init(&ld);
        ld.color = C(TH->line);
        ld.opa = 153;
        ld.width = 1;
        ld.p1.x = a.x1 + LM; ld.p1.y = y; ld.p2.x = a.x1 + LM + w; ld.p2.y = y;
        lv_draw_line(layer, &ld);
        char s[16];
        snprintf(s, sizeof s, "%ld°", lround(mx * (1 - (double)k / nb)));
        lv_area_t ta = { a.x1, y - fh / 2, a.x1 + LM - 6, y + fh / 2 };
        td.align = LV_TEXT_ALIGN_RIGHT;
        td.text = s;
        td.text_local = 1;
        lv_draw_label(layer, &td, &ta);
    }
    lv_area_t ta = { a.x1 + LM, a.y2 - fh, a.x1 + LM + w, a.y2 };
    td.align = LV_TEXT_ALIGN_LEFT;
    td.text = tr("5 min ago");
    lv_draw_label(layer, &td, &ta);
    td.align = LV_TEXT_ALIGN_RIGHT;
    td.text = tr("now");
    lv_draw_label(layer, &td, &ta);
    for (int i = 0; i < g->n; i++) {
        int k = g->idx[i], n = P.hist_n[k];
        if (n < 2) continue;
        rgb_t col = TH->series[i % 6];
        #define GX(j) (a.x1 + LM + w * (1.0 - (double)(n - 1 - (j)) / 299))
        #define GY(v) (a.y1 + 8 + h * (1.0 - (v) / mx))
        lv_draw_line_dsc_init(&ld);
        ld.color = C(col);
        ld.opa = 140;
        ld.width = 2;
        for (int j = 0; j < n; j += 6) {        /* consigne en pointillés */
            if (P.hist_g[k][j] <= 0) continue;
            int j2 = j + 3 < n - 1 ? j + 3 : n - 1;
            ld.p1.x = (lv_value_precise_t)GX(j); ld.p1.y = (lv_value_precise_t)GY(P.hist_g[k][j]);
            ld.p2.x = (lv_value_precise_t)GX(j2); ld.p2.y = ld.p1.y;
            lv_draw_line(layer, &ld);
        }
        lv_draw_line_dsc_init(&ld);
        ld.color = C(col);
        ld.width = 3;
        ld.round_start = ld.round_end = 1;
        /* un point sur deux suffit pour la largeur de l'écran */
        for (int j = 2; j < n; j += 2) {
            ld.p1.x = (lv_value_precise_t)GX(j - 2); ld.p1.y = (lv_value_precise_t)GY(P.hist_t[k][j - 2]);
            ld.p2.x = (lv_value_precise_t)GX(j); ld.p2.y = (lv_value_precise_t)GY(P.hist_t[k][j]);
            lv_draw_line(layer, &ld);
        }
        #undef GX
        #undef GY
    }
}

lv_obj_t *graph(lv_obj_t *parent, int x, int y, int w, int h, const int *idx, int n)
{
    graph_t *g = calloc(1, sizeof *g);
    g->n = n > 6 ? 6 : n;
    for (int i = 0; i < g->n; i++) g->idx[i] = idx[i];
    lv_obj_t *o = box(parent, x, y, w, h);
    lv_obj_add_event_cb(o, graph_draw, LV_EVENT_DRAW_MAIN, g);
    lv_obj_add_event_cb(o, graph_draw, LV_EVENT_DELETE, g);
    return o;
}

/* ------------------------------------------------------------ liste qui défile */
lv_obj_t *scroller(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *o = box(parent, x, y, w, h);
    lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(o, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_bg_color(o, C(TH->accent), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(o, 5, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(o, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(o, 0, LV_PART_SCROLLBAR);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_EVENT_BUBBLE);
    return o;
}

lv_obj_t *btn_cap(lv_obj_t *o)
{
    btn_t *b = B(o);
    return b ? b->cap : NULL;
}

/* ------------------------------------------------------------ pastille de bobine du CFS */
lv_obj_t *swatch(lv_obj_t *parent, int x, int y, int d)
{
    lv_obj_t *o = box(parent, x, y, d, d);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_outline_pad(o, d >= 30 ? 4 : 2, 0);
    lv_obj_t *q = label(o, "?", font(F_BOLD, d >= 30 ? d / 2 : 12), TH->muted);
    lv_obj_center(q);
    return o;
}

void swatch_set(lv_obj_t *o, const cfs_slot_t *s, bool active)
{
    if (!o) return;
    int d = lv_obj_get_style_width(o, 0);
    lv_obj_t *q = lv_obj_get_child(o, 0);
    bool empty = s->kind == SLOT_EMPTY;
    lv_obj_set_style_bg_opa(o, empty ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    rgb_t fill = s->has_color ? s->color : TH->raised;
    lv_obj_set_style_bg_color(o, C(fill), 0);
    /* liseré : un noir sur fond noir, ou un blanc sur fond clair, resterait invisible */
    lv_obj_set_style_border_width(o, empty ? 2 : 1, 0);
    lv_obj_set_style_border_color(o, C(empty ? TH->muted : mix(fill, TH->text, 0.35)), 0);
    lv_obj_set_style_border_opa(o, empty ? 150 : LV_OPA_COVER, 0);
    lv_obj_set_style_outline_width(o, active ? (d >= 30 ? 3 : 2) : 0, 0);
    lv_obj_set_style_outline_color(o, C(TH->accentInk), 0);
    if (q) {
        if (!empty && !s->has_color) lv_obj_remove_flag(q, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(q, LV_OBJ_FLAG_HIDDEN);
    }
}

void btn_set_tint(lv_obj_t *o, rgb_t c)
{
    btn_t *b = B(o);
    if (!b) return;
    b->tinted = true;
    b->tint = c;
    btn_style(b);
}
