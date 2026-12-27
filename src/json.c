#include "json.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define JSON_MAX_DEPTH 64

typedef struct {
    const char *src;
    size_t len;
    size_t pos;
    int depth;
    char *err;
    size_t err_cap;
} JsonParser;

static void set_err(JsonParser *p, const char *msg) {
    if (p->err && p->err_cap > 0 && p->err[0] == '\0') {
        snprintf(p->err, p->err_cap, "JSON error at byte %zu: %s", p->pos, msg);
    }
}

static void skip_ws(JsonParser *p) {
    while (p->pos < p->len) {
        char c = p->src[p->pos];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') p->pos++;
        else break;
    }
}

static JsonValue *alloc_val(JsonType t) {
    JsonValue *v = (JsonValue *)calloc(1, sizeof(JsonValue));
    if (v) v->type = t;
    return v;
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static char *parse_raw_string(JsonParser *p) {
    if (p->pos >= p->len || p->src[p->pos] != '"') {
        set_err(p, "expected '\"'");
        return NULL;
    }
    p->pos++; /* skip opening quote */

    size_t cap = 32;
    size_t out_len = 0;
    char *out = (char *)malloc(cap);
    if (!out) return NULL;

    while (p->pos < p->len) {
        unsigned char c = (unsigned char)p->src[p->pos++];
        if (c == '"') {
            out[out_len] = '\0';
            return out;
        }
        if (c == '\\') {
            if (p->pos >= p->len) {
                free(out);
                set_err(p, "unterminated escape");
                return NULL;
            }
            char e = p->src[p->pos++];
            switch (e) {
                case '"':  c = '"';  break;
                case '\\': c = '\\'; break;
                case '/':  c = '/';  break;
                case 'b':  c = '\b'; break;
                case 'f':  c = '\f'; break;
                case 'n':  c = '\n'; break;
                case 'r':  c = '\r'; break;
                case 't':  c = '\t'; break;
                case 'u': {
                    if (p->pos + 4 > p->len) {
                        free(out);
                        set_err(p, "incomplete \\u escape");
                        return NULL;
                    }
                    int h0 = hex_val(p->src[p->pos]);
                    int h1 = hex_val(p->src[p->pos + 1]);
                    int h2 = hex_val(p->src[p->pos + 2]);
                    int h3 = hex_val(p->src[p->pos + 3]);
                    if (h0 < 0 || h1 < 0 || h2 < 0 || h3 < 0) {
                        free(out);
                        set_err(p, "invalid \\u hex");
                        return NULL;
                    }
                    unsigned int cp = (unsigned int)((h0 << 12) | (h1 << 8) | (h2 << 4) | h3);
                    p->pos += 4;
                    if (out_len + 5 >= cap) {
                        cap *= 2;
                        char *tmp = (char *)realloc(out, cap);
                        if (!tmp) { free(out); return NULL; }
                        out = tmp;
                    }
                    if (cp < 0x80) {
                        out[out_len++] = (char)cp;
                    } else if (cp < 0x800) {
                        out[out_len++] = (char)(0xC0 | (cp >> 6));
                        out[out_len++] = (char)(0x80 | (cp & 0x3F));
                    } else {
                        out[out_len++] = (char)(0xE0 | (cp >> 12));
                        out[out_len++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                        out[out_len++] = (char)(0x80 | (cp & 0x3F));
                    }
                    continue;
                }
                default:
                    free(out);
                    set_err(p, "unknown escape sequence");
                    return NULL;
            }
        }
        if (out_len + 2 >= cap) {
            cap *= 2;
            char *tmp = (char *)realloc(out, cap);
            if (!tmp) { free(out); return NULL; }
            out = tmp;
        }
        out[out_len++] = (char)c;
    }

    free(out);
    set_err(p, "unterminated string");
    return NULL;
}

static JsonValue *parse_value(JsonParser *p);

static JsonValue *parse_array(JsonParser *p) {
    if (++p->depth > JSON_MAX_DEPTH) {
        set_err(p, "maximum nesting depth exceeded");
        return NULL;
    }
    p->pos++; /* skip '[' */
    JsonValue *arr = alloc_val(JSON_ARRAY);
    if (!arr) return NULL;

    skip_ws(p);
    if (p->pos < p->len && p->src[p->pos] == ']') {
        p->pos++;
        p->depth--;
        return arr;
    }

    for (;;) {
        skip_ws(p);
        JsonValue *item = parse_value(p);
        if (!item) {
            json_free(arr);
            return NULL;
        }
        if (arr->as.array.count == arr->as.array.cap) {
            size_t ncap = arr->as.array.cap ? arr->as.array.cap * 2 : 8;
            JsonValue **tmp = (JsonValue **)realloc(arr->as.array.items, ncap * sizeof(JsonValue *));
            if (!tmp) { json_free(item); json_free(arr); return NULL; }
            arr->as.array.items = tmp;
            arr->as.array.cap = ncap;
        }
        arr->as.array.items[arr->as.array.count++] = item;

        skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == ',') {
            p->pos++;
            continue;
        }
        if (p->pos < p->len && p->src[p->pos] == ']') {
            p->pos++;
            p->depth--;
            return arr;
        }
        json_free(arr);
        set_err(p, "expected ',' or ']' in array");
        return NULL;
    }
}

static JsonValue *parse_object(JsonParser *p) {
    if (++p->depth > JSON_MAX_DEPTH) {
        set_err(p, "maximum nesting depth exceeded");
        return NULL;
    }
    p->pos++; /* skip '{' */
    JsonValue *obj = alloc_val(JSON_OBJECT);
    if (!obj) return NULL;

    skip_ws(p);
    if (p->pos < p->len && p->src[p->pos] == '}') {
        p->pos++;
        p->depth--;
        return obj;
    }

    for (;;) {
        skip_ws(p);
        char *key = parse_raw_string(p);
        if (!key) {
            json_free(obj);
            return NULL;
        }
        skip_ws(p);
        if (p->pos >= p->len || p->src[p->pos] != ':') {
            free(key);
            json_free(obj);
            set_err(p, "expected ':' after object key");
            return NULL;
        }
        p->pos++;
        skip_ws(p);
        JsonValue *val = parse_value(p);
        if (!val) {
            free(key);
            json_free(obj);
            return NULL;
        }
        if (obj->as.object.count == obj->as.object.cap) {
            size_t ncap = obj->as.object.cap ? obj->as.object.cap * 2 : 8;
            JsonPair *tmp = (JsonPair *)realloc(obj->as.object.pairs, ncap * sizeof(JsonPair));
            if (!tmp) { free(key); json_free(val); json_free(obj); return NULL; }
            obj->as.object.pairs = tmp;
            obj->as.object.cap = ncap;
        }
        obj->as.object.pairs[obj->as.object.count].key = key;
        obj->as.object.pairs[obj->as.object.count].value = val;
        obj->as.object.count++;

        skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == ',') {
            p->pos++;
            continue;
        }
        if (p->pos < p->len && p->src[p->pos] == '}') {
            p->pos++;
            p->depth--;
            return obj;
        }
        json_free(obj);
        set_err(p, "expected ',' or '}' in object");
        return NULL;
    }
}

