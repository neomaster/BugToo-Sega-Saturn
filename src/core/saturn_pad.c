#include "saturn_pad.h"

void bt_pad_reset(bt_saturn_pad *pad) {
    if (!pad) return;
    pad->held = 0;
    pad->prev = 0;
    pad->pressed = 0;
    pad->released = 0;
}

void bt_pad_update(bt_saturn_pad *pad, uint32_t buttons) {
    if (!pad) return;
    pad->prev = pad->held;
    pad->held = buttons;
    pad->pressed = buttons & ~pad->prev;
    pad->released = pad->prev & ~buttons;
}
