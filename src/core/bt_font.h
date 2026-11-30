#ifndef BT_FONT_H
#define BT_FONT_H

#include <stdint.h>

void bt_draw_rect_alpha(uint8_t *fb, unsigned w, unsigned h,
                        int x, int y, int rw, int rh,
                        uint8_t r, uint8_t g, uint8_t b, uint8_t a);

void bt_draw_text(uint8_t *fb, unsigned w, unsigned h,
                  int x, int y, const char *text,
                  uint8_t r, uint8_t g, uint8_t b);

void bt_draw_text_shadow(uint8_t *fb, unsigned w, unsigned h,
                         int x, int y, const char *text,
                         uint8_t r, uint8_t g, uint8_t b);

#endif
