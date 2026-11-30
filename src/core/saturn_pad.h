#ifndef BT_SATURN_PAD_H
#define BT_SATURN_PAD_H

#include <stdint.h>

#define BT_PAD_UP     (1u << 0)
#define BT_PAD_DOWN   (1u << 1)
#define BT_PAD_LEFT   (1u << 2)
#define BT_PAD_RIGHT  (1u << 3)
#define BT_PAD_A      (1u << 4)
#define BT_PAD_B      (1u << 5)
#define BT_PAD_C      (1u << 6)
#define BT_PAD_START  (1u << 7)
#define BT_PAD_X      (1u << 8)
#define BT_PAD_Y      (1u << 9)
#define BT_PAD_Z      (1u << 10)
#define BT_PAD_L      (1u << 11)
#define BT_PAD_R      (1u << 12)

typedef struct {
    uint32_t held;
    uint32_t prev;
    uint32_t pressed;
    uint32_t released;
} bt_saturn_pad;

void bt_pad_reset(bt_saturn_pad *pad);
void bt_pad_update(bt_saturn_pad *pad, uint32_t buttons);

#endif
