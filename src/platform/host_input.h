#ifndef BT_HOST_INPUT_H
#define BT_HOST_INPUT_H

#include <stdint.h>

typedef enum {
    BT_HID_PROFILE_GENERIC = 0,
    BT_HID_PROFILE_SONY    = 1,
    BT_HID_PROFILE_NINTENDO = 2
} bt_hid_profile;

void bt_host_input_init(void *hwnd);
void bt_host_input_shutdown(void);
void bt_host_input_refresh_devices(void);
int  bt_host_input_process_wm_input(void *lparam);

uint32_t bt_host_input_key_button(unsigned vk);
uint32_t bt_host_input_keyboard_buttons(void);
uint32_t bt_host_input_joystick_buttons(void);
unsigned bt_host_input_joystick_count(void);

uint32_t bt_host_input_map_xinput(uint16_t buttons, uint8_t lt, uint8_t rt,
                                  int16_t lx, int16_t ly);
uint32_t bt_host_input_map_winmm(uint32_t buttons, uint32_t pov,
                                 uint32_t x_pos, uint32_t x_min, uint32_t x_max,
                                 uint32_t y_pos, uint32_t y_min, uint32_t y_max);

bt_hid_profile bt_host_input_hid_profile(uint16_t vendor_id, uint16_t product_id);
uint32_t bt_host_input_map_hid(bt_hid_profile profile, uint32_t buttons_mask,
                               int32_t hat_val, int32_t hat_min, int32_t hat_max,
                               int32_t x_val, int32_t x_min, int32_t x_max,
                               int32_t y_val, int32_t y_min, int32_t y_max,
                               uint8_t lt, uint8_t rt);

#endif
