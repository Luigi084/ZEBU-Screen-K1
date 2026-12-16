/* ZEBU Screen K1 - client Moonraker : JSON-RPC sur websocket (RFC 6455), sans fil d'exécution.
 * La liaison se refait toute seule toutes les 2 secondes.
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "moonraker.h"
#include "util.h"
#include "version.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

enum { ST_IDLE, ST_CONNECTING, ST_HANDSHAKE, ST_OPEN };

typedef struct { int id; mr_cb cb; void *ctx; } pending_t;

static struct {
    char host[128];
    int port;
    mr_events_t ev;
    bool run;
    int fd, st;
    double retry_at, last_rx, ping_at;
    char *in; size_t in_len, in_cap;          /* octets reçus pas encore traités */
    char *msg; size_t msg_len, msg_cap;       /* message fragmenté en cours */
    char *out; size_t out_len, out_cap;       /* octets à envoyer */
    int next_id;
    pending_t *pend; int npend, cap_pend;
} M = { .fd = -1 };

static void buf_add(char **b, size_t *len, size_t *cap, const void *data, size_t n)
{
    if (*len + n + 1 > *cap) {
        size_t nc = *cap ? *cap : 4096;
        while (nc < *len + n + 1) nc *= 2;
        *b = realloc(*b, nc);
        *cap = nc;
    }
    memcpy(*b + *len, data, n);
    *len += n;
    (*b)[*len] = 0;
}

static void drop_front(char *b, size_t *len, size_t n)
{
    memmove(b, b + n, *len - n);
    *len -= n;
}

static void close_link(void)
{
    bool was_open = M.st == ST_OPEN;
    if (M.fd >= 0) close(M.fd);
    M.fd = -1;
    M.st = ST_IDLE;
    M.in_len = M.msg_len = M.out_len = 0;
    M.npend = 0;
    M.retry_at = now_mono() + 2.0;
    if (was_open && M.ev.closed) M.ev.closed();
}

static void send_raw(const void *data, size_t n) { buf_add(&M.out, &M.out_len, &M.out_cap, data, n); }

static void send_frame(int opcode, const char *data, size_t n)
{
    unsigned char h[14];
    size_t hl = 0;
    h[hl++] = 0x80 | (unsigned char)opcode;
    if (n < 126) h[hl++] = 0x80 | (unsigned char)n;
    else if (n < 65536) { h[hl++] = 0x80 | 126; h[hl++] = (unsigned char)(n >> 8); h[hl++] = (unsigned char)n; }
    else {
        h[hl++] = 0x80 | 127;
        for (int i = 7; i >= 0; i--) h[hl++] = (unsigned char)((uint64_t)n >> (8 * i));
    }
    unsigned char mask[4];
    for (int i = 0; i < 4; i++) mask[i] = (unsigned char)(rand() & 0xff);
    memcpy(h + hl, mask, 4);
    hl += 4;
    send_raw(h, hl);
    size_t start = M.out_len;
    send_raw(data, n);
    for (size_t i = 0; i < n; i++) M.out[start + i] ^= mask[i & 3];
}

static void flush_out(void)
{
    while (M.fd >= 0 && M.out_len) {
        ssize_t w = send(M.fd, M.out, M.out_len, MSG_NOSIGNAL);
        if (w > 0) { drop_front(M.out, &M.out_len, (size_t)w); continue; }
        if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return;
        close_link();
        return;
    }
}

static void start_connect(void)
{
    struct sockaddr_in sa = { .sin_family = AF_INET, .sin_port = htons((uint16_t)M.port) };
    if (inet_pton(AF_INET, M.host, &sa.sin_addr) != 1) {
        struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM }, *res = NULL;
        if (getaddrinfo(M.host, NULL, &hints, &res) != 0 || !res) {
            M.retry_at = now_mono() + 2.0;
            return;
        }
        sa.sin_addr = ((struct sockaddr_in *)res->ai_addr)->sin_addr;
        freeaddrinfo(res);
    }
    M.fd = socket(AF_INET, SOCK_STREAM, 0);
    if (M.fd < 0) { M.retry_at = now_mono() + 2.0; return; }
    fcntl(M.fd, F_SETFL, fcntl(M.fd, F_GETFL) | O_NONBLOCK);
    int one = 1;
    setsockopt(M.fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    M.st = ST_CONNECTING;
    M.last_rx = now_mono();
    if (connect(M.fd, (struct sockaddr *)&sa, sizeof sa) < 0 && errno != EINPROGRESS) close_link();
}

