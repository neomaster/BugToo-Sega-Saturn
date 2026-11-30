#include "core/sha256.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    uint8_t dig[32];
    char hex[65];

    bt_sha256_bytes("", 0, dig);
    bt_sha256_hex(dig, hex);
    if (strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") != 0) {
        fprintf(stderr, "empty sha256 mismatch: %s\n", hex);
        return 1;
    }

    bt_sha256_bytes("abc", 3, dig);
    bt_sha256_hex(dig, hex);
    if (strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") != 0) {
        fprintf(stderr, "abc sha256 mismatch: %s\n", hex);
        return 1;
    }

    printf("test_sha256: PASS\n");
    return 0;
}
