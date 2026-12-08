#include "host_input.h"
#include "core/saturn_pad.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#pragma warning(push, 0)
#ifndef _NTDEF_
typedef LONG NTSTATUS;
#endif
#include <hidusage.h>
#include <hidpi.h>
#pragma warning(pop)

#ifndef RIDEV_DEVNOTIFY
#define RIDEV_DEVNOTIFY 0x00002000
#endif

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

typedef NTSTATUS (__stdcall *hidp_get_caps_fn)(PHIDP_PREPARSED_DATA, PHIDP_CAPS);
typedef NTSTATUS (__stdcall *hidp_get_value_caps_fn)(HIDP_REPORT_TYPE, PHIDP_VALUE_CAPS, PUSHORT, PHIDP_PREPARSED_DATA);
typedef NTSTATUS (__stdcall *hidp_get_usages_fn)(HIDP_REPORT_TYPE, USAGE, USHORT, PUSAGE, PULONG, PHIDP_PREPARSED_DATA, PCHAR, ULONG);
typedef NTSTATUS (__stdcall *hidp_get_usage_value_fn)(HIDP_REPORT_TYPE, USAGE, USHORT, USAGE, PULONG, PHIDP_PREPARSED_DATA, PCHAR, ULONG);

typedef struct {
    hidp_get_caps_fn        get_caps;
    hidp_get_value_caps_fn  get_value_caps;
    hidp_get_usages_fn      get_usages;
    hidp_get_usage_value_fn get_usage_value;
    int                     loaded;
} bt_hid_api;

#define BT_MAX_HID_DEVS 16

typedef struct {
    HANDLE               handle;
    bt_hid_profile       profile;
    PHIDP_PREPARSED_DATA preparsed;
    USHORT               num_buttons;
    int                  has_x, has_y, has_hat, has_rx, has_ry, has_z, has_rz;
    int32_t              x_min, x_max;
    int32_t              y_min, y_max;
    int32_t              hat_min, hat_max;
    int32_t              rx_min, rx_max;
    int32_t              ry_min, ry_max;
    int32_t              z_min, z_max;
    int32_t              rz_min, rz_max;
    uint32_t             pad_state;
} bt_hid_dev;

static bt_hid_dev g_hid_devs[BT_MAX_HID_DEVS];
static int        g_hid_dev_count = 0;
static int        g_raw_input_ready = 0;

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

static const bt_hid_api *load_hid_api(void) {
    static bt_hid_api api;
    if (!api.loaded) {
        api.loaded = 1;
        HMODULE h = LoadLibraryA("hid.dll");
        if (h) {
            api.get_caps        = (hidp_get_caps_fn)(void *)GetProcAddress(h, "HidP_GetCaps");
            api.get_value_caps  = (hidp_get_value_caps_fn)(void *)GetProcAddress(h, "HidP_GetValueCaps");
            api.get_usages      = (hidp_get_usages_fn)(void *)GetProcAddress(h, "HidP_GetUsages");
            api.get_usage_value = (hidp_get_usage_value_fn)(void *)GetProcAddress(h, "HidP_GetUsageValue");
        }
    }
    return (api.get_caps && api.get_value_caps && api.get_usages && api.get_usage_value)
           ? &api : NULL;
}

static void free_hid_devs(void) {
    for (int i = 0; i < g_hid_dev_count; ++i) {
        free(g_hid_devs[i].preparsed);
    }
    memset(g_hid_devs, 0, sizeof(g_hid_devs));
    g_hid_dev_count = 0;
}

static int is_xinput_raw_device(HANDLE hdev) {
    char name[512];
    UINT sz = sizeof(name);
    if (GetRawInputDeviceInfoA(hdev, RIDI_DEVICENAME, name, &sz) == (UINT)-1) {
        return 0;
    }
    name[sizeof(name) - 1] = '\0';
    return strstr(name, "IG_") != NULL;
}

static uint8_t normalize_trigger_u8(ULONG raw, int32_t lmin, int32_t lmax) {
    if (lmax <= lmin) return 0;
    int32_t val = (int32_t)raw;
    if (val <= lmin) return 0;
    if (val >= lmax) return 255u;
    int64_t num = (int64_t)(val - lmin) * 255;
    return (uint8_t)(num / (int64_t)(lmax - lmin));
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
        case 'N': case 0x10u: return BT_PAD_Z; /* N / Shift -> Run */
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
    if (buttons & 0x0020u) out |= BT_PAD_Z; /* Xbox Back/View -> Run (Saturn Z) */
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
    if (buttons & 0x40u) out |= BT_PAD_Z;
    if (buttons & 0x80u) out |= BT_PAD_START;
    return out;
}

