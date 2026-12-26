#include "base64.h"

#include <stdlib.h>

static int b64_val(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

int base64_decode(const char *input, size_t input_len, uint8_t **out_data, size_t *out_len) {
    if (!input || !out_data || !out_len) return -1;
    *out_data = NULL;
    *out_len = 0;

    size_t max_out = (input_len / 4 + 1) * 3 + 4;
    uint8_t *buf = (uint8_t *)malloc(max_out);
    if (!buf) return -1;

    size_t pos = 0;
    int quad[4];
    int qlen = 0;
    int pad = 0;

    for (size_t i = 0; i < input_len; ++i) {
        unsigned char c = (unsigned char)input[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        if (c == '=') {
            quad[qlen++] = 0;
            pad++;
        } else {
            int v = b64_val(c);
            if (v < 0) {
                free(buf);
                return -1;
            }
            quad[qlen++] = v;
        }
        if (qlen == 4) {
            uint32_t triple = ((uint32_t)quad[0] << 18) |
                              ((uint32_t)quad[1] << 12) |
                              ((uint32_t)quad[2] << 6)  |
                              ((uint32_t)quad[3]);
            if (pos + 3 > max_out) {
                free(buf);
                return -1;
            }
            buf[pos++] = (uint8_t)((triple >> 16) & 0xFF);
            if (pad < 2) buf[pos++] = (uint8_t)((triple >> 8) & 0xFF);
            if (pad < 1) buf[pos++] = (uint8_t)(triple & 0xFF);
            qlen = 0;
            pad = 0;
        }
    }

    if (qlen != 0) {
        free(buf);
        return -1;
    }

    *out_data = buf;
    *out_len = pos;
    return 0;
}

char *base64_encode(const uint8_t *data, size_t data_len) {
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t out_len = ((data_len + 2) / 3) * 4;
    char *out = (char *)malloc(out_len + 1);
    if (!out) return NULL;

    size_t i = 0, j = 0;
    while (i < data_len) {
        uint32_t a = i < data_len ? data[i++] : 0;
        uint32_t b = i < data_len ? data[i++] : 0;
        uint32_t c = i < data_len ? data[i++] : 0;
        uint32_t triple = (a << 16) | (b << 8) | c;
        out[j++] = tbl[(triple >> 18) & 0x3F];
        out[j++] = tbl[(triple >> 12) & 0x3F];
        out[j++] = tbl[(triple >> 6) & 0x3F];
        out[j++] = tbl[triple & 0x3F];
    }

    size_t rem = data_len % 3;
    if (rem == 1) {
        out[out_len - 1] = '=';
        out[out_len - 2] = '=';
    } else if (rem == 2) {
        out[out_len - 1] = '=';
    }
    out[out_len] = '\0';
    return out;
}
