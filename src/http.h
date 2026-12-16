/* ZEBU Screen K1 - téléchargements HTTP (aperçus des pièces) dans un fil à part
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#ifndef ZEBU_HTTP_H
#define ZEBU_HTTP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* image décodée : pixels BGRA (ARGB8888 de LVGL) ; NULL si échec. Le receveur garde la mémoire (free). */
typedef void (*http_image_cb)(uint8_t *pix, int w, int h, void *ctx);

void http_init(void);
/* télécharge un PNG, le décode et, si crop, le recadre sur la partie non transparente */
void http_get_image(const char *url, bool crop, http_image_cb cb, void *ctx);
/* livre les résultats terminés (fil principal) */
void http_poll(void);
/* oublie les demandes en attente dont le contexte vaut ctx (page fermée) */
void http_cancel(void *ctx);
/* encode un texte pour une adresse (chemins de fichiers) */
void url_quote(const char *in, char *out, size_t n);

#endif
