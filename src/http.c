/* ZEBU Screen K1 - téléchargements HTTP (aperçus des pièces) dans un fil à part
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "http.h"
#include "util.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "lvgl.h"
#include "src/libs/lodepng/lodepng.h"

typedef struct job {
    char url[640];
    bool crop;
    http_image_cb cb;
    void *ctx;
    bool cancelled;
    uint8_t *pix; int w, h;
    struct job *next;
} job_t;

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static job_t *todo, *done;
static job_t *working;

void url_quote(const char *in, char *out, size_t n)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t o = 0;
    for (; *in && o + 4 < n; in++) {
        unsigned char c = (unsigned char)*in;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-_.~/", c))
            out[o++] = (char)c;
        else { out[o++] = '%'; out[o++] = hex[c >> 4]; out[o++] = hex[c & 15]; }
    }
    out[o] = 0;
}

/* GET http://hote:port/chemin en HTTP/1.0 (pas de découpage « chunked ») */
static uint8_t *fetch(const char *url, size_t *len)
{
    if (!starts_with(url, "http://")) return NULL;
    char host[128] = "", path[600] = "/";
    int port = 80;
    const char *h = url + 7, *slash = strchr(h, '/');
    size_t hl = slash ? (size_t)(slash - h) : strlen(h);
    if (hl >= sizeof host) return NULL;
    memcpy(host, h, hl);
    host[hl] = 0;
    if (slash) scopy(path, slash, sizeof path);
    char *colon = strchr(host, ':');
    if (colon) { *colon = 0; port = atoi(colon + 1); }

    struct sockaddr_in sa = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port) };
    if (inet_pton(AF_INET, host, &sa.sin_addr) != 1) {
        struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM }, *res = NULL;
        if (getaddrinfo(host, NULL, &hints, &res) != 0 || !res) return NULL;
        sa.sin_addr = ((struct sockaddr_in *)res->ai_addr)->sin_addr;
        freeaddrinfo(res);
    }
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return NULL;
    struct timeval tv = { 5, 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    if (connect(fd, (struct sockaddr *)&sa, sizeof sa) < 0) { close(fd); return NULL; }
    char req[900];
    int n = snprintf(req, sizeof req, "GET %s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n", path, host);
    if (send(fd, req, (size_t)n, MSG_NOSIGNAL) != n) { close(fd); return NULL; }
    size_t cap = 65536, got = 0;
    uint8_t *buf = malloc(cap);
    for (;;) {
        if (got + 16384 > cap) {
            if (cap > 16u * 1024 * 1024) break;
            cap *= 2;
            buf = realloc(buf, cap);
        }
        ssize_t r = recv(fd, buf + got, cap - got, 0);
        if (r <= 0) break;
        got += (size_t)r;
    }
    close(fd);
    uint8_t *body = NULL;
    for (size_t i = 0; i + 3 < got; i++)
        if (!memcmp(buf + i, "\r\n\r\n", 4)) { body = buf + i + 4; break; }
    if (!body || got < 12 || memcmp(buf + 9, "200", 3)) { free(buf); return NULL; }
    *len = got - (size_t)(body - buf);
    memmove(buf, body, *len);
    return buf;
}

static void decode(job_t *j)
{
    size_t len = 0;
    uint8_t *data = fetch(j->url, &len);
    if (!data) return;
    /* la copie de lodepng fournie par LVGL renvoie un lv_draw_buf_t (pixels RGBA) */
    unsigned char *out = NULL;
    unsigned w = 0, h = 0;
    unsigned err = lodepng_decode32(&out, &w, &h, data, len);
    free(data);
    if (err || !out) return;
    lv_draw_buf_t *db = (lv_draw_buf_t *)out;
    const uint8_t *rgba = db->data;
    uint32_t stride = db->header.stride ? db->header.stride : w * 4;
    unsigned x0 = 0, y0 = 0, x1 = w - 1, y1 = h - 1;
    if (j->crop) {                      /* recadre au plus près de la pièce (pixels non transparents) */
        bool any = false;
        x0 = w; y0 = h; x1 = 0; y1 = 0;
        for (unsigned y = 0; y < h; y++)
            for (unsigned x = 0; x < w; x++)
                if (rgba[y * stride + x * 4 + 3] > 40) {
                    any = true;
                    if (x < x0) x0 = x;
                    if (x > x1) x1 = x;
                    if (y < y0) y0 = y;
                    if (y > y1) y1 = y;
                }
        if (!any) { lv_draw_buf_destroy(db); return; }
    }
    int cw = (int)(x1 - x0 + 1), chh = (int)(y1 - y0 + 1);
    uint8_t *pix = malloc((size_t)cw * chh * 4);
    for (int y = 0; y < chh; y++)
        for (int x = 0; x < cw; x++) {
            const uint8_t *s = rgba + (y0 + y) * stride + (x0 + x) * 4;
            uint8_t *d = pix + (y * cw + x) * 4;
            d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; d[3] = s[3];
        }
    lv_draw_buf_destroy(db);
    j->pix = pix;
    j->w = cw;
    j->h = chh;
}

static void *worker(void *arg)
{
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&mu);
        while (!todo) pthread_cond_wait(&cv, &mu);
        job_t *j = todo;
        todo = j->next;
        working = j;
        bool skip = j->cancelled;
        pthread_mutex_unlock(&mu);
        if (!skip) decode(j);
        pthread_mutex_lock(&mu);
        working = NULL;
        j->next = done;
        done = j;
        pthread_mutex_unlock(&mu);
    }
    return NULL;
}

void http_init(void)
{
    pthread_t t;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 512 * 1024);
    pthread_create(&t, &a, worker, NULL);
    pthread_detach(t);
}

void http_get_image(const char *url, bool crop, http_image_cb cb, void *ctx)
{
    job_t *j = calloc(1, sizeof *j);
    scopy(j->url, url, sizeof j->url);
    j->crop = crop;
    j->cb = cb;
    j->ctx = ctx;
    pthread_mutex_lock(&mu);
    job_t **p = &todo;                  /* à la fin : ordre d'arrivée */
    while (*p) p = &(*p)->next;
    *p = j;
    pthread_cond_signal(&cv);
    pthread_mutex_unlock(&mu);
}

void http_cancel(void *ctx)
{
    pthread_mutex_lock(&mu);
    for (job_t *j = todo; j; j = j->next) if (j->ctx == ctx) j->cancelled = true;
    for (job_t *j = done; j; j = j->next) if (j->ctx == ctx) j->cancelled = true;
    if (working && working->ctx == ctx) working->cancelled = true;
    pthread_mutex_unlock(&mu);
}

void http_poll(void)
{
    pthread_mutex_lock(&mu);
    job_t *list = done;
    done = NULL;
    pthread_mutex_unlock(&mu);
    /* remet dans l'ordre d'arrivée */
    job_t *rev = NULL;
    while (list) { job_t *n = list->next; list->next = rev; rev = list; list = n; }
    while (rev) {
        job_t *n = rev->next;
        if (!rev->cancelled && rev->cb) rev->cb(rev->pix, rev->w, rev->h, rev->ctx);
        else free(rev->pix);
        free(rev);
        rev = n;
    }
}
