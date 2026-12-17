/* ZEBU Screen K1 - motifs de fond dessinés par l'écran (clé « pattern » d'un thème), relief simulé :
 * lumière en haut à gauche, dans la couleur de fond du thème. Calculé une fois par changement de thème,
 * point par point (les bords en biais sont lissés : 4 échantillons par point). Mêmes dessins que
 * qml/Patterns.js de ZEBU Screen, pour une image de 1280 px de côté recadrée pour remplir l'écran.
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "patterns.h"

#include <math.h>
#include <string.h>

typedef struct { double r, g, b; } col_t;

static col_t rgbc(rgb_t c) { return (col_t){ (c >> 16) & 255, (c >> 8) & 255, c & 255 }; }

/* v de -1 à 1 : vers le noir ou vers le blanc, en gardant la teinte */
static col_t shade(rgb_t c, double v)
{
    col_t a = rgbc(c);
    if (v > 1) v = 1;
    if (v < -1) v = -1;
    if (v > 0) return (col_t){ a.r + (255 - a.r) * v, a.g + (255 - a.g) * v, a.b + (255 - a.b) * v };
    return (col_t){ a.r * (1 + v), a.g * (1 + v), a.b * (1 + v) };
}

static col_t lerp(col_t a, col_t b, double t)
{
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return (col_t){ a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
}

/* dégradé à trois arrêts : 0, m, 1 */
static col_t stops3(col_t a, col_t b, col_t c, double m, double t)
{
    return t < m ? lerp(a, b, t / m) : lerp(b, c, (t - m) / (1 - m));
}

typedef struct {
    int kind;
    rgb_t bg;
    double e, size, x0, y0;
    col_t base, b0, b1, b2, shadow;     /* couleurs du motif */
} pat_t;

enum { P_NONE, P_GRADIENT, P_HONEYCOMB, P_TREADPLATE, P_CARBON };

/* ---------- nid d'abeille : alvéoles en relief, pointe en haut */
static bool in_hex(double x, double y, double r)
{
    const double h = 0.8660254037844386;
    x = fabs(x);
    y = fabs(y);
    return x <= r * h && x * 0.5 + y * h <= r * h;
}

static col_t honeycomb(const pat_t *p, double x, double y)
{
    double r = p->size, dx = sqrt(3.0) * r, dy = 1.5 * r;
    double ly = y - p->y0;
    int row0 = (int)floor(ly / dy);
    for (int row = row0 - 1; row <= row0 + 1; row++) {
        double cy = p->y0 + row * dy, off = (row & 1) ? dx / 2 : 0;
        int col = (int)floor((x - p->x0 - off) / dx + 0.5);
        for (int c = col - 1; c <= col + 1; c++) {
            double cx = p->x0 + c * dx + off, u = x - cx, v = y - cy;
            if (!in_hex(u, v, r * 0.90)) continue;
            if (in_hex(u, v, r * 0.74)) return p->b1;      /* dessus de l'alvéole */
            return stops3(p->b0, p->b1, p->b2, 0.5, (u + v + 2 * r) / (4 * r));     /* biseau */
        }
    }
    return p->base;                                         /* fond entre les alvéoles */
}

/* ---------- tôle larmée : larmes inclinées à ±45°, ombre portée en bas à droite */
static col_t treadplate(const pat_t *p, double x, double y)
{
    double s = p->size;
    int i = (int)floor((x - p->x0) / s), j = (int)floor((y - p->y0) / s);
    col_t out = p->base;
    bool shadowed = false;
    /* une larme peut déborder sur la case voisine : on regarde les 4 plus proches */
    for (int jj = j - 1; jj <= j + 1; jj++)
        for (int ii = i - 1; ii <= i + 1; ii++) {
            double cx = p->x0 + (ii + 0.5) * s, cy = p->y0 + (jj + 0.5) * s;
            double a = (((ii + jj) % 2 + 2) % 2 == 0 ? 1 : -1) * M_PI / 4, ca = cos(a), sa = sin(a);
            double u = x - cx, v = y - cy;
            double lu = u * ca + v * sa, lv = -u * sa + v * ca;          /* dans le repère de la larme */
            double eu = lu / (0.36 * s), ev = lv / (0.10 * s);
            if (eu * eu + ev * ev <= 1) return stops3(p->b0, p->b1, p->b2, 0.55, (ev + 1) / 2);
            double su = (lu - 0.035 * s) / (0.36 * s), sv = (lv - 0.035 * s) / (0.10 * s);
            if (su * su + sv * sv <= 1) shadowed = true;
        }
    return shadowed ? p->shadow : out;
}

/* ---------- carbone en relief : sergé 2/2, chaque mèche brillante au milieu */
static col_t carbon3d(const pat_t *p, double x, double y)
{
    double s = p->size;
    double fx = (x - p->x0) / s, fy = (y - p->y0) / s;
    int i = (int)floor(fx), j = (int)floor(fy);
    double lx = fx - i, ly = fy - j;
    bool horiz = (((i + j) % 4) + 4) % 4 < 2;
    double t = horiz ? ly : 1 - lx;
    const col_t *c = horiz ? &p->b0 : &p->b2;       /* b0/b1 : travers, b2/shadow : long */
    return horiz ? stops3(c[0], p->b1, c[0], 0.45, t) : stops3(c[0], p->shadow, c[0], 0.45, t);
}

static col_t sample(const pat_t *p, double x, double y)
{
    switch (p->kind) {
    case P_HONEYCOMB: return honeycomb(p, x, y);
    case P_TREADPLATE: return treadplate(p, x, y);
    case P_CARBON: return carbon3d(p, x, y);
    default: return p->base;
    }
}

bool pattern_known(const char *name)
{
    return !strcmp(name, "gradient") || !strcmp(name, "honeycomb") || !strcmp(name, "treadplate") || !strcmp(name, "carbon3d");
}

void pattern_render(uint8_t *buf, int w, int h, const theme_t *t)
{
    pat_t p;
    memset(&p, 0, sizeof p);
    p.bg = t->bg;
    double relief = t->pattern_relief / 100.0, scale = t->pattern_scale / 100.0;
    double side = w > h ? w : h, k = side / 1280.0;
    p.x0 = (w - side) / 2;
    p.y0 = (h - side) / 2;
    p.base = rgbc(t->bg);
    if (!strcmp(t->pattern, "gradient")) {
        p.kind = P_GRADIENT;
        double a = 0.10 + 0.40 * relief;
        p.b0 = shade(t->bg, a * 0.5);
        p.b2 = shade(t->bg, -a * 0.5);
    } else if (!strcmp(t->pattern, "honeycomb")) {
        p.kind = P_HONEYCOMB;
        p.size = 40 * scale * k;
        p.e = 0.06 + 0.22 * relief;
        p.base = shade(t->bg, -0.12 - 0.10 * relief);
        p.b0 = shade(t->bg, p.e);
        p.b1 = rgbc(t->bg);
        p.b2 = shade(t->bg, -p.e * 1.2);
    } else if (!strcmp(t->pattern, "treadplate")) {
        p.kind = P_TREADPLATE;
        p.size = 64 * scale * k;
        p.e = 0.10 + 0.30 * relief;
        p.b0 = shade(t->bg, p.e);
        p.b1 = shade(t->bg, p.e * 0.2);
        p.b2 = shade(t->bg, -p.e);
        p.shadow = shade(t->bg, -p.e * 0.8);
    } else if (!strcmp(t->pattern, "carbon3d")) {
        p.kind = P_CARBON;
        p.size = 16 * scale * k;
        p.e = 0.04 + 0.16 * relief;
        p.b0 = shade(t->bg, 0.03 - p.e);          /* mèche en travers : bords, milieu */
        p.b1 = shade(t->bg, 0.03 + p.e * 0.8);
        p.b2 = shade(t->bg, -0.05 - p.e);         /* mèche en long */
        p.shadow = shade(t->bg, -0.05 + p.e * 0.8);
    }
    if (p.size > 0 && p.size < 2) p.size = 2;

    /* dégradé : du haut à gauche vers le bas, même axe que l'image carrée */
    double gx = side * 0.35 / 1.35, gy = side, gl = gx * gx + gy * gy;
    bool smooth = p.kind == P_HONEYCOMB || p.kind == P_TREADPLATE;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            col_t c;
            if (p.kind == P_GRADIENT) {
                double tt = ((x - p.x0) * gx + (y - p.y0) * gy) / gl;
                c = lerp(p.b0, p.b2, tt);
            } else if (smooth) {
                col_t a = sample(&p, x + 0.25, y + 0.25), b = sample(&p, x + 0.75, y + 0.25);
                col_t d = sample(&p, x + 0.25, y + 0.75), e = sample(&p, x + 0.75, y + 0.75);
                c = (col_t){ (a.r + b.r + d.r + e.r) / 4, (a.g + b.g + d.g + e.g) / 4, (a.b + b.b + d.b + e.b) / 4 };
            } else c = sample(&p, x + 0.5, y + 0.5);
            uint8_t *o = buf + ((size_t)y * w + x) * 4;
            o[0] = (uint8_t)lround(c.b);
            o[1] = (uint8_t)lround(c.g);
            o[2] = (uint8_t)lround(c.r);
            o[3] = 0xff;
        }
}
