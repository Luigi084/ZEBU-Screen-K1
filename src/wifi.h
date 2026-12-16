/* ZEBU Screen K1 - Wi-Fi par wpa_supplicant (socket de contrôle, comme sur la K1)
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#ifndef ZEBU_WIFI_H
#define ZEBU_WIFI_H

#include <stdbool.h>

#define MAX_NETS 40

typedef struct {
    char ssid[64];
    int signal;             /* 0 à 100 */
    int id;                 /* réseau enregistré : son numéro, sinon -1 */
    bool secure, enterprise, saved, current;
} wnet_t;

typedef struct {
    bool ok;                /* wpa_supplicant joignable */
    bool connected;
    char ssid[64], ip[48], iface[32];
    wnet_t nets[MAX_NETS];
    int n;
    char busy[64];          /* "", "scan" ou le réseau en cours de connexion */
    unsigned serial;        /* change à chaque nouvelle lecture */
} wifi_t;

extern wifi_t WF;

void wifi_watch(bool on);       /* page Wi-Fi ouverte : lectures régulières */
void wifi_tick(void);           /* une fois par seconde */
void wifi_scan(void);
void wifi_connect(const char *ssid, const char *password);
void wifi_forget(const char *ssid);
bool wifi_valid_password(const char *p);
const char *wifi_summary(void);

#endif
