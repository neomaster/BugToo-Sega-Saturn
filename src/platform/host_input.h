#ifndef BT_HOST_INPUT_H
#define BT_HOST_INPUT_H

#include <stdint.h>

uint32_t bt_host_input_key_button(unsigned vk);
uint32_t bt_host_input_keyboard_buttons(void);
uint32_t bt_host_input_joystick_buttons(void);
unsigned bt_host_input_joystick_count(void);

uint32_t bt_host_input_map_xinput(uint16_t buttons, uint8_t lt, uint8_t rt,
                                  int16_t lx, int16_t ly);
uint32_t bt_host_input_map_winmm(uint32_t buttons, uint32_t pov,
                                 uint32_t x_pos, uint32_t x_min, uint32_t x_max,
                                 uint32_t y_pos, uint32_t y_min, uint32_t y_max);

#endif
