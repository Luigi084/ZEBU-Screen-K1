/* ZEBU Screen K1 - CFS de Creality : lecture de l'objet Klipper « box »
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#ifndef ZEBU_CFS_H
#define ZEBU_CFS_H

#include "cJSON.h"
#include "printer.h"

void cfs_parse(cJSON *box, cfs_t *out);

#endif
