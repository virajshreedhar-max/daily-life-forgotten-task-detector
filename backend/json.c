#define _POSIX_C_SOURCE 200809L

#include "json.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Reader                                                              */
/* ------------------------------------------------------------------ */

static const char *skip_ws(const char *p)
{
    while (p && *p && isspace((unsigned char)*p)) p++;
    return p;
}

/*
 * Scans the flat object for "key" at the top level and returns a pointer to
 * the first character of its value.  Nested objects/arrays are skipped so a
 * key inside a child object cannot be mistaken for a top-level key.
 */
const char *json_find(const char *obj, const char *key, size_t *len)
{
    if (!obj || !key) return NULL;
    const char *p = skip_ws(obj);
    if (*p != '{') return NULL;
    p++;
    int depth = 0;
    while (*p) {
        p = skip_ws(p);
        if (*p == '}') return NULL;
        if (*p == ',') { p++; continue; }
        if (*p != '"') break; /* malformed */
        /* read key */
        const char *kstart = ++p;
        while (*p && *p != '"') {
            if (*p == '\\' && p[1]) p++;
            p++;
        }
        size_t klen = (size_t)(p - kstart);
        if (*p == '"') p++;
        p = skip_ws(p);
        if (*p != ':') return NULL;
        p = skip_ws(p + 1);

        const char *vstart = p;
        const char *vend = NULL;
        if (*p == '"') {
            p++;
            while (*p) {
                if (*p == '\\' && p[1]) { p += 2; continue; }
                if (*p == '"') { p++; break; }
                p++;
            }
            vend = p;
        } else if (*p == '{' || *p == '[') {
            depth = 0;
            do {
                if (*p == '{' || *p == '[') depth++;
                else if (*p == '}' || *p == ']') depth--;
                if (depth == 0) { p++; break; }
                if (*p == '"') {
                    p++;
                    while (*p) {
                        if (*p == '\\' && p[1]) { p += 2; continue; }
                        if (*p == '"') { p++; break; }
                        p++;
                    }
                    continue;
                }
                p++;
            } while (*p);
            vend = p;
        } else {
            while (*p && *p != ',' && *p != '}') p++;
            vend = p;
        }
        if (klen == strlen(key) && strncmp(kstart, key, klen) == 0) {
            if (len) *len = (size_t)(vend - vstart);
            return vstart;
        }
        p = skip_ws(vend);
    }
    return NULL;
}

int json_get_string(const char *obj, const char *key, char *out, size_t outsz)
{
    size_t len = 0;
    const char *v = json_find(obj, key, &len);
    if (!v || !out || outsz == 0) return 0;
    if (*v != '"') return 0;
    v++;
    if (len >= 2) len -= 2; else len = 0;
    size_t o = 0;
    for (size_t i = 0; i < len && o + 1 < outsz; i++) {
        char c = v[i];
        if (c == '\\' && i + 1 < len) {
            char e = v[++i];
            switch (e) {
                case 'n': c = '\n'; break;
                case 't': c = '\t'; break;
                case 'r': c = '\r'; break;
                case 'b': c = '\b'; break;
                case 'f': c = '\f'; break;
                case '/': c = '/'; break;
                case '\\': c = '\\'; break;
                case '"': c = '"'; break;
                case 'u': {
                    /* Keep ASCII only: decode \uXXXX when it maps to ASCII. */
                    if (i + 4 < len) {
                        char hex[5] = {v[i + 1], v[i + 2], v[i + 3], v[i + 4], 0};
                        long cp = strtol(hex, NULL, 16);
                        i += 4;
                        c = (cp > 0 && cp < 128) ? (char)cp : '?';
                    } else {
                        c = '?';
                    }
                    break;
                }
                default: c = e; break;
            }
        }
        out[o++] = c;
    }
    out[o] = '\0';
    return 1;
}

int json_get_int(const char *obj, const char *key, int *out)
{
    size_t len = 0;
    const char *v = json_find(obj, key, &len);
    if (!v || !out) return 0;
    if (*v == '"') { v++; }
    char *end = NULL;
    long val = strtol(v, &end, 10);
    if (end == v) return 0;
    *out = (int)val;
    return 1;
}

