/* ZEBU Screen K1 - client Moonraker : JSON-RPC sur websocket, sans fil d'exécution
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#ifndef ZEBU_MOONRAKER_H
#define ZEBU_MOONRAKER_H

#include <stdbool.h>
#include "cJSON.h"

typedef void (*mr_cb)(cJSON *result, const char *err, void *ctx);

typedef struct {
    void (*opened)(void);
    void (*closed)(void);
    void (*notify)(const char *method, cJSON *params);
} mr_events_t;

void mr_start(const char *host, int port, const mr_events_t *ev);
void mr_stop(void);
/* envoie une requête (params repris, peut être NULL) ; false si la liaison est coupée */
bool mr_call(const char *method, cJSON *params, mr_cb cb, void *ctx);
bool mr_is_open(void);
/* à appeler en boucle : attend au plus timeout_ms une activité réseau, puis la traite */
void mr_poll(int timeout_ms);
void mr_forget_callbacks(void);
const char *mr_host(void);
int mr_port(void);

#endif
