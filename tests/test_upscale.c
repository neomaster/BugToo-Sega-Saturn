#include "core/saturn_pad.h"
#include "core/upscale.h"
#include "platform/host_input.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    uint8_t src[16 * 16 * 4];
    for (unsigned y = 0; y < 16; ++y) {
        for (unsigned x = 0; x < 16; ++x) {
            uint8_t *p = src + (y * 16u + x) * 4u;
            p[0] = (uint8_t)((x == y) ? 255 : 20);
            p[1] = (uint8_t)(y * 16u);
            p[2] = (uint8_t)(x * 16u);
            p[3] = 255u;
        }
    }

    uint8_t dst[48 * 48 * 4];
    bt_upscale_mode modes[5] = {
        BT_UPSCALE_NEAREST, BT_UPSCALE_SCALE2X, BT_UPSCALE_SCALE3X,
        BT_UPSCALE_XBR2X, BT_UPSCALE_XBR3X
    };
    for (int i = 0; i < 5; ++i) {
        unsigned f = bt_upscale_factor(modes[i], 2u);
        memset(dst, 0, sizeof(dst));
        bt_upscale_rgba(src, 16, 16, dst, f, modes[i]);
        if (dst[3] != 255u) return 1;
        bt_upscale_mode parsed;
        if (bt_upscale_parse(bt_upscale_name(modes[i]), &parsed) != 0 || parsed != modes[i]) return 1;
    }

    /* Verify keyboard, XInput, and WinMM pad mappings */
    if (bt_host_input_key_button('X') != BT_PAD_B) return 1;
    if (bt_host_input_key_button('Z') != BT_PAD_A) return 1;
    if (bt_host_input_map_xinput(0x1010u, 0, 0, 20000, 0) != (BT_PAD_START | BT_PAD_B | BT_PAD_RIGHT)) return 1;
    if (bt_host_input_map_winmm(0x83u, 0u, 32768u, 0u, 65535u, 32768u, 0u, 65535u) !=
        (BT_PAD_UP | BT_PAD_A | BT_PAD_B | BT_PAD_START)) return 1;

    printf("test_upscale: PASS (5 upscale filters + keyboard/XInput/WinMM input maps)\n");
    return 0;
}
