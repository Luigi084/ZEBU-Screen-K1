/* ZEBU Screen K1 - petits outils communs.
 * Copyright (C) 2026 Luigi Laplace - GPL-3.0-or-later */
#include "util.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

void scopy(char *dst, const char *src, size_t n)
{
    if (!n) return;
    if (!src) src = "";
    size_t l = strlen(src);
    if (l >= n) l = n - 1;
    memcpy(dst, src, l);
    dst[l] = 0;
}

char *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) { fclose(f); return NULL; }
    char *buf = malloc((size_t)n + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    buf[got] = 0;
    if (len) *len = got;
    return buf;
}

bool write_file_atomic(const char *path, const char *data, size_t len)
{
    char tmp[600];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return false;
    size_t done = 0;
    while (done < len) {
        ssize_t w = write(fd, data + done, len - done);
        if (w < 0) {
            if (errno == EINTR) continue;
            close(fd);
            unlink(tmp);
            return false;
        }
        done += (size_t)w;
    }
    fsync(fd);                  /* survit à une coupure de courant */
    close(fd);
    if (rename(tmp, path) != 0) { unlink(tmp); return false; }
    return true;
}

bool file_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

bool dir_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

void mkdirs(const char *path)
{
    char p[512];
    scopy(p, path, sizeof p);
    for (char *s = p + 1; *s; s++)
        if (*s == '/') { *s = 0; mkdir(p, 0755); *s = '/'; }
    mkdir(p, 0755);
}

void fmt_dur(double sec, char *out, size_t n)
{
    if (sec < 0) { scopy(out, "—", n); return; }
    long t = (long)sec, h = t / 3600, m = (t % 3600) / 60, s = t % 60;
    if (h) snprintf(out, n, "%ld h %02ld", h, m);
    else if (m >= 10) snprintf(out, n, "%ld min", m);
    else if (m) snprintf(out, n, "%ld min %02ld", m, s);
    else snprintf(out, n, "%ld s", s);
}

double now_mono(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

bool starts_with(const char *s, const char *p) { return s && p && strncmp(s, p, strlen(p)) == 0; }

bool ends_with_ci(const char *s, const char *suffix)
{
    size_t a = strlen(s), b = strlen(suffix);
    return a >= b && strcasecmp(s + a - b, suffix) == 0;
}

void str_upper(char *s) { for (; *s; s++) *s = (char)toupper((unsigned char)*s); }

bool streq_ci(const char *a, const char *b) { return a && b && strcasecmp(a, b) == 0; }

char *str_replace(const char *s, const char *from, const char *to)
{
    size_t fl = strlen(from), tl = strlen(to), cnt = 0;
    if (!fl) return strdup(s);
    for (const char *p = s; (p = strstr(p, from)); p += fl) cnt++;
    char *out = malloc(strlen(s) + cnt * (tl > fl ? tl - fl : 0) + 1), *o = out;
    const char *p = s, *q;
    while ((q = strstr(p, from))) {
        memcpy(o, p, (size_t)(q - p)); o += q - p;
        memcpy(o, to, tl); o += tl;
        p = q + fl;
    }
    strcpy(o, p);
    return out;
}

double jnum(const cJSON *o, const char *key, double def)
{
    const cJSON *v = key ? cJSON_GetObjectItemCaseSensitive(o, key) : o;
    if (cJSON_IsNumber(v)) return v->valuedouble;
    if (cJSON_IsBool(v)) return cJSON_IsTrue(v) ? 1 : 0;
    if (cJSON_IsString(v) && v->valuestring[0]) {
        char *end;
        double d = strtod(v->valuestring, &end);
        if (end != v->valuestring) return d;
    }
    return def;
}

const char *jstr(const cJSON *o, const char *key, const char *def)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsString(v) ? v->valuestring : def;
}

bool jbool(const cJSON *o, const char *key, bool def)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    if (cJSON_IsBool(v)) return cJSON_IsTrue(v);
    if (cJSON_IsNumber(v)) return v->valuedouble != 0;
    return def;
}

cJSON *jobj(const cJSON *o, const char *key) { return cJSON_GetObjectItemCaseSensitive(o, key); }

cJSON *json_merge(const cJSON *base, const cJSON *over)
{
    cJSON *out = cJSON_Duplicate(base, 1);
    if (cJSON_IsObject(over)) json_update(out, over);
    return out;
}

void json_update(cJSON *dst, const cJSON *src)
{
    const cJSON *it;
    cJSON_ArrayForEach(it, src) {
        cJSON *cur = cJSON_GetObjectItemCaseSensitive(dst, it->string);
        if (cJSON_IsObject(it) && cJSON_IsObject(cur)) json_update(cur, it);
        else if (cur) cJSON_ReplaceItemInObjectCaseSensitive(dst, it->string, cJSON_Duplicate(it, 1));
        else cJSON_AddItemToObject(dst, it->string, cJSON_Duplicate(it, 1));
    }
}