static void send_handshake(void)
{
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    unsigned char raw[16];
    char key[25];
    for (int i = 0; i < 16; i++) raw[i] = (unsigned char)(rand() & 0xff);
    int k = 0;
    for (int i = 0; i < 15; i += 3) {
        unsigned v = (unsigned)raw[i] << 16 | (unsigned)raw[i + 1] << 8 | raw[i + 2];
        key[k++] = b64[v >> 18 & 63]; key[k++] = b64[v >> 12 & 63]; key[k++] = b64[v >> 6 & 63]; key[k++] = b64[v & 63];
    }
    unsigned v = (unsigned)raw[15] << 16;
    key[k++] = b64[v >> 18 & 63]; key[k++] = b64[v >> 12 & 63]; key[k++] = '='; key[k++] = '=';
    key[k] = 0;
    char req[512];
    int n = snprintf(req, sizeof req,
                     "GET /websocket HTTP/1.1\r\nHost: %s:%d\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                     "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n", M.host, M.port, key);
    send_raw(req, (size_t)n);
    M.st = ST_HANDSHAKE;
}

static void dispatch(char *text)
{
    cJSON *m = cJSON_Parse(text);
    if (!m) return;
    const char *method = jstr(m, "method", NULL);
    if (method) {
        if (M.ev.notify) M.ev.notify(method, jobj(m, "params"));
        cJSON_Delete(m);
        return;
    }
    int id = (int)jnum(m, "id", -1);
    for (int i = 0; i < M.npend; i++) {
        if (M.pend[i].id != id) continue;
        pending_t p = M.pend[i];
        M.pend[i] = M.pend[--M.npend];
        if (p.cb) {
            cJSON *err = jobj(m, "error");
            char emsg[300] = "";
            if (err) {
                const char *s = jstr(err, "message", NULL);
                if (s) scopy(emsg, s, sizeof emsg);
                else { char *t = cJSON_PrintUnformatted(err); scopy(emsg, t, sizeof emsg); free(t); }
            }
            p.cb(jobj(m, "result"), err ? emsg : NULL, p.ctx);
        }
        break;
    }
    cJSON_Delete(m);
}

/* découpe les trames reçues ; renvoie false si la liaison a été fermée */
static bool parse_frames(void)
{
    for (;;) {
        if (M.in_len < 2) return true;
        unsigned char *b = (unsigned char *)M.in;
        int fin = b[0] & 0x80, op = b[0] & 0x0f;
        uint64_t len = b[1] & 0x7f;
        size_t hl = 2;
        if (len == 126) {
            if (M.in_len < 4) return true;
            len = (uint64_t)b[2] << 8 | b[3];
            hl = 4;
        } else if (len == 127) {
            if (M.in_len < 10) return true;
            len = 0;
            for (int i = 0; i < 8; i++) len = len << 8 | b[2 + i];
            hl = 10;
        }
        bool masked = b[1] & 0x80;
        if (masked) hl += 4;
        if (len > 64u * 1024 * 1024) { close_link(); return false; }
        if (M.in_len < hl + len) return true;
        char *payload = M.in + hl;
        if (masked)
            for (uint64_t i = 0; i < len; i++) payload[i] ^= M.in[hl - 4 + (i & 3)];
        if (op == 0x8) { close_link(); return false; }               /* fermeture */
        if (op == 0x9) send_frame(0xA, payload, (size_t)len);         /* ping : pong */
        else if (op == 0x1 || op == 0x2 || op == 0x0) {
            buf_add(&M.msg, &M.msg_len, &M.msg_cap, payload, (size_t)len);
            if (fin) {
                char *text = M.msg;
                M.msg = NULL; size_t l = M.msg_len; (void)l;
                M.msg_len = M.msg_cap = 0;
                drop_front(M.in, &M.in_len, hl + (size_t)len);
                dispatch(text);
                free(text);
                if (M.st != ST_OPEN) return false;
                continue;
            }
        }
        drop_front(M.in, &M.in_len, hl + (size_t)len);
    }
}

static void read_in(void)
{
    char buf[16384];
    for (;;) {
        ssize_t r = recv(M.fd, buf, sizeof buf, 0);
        if (r > 0) { buf_add(&M.in, &M.in_len, &M.in_cap, buf, (size_t)r); M.last_rx = now_mono(); continue; }
        if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) break;
        close_link();                       /* r == 0 : fermé par l'autre bout */
        return;
    }
    if (M.st == ST_HANDSHAKE) {
        char *end = strstr(M.in, "\r\n\r\n");
        if (!end) return;
        if (!starts_with(M.in, "HTTP/1.1 101")) { close_link(); return; }
        drop_front(M.in, &M.in_len, (size_t)(end + 4 - M.in));
        M.st = ST_OPEN;
        M.ping_at = now_mono() + 20;
        if (M.ev.opened) M.ev.opened();
        if (M.st != ST_OPEN) return;
    }
    if (M.st == ST_OPEN) parse_frames();
}