int json_get_bool(const char *obj, const char *key, int *out)
{
    size_t len = 0;
    const char *v = json_find(obj, key, &len);
    if (!v || !out) return 0;
    if (strncmp(v, "true", 4) == 0) { *out = 1; return 1; }
    if (strncmp(v, "false", 5) == 0) { *out = 0; return 1; }
    int num = 0;
    if (json_get_int(obj, key, &num)) { *out = num != 0; return 1; }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Writer                                                              */
/* ------------------------------------------------------------------ */

static int jw_reserve(JsonWriter *w, size_t extra)
{
    if (w->failed) return 0;
    if (w->len + extra + 1 <= w->cap) return 1;
    size_t cap = w->cap ? w->cap : 1024;
    while (cap < w->len + extra + 1) cap *= 2;
    char *nb = (char *)realloc(w->buf, cap);
    if (!nb) { w->failed = 1; return 0; }
    w->buf = nb;
    w->cap = cap;
    return 1;
}

static void jw_putc(JsonWriter *w, char c)
{
    if (!jw_reserve(w, 1)) return;
    w->buf[w->len++] = c;
    w->buf[w->len] = '\0';
}

static void jw_puts(JsonWriter *w, const char *s)
{
    size_t n = strlen(s);
    if (!jw_reserve(w, n)) return;
    memcpy(w->buf + w->len, s, n);
    w->len += n;
    w->buf[w->len] = '\0';
}

void jw_init(JsonWriter *w)
{
    memset(w, 0, sizeof *w);
    w->first[0] = 1;
}

void jw_free(JsonWriter *w)
{
    free(w->buf);
    w->buf = NULL;
    w->len = w->cap = 0;
}

const char *jw_body(const JsonWriter *w)
{
    return w->buf ? w->buf : "";
}

static void jw_sep(JsonWriter *w)
{
    if (!w->first[w->depth]) jw_putc(w, ',');
    w->first[w->depth] = 0;
}

void jw_obj(JsonWriter *w)
{
    jw_sep(w);
    jw_putc(w, '{');
    if (w->depth < JW_MAX_DEPTH) w->depth++;
    w->first[w->depth] = 1;
}

void jw_obj_end(JsonWriter *w)
{
    if (w->depth > 0) w->depth--;
    jw_putc(w, '}');
    w->first[w->depth] = 0;
}

void jw_arr(JsonWriter *w)
{
    jw_sep(w);
    jw_putc(w, '[');
    if (w->depth < JW_MAX_DEPTH) w->depth++;
    w->first[w->depth] = 1;
}

void jw_arr_end(JsonWriter *w)
{
    if (w->depth > 0) w->depth--;
    jw_putc(w, ']');
    w->first[w->depth] = 0;
}

void jw_key(JsonWriter *w, const char *key)
{
    jw_sep(w);
    jw_puts(w, "\"");
    /* keys are internal identifiers: escape defensively */
    for (const char *p = key; *p; p++) {
        if (*p == '"' || *p == '\\') jw_putc(w, '\\');
        jw_putc(w, *p);
    }
    jw_puts(w, "\":");
    w->first[w->depth] = 1; /* the value must not emit a comma */
}

void jw_str(JsonWriter *w, const char *s)
{
    jw_sep(w);
    jw_putc(w, '"');
    if (s) {
        for (const char *p = s; *p; p++) {
            unsigned char c = (unsigned char)*p;
            switch (c) {
                case '"': jw_puts(w, "\\\""); break;
                case '\\': jw_puts(w, "\\\\"); break;
                case '\n': jw_puts(w, "\\n"); break;
                case '\r': jw_puts(w, "\\r"); break;
                case '\t': jw_puts(w, "\\t"); break;
                default:
                    if (c < 0x20) {
                        char tmp[8];
                        snprintf(tmp, sizeof tmp, "\\u%04x", c);
                        jw_puts(w, tmp);
                    } else {
                        jw_putc(w, (char)c);
                    }
            }
        }
    }
    jw_putc(w, '"');
    w->first[w->depth] = 0;
}

void jw_int(JsonWriter *w, long long v)
{
    char tmp[32];
    snprintf(tmp, sizeof tmp, "%lld", v);
    jw_sep(w);
    jw_puts(w, tmp);
    w->first[w->depth] = 0;
}

void jw_double(JsonWriter *w, double v, int decimals)
{
    char tmp[64];
    snprintf(tmp, sizeof tmp, "%.*f", decimals, v);
    jw_sep(w);
    jw_puts(w, tmp);
    w->first[w->depth] = 0;
}

void jw_bool(JsonWriter *w, int v)
{
    jw_sep(w);
    jw_puts(w, v ? "true" : "false");
    w->first[w->depth] = 0;
}

void jw_null(JsonWriter *w)
{
    jw_sep(w);
    jw_puts(w, "null");
    w->first[w->depth] = 0;
}
