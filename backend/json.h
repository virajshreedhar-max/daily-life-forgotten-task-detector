#ifndef JSON_H
#define JSON_H

#include <stddef.h>

/* ------------------------------------------------------------------ */
/* Reader: locates fields inside a flat JSON object (request bodies).  */
/* ------------------------------------------------------------------ */

const char *json_find(const char *obj, const char *key, size_t *len);
int json_get_string(const char *obj, const char *key, char *out, size_t outsz);
int json_get_int(const char *obj, const char *key, int *out);
int json_get_bool(const char *obj, const char *key, int *out);

/* ------------------------------------------------------------------ */
/* Writer: growable buffer with automatic comma handling.              */
/* ------------------------------------------------------------------ */

#define JW_MAX_DEPTH 12

typedef struct {
    char *buf;
    size_t len;
    size_t cap;
    int depth;
    int first[JW_MAX_DEPTH + 1];
    int failed;
} JsonWriter;

void jw_init(JsonWriter *w);
void jw_free(JsonWriter *w);
const char *jw_body(const JsonWriter *w);

void jw_obj(JsonWriter *w);
void jw_obj_end(JsonWriter *w);
void jw_arr(JsonWriter *w);
void jw_arr_end(JsonWriter *w);
void jw_key(JsonWriter *w, const char *key);
void jw_str(JsonWriter *w, const char *s);
void jw_int(JsonWriter *w, long long v);
void jw_double(JsonWriter *w, double v, int decimals);
void jw_bool(JsonWriter *w, int v);
void jw_null(JsonWriter *w);

#endif /* JSON_H */