void mr_start(const char *host, int port, const mr_events_t *ev)
{
    mr_stop();
    scopy(M.host, host, sizeof M.host);
    M.port = port;
    M.ev = *ev;
    M.run = true;
    M.retry_at = 0;
}

void mr_stop(void)
{
    M.ev.closed = NULL;
    if (M.fd >= 0) close_link();
    M.run = false;
    M.npend = 0;
}

bool mr_is_open(void) { return M.st == ST_OPEN; }
const char *mr_host(void) { return M.host; }
int mr_port(void) { return M.port; }
void mr_forget_callbacks(void) { M.npend = 0; }

bool mr_call(const char *method, cJSON *params, mr_cb cb, void *ctx)
{
    if (M.st != ST_OPEN) { cJSON_Delete(params); return false; }
    int id = ++M.next_id;
    cJSON *req = cJSON_CreateObject();
    cJSON_AddStringToObject(req, "jsonrpc", "2.0");
    cJSON_AddStringToObject(req, "method", method);
    cJSON_AddItemToObject(req, "params", params ? params : cJSON_CreateObject());
    cJSON_AddNumberToObject(req, "id", id);
    char *txt = cJSON_PrintUnformatted(req);
    cJSON_Delete(req);
    send_frame(0x1, txt, strlen(txt));
    free(txt);
    if (cb) {
        if (M.npend == M.cap_pend) {
            M.cap_pend = M.cap_pend ? M.cap_pend * 2 : 64;
            M.pend = realloc(M.pend, sizeof(pending_t) * (size_t)M.cap_pend);
        }
        M.pend[M.npend++] = (pending_t){ id, cb, ctx };
    }
    flush_out();
    return true;
}

void mr_poll(int timeout_ms)
{
    double now = now_mono();
    if (!M.run) { if (timeout_ms > 0) poll(NULL, 0, timeout_ms); return; }
    if (M.st == ST_IDLE) {
        if (now >= M.retry_at) start_connect();
        if (M.st == ST_IDLE) { if (timeout_ms > 0) poll(NULL, 0, timeout_ms); return; }
    }
    struct pollfd p = { .fd = M.fd, .events = POLLIN };
    if (M.st == ST_CONNECTING || M.out_len) p.events |= POLLOUT;
    int r = poll(&p, 1, timeout_ms);
    now = now_mono();
    if (r > 0) {
        if (M.st == ST_CONNECTING && (p.revents & (POLLOUT | POLLERR | POLLHUP))) {
            int err = 0;
            socklen_t l = sizeof err;
            getsockopt(M.fd, SOL_SOCKET, SO_ERROR, &err, &l);
            if (err) { close_link(); return; }
            send_handshake();
        }
        if (M.fd >= 0 && (p.revents & (POLLIN | POLLHUP | POLLERR))) read_in();
        if (M.fd >= 0 && M.out_len) flush_out();
    }
    if (M.st == ST_CONNECTING && now - M.last_rx > 5) { close_link(); return; }
    if (M.st == ST_HANDSHAKE && now - M.last_rx > 5) { close_link(); return; }
    if (M.st == ST_OPEN) {
        if (now - M.last_rx > 45) { close_link(); return; }       /* liaison morte */
        if (now > M.ping_at) { send_frame(0x9, "", 0); flush_out(); M.ping_at = now + 20; }
    }
}
