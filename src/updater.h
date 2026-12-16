/* ZEBU Screen K1 - mises à jour depuis les versions publiées sur GitHub
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#ifndef ZEBU_UPDATER_H
#define ZEBU_UPDATER_H

#include <stdbool.h>

void upd_init(void);
void upd_tick(void);            /* une fois par seconde */
void upd_check(void);
void upd_install(void);
void upd_touched(void);
const char *upd_text(void);
bool upd_available(void);
bool upd_enabled(void);
bool upd_auto(void);
void upd_set_auto(bool on);
/* le programme doit se fermer pour que la nouvelle version démarre */
bool upd_restart_wanted(void);

#endif