static JsonValue *parse_number(JsonParser *p) {
    char tmp[64];
    size_t start = p->pos;
    if (p->pos < p->len && p->src[p->pos] == '-') p->pos++;
    while (p->pos < p->len && isdigit((unsigned char)p->src[p->pos])) p->pos++;
    if (p->pos < p->len && p->src[p->pos] == '.') {
        p->pos++;
        while (p->pos < p->len && isdigit((unsigned char)p->src[p->pos])) p->pos++;
    }
    if (p->pos < p->len && (p->src[p->pos] == 'e' || p->src[p->pos] == 'E')) {
        p->pos++;
        if (p->pos < p->len && (p->src[p->pos] == '+' || p->src[p->pos] == '-')) p->pos++;
        while (p->pos < p->len && isdigit((unsigned char)p->src[p->pos])) p->pos++;
    }
    size_t n = p->pos - start;
    if (n == 0 || n >= sizeof(tmp)) {
        set_err(p, "invalid number");
        return NULL;
    }
    memcpy(tmp, p->src + start, n);
    tmp[n] = '\0';
    char *end = NULL;
    double val = strtod(tmp, &end);
    if (end != tmp + n) {
        set_err(p, "malformed number");
        return NULL;
    }
    JsonValue *v = alloc_val(JSON_NUMBER);
    if (v) v->as.number = val;
    return v;
}

