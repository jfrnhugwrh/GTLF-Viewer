#ifndef JSON_H
#define JSON_H

#include <stddef.h>

typedef enum {
    JSON_NULL = 0,
    JSON_BOOL,
    JSON_NUMBER,
    JSON_STRING,
    JSON_ARRAY,
    JSON_OBJECT
} JsonType;

typedef struct JsonValue JsonValue;

typedef struct {
    char *key;
    JsonValue *value;
} JsonPair;

struct JsonValue {
    JsonType type;
    union {
        int boolean;
        double number;
        char *string;
        struct {
            JsonValue **items;
            size_t count;
            size_t cap;
        } array;
        struct {
            JsonPair *pairs;
            size_t count;
            size_t cap;
        } object;
    } as;
};

JsonValue *json_parse(const char *src, size_t len, char *err_buf, size_t err_cap);
void json_free(JsonValue *v);

const JsonValue *json_get(const JsonValue *obj, const char *key);
const char *json_as_string(const JsonValue *v, const char *fallback);
double json_as_number(const JsonValue *v, double fallback);
int json_as_int(const JsonValue *v, int fallback);
int json_as_bool(const JsonValue *v, int fallback);

#endif
