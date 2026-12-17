/* ZEBU Screen K1 - état de l'imprimante, calculé depuis Moonraker (comme zscreen/printer.py)
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#ifndef ZEBU_PRINTER_H
#define ZEBU_PRINTER_H

#include <stdbool.h>
#include <stdint.h>
#include "cJSON.h"

#define MAX_HEATERS 10
#define MAX_MACROS 96
#define MAX_PRESETS 8
#define MAX_FILES 200
#define MAX_DIRS 50
#define MAX_LOG 80
#define HIST 300                /* points d'historique (1 par seconde) */

typedef struct {
    char id[64];                /* objet Klipper : extruder, heater_bed, temperature_sensor x */
    char shortname[48];
    char label[48];
    const char *icon;
    bool heater;
    int max;
} heater_t;

typedef struct { bool has; double t, target, power; } temp_t;

typedef struct { char name[64]; char label[64]; char desc[160]; } macro_t;

typedef struct {
    char name[32];
    char macro[64];             /* préchauffage par macro PREHEAT_x */
    int n;
    char heater[6][48];
    double value[6];
    int nfans;
    char fan[4][48];
    double fanval[4];
    char gcode[256];
} preset_t;

typedef struct { char name[32]; int temp; } material_t;

typedef struct {
    char name[128], path[256], date[20], time[24], weight[16], filament[32];
    char thumb[512];            /* adresse de l'aperçu (petit) */
    double modified;
} file_t;

typedef struct {
    char state[16];             /* offline starting error standby printing paused complete cancelled failed */
    char msg[256];
    bool active, busy;
    char file[128], path[256];
    double progress;
    int layer, layers;
    char elapsed[24], remaining[24], eta[8];
    int speed, flow, fan;
    bool has_fan;
    double light;               /* lumière, de 0 à 1 ; -1 si inconnue */
    double zoff;
    double pos[3];
    char homed[4];
    bool all_homed, can_extrude;
    temp_t temps[MAX_HEATERS];
} pstate_t;

typedef struct {
    char stage[8];              /* idle heat move done */
    char action[8];             /* load unload */
    double target;
    bool hot;                   /* l'extrudeur a commencé à bouger */
    double feed;                /* vitesse réelle de l'extrudeur, mm/s, négative au déchargement */
} filament_t;

typedef struct { char t[200]; bool err; } logline_t;

/* CFS de Creality (module Klipper « box ») : un boîtier de 4 emplacements */
enum { SLOT_EMPTY, SLOT_UNSET, SLOT_DEFINED };
typedef struct {
    int kind;                   /* vide, bobine sans description (sans RFID), décrite */
    char name[48], material[24], brand[32];
    bool has_color;
    uint32_t color;             /* 0xRRGGBB */
    int remain;                 /* mètres restants, -1 inconnu */
} cfs_slot_t;

typedef struct {
    bool present;               /* objet « box » connecté */
    int box;                    /* 1 à 4 : premier boîtier connecté */
    char version[24];
    cfs_slot_t slot[4];
    int active;                 /* emplacement en cours (dernière commande T), -1 inconnu */
} cfs_t;

typedef struct {
    bool open;
    char title[128];
    char text[1024];
    int nbtn, nfoot;
    struct { char label[64]; char gcode[192]; char style[16]; } btn[10], foot[4];
} prompt_t;

/* ce qui a changé depuis le dernier appel à printer_take_changes() */
enum {
    CH_STATE = 1, CH_STRUCT = 2, CH_FILES = 4, CH_HISTORY = 8, CH_LOG = 16, CH_PROMPT = 32,
    CH_THUMB = 64, CH_FILAMENT = 128, CH_PRESETS = 256, CH_CFS = 512, CH_LIGHT = 1024
};

typedef struct {
    pstate_t s;
    heater_t heaters[MAX_HEATERS]; int nheaters;
    macro_t macros[MAX_MACROS]; int nmacros;
    preset_t presets[MAX_PRESETS]; int npresets;
    material_t materials[4]; int nmaterials;
    macro_t move_macros[2]; int nmove_macros;
    bool move_macro_ask[2];
    bool macros_heat;
    double min_extrude;
    file_t files[MAX_FILES]; int nfiles;
    char dirs[MAX_DIRS][96]; int ndirs;
    char folder[256];
    logline_t log[MAX_LOG]; int nlog;
    prompt_t prompt;
    filament_t fil;
    cfs_t cfs;
    bool cfs_unload_macro, cfs_refresh_macro;
    bool light;                 /* bouton de la lumière dans le bandeau */
    /* aperçu de la pièce en cours : pixels BGRA (ordre LVGL ARGB8888), recadrés sur la pièce */
    uint8_t *thumb; int thumb_w, thumb_h; unsigned thumb_serial;
    /* historique : température et consigne */
    float hist_t[MAX_HEATERS][HIST], hist_g[MAX_HEATERS][HIST]; int hist_n[MAX_HEATERS];
} printer_t;

extern printer_t P;

void printer_init(void);
void printer_connect(const char *host, int port);
/* à appeler souvent : réseau, calculs regroupés, horloge */
void printer_poll(int timeout_ms);
unsigned printer_take_changes(void);
/* message à afficher : genre "info" ou "error" ; renvoie false s'il n'y en a pas */
bool printer_take_toast(char *text, int n, char *kind);
void printer_toast(const char *text, const char *kind);

int heater_index(const char *id);
const preset_t *preset_for_heater(int i, const char *shortname, double *value);

/* commandes */
void pr_gcode(const char *script);
void pr_set_temp(const char *shortname, double target);
void pr_preset(const preset_t *p);
void pr_cooldown(void);
void pr_move(char axis, double dist);
void pr_extrude(double dist);
void pr_babystep(double d);
void pr_set_speed(int v);
void pr_set_flow(int v);
void pr_set_fan(int v);
void pr_pause(void);
void pr_resume(void);
void pr_cancel(void);
void pr_start(const char *path);
void pr_clear_job(void);
void pr_emergency_stop(void);
void pr_restart_klipper(void);
void pr_restart_firmware(void);
void pr_reboot(void);
void pr_shutdown(void);
void pr_dismiss_prompt(void);
void pr_list_dir(const char *path);
void pr_start_filament(const char *action, double target);
void pr_cancel_filament(void);
void pr_filament_seen(void);
/* CFS : relire les bobines, charger l'emplacement 0 à 3, décharger */
void pr_cfs_refresh(void);
void pr_cfs_load(int slot);
void pr_cfs_unload(void);
/* lumière : macro TOGGLE_LED (ou voisine), sinon éteint → 30 → 60 → 100 % sur output_pin LED */
void pr_light_toggle(void);
bool cfs_actions_allowed(void);

#endif