bt_hid_profile bt_host_input_hid_profile(uint16_t vendor_id, uint16_t product_id) {
    (void)product_id;
    if (vendor_id == 0x054Cu) return BT_HID_PROFILE_SONY;
    if (vendor_id == 0x057Eu) return BT_HID_PROFILE_NINTENDO;
    return BT_HID_PROFILE_GENERIC;
}

static uint32_t map_hid_hat(int32_t hat_val, int32_t hat_min, int32_t hat_max) {
    if (hat_max <= hat_min || hat_val < hat_min || hat_val > hat_max) {
        return 0u;
    }
    int32_t span = hat_max - hat_min;
    if (span != 7 && span != 3) {
        return 0u;
    }
    int32_t dir = (span == 3) ? ((hat_val - hat_min) * 2) : (hat_val - hat_min);
    uint32_t out = 0u;
    if (dir == 7 || dir == 0 || dir == 1) out |= BT_PAD_UP;
    if (dir == 1 || dir == 2 || dir == 3) out |= BT_PAD_RIGHT;
    if (dir == 3 || dir == 4 || dir == 5) out |= BT_PAD_DOWN;
    if (dir == 5 || dir == 6 || dir == 7) out |= BT_PAD_LEFT;
    return out;
}

static int32_t normalize_axis_1000(int32_t val, int32_t amin, int32_t amax) {
    if (amax <= amin) return 0;
    int64_t span = (int64_t)amax - (int64_t)amin;
    int64_t mid  = ((int64_t)amin + (int64_t)amax) / 2;
    int64_t norm = ((int64_t)val - mid) * 2000 / span;
    if (norm < -1000) norm = -1000;
    if (norm >  1000) norm =  1000;
    return (int32_t)norm;
}

uint32_t bt_host_input_map_hid(bt_hid_profile profile, uint32_t buttons_mask,
                               int32_t hat_val, int32_t hat_min, int32_t hat_max,
                               int32_t x_val, int32_t x_min, int32_t x_max,
                               int32_t y_val, int32_t y_min, int32_t y_max,
                               uint8_t lt, uint8_t rt) {
    uint32_t out = map_hid_hat(hat_val, hat_min, hat_max);

    int32_t nx = normalize_axis_1000(x_val, x_min, x_max);
    int32_t ny = normalize_axis_1000(y_val, y_min, y_max);
    if (nx < -250) out |= BT_PAD_LEFT;
    if (nx >  250) out |= BT_PAD_RIGHT;
    if (ny < -250) out |= BT_PAD_UP;
    if (ny >  250) out |= BT_PAD_DOWN;

    if (lt > 64u) out |= BT_PAD_L;
    if (rt > 64u) out |= BT_PAD_R;

    switch (profile) {
        case BT_HID_PROFILE_SONY:
            if (buttons_mask & (1u << 0))  out |= BT_PAD_A;     /* Square */
            if (buttons_mask & (1u << 1))  out |= BT_PAD_B;     /* Cross */
            if (buttons_mask & (1u << 2))  out |= BT_PAD_C;     /* Circle */
            if (buttons_mask & (1u << 3))  out |= BT_PAD_Y;     /* Triangle */
            if (buttons_mask & ((1u << 4) | (1u << 6))) out |= BT_PAD_L; /* L1/L2 */
            if (buttons_mask & ((1u << 5) | (1u << 7))) out |= BT_PAD_R; /* R1/R2 */
            if (buttons_mask & ((1u << 8) | (1u << 10))) out |= BT_PAD_Z; /* Share/Create or L3 */
            if (buttons_mask & (1u << 9))  out |= BT_PAD_START; /* Options */
            if (buttons_mask & ((1u << 12) | (1u << 13))) out |= BT_PAD_X;
            break;

        case BT_HID_PROFILE_NINTENDO:
            if (buttons_mask & (1u << 0))  out |= BT_PAD_B;     /* B (bottom) */
            if (buttons_mask & (1u << 1))  out |= BT_PAD_C;     /* A (right) */
            if (buttons_mask & (1u << 2))  out |= BT_PAD_A;     /* Y (left) */
            if (buttons_mask & (1u << 3))  out |= BT_PAD_Y;     /* X (top) */
            if (buttons_mask & ((1u << 4) | (1u << 6))) out |= BT_PAD_L; /* L/ZL */
            if (buttons_mask & ((1u << 5) | (1u << 7))) out |= BT_PAD_R; /* R/ZR */
            if (buttons_mask & ((1u << 8) | (1u << 10))) out |= BT_PAD_Z; /* - or L3 */
            if (buttons_mask & (1u << 9))  out |= BT_PAD_START; /* + */
            if (buttons_mask & ((1u << 12) | (1u << 13))) out |= BT_PAD_X;
            break;

        case BT_HID_PROFILE_GENERIC:
        default:
            if (buttons_mask & (1u << 0))  out |= BT_PAD_A;
            if (buttons_mask & (1u << 1))  out |= BT_PAD_B;
            if (buttons_mask & (1u << 2))  out |= BT_PAD_C;
            if (buttons_mask & (1u << 3))  out |= BT_PAD_X;
            if (buttons_mask & ((1u << 4) | (1u << 6))) out |= BT_PAD_L;
            if (buttons_mask & ((1u << 5) | (1u << 7))) out |= BT_PAD_R;
            if (buttons_mask & ((1u << 8) | (1u << 10))) out |= BT_PAD_Z;
            if (buttons_mask & (1u << 9))  out |= BT_PAD_START;
            break;
    }

    return out;
}

