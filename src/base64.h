#ifndef BASE64_H
#define BASE64_H

#include <stddef.h>
#include <stdint.h>

/* Decodes base64 string into newly allocated buffer. Caller frees *out_data. Returns 0 on success. */
int base64_decode(const char *input, size_t input_len, uint8_t **out_data, size_t *out_len);

/* Encodes raw bytes into NUL-terminated base64 string. Caller frees return value. */
char *base64_encode(const uint8_t *data, size_t data_len);

#endif
