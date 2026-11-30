#include "host_input.h"
#include "core/saturn_pad.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

typedef struct {
    uint16_t wButtons;
    uint8_t  bLeftTrigger;
    uint8_t  bRightTrigger;
    int16_t  sThumbLX;
    int16_t  sThumbLY;
    int16_t  sThumbRX;
    int16_t  sThumbRY;
} bt_xinput_gamepad;

typedef struct {
    uint32_t dwPacketNumber;
    bt_xinput_gamepad Gamepad;
} bt_xinput_state;

typedef DWORD (WINAPI *xinput_get_state_fn)(DWORD, bt_xinput_state *);

static xinput_get_state_fn load_xinput(void) {
    static int tried = 0;
    static xinput_get_state_fn fn = NULL;
    if (!tried) {
        tried = 1;
        static const char *const dlls[] = { "xinput1_4.dll", "xinput9_1_0.dll", "xinput1_3.dll" };
        for (int i = 0; i < 3; ++i) {
            HMODULE h = LoadLibraryA(dlls[i]);
            if (h) {
                fn = (xinput_get_state_fn)(void *)GetProcAddress(h, "XInputGetState");
                if (fn) break;
            }
        }
    }
    return fn;
}
#endif

uint32_t bt_host_input_key_button(unsigned vk) {
    switch (vk) {
        case 0x26u: case 'W': return BT_PAD_UP;
        case 0x28u: case 'S': return BT_PAD_DOWN;
        case 0x25u: case 'A': return BT_PAD_LEFT;
        case 0x27u: case 'D': return BT_PAD_RIGHT;
        case 'Z':             return BT_PAD_A;
        case 'X': case 0x20u: return BT_PAD_B;
        case 'C':             return BT_PAD_C;
        case 0x0Du:           return BT_PAD_START;
        case 'V':             return BT_PAD_X;
        case 'B':             return BT_PAD_Y;
        case 'N':             return BT_PAD_Z;
        case 'Q':             return BT_PAD_L;
        case 'E':             return BT_PAD_R;
        default:              return 0u;
    }
}

uint32_t bt_host_input_map_xinput(uint16_t buttons, uint8_t lt, uint8_t rt,
                                  int16_t lx, int16_t ly) {
    uint32_t out = 0;
    if ((buttons & 0x0001u) || ly >  12000) out |= BT_PAD_UP;
    if ((buttons & 0x0002u) || ly < -12000) out |= BT_PAD_DOWN;
    if ((buttons & 0x0004u) || lx < -12000) out |= BT_PAD_LEFT;
    if ((buttons & 0x0008u) || lx >  12000) out |= BT_PAD_RIGHT;
    if (buttons & 0x0010u) out |= BT_PAD_START;
    if (buttons & 0x1000u) out |= BT_PAD_B; /* Xbox A -> Jump (Saturn B) */
    if (buttons & 0x2000u) out |= BT_PAD_C; /* Xbox B -> C */
    if (buttons & 0x4000u) out |= BT_PAD_A; /* Xbox X -> Attack (Saturn A) */
    if (buttons & 0x8000u) out |= BT_PAD_Y;
    if ((buttons & 0x0100u) || lt > 64u) out |= BT_PAD_L;
    if ((buttons & 0x0200u) || rt > 64u) out |= BT_PAD_R;
    return out;
}

uint32_t bt_host_input_map_winmm(uint32_t buttons, uint32_t pov,
                                 uint32_t x_pos, uint32_t x_min, uint32_t x_max,
                                 uint32_t y_pos, uint32_t y_min, uint32_t y_max) {
    uint32_t out = 0;
    if (x_max > x_min) {
        uint32_t span = x_max - x_min;
        if (x_pos < x_min + span / 3u) out |= BT_PAD_LEFT;
        if (x_pos > x_max - span / 3u) out |= BT_PAD_RIGHT;
    }
    if (y_max > y_min) {
        uint32_t span = y_max - y_min;
        if (y_pos < y_min + span / 3u) out |= BT_PAD_UP;
        if (y_pos > y_max - span / 3u) out |= BT_PAD_DOWN;
    }
    if (pov != 0xFFFFu && pov < 36000u) {
        if (pov <= 4500u || pov >= 31500u) out |= BT_PAD_UP;
        if (pov >= 4500u && pov <= 13500u) out |= BT_PAD_RIGHT;
        if (pov >= 13500u && pov <= 22500u) out |= BT_PAD_DOWN;
        if (pov >= 22500u && pov <= 31500u) out |= BT_PAD_LEFT;
    }
    if (buttons & 0x01u) out |= BT_PAD_A;
    if (buttons & 0x02u) out |= BT_PAD_B;
    if (buttons & 0x04u) out |= BT_PAD_C;
    if (buttons & 0x08u) out |= BT_PAD_X;
    if (buttons & 0x10u) out |= BT_PAD_L;
    if (buttons & 0x20u) out |= BT_PAD_R;
    if (buttons & 0x80u) out |= BT_PAD_START;
    return out;
}

uint32_t bt_host_input_joystick_buttons(void) {
    uint32_t out = 0;
#ifdef _WIN32
    xinput_get_state_fn get_state = load_xinput();
    if (get_state) {
        for (DWORD i = 0; i < 4; ++i) {
            bt_xinput_state st;
            if (get_state(i, &st) == 0) {
                out |= bt_host_input_map_xinput(st.Gamepad.wButtons,
                                                st.Gamepad.bLeftTrigger,
                                                st.Gamepad.bRightTrigger,
                                                st.Gamepad.sThumbLX,
                                                st.Gamepad.sThumbLY);
            }
        }
    }
    UINT nj = joyGetNumDevs();
    if (nj > 4u) nj = 4u;
    for (UINT i = 0; i < nj; ++i) {
        JOYINFOEX ji;
        ji.dwSize = sizeof(ji);
        ji.dwFlags = JOY_RETURNALL;
        if (joyGetPosEx(i, &ji) == JOYERR_NOERROR) {
            JOYCAPSA jc;
            uint32_t xmin = 0, xmax = 65535u, ymin = 0, ymax = 65535u;
            if (joyGetDevCapsA(i, &jc, sizeof(jc)) == JOYERR_NOERROR) {
                xmin = jc.wXmin; xmax = jc.wXmax;
                ymin = jc.wYmin; ymax = jc.wYmax;
            }
            out |= bt_host_input_map_winmm(ji.dwButtons, ji.dwPOV,
                                           ji.dwXpos, xmin, xmax,
                                           ji.dwYpos, ymin, ymax);
        }
    }
#endif
    return out;
}

unsigned bt_host_input_joystick_count(void) {
    unsigned cnt = 0;
#ifdef _WIN32
    xinput_get_state_fn get_state = load_xinput();
    if (get_state) {
        for (DWORD i = 0; i < 4; ++i) {
            bt_xinput_state st;
            if (get_state(i, &st) == 0) cnt++;
        }
    }
#endif
    return cnt;
}

uint32_t bt_host_input_keyboard_buttons(void) {
    uint32_t out = 0;
#ifdef _WIN32
    static const unsigned keys[] = {
        0x26u, 0x28u, 0x25u, 0x27u,
        'W', 'S', 'A', 'D',
        'Z', 'X', 'C', 0x20u, 0x0Du,
        'V', 'B', 'N', 'Q', 'E'
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        if ((GetAsyncKeyState((int)keys[i]) & 0x8000) != 0) {
            out |= bt_host_input_key_button(keys[i]);
        }
    }
#endif
    out |= bt_host_input_joystick_buttons();
    return out;
}