void bt_host_input_refresh_devices(void) {
#ifdef _WIN32
    free_hid_devs();
    const bt_hid_api *api = load_hid_api();
    if (!api) return;

    UINT n = 0;
    if (GetRawInputDeviceList(NULL, &n, sizeof(RAWINPUTDEVICELIST)) != 0 || n == 0) {
        return;
    }
    RAWINPUTDEVICELIST *list = (RAWINPUTDEVICELIST *)malloc(sizeof(RAWINPUTDEVICELIST) * n);
    if (!list) return;
    if (GetRawInputDeviceList(list, &n, sizeof(RAWINPUTDEVICELIST)) == (UINT)-1) {
        free(list);
        return;
    }

    for (UINT i = 0; i < n && g_hid_dev_count < BT_MAX_HID_DEVS; ++i) {
        if (list[i].dwType != RIM_TYPEHID) continue;
        HANDLE hdev = list[i].hDevice;

        RID_DEVICE_INFO info;
        info.cbSize = sizeof(info);
        UINT isz = sizeof(info);
        if (GetRawInputDeviceInfoA(hdev, RIDI_DEVICEINFO, &info, &isz) == (UINT)-1) continue;
        if (info.hid.usUsagePage != HID_USAGE_PAGE_GENERIC) continue;
        if (info.hid.usUsage != HID_USAGE_GENERIC_JOYSTICK &&
            info.hid.usUsage != HID_USAGE_GENERIC_GAMEPAD &&
            info.hid.usUsage != HID_USAGE_GENERIC_MULTI_AXIS_CONTROLLER) {
            continue;
        }
        if (is_xinput_raw_device(hdev)) continue;

        UINT psz = 0;
        if (GetRawInputDeviceInfoA(hdev, RIDI_PREPARSEDDATA, NULL, &psz) != 0 || psz == 0) continue;
        PHIDP_PREPARSED_DATA prep = (PHIDP_PREPARSED_DATA)malloc(psz);
        if (!prep) continue;
        if (GetRawInputDeviceInfoA(hdev, RIDI_PREPARSEDDATA, prep, &psz) == (UINT)-1) {
            free(prep);
            continue;
        }

        HIDP_CAPS caps;
        if (api->get_caps(prep, &caps) != HIDP_STATUS_SUCCESS) {
            free(prep);
            continue;
        }

        bt_hid_dev *dev = &g_hid_devs[g_hid_dev_count];
        memset(dev, 0, sizeof(*dev));
        dev->handle    = hdev;
        dev->profile   = bt_host_input_hid_profile((uint16_t)info.hid.dwVendorId,
                                                   (uint16_t)info.hid.dwProductId);
        dev->preparsed = prep;

        if (caps.NumberInputValueCaps > 0) {
            USHORT vcount = caps.NumberInputValueCaps;
            PHIDP_VALUE_CAPS vcaps = (PHIDP_VALUE_CAPS)calloc(vcount, sizeof(HIDP_VALUE_CAPS));
            if (vcaps && api->get_value_caps(HidP_Input, vcaps, &vcount, prep) == HIDP_STATUS_SUCCESS) {
                for (USHORT v = 0; v < vcount; ++v) {
                    if (vcaps[v].UsagePage != HID_USAGE_PAGE_GENERIC || vcaps[v].IsRange) continue;
                    USAGE u = vcaps[v].NotRange.Usage;
                    int32_t lmin = vcaps[v].LogicalMin;
                    int32_t lmax = vcaps[v].LogicalMax;
                    if (u == HID_USAGE_GENERIC_X) {
                        dev->has_x = 1; dev->x_min = lmin; dev->x_max = lmax;
                    } else if (u == HID_USAGE_GENERIC_Y) {
                        dev->has_y = 1; dev->y_min = lmin; dev->y_max = lmax;
                    } else if (u == HID_USAGE_GENERIC_HATSWITCH) {
                        dev->has_hat = 1; dev->hat_min = lmin; dev->hat_max = lmax;
                    } else if (u == HID_USAGE_GENERIC_RX) {
                        dev->has_rx = 1; dev->rx_min = lmin; dev->rx_max = lmax;
                    } else if (u == HID_USAGE_GENERIC_RY) {
                        dev->has_ry = 1; dev->ry_min = lmin; dev->ry_max = lmax;
                    } else if (u == HID_USAGE_GENERIC_Z) {
                        dev->has_z = 1; dev->z_min = lmin; dev->z_max = lmax;
                    } else if (u == HID_USAGE_GENERIC_RZ) {
                        dev->has_rz = 1; dev->rz_min = lmin; dev->rz_max = lmax;
                    }
                }
            }
            free(vcaps);
        }

        g_hid_dev_count++;
    }
    free(list);
#endif
}

