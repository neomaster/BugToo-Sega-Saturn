#ifndef BT_SHA256_H
#define BT_SHA256_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t state[8];
    uint64_t bitcount;
    uint8_t buffer[64];
} bt_sha256_ctx;

void bt_sha256_init(bt_sha256_ctx *ctx);
void bt_sha256_update(bt_sha256_ctx *ctx, const void *data, size_t len);
void bt_sha256_final(bt_sha256_ctx *ctx, uint8_t digest[32]);
void bt_sha256_bytes(const void *data, size_t len, uint8_t digest[32]);
void bt_sha256_hex(const uint8_t digest[32], char hex[65]);

#endif
