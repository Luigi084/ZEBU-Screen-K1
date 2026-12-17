/* ZEBU Screen K1 - décors animés : la pièce qui se remplit (la surface ondule comme de l'eau)
 * et le ciel étoilé de la veille. Cadence basse et petites surfaces redessinées :
 * l'ordinateur de l'imprimante a mieux à faire. Même rendu que zscreen/scenery.py.
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "ui.h"
#include "util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ mise à l'échelle d'une image BGRA */
uint8_t *scale_bgra(const uint8_t *src, int sw, int sh, int dw, int dh)
{
    if (dw < 1 || dh < 1) return NULL;
    uint8_t *out = malloc((size_t)dw * dh * 4);
    /* moyenne de la zone couverte par chaque pixel (réduction propre), alpha prémultiplié */
    for (int y = 0; y < dh; y++) {
        double fy0 = (double)y * sh / dh, fy1 = (double)(y + 1) * sh / dh;
        int y0 = (int)fy0, y1 = (int)ceil(fy1);
        if (y1 > sh) y1 = sh;
        for (int x = 0; x < dw; x++) {
            double fx0 = (double)x * sw / dw, fx1 = (double)(x + 1) * sw / dw;
            int x0 = (int)fx0, x1 = (int)ceil(fx1);
            if (x1 > sw) x1 = sw;
            double acc[4] = {0, 0, 0, 0}, wsum = 0;
            for (int yy = y0; yy < y1; yy++) {
                double wy = fmin(yy + 1, fy1) - fmax(yy, fy0);
                if (wy <= 0) continue;
                for (int xx = x0; xx < x1; xx++) {
                    double wx = fmin(xx + 1, fx1) - fmax(xx, fx0);
                    if (wx <= 0) continue;
                    double wgt = wx * wy;
                    const uint8_t *p = src + ((size_t)yy * sw + xx) * 4;
                    double a = p[3] / 255.0;
                    acc[0] += p[0] * a * wgt; acc[1] += p[1] * a * wgt; acc[2] += p[2] * a * wgt;
                    acc[3] += p[3] * wgt;
                    wsum += wgt;
                }
            }
            uint8_t *d = out + ((size_t)y * dw + x) * 4;
            if (wsum <= 0 || acc[3] <= 0.01) { d[0] = d[1] = d[2] = d[3] = 0; continue; }
            double a = acc[3] / wsum;
            for (int c = 0; c < 3; c++) d[c] = (uint8_t)CLAMP(lround(acc[c] / wsum / (a / 255.0)), 0, 255);
            d[3] = (uint8_t)CLAMP(lround(a), 0, 255);
        }
    }
    return out;
}

/* ------------------------------------------------------------ la pièce et la surface qui ondule */
#define SWELL 4                 /* hauteur des vagues */
#define BAND (2 * (SWELL + 2))  /* bande redessinée autour de la couche en cours */

struct stage {
    lv_obj_t *root, *part, *ghost, *fill, *fill_img, *nozzle, *line, *wave, *tag, *tag_num;
    int W, H;
    int pw, ph, px, py;         /* pièce affichée : taille et position dans la scène */
    uint8_t *pix;               /* aperçu à la taille affichée */
    lv_image_dsc_t dsc;
    uint8_t *wbuf;              /* pixels de la bande de vague */
    int ww;
    double t, last, amp;        /* horloge de la vague, amplitude actuelle */
    double f_shown;             /* hauteur remplie affichée (animée) */
    double f_from, f_to, f_t0;
    lv_timer_t *timer;
    bool live, flowing;
    unsigned serial;
};

static double ease_out_cubic(double x) { x = 1 - x; return 1 - x * x * x; }

static double surface(stage_t *s, double x)
{
    /* deux houles lentes qui se croisent, calmes au bord droit, contre l'étiquette */
    double calm = fmin(1.0, (s->ww - x) / 34.0);
    if (calm < 0) calm = 0;
    return s->amp * calm * (0.62 * sin(x / 21.0 + 1.5 * s->t) + 0.38 * sin(x / 13.0 - 1.05 * s->t));
}