void bt_host_input_init(void *hwnd) {
#ifdef _WIN32
    if (!hwnd) return;
    RAWINPUTDEVICE rids[3];
    for (int i = 0; i < 3; ++i) {
        rids[i].usUsagePage = HID_USAGE_PAGE_GENERIC;
        rids[i].dwFlags     = RIDEV_DEVNOTIFY;
        rids[i].hwndTarget  = (HWND)hwnd;
    }
    rids[0].usUsage = HID_USAGE_GENERIC_JOYSTICK;
    rids[1].usUsage = HID_USAGE_GENERIC_GAMEPAD;
    rids[2].usUsage = HID_USAGE_GENERIC_MULTI_AXIS_CONTROLLER;
    if (RegisterRawInputDevices(rids, 3, sizeof(RAWINPUTDEVICE))) {
        g_raw_input_ready = 1;
    }
    bt_host_input_refresh_devices();
#else
    (void)hwnd;
#endif
}

void bt_host_input_shutdown(void) {
#ifdef _WIN32
    free_hid_devs();
    g_raw_input_ready = 0;
#endif
}

int bt_host_input_process_wm_input(void *lparam) {
#ifdef _WIN32
    if (!lparam) return 0;
    const bt_hid_api *api = load_hid_api();
    if (!api) return 0;

    HRAWINPUT hri = (HRAWINPUT)lparam;
    UINT sz = 0;
    if (GetRawInputData(hri, RID_INPUT, NULL, &sz, sizeof(RAWINPUTHEADER)) != 0 || sz == 0) {
        return 0;
    }
    uint8_t stack_buf[512];
    uint8_t *buf = (sz <= sizeof(stack_buf)) ? stack_buf : (uint8_t *)malloc(sz);
    if (!buf) return 0;
    if (GetRawInputData(hri, RID_INPUT, buf, &sz, sizeof(RAWINPUTHEADER)) != sz) {
        if (buf != stack_buf) free(buf);
        return 0;
    }

    RAWINPUT *raw = (RAWINPUT *)buf;
    if (raw->header.dwType != RIM_TYPEHID || raw->data.hid.dwSizeHid == 0) {
        if (buf != stack_buf) free(buf);
        return 0;
    }

    bt_hid_dev *dev = NULL;
    for (int i = 0; i < g_hid_dev_count; ++i) {
        if (g_hid_devs[i].handle == raw->header.hDevice) {
            dev = &g_hid_devs[i];
            break;
        }
    }
    if (!dev) {
        bt_host_input_refresh_devices();
        for (int i = 0; i < g_hid_dev_count; ++i) {
            if (g_hid_devs[i].handle == raw->header.hDevice) {
                dev = &g_hid_devs[i];
                break;
            }
        }
    }
    if (!dev || !dev->preparsed) {
        if (buf != stack_buf) free(buf);
        return 0;
    }

    PCHAR report = (PCHAR)raw->data.hid.bRawData;
    ULONG rlen   = raw->data.hid.dwSizeHid;

    USAGE usages[32];
    ULONG ulen = 32;
    uint32_t btn_mask = 0u;
    if (api->get_usages(HidP_Input, HID_USAGE_PAGE_BUTTON, 0, usages, &ulen,
                        dev->preparsed, report, rlen) == HIDP_STATUS_SUCCESS) {
        for (ULONG u = 0; u < ulen; ++u) {
            if (usages[u] >= 1u && usages[u] <= 32u) {
                btn_mask |= (1u << (usages[u] - 1u));
            }
        }
    }

    int32_t x_val = 0, y_val = 0, hat_val = -1;
    uint8_t lt = 0, rt = 0;
    ULONG val = 0;

    if (dev->has_x && api->get_usage_value(HidP_Input, HID_USAGE_PAGE_GENERIC, 0,
            HID_USAGE_GENERIC_X, &val, dev->preparsed, report, rlen) == HIDP_STATUS_SUCCESS) {
        x_val = (int32_t)val;
    } else {
        x_val = (dev->x_min + dev->x_max) / 2;
    }

    if (dev->has_y && api->get_usage_value(HidP_Input, HID_USAGE_PAGE_GENERIC, 0,
            HID_USAGE_GENERIC_Y, &val, dev->preparsed, report, rlen) == HIDP_STATUS_SUCCESS) {
        y_val = (int32_t)val;
    } else {
        y_val = (dev->y_min + dev->y_max) / 2;
    }

    if (dev->has_hat && api->get_usage_value(HidP_Input, HID_USAGE_PAGE_GENERIC, 0,
            HID_USAGE_GENERIC_HATSWITCH, &val, dev->preparsed, report, rlen) == HIDP_STATUS_SUCCESS) {
        hat_val = (int32_t)val;
    }

    if (dev->profile == BT_HID_PROFILE_SONY) {
        if (dev->has_rx && api->get_usage_value(HidP_Input, HID_USAGE_PAGE_GENERIC, 0,
                HID_USAGE_GENERIC_RX, &val, dev->preparsed, report, rlen) == HIDP_STATUS_SUCCESS) {
            lt = normalize_trigger_u8(val, dev->rx_min, dev->rx_max);
        }
        if (dev->has_ry && api->get_usage_value(HidP_Input, HID_USAGE_PAGE_GENERIC, 0,
                HID_USAGE_GENERIC_RY, &val, dev->preparsed, report, rlen) == HIDP_STATUS_SUCCESS) {
            rt = normalize_trigger_u8(val, dev->ry_min, dev->ry_max);
        }
    } else if (dev->has_z && dev->has_rz) {
        if (api->get_usage_value(HidP_Input, HID_USAGE_PAGE_GENERIC, 0,
                HID_USAGE_GENERIC_Z, &val, dev->preparsed, report, rlen) == HIDP_STATUS_SUCCESS) {
            lt = normalize_trigger_u8(val, dev->z_min, dev->z_max);
        }
        if (api->get_usage_value(HidP_Input, HID_USAGE_PAGE_GENERIC, 0,
                HID_USAGE_GENERIC_RZ, &val, dev->preparsed, report, rlen) == HIDP_STATUS_SUCCESS) {
            rt = normalize_trigger_u8(val, dev->rz_min, dev->rz_max);
        }
    }

    dev->pad_state = bt_host_input_map_hid(dev->profile, btn_mask,
                                           hat_val, dev->hat_min, dev->hat_max,
                                           x_val, dev->x_min, dev->x_max,
                                           y_val, dev->y_min, dev->y_max,
                                           lt, rt);

    if (buf != stack_buf) free(buf);
    return 1;
#else
    (void)lparam;
    return 0;
#endif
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
    for (int i = 0; i < g_hid_dev_count; ++i) {
        out |= g_hid_devs[i].pad_state;
    }
    if (!g_raw_input_ready || g_hid_dev_count == 0) {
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
    cnt += (unsigned)g_hid_dev_count;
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
        'V', 'B', 'N', 0x10u, 'Q', 'E'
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
