/* ZEBU Screen K1 - motifs de fond (gradient, honeycomb, treadplate, carbon3d)
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#ifndef ZEBU_PATTERNS_H
#define ZEBU_PATTERNS_H

#include "theme.h"
#include <stdbool.h>
#include <stdint.h>

bool pattern_known(const char *name);
/* buf : w x h points XRGB8888 */
void pattern_render(uint8_t *buf, int w, int h, const theme_t *t);

#endif
