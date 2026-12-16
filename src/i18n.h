/* ZEBU Screen K1 - traductions : lang/xx.json, clés en anglais (mêmes fichiers que ZEBU Screen)
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#ifndef ZEBU_I18N_H
#define ZEBU_I18N_H

typedef struct { char id[8]; char name[48]; } lang_t;

void i18n_load(const char *here, const char *user_dir);
void i18n_use(const char *lang);        /* vide : celle du système, sinon l'anglais */
const char *i18n_current(void);
int i18n_languages(const lang_t **out);
/* texte traduit (pointeur stable jusqu'au prochain changement de langue) */
const char *tr(const char *key);
/* texte traduit avec %1, %2… remplacés ; résultat dans un tampon tournant (16 de 512 octets) */
const char *trf(const char *key, ...);  /* arguments : chaînes, terminées par NULL */

#endif