/* dessine la bande : l'aperçu sous la crête, puis la crête, lissée */
static void wave_paint(stage_t *s)
{
    if (!s->wbuf) return;
    lv_color32_t ink;
    rgb_t c = TH->accentInk;
    ink.red = (c >> 16) & 0xff; ink.green = (c >> 8) & 0xff; ink.blue = c & 0xff;
    double mid = BAND / 2.0;
    int line = (int)lround(s->ph * (1 - s->f_shown));      /* trait, depuis le haut de la pièce */
    memset(s->wbuf, 0, (size_t)s->ww * BAND * 4);
    for (int x = 0; x < s->ww; x++) {
        double crest = mid + surface(s, x + 0.5);
        int ix = x - s->px;                                 /* colonne dans l'aperçu */
        for (int y = 0; y < BAND; y++) {
            uint8_t *d = s->wbuf + ((size_t)y * s->ww + x) * 4;
            double cov = CLAMP((y + 1) - crest, 0.0, 1.0);  /* part du pixel sous la crête */
            if (s->pix && cov > 0 && ix >= 0 && ix < s->pw) {
                int iy = line + (y - BAND / 2);
                if (iy >= 0 && iy < s->ph) {
                    const uint8_t *p = s->pix + ((size_t)iy * s->pw + ix) * 4;
                    d[0] = p[0]; d[1] = p[1]; d[2] = p[2];
                    d[3] = (uint8_t)(p[3] * cov);
                }
            }
            double dist = fabs((y + 0.5) - crest);
            double a = CLAMP(1.5 - dist, 0.0, 1.0);         /* trait de 2 px */
            if (a > 0) {
                double ba = d[3] / 255.0, oa = a + ba * (1 - a);
                if (oa > 0) {
                    d[2] = (uint8_t)lround((ink.red * a + d[2] * ba * (1 - a)) / oa);
                    d[1] = (uint8_t)lround((ink.green * a + d[1] * ba * (1 - a)) / oa);
                    d[0] = (uint8_t)lround((ink.blue * a + d[0] * ba * (1 - a)) / oa);
                    d[3] = (uint8_t)lround(oa * 255);
                }
            }
        }
    }
    lv_obj_invalidate(s->wave);
}

/* hauteur remplie, trait et étiquette à la place voulue */
static void stage_place(stage_t *s)
{
    if (!s->part) return;
    int lineY = s->py + (int)lround(s->ph * (1 - s->f_shown));   /* dans la scène */
    int fh = (int)lround(s->ph * s->f_shown) - SWELL - 2;
    if (fh < 0) fh = 0;
    if (s->live) {
        lv_obj_set_height(s->fill, fh);
        lv_obj_set_y(s->fill, s->ph - fh);
        lv_obj_set_y(s->fill_img, -(s->ph - fh));
    }
    lv_obj_set_y(s->line, lineY - BAND / 2);
    int ty = lineY - 14;
    if (ty < 0) ty = 0;
    lv_obj_set_y(s->tag, ty);
}

static void stage_timer(lv_timer_t *t)
{
    stage_t *s = lv_timer_get_user_data(t);
    double now = now_mono(), dt = fmin(0.2, now - s->last);
    s->last = now;
    bool moving = false;
    /* hauteur remplie : glisse en 600 ms */
    if (s->f_shown != s->f_to) {
        double k = (now - s->f_t0) / 0.6;
        s->f_shown = k >= 1 ? s->f_to : s->f_from + (s->f_to - s->f_from) * ease_out_cubic(k);
        stage_place(s);
        moving = true;
    }
    /* en pause, l'eau se calme en 900 ms */
    double want = s->flowing ? SWELL : 0;
    if (s->amp != want) {
        double step = SWELL * dt / 0.9;
        s->amp = s->amp < want ? fmin(want, s->amp + step) : fmax(want, s->amp - step);
        moving = true;
    }
    if (s->flowing || s->amp > 0) { s->t += dt; moving = true; }
    if (moving && s->live && s->part) wave_paint(s);
}

static void stage_free_pix(stage_t *s)
{
    free(s->pix);
    s->pix = NULL;
}