static JsonValue *parse_value(JsonParser *p) {
    skip_ws(p);
    if (p->pos >= p->len) {
        set_err(p, "unexpected end of input");
        return NULL;
    }
    char c = p->src[p->pos];
    if (c == '{') return parse_object(p);
    if (c == '[') return parse_array(p);
    if (c == '"') {
        char *s = parse_raw_string(p);
        if (!s) return NULL;
        JsonValue *v = alloc_val(JSON_STRING);
        if (!v) { free(s); return NULL; }
        v->as.string = s;
        return v;
    }
    if (c == '-' || isdigit((unsigned char)c)) return parse_number(p);
    if (p->pos + 4 <= p->len && memcmp(p->src + p->pos, "true", 4) == 0) {
        p->pos += 4;
        JsonValue *v = alloc_val(JSON_BOOL);
        if (v) v->as.boolean = 1;
        return v;
    }
    if (p->pos + 5 <= p->len && memcmp(p->src + p->pos, "false", 5) == 0) {
        p->pos += 5;
        JsonValue *v = alloc_val(JSON_BOOL);
        if (v) v->as.boolean = 0;
        return v;
    }
    if (p->pos + 4 <= p->len && memcmp(p->src + p->pos, "null", 4) == 0) {
        p->pos += 4;
        return alloc_val(JSON_NULL);
    }
    set_err(p, "unexpected token");
    return NULL;
}

JsonValue *json_parse(const char *src, size_t len, char *err_buf, size_t err_cap) {
    if (err_buf && err_cap > 0) err_buf[0] = '\0';
    if (!src || len == 0) {
        if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "empty JSON input");
        return NULL;
    }
    /* Strip UTF-8 BOM if present (common in Windows/exported scene.gltf files) */
    if (len >= 3 &&
        (unsigned char)src[0] == 0xEF &&
        (unsigned char)src[1] == 0xBB &&
        (unsigned char)src[2] == 0xBF) {
        src += 3;
        len -= 3;
    }
    JsonParser p = {src, len, 0, 0, err_buf, err_cap};
    JsonValue *root = parse_value(&p);
    if (!root) return NULL;
    return root;
}

void json_free(JsonValue *v) {
    if (!v) return;
    if (v->type == JSON_STRING) {
        free(v->as.string);
    } else if (v->type == JSON_ARRAY) {
        for (size_t i = 0; i < v->as.array.count; ++i) {
            json_free(v->as.array.items[i]);
        }
        free(v->as.array.items);
    } else if (v->type == JSON_OBJECT) {
        for (size_t i = 0; i < v->as.object.count; ++i) {
            free(v->as.object.pairs[i].key);
            json_free(v->as.object.pairs[i].value);
        }
        free(v->as.object.pairs);
    }
    free(v);
}

const JsonValue *json_get(const JsonValue *obj, const char *key) {
    if (!obj || obj->type != JSON_OBJECT || !key) return NULL;
    for (size_t i = 0; i < obj->as.object.count; ++i) {
        if (strcmp(obj->as.object.pairs[i].key, key) == 0) {
            return obj->as.object.pairs[i].value;
        }
    }
    return NULL;
}

const char *json_as_string(const JsonValue *v, const char *fallback) {
    if (v && v->type == JSON_STRING && v->as.string) return v->as.string;
    return fallback;
}

double json_as_number(const JsonValue *v, double fallback) {
    if (v && v->type == JSON_NUMBER) return v->as.number;
    return fallback;
}

int json_as_int(const JsonValue *v, int fallback) {
    if (v && v->type == JSON_NUMBER) return (int)v->as.number;
    return fallback;
}

int json_as_bool(const JsonValue *v, int fallback) {
    if (v && v->type == JSON_BOOL) return v->as.boolean ? 1 : 0;
    return fallback;
}