static void stage_build_part(stage_t *s)
{
    if (s->part) { lv_obj_delete(s->part); s->part = NULL; }
    stage_free_pix(s);
    if (!P.thumb) {
        lv_obj_remove_flag(s->nozzle, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s->line, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s->tag, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_add_flag(s->nozzle, LV_OBJ_FLAG_HIDDEN);
    double ratio = (double)P.thumb_w / P.thumb_h;
    int maxh = s->H - 26, maxw = s->W - (s->live ? 70 : 20);
    int ph = maxh;
    if (ph > maxw / ratio) ph = (int)(maxw / ratio);
    int pw = (int)lround(ph * ratio);
    if (ph < 8 || pw < 8) return;
    s->pw = pw;
    s->ph = ph;
    s->px = (s->W - pw) / 2 + (s->live ? -24 : 0);
    s->py = s->H - 10 - ph;
    s->pix = scale_bgra(P.thumb, P.thumb_w, P.thumb_h, pw, ph);
    memset(&s->dsc, 0, sizeof s->dsc);
    s->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    s->dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
    s->dsc.header.w = pw;
    s->dsc.header.h = ph;
    s->dsc.header.stride = pw * 4;
    s->dsc.data = s->pix;
    s->dsc.data_size = (uint32_t)(pw * ph * 4);
    lv_image_cache_drop(&s->dsc);

    s->part = box(s->root, s->px, s->py, pw, ph);
    lv_obj_move_to_index(s->part, 0);
    s->ghost = lv_image_create(s->part);
    lv_image_set_src(s->ghost, &s->dsc);
    lv_obj_set_style_image_opa(s->ghost, s->live ? 51 : LV_OPA_COVER, 0);
    if (s->live) {
        s->fill = box(s->part, 0, ph, pw, 0);             /* coupe l'aperçu sous le trait */
        s->fill_img = lv_image_create(s->fill);
        lv_image_set_src(s->fill_img, &s->dsc);
        lv_obj_set_pos(s->fill_img, 0, -ph);
        lv_obj_remove_flag(s->line, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s->tag, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s->line, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s->tag, LV_OBJ_FLAG_HIDDEN);
    }
    stage_place(s);
    if (s->live) wave_paint(s);
}

stage_t *stage_create(lv_obj_t *parent, int x, int y, int w, int h)
{
    stage_t *s = calloc(1, sizeof *s);
    s->W = w;
    s->H = h;
    s->root = box(parent, x, y, w, h);
    lv_obj_add_flag(s->root, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    s->nozzle = ico(s->root, "printer-3d-nozzle", 90, TH->line);
    lv_obj_align(s->nozzle, LV_ALIGN_CENTER, 0, 0);
    rect(s->root, 0, h - 9, w, 5, TH->line, 2);                     /* plateau */
    /* couche en cours : la vague, puis l'étiquette */
    s->line = box(s->root, 0, 0, w, BAND);
    lv_obj_add_flag(s->line, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    s->tag = rect(s->root, w - 60, 0, 60, 28, TH->accent, TH->radius < 8 ? TH->radius : 8);
    s->tag_num = num(s->tag, "", 20, TH->onAccent);
    lv_obj_center(s->tag_num);
    s->ww = w - 60;
    s->wbuf = calloc((size_t)s->ww * BAND, 4);
    s->wave = lv_canvas_create(s->line);
    lv_canvas_set_buffer(s->wave, s->wbuf, s->ww, BAND, LV_COLOR_FORMAT_ARGB8888);
    lv_obj_set_pos(s->wave, 0, 0);
    s->live = true;
    s->amp = 0;
    s->last = now_mono();
    s->f_shown = s->f_to = 0;
    s->serial = P.thumb_serial - 1;
    stage_update(s);
    s->timer = lv_timer_create(stage_timer, 66, s);     /* 15 images par seconde au plus */
    return s;
}

void stage_update(stage_t *s)
{
    const pstate_t *st = &P.s;
    bool live = strcmp(st->state, "complete") != 0;
    double f = st->layers > 0 ? fmin(1.0, (double)st->layer / st->layers) : st->progress;
    s->flowing = !strcmp(st->state, "printing") && !U.asleep;
    char t[24];
    if (st->layers > 0) snprintf(t, sizeof t, "%d", st->layer);
    else snprintf(t, sizeof t, "%ld %%", lround(st->progress * 100));
    if (strcmp(lv_label_get_text(s->tag_num), t)) {
        lv_label_set_text(s->tag_num, t);
        int tw = text_width(t, font(F_NUM, 20)) + 16;
        lv_obj_set_width(s->tag, tw);
        lv_obj_set_x(s->tag, s->W - tw);
        lv_obj_center(s->tag_num);
        int nww = s->W - tw;
        if (nww != s->ww && nww > 0) {          /* bande de vague jusqu'à l'étiquette */
            s->ww = nww;
            free(s->wbuf);
            s->wbuf = calloc((size_t)s->ww * BAND, 4);
            lv_canvas_set_buffer(s->wave, s->wbuf, s->ww, BAND, LV_COLOR_FORMAT_ARGB8888);
        }
    }
    if (live != s->live || s->serial != P.thumb_serial) {
        s->live = live;
        s->serial = P.thumb_serial;
        s->f_shown = s->f_to = s->f_from = f;
        stage_build_part(s);
        return;
    }
    if (fabs(f - s->f_to) > 1e-6) {
        s->f_from = s->f_shown;
        s->f_to = f;
        s->f_t0 = now_mono();
    }
}

void stage_thumb(stage_t *s) { stage_update(s); }

void stage_delete(stage_t *s)
{
    if (!s) return;
    lv_timer_delete(s->timer);
    if (s->part) lv_image_cache_drop(&s->dsc);
    stage_free_pix(s);
    free(s->wbuf);
    free(s);
}

/* ------------------------------------------------------------ ciel étoilé de la veille */
typedef struct {
    float ax, ay, a, speed, r, light, beat, ph;
    lv_color_t c;
    lv_area_t last;
} star_t;

typedef struct {
    lv_obj_t *obj;
    star_t *stars;
    int n, w, h;
    double t, last;
    float level;
    lv_timer_t *timer;
} sky_t;

static uint32_t rnd_state = 7;
static double rnd(void)
{
    rnd_state = rnd_state * 1664525u + 1013904223u;
    return (rnd_state >> 8) / 16777216.0;
}

static void star_pos(sky_t *k, const star_t *s, double *x, double *y, double *light)
{
    double a = s->a + s->speed * k->t;
    *x = k->w / 2.0 + s->ax * cos(a);
    *y = k->h / 2.0 + s->ay * sin(a);
    *light = s->light * (0.78 + 0.22 * sin(s->beat * k->t + s->ph));
}

static void star_area(const star_t *s, double x, double y, lv_area_t *out, const lv_area_t *base)
{
    double R = s->r > 1.9 ? s->r * 3.2 : s->r;
    out->x1 = base->x1 + (int32_t)floor(x - R - 1);
    out->y1 = base->y1 + (int32_t)floor(y - R - 1);
    out->x2 = base->x1 + (int32_t)ceil(x + R + 1);
    out->y2 = base->y1 + (int32_t)ceil(y + R + 1);
}

static void sky_draw(lv_event_t *e)
{
    sky_t *k = lv_event_get_user_data(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t base;
    lv_obj_get_coords(k->obj, &base);
    lv_draw_rect_dsc_t d;
    for (int i = 0; i < k->n; i++) {
        star_t *s = &k->stars[i];
        double x, y, light;
        star_pos(k, s, &x, &y, &light);
        if (x < -4 || x > k->w + 4 || y < -4 || y > k->h + 4) continue;
        double lv = light * k->level;
        if (s->r > 1.9) {                           /* halo des plus proches */
            static const double K[2][2] = {{3.2, 0.10}, {2.0, 0.18}};
            for (int j = 0; j < 2; j++) {
                lv_draw_rect_dsc_init(&d);
                d.bg_color = s->c;
                d.bg_opa = (lv_opa_t)CLAMP(lround(K[j][1] * lv * 255), 0, 255);
                d.radius = LV_RADIUS_CIRCLE;
                double R = s->r * K[j][0];
                lv_area_t a = { base.x1 + (int32_t)lround(x - R), base.y1 + (int32_t)lround(y - R),
                                base.x1 + (int32_t)lround(x + R), base.y1 + (int32_t)lround(y + R) };
                lv_draw_rect(layer, &d, &a);
            }
        }
        lv_draw_rect_dsc_init(&d);
        d.bg_color = s->c;
        d.bg_opa = (lv_opa_t)CLAMP(lround(lv * 255), 0, 255);
        d.radius = LV_RADIUS_CIRCLE;
        lv_area_t a = { base.x1 + (int32_t)lround(x - s->r), base.y1 + (int32_t)lround(y - s->r),
                        base.x1 + (int32_t)lround(x + s->r), base.y1 + (int32_t)lround(y + s->r) };
        if (a.x2 <= a.x1) a.x2 = a.x1 + 1;
        if (a.y2 <= a.y1) a.y2 = a.y1 + 1;
        lv_draw_rect(layer, &d, &a);
    }
}

static void sky_timer(lv_timer_t *t)
{
    sky_t *k = lv_timer_get_user_data(t);
    double now = now_mono();
    k->t += fmin(0.4, now - k->last);       /* reprend où il en était après un arrêt */
    k->last = now;
    lv_area_t base;
    lv_obj_get_coords(k->obj, &base);
    /* ne redessine que l'ancienne et la nouvelle place de chaque étoile */
    for (int i = 0; i < k->n; i++) {
        star_t *s = &k->stars[i];
        double x, y, light;
        star_pos(k, s, &x, &y, &light);
        lv_area_t a;
        star_area(s, x, y, &a, &base);
        if (s->last.x2 > s->last.x1) {
            lv_area_t u = { LV_MIN(a.x1, s->last.x1), LV_MIN(a.y1, s->last.y1), LV_MAX(a.x2, s->last.x2),
                            LV_MAX(a.y2, s->last.y2) };
            lv_obj_invalidate_area(k->obj, &u);
        } else lv_obj_invalidate_area(k->obj, &a);
        s->last = a;
    }
}

static void sky_del(lv_event_t *e)
{
    sky_t *k = lv_event_get_user_data(e);
    if (k->timer) lv_timer_delete(k->timer);
    free(k->stars);
    free(k);
}

lv_obj_t *sky_create(lv_obj_t *parent, int w, int h)
{
    static const rgb_t tints[5] = {0xffffff, 0xffffff, 0xdfe9ff, 0xc4d6ff, 0xffeccf};
    sky_t *k = calloc(1, sizeof *k);
    k->w = w;
    k->h = h;
    k->level = 1;
    k->obj = rect(parent, 0, 0, w, h, 0x000000, 0);
    rnd_state = 7;
    double ax = w / sqrt(2.0), ay = h / sqrt(2.0);  /* orbites à la forme de l'écran, coins compris */
    double hole = fmax(330.0 / 2 / ax, 250.0 / 2 / ay);
    int n = (int)fmin(170, fmax(60, w * h / 3200.0));
    k->stars = calloc((size_t)n, sizeof(star_t));
    k->n = n;
    for (int i = 0; i < n; i++) {
        double near = pow(rnd(), 3);                /* beaucoup de lointaines, quelques proches */
        double r = sqrt(hole * hole + rnd() * fmax(0.0, 1 - hole * hole));
        star_t *s = &k->stars[i];
        s->ax = (float)(ax * r);
        s->ay = (float)(ay * r);
        s->a = (float)(rnd() * 2 * M_PI);
        s->speed = (float)(2 * M_PI / (300 - 150 * near));
        s->r = (float)(1.0 + 1.7 * near);
        s->light = (float)(0.55 + 0.45 * near);
        s->beat = (float)(0.5 + rnd() * 1.2);
        s->ph = (float)(rnd() * 6.3);
        s->c = C(tints[(int)(rnd() * 5) % 5]);
    }
    lv_obj_add_event_cb(k->obj, sky_draw, LV_EVENT_DRAW_MAIN, k);
    lv_obj_add_event_cb(k->obj, sky_del, LV_EVENT_DELETE, k);
    lv_obj_set_user_data(k->obj, k);
    return k->obj;
}

void sky_run(lv_obj_t *obj, bool on, float level)
{
    sky_t *k = lv_obj_get_user_data(obj);
    if (!k) return;
    if (k->level != level) { k->level = level; lv_obj_invalidate(obj); }
    if (on && !k->timer) {
        k->last = now_mono();
        k->timer = lv_timer_create(sky_timer, 100, k);      /* 10 images par seconde */
    } else if (!on && k->timer) {
        lv_timer_delete(k->timer);
        k->timer = NULL;
    }
}

/* ------------------------------------------------------------ extrudeur en coupe (chargement, déchargement)
 * Les poulies poussent le filament, qui fond et coule ; au déchargement, tout repart vers le haut.
 * Dessiné dans un cadre de 240 x 340, agrandi à la taille de l'élément. Même dessin que la classe Feed
 * de zscreen/scenery.py. */
#define FW 240.0
#define FH 340.0
#define FCX 120.0
#define GEAR_Y 92.0
#define PITCH 33.0
#define TEETH 16
#define BLOCK 214.0
#define TIP 286.0
#define FLOOR 331.0

typedef struct {
    lv_obj_t *obj;
    lv_timer_t *timer;
    bool load, running, active;
    double heat, speed, last;
    double travel;              /* chemin des poulies, négatif vers le haut */
    double tip;                 /* bout du filament */
    double melted;              /* secondes de coulée */
    rgb_t filament, hot, metal, plate, inner, ink;
    /* le cadre sur l'écran, pendant le dessin */
    lv_layer_t *layer;
    double k, ox, oy;
} feed_t;

static int32_t FX(feed_t *f, double x) { return (int32_t)lround(f->ox + x * f->k); }
static int32_t FY(feed_t *f, double y) { return (int32_t)lround(f->oy + y * f->k); }

static void f_rect(feed_t *f, double x, double y, double w, double h, rgb_t c, double r, lv_opa_t opa)
{
    if (w <= 0 || h <= 0) return;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = C(c);
    d.bg_opa = opa;
    d.radius = (int32_t)lround(r * f->k);
    lv_area_t a = { FX(f, x), FY(f, y), FX(f, x + w) - 1, FY(f, y + h) - 1 };
    if (a.x2 < a.x1) a.x2 = a.x1;
    if (a.y2 < a.y1) a.y2 = a.y1;
    lv_draw_rect(f->layer, &d, &a);
}

static void f_disc(feed_t *f, double x, double y, double rx, double ry, rgb_t c, rgb_t border, double bw)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = C(c);
    d.radius = LV_RADIUS_CIRCLE;
    if (bw > 0) {
        d.border_color = C(border);
        d.border_width = LV_MAX(1, (int32_t)lround(bw * f->k));
    }
    lv_area_t a = { FX(f, x - rx), FY(f, y - ry), FX(f, x + rx), FY(f, y + ry) };
    lv_draw_rect(f->layer, &d, &a);
}

static void f_line(feed_t *f, double x1, double y1, double x2, double y2, rgb_t c, double w, bool round, lv_opa_t opa)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = C(c);
    d.opa = opa;
    d.width = LV_MAX(1, (int32_t)lround(w * f->k));
    d.round_start = d.round_end = round;
    d.p1.x = (lv_value_precise_t)(f->ox + x1 * f->k);
    d.p1.y = (lv_value_precise_t)(f->oy + y1 * f->k);
    d.p2.x = (lv_value_precise_t)(f->ox + x2 * f->k);
    d.p2.y = (lv_value_precise_t)(f->oy + y2 * f->k);
    /* presque horizontal ou vertical : LVGL le dessine de travers (trait qui déborde), on le redresse */
    if (fabs((double)(d.p2.y - d.p1.y)) < 0.5) d.p2.y = d.p1.y;
    if (fabs((double)(d.p2.x - d.p1.x)) < 0.5) d.p2.x = d.p1.x;
    /* et toujours de gauche à droite (de haut en bas) : à l'envers, un trait droit déborde aussi */
    if (d.p1.x > d.p2.x || (d.p1.x == d.p2.x && d.p1.y > d.p2.y)) {
        lv_point_precise_t q = d.p1;
        d.p1 = d.p2;
        d.p2 = q;
    }
    lv_draw_line(f->layer, &d);
}

static double feed_tip(feed_t *f) { return f->tip; }

static void feed_reset(feed_t *f)
{
    f->travel = 0;
    f->tip = f->load ? GEAR_Y + 6 : TIP;
    f->melted = 0;
}

/* vitesse réelle (mm/s) → unités du cadre par seconde, dans des limites agréables à l'œil */
static double feed_pace(feed_t *f)
{
    double v = f->speed;
    if (v == 0) return 0;
    double a = fmax(26.0, fmin(v > 0 ? 90.0 : 60.0, fabs(v) * (v > 0 ? 6 : 3.5)));
    return v > 0 ? a : -a;
}

static bool feed_flowing(feed_t *f) { return f->running && f->speed > 0 && f->tip >= TIP; }

static void feed_gear(feed_t *f, double x, double a)
{
    double y = GEAR_Y;
    /* dents : traits épais du rayon 27 au rayon 35, sur un disque ; liseré couleur du corps */
    for (int pass = 0; pass < 2; pass++) {
        rgb_t c = pass ? f->ink : f->plate;
        double grow = pass ? 0 : 1.6;
        for (int i = 0; i < TEETH; i++) {
            double t = a + i * 2 * M_PI / TEETH;
            f_line(f, x + 26 * cos(t), y + 26 * sin(t), x + (35 + grow * 0.5) * cos(t), y + (35 + grow * 0.5) * sin(t), c,
                   6.2 + grow * 2, false, LV_OPA_COVER);
        }
        f_disc(f, x, y, 29.5 + grow, 29.5 + grow, c, c, 0);
    }
    for (int i = 0; i < 4; i++) {           /* trous : la rotation se voit d'un coup d'œil */
        double t = a + i * M_PI / 2;
        f_disc(f, x + 17.5 * cos(t), y + 17.5 * sin(t), 5, 5, f->plate, f->plate, 0);
    }
    f_disc(f, x, y, 6, 6, f->plate, f->plate, 0);
}

static void feed_strand(feed_t *f)
{
    double cx = FCX, tip = feed_tip(f), melt = BLOCK + 8;
    rgb_t soft = mix(f->filament, f->hot, 0.75);
    lv_opa_t opa = LV_OPA_COVER;
    if (tip > 0) f_rect(f, cx - 6.5, 0, 13, fmin(tip, melt), f->filament, 0, opa);
    if (tip > melt) {
        f_rect(f, cx - 6.5, melt - 0.5, 13, fmin(tip, BLOCK + 50) - melt + 0.5, soft, 0, opa);
        if (tip > BLOCK + 50) f_rect(f, cx - 3, BLOCK + 49, 6, tip - BLOCK - 49, soft, 0, opa);
    }
    /* stries : on voit le filament avancer */
    int lum = (int)(0.299 * ((f->filament >> 16) & 255) + 0.587 * ((f->filament >> 8) & 255) + 0.114 * (f->filament & 255));
    rgb_t shine = mix(f->filament, lum < 150 ? 0xffffff : 0x000000, 0.35);
    double y = fmod(f->travel, 17.0);
    if (y < 0) y += 17;
    y -= 17;
    for (; y < fmin(tip, melt) - 5; y += 17)
        if (y > 0) f_line(f, cx - 5.2, y + 4, cx + 5.2, y, shine, 2.2, false, opa);
}

static void feed_melt(feed_t *f)
{
    /* le fil qui coule sous la buse, puis s'enroule en petit tas */
    double cx = FCX, t = f->melted;
    double end = fmin(FLOOR, TIP + 60 * t);
    rgb_t hot = mix(f->filament, f->hot, 0.75);
    if (end >= FLOOR) {
        double grown = fmin(1.0, (t - 0.75) / 7);
        if (grown < 0) grown = 0;
        int rows = 1 + (int)(grown * 3);
        for (int i = 0; i < rows; i++) {
            double rx = (13 + 25 * grown) * (1 - i / (rows + 1.2));
            f_disc(f, cx + 2.5 * sin(i * 2.4), FLOOR - 1 - i * 6.5, rx, 5.5, f->filament, mix(f->filament, 0, 0.3), 1.2);
        }
        end -= 5 + (rows - 1) * 6.5;
    }
    if (!feed_flowing(f)) return;           /* plus rien ne sort : il reste le tas */
    double px = cx, py = TIP - 1;
    for (double y = TIP; y < end;) {
        y = fmin(end, y + 3);
        double far = (y - TIP) / (FLOOR - TIP);
        double x = cx + 7 * far * far * sin(4.2 * t - 3.0 * far);
        f_line(f, px, py, x, y, hot, 5.5, true, LV_OPA_COVER);
        px = x;
        py = y;
    }
}

static void feed_draw(lv_event_t *e)
{
    feed_t *f = lv_event_get_user_data(e);
    lv_area_t c;
    lv_obj_get_coords(f->obj, &c);
    double w = lv_area_get_width(&c), h = lv_area_get_height(&c);
    f->k = fmin(w / FW, h / FH);
    if (f->k <= 0) return;
    f->layer = lv_event_get_layer(e);
    f->ox = c.x1 + (w - FW * f->k) / 2;
    f->oy = c.y1 + (h - FH * f->k) / 2;
    double cx = FCX;
    rgb_t warm = mix(f->metal, f->hot, CLAMP(f->heat, 0, 1));
    f_rect(f, 34, 34, 172, 116, f->plate, 14, LV_OPA_COVER);        /* corps */
    f_rect(f, cx - 15, 8, 30, 34, f->metal, 5, LV_OPA_COVER);       /* entrée */
    for (int i = 0; i < 4; i++) f_rect(f, cx - 40, 156 + i * 13, 80, 8, f->metal, 3, LV_OPA_COVER);   /* radiateur */
    f_rect(f, cx - 13, 150, 26, BLOCK - 148, f->metal, 0, LV_OPA_COVER);
    f_rect(f, cx - 46, BLOCK, 92, 44, warm, 7, LV_OPA_COVER);       /* bloc chauffant */
    /* buse : un collier, puis un cône dessiné ligne à ligne (sans joint visible) */
    rgb_t brass = 0xc99a3f;
    f_rect(f, cx - 20, BLOCK + 44, 40, 10, brass, 0, LV_OPA_COVER);
    double y0 = BLOCK + 54, y1 = TIP, step = 1 / f->k;
    for (double y = y0; y < y1; y += step) {
        double k = (y + step / 2 - y0) / (y1 - y0), half = 20 - 13 * k;
        f_rect(f, cx - half, y, 2 * half, step, brass, 0, LV_OPA_COVER);
    }
    f_rect(f, cx - 9, 0, 18, BLOCK + 50, f->inner, 0, LV_OPA_COVER);              /* passage, vu en coupe */
    f_rect(f, cx - 4, BLOCK + 48, 8, TIP - BLOCK - 48, f->inner, 0, LV_OPA_COVER);
    feed_strand(f);
    double turn = f->travel / PITCH;
    feed_gear(f, cx - PITCH - 7, turn);
    feed_gear(f, cx + PITCH + 7, -turn + M_PI / TEETH);
    if (f->melted > 0) feed_melt(f);
}

static void feed_timer(lv_timer_t *t)
{
    feed_t *f = lv_timer_get_user_data(t);
    double now = now_mono(), dt = fmin(0.2, now - f->last);     /* reprend où il en était après un arrêt */
    f->last = now;
    double d = feed_pace(f) * dt;
    f->travel += d;
    if (d > 0 && f->tip >= TIP) f->melted += dt;
    f->tip = fmax(-20.0, fmin(TIP, f->tip + d));
    lv_obj_invalidate(f->obj);
}

static void feed_del(lv_event_t *e)
{
    feed_t *f = lv_event_get_user_data(e);
    if (f->timer) lv_timer_delete(f->timer);
    free(f);
}

lv_obj_t *feed_create(lv_obj_t *parent, int x, int y, int w, int h)
{
    feed_t *f = calloc(1, sizeof *f);
    f->obj = box(parent, x, y, w, h);
    f->load = true;
    f->heat = 1;
    feed_reset(f);
    f->filament = TH->accent;
    f->hot = TH->hot;
    f->metal = TH->line;
    f->plate = TH->raised;
    f->inner = TH->bg;
    f->ink = TH->muted;
    lv_obj_add_event_cb(f->obj, feed_draw, LV_EVENT_DRAW_MAIN, f);
    lv_obj_add_event_cb(f->obj, feed_del, LV_EVENT_DELETE, f);
    lv_obj_set_user_data(f->obj, f);
    return f->obj;
}

void feed_set(lv_obj_t *obj, bool load, bool active, double speed, bool running, double heat)
{
    feed_t *f = obj ? lv_obj_get_user_data(obj) : NULL;
    if (!f) return;
    bool redraw = false;
    if (f->load != load || (active && !f->active)) { f->load = load; feed_reset(f); redraw = true; }
    f->active = active;
    f->speed = speed;
    if (fabs(f->heat - heat) > 0.01) { f->heat = heat; redraw = true; }
    if (running && !f->timer) {
        f->last = now_mono();
        f->timer = lv_timer_create(feed_timer, 60, f);      /* environ 16 images par seconde */
    } else if (!running && f->timer) {
        lv_timer_delete(f->timer);
        f->timer = NULL;
    }
    if (f->running != running) { f->running = running; redraw = true; }
    if (redraw) lv_obj_invalidate(f->obj);
}
