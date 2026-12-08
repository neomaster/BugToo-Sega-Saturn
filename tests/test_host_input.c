#include "core/saturn_pad.h"
#include "platform/host_input.h"
#include <stdio.h>
#include <string.h>

static int fail(const char *msg) {
    fprintf(stderr, "test_host_input: FAIL (%s)\n", msg);
    return 1;
}

static int expect_u32(uint32_t got, uint32_t want, const char *msg) {
    if (got != want) {
        fprintf(stderr, "test_host_input: FAIL (%s) got=0x%08X want=0x%08X\n",
                msg, (unsigned)got, (unsigned)want);
        return 1;
    }
    return 0;
}

/* ---- 1) Keyboard VK → Saturn button ---- */
static int test_key_button(void) {
    struct {
        unsigned vk;
        uint32_t want;
    } mapped[] = {
        { 0x26u, BT_PAD_UP },
        { 0x28u, BT_PAD_DOWN },
        { 0x25u, BT_PAD_LEFT },
        { 0x27u, BT_PAD_RIGHT },
        { 'W',   BT_PAD_UP },
        { 'A',   BT_PAD_LEFT },
        { 'S',   BT_PAD_DOWN },
        { 'D',   BT_PAD_RIGHT },
        { 'Z',   BT_PAD_A },
        { 'X',   BT_PAD_B },
        { 0x20u, BT_PAD_B },
        { 'C',   BT_PAD_C },
        { 0x0Du, BT_PAD_START },
        { 'V',   BT_PAD_X },
        { 'B',   BT_PAD_Y },
        { 'N',   BT_PAD_Z },
        { 0x10u, BT_PAD_Z },
        { 'Q',   BT_PAD_L },
        { 'E',   BT_PAD_R }
    };
    for (size_t i = 0; i < sizeof(mapped) / sizeof(mapped[0]); ++i) {
        const uint32_t got = bt_host_input_key_button(mapped[i].vk);
        if (got != mapped[i].want) {
            fprintf(stderr, "test_host_input: FAIL (key vk=0x%02X) got=0x%08X want=0x%08X\n",
                    mapped[i].vk, (unsigned)got, (unsigned)mapped[i].want);
            return 1;
        }
    }

    if (bt_host_input_key_button(0u) != 0u) return fail("key unmapped 0");
    if (bt_host_input_key_button('P') != 0u) return fail("key unmapped P");
    if (bt_host_input_key_button(0x1Bu) != 0u) return fail("key unmapped Esc");
    return 0;
}

/* ---- 2) XInput digital / triggers / stick ---- */
static int test_map_xinput(void) {
    struct {
        uint16_t buttons;
        uint32_t want;
    } bits[] = {
        { 0x0001u, BT_PAD_UP },
        { 0x0002u, BT_PAD_DOWN },
        { 0x0004u, BT_PAD_LEFT },
        { 0x0008u, BT_PAD_RIGHT },
        { 0x0010u, BT_PAD_START },
        { 0x0020u, BT_PAD_Z },
        { 0x0100u, BT_PAD_L },
        { 0x0200u, BT_PAD_R },
        { 0x1000u, BT_PAD_B },
        { 0x2000u, BT_PAD_C },
        { 0x4000u, BT_PAD_A },
        { 0x8000u, BT_PAD_Y }
    };
    for (size_t i = 0; i < sizeof(bits) / sizeof(bits[0]); ++i) {
        const uint32_t got = bt_host_input_map_xinput(bits[i].buttons, 0u, 0u, 0, 0);
        if (expect_u32(got, bits[i].want, "xinput digital bit") != 0) return 1;
    }

    /* Triggers: threshold is > 64 (64 off, 65 on). */
    if (expect_u32(bt_host_input_map_xinput(0u, 64u, 0u, 0, 0), 0u,
                   "xinput lt==64 off") != 0) return 1;
    if (expect_u32(bt_host_input_map_xinput(0u, 65u, 0u, 0, 0), BT_PAD_L,
                   "xinput lt==65 on") != 0) return 1;
    if (expect_u32(bt_host_input_map_xinput(0u, 0u, 64u, 0, 0), 0u,
                   "xinput rt==64 off") != 0) return 1;
    if (expect_u32(bt_host_input_map_xinput(0u, 0u, 65u, 0, 0), BT_PAD_R,
                   "xinput rt==65 on") != 0) return 1;

    /* Stick deadzone ±12000; ±12001 engages. */
    if (expect_u32(bt_host_input_map_xinput(0u, 0u, 0u, 12000, 0), 0u,
                   "xinput lx=+12000 dead") != 0) return 1;
    if (expect_u32(bt_host_input_map_xinput(0u, 0u, 0u, -12000, 0), 0u,
                   "xinput lx=-12000 dead") != 0) return 1;
    if (expect_u32(bt_host_input_map_xinput(0u, 0u, 0u, 0, 12000), 0u,
                   "xinput ly=+12000 dead") != 0) return 1;
    if (expect_u32(bt_host_input_map_xinput(0u, 0u, 0u, 0, -12000), 0u,
                   "xinput ly=-12000 dead") != 0) return 1;

    if (expect_u32(bt_host_input_map_xinput(0u, 0u, 0u, 12001, 0), BT_PAD_RIGHT,
                   "xinput lx=+12001 RIGHT") != 0) return 1;
    if (expect_u32(bt_host_input_map_xinput(0u, 0u, 0u, -12001, 0), BT_PAD_LEFT,
                   "xinput lx=-12001 LEFT") != 0) return 1;
    if (expect_u32(bt_host_input_map_xinput(0u, 0u, 0u, 0, 12001), BT_PAD_UP,
                   "xinput ly=+12001 UP") != 0) return 1;
    if (expect_u32(bt_host_input_map_xinput(0u, 0u, 0u, 0, -12001), BT_PAD_DOWN,
                   "xinput ly=-12001 DOWN") != 0) return 1;

    /* Combined smoke (matches test_upscale). */
    if (expect_u32(bt_host_input_map_xinput(0x1010u, 0u, 0u, 20000, 0),
                   BT_PAD_START | BT_PAD_B | BT_PAD_RIGHT,
                   "xinput combo START|B|RIGHT") != 0) return 1;
    return 0;
}

/* ---- 3) WinMM axes / POV / buttons ---- */
static int test_map_winmm(void) {
    const uint32_t xmin = 0u, xmax = 65535u, ymin = 0u, ymax = 65535u;
    const uint32_t span = xmax - xmin; /* 65535 */
    const uint32_t x_lo = xmin + span / 3u;
    const uint32_t x_hi = xmax - span / 3u;
    const uint32_t y_lo = ymin + span / 3u;
    const uint32_t y_hi = ymax - span / 3u;
    const uint32_t mid = 32768u;

    /* Left / right thirds on X. */
    if (expect_u32(bt_host_input_map_winmm(0u, 0xFFFFu, x_lo - 1u, xmin, xmax, mid, ymin, ymax),
                   BT_PAD_LEFT, "winmm X left third") != 0) return 1;
    if (expect_u32(bt_host_input_map_winmm(0u, 0xFFFFu, mid, xmin, xmax, mid, ymin, ymax),
                   0u, "winmm X center dead") != 0) return 1;
    if (expect_u32(bt_host_input_map_winmm(0u, 0xFFFFu, x_hi + 1u, xmin, xmax, mid, ymin, ymax),
                   BT_PAD_RIGHT, "winmm X right third") != 0) return 1;

    /* Up / down thirds on Y (Y decreases toward top in typical WinMM). */
    if (expect_u32(bt_host_input_map_winmm(0u, 0xFFFFu, mid, xmin, xmax, y_lo - 1u, ymin, ymax),
                   BT_PAD_UP, "winmm Y up third") != 0) return 1;
    if (expect_u32(bt_host_input_map_winmm(0u, 0xFFFFu, mid, xmin, xmax, mid, ymin, ymax),
                   0u, "winmm Y center dead") != 0) return 1;
    if (expect_u32(bt_host_input_map_winmm(0u, 0xFFFFu, mid, xmin, xmax, y_hi + 1u, ymin, ymax),
                   BT_PAD_DOWN, "winmm Y down third") != 0) return 1;

    /* Degenerate ranges: no crash, no axis bits. */
    if (expect_u32(bt_host_input_map_winmm(0u, 0xFFFFu, 0u, 100u, 100u, 0u, 100u, 100u),
                   0u, "winmm degenerate equal") != 0) return 1;
    if (expect_u32(bt_host_input_map_winmm(0u, 0xFFFFu, 50u, 200u, 100u, 50u, 200u, 100u),
                   0u, "winmm degenerate inverted") != 0) return 1;

    /* POV centered / invalid → no hat bits. */
    if (expect_u32(bt_host_input_map_winmm(0u, 0xFFFFu, mid, xmin, xmax, mid, ymin, ymax),
                   0u, "winmm POV centered FFFF") != 0) return 1;
    if (expect_u32(bt_host_input_map_winmm(0u, 36000u, mid, xmin, xmax, mid, ymin, ymax),
                   0u, "winmm POV 36000 invalid") != 0) return 1;

    /* 4 cardinals + 4 diagonals. */
    struct {
        uint32_t pov;
        uint32_t want;
    } hats[] = {
        { 0u,     BT_PAD_UP },
        { 9000u,  BT_PAD_RIGHT },
        { 18000u, BT_PAD_DOWN },
        { 27000u, BT_PAD_LEFT },
        { 4500u,  BT_PAD_UP | BT_PAD_RIGHT },
        { 13500u, BT_PAD_RIGHT | BT_PAD_DOWN },
        { 22500u, BT_PAD_DOWN | BT_PAD_LEFT },
        { 31500u, BT_PAD_LEFT | BT_PAD_UP }
    };
    for (size_t i = 0; i < sizeof(hats) / sizeof(hats[0]); ++i) {
        const uint32_t got = bt_host_input_map_winmm(0u, hats[i].pov, mid, xmin, xmax, mid, ymin, ymax);
        if (expect_u32(got, hats[i].want, "winmm POV direction") != 0) {
            fprintf(stderr, "  (pov=%u)\n", (unsigned)hats[i].pov);
            return 1;
        }
    }

    /* 7 button masks. */
    struct {
        uint32_t buttons;
        uint32_t want;
    } btns[] = {
        { 0x01u, BT_PAD_A },
        { 0x02u, BT_PAD_B },
        { 0x04u, BT_PAD_C },
        { 0x08u, BT_PAD_X },
        { 0x10u, BT_PAD_L },
        { 0x20u, BT_PAD_R },
        { 0x40u, BT_PAD_Z },
        { 0x80u, BT_PAD_START }
    };
    for (size_t i = 0; i < sizeof(btns) / sizeof(btns[0]); ++i) {
        const uint32_t got = bt_host_input_map_winmm(btns[i].buttons, 0xFFFFu,
                                                     mid, xmin, xmax, mid, ymin, ymax);
        if (expect_u32(got, btns[i].want, "winmm button mask") != 0) return 1;
    }

    /* Combo smoke (matches test_upscale). */
    if (expect_u32(bt_host_input_map_winmm(0x83u, 0u, mid, xmin, xmax, mid, ymin, ymax),
                   BT_PAD_UP | BT_PAD_A | BT_PAD_B | BT_PAD_START,
                   "winmm combo 0x83 + POV 0") != 0) return 1;
    return 0;
}

/* ---- 4) bt_pad_reset / bt_pad_update edge machine ---- */
static int test_pad_edges(void) {
    bt_saturn_pad pad;
    memset(&pad, 0xA5, sizeof(pad));
    bt_pad_reset(&pad);
    if (pad.held != 0u || pad.prev != 0u || pad.pressed != 0u || pad.released != 0u) {
        return fail("pad_reset not zero");
    }

    /* Frame 1: press A+B → held=A|B, pressed=A|B, released=0. */
    bt_pad_update(&pad, BT_PAD_A | BT_PAD_B);
    if (expect_u32(pad.held, BT_PAD_A | BT_PAD_B, "pad held A|B") != 0) return 1;
    if (expect_u32(pad.prev, 0u, "pad prev after first") != 0) return 1;
    if (expect_u32(pad.pressed, BT_PAD_A | BT_PAD_B, "pad pressed rising A|B") != 0) return 1;
    if (expect_u32(pad.released, 0u, "pad released none") != 0) return 1;

    /* Frame 2: hold same → pressed=0 (no rising edge). */
    bt_pad_update(&pad, BT_PAD_A | BT_PAD_B);
    if (expect_u32(pad.held, BT_PAD_A | BT_PAD_B, "pad held steady") != 0) return 1;
    if (expect_u32(pad.prev, BT_PAD_A | BT_PAD_B, "pad prev steady") != 0) return 1;
    if (expect_u32(pad.pressed, 0u, "pad pressed none while held") != 0) return 1;
    if (expect_u32(pad.released, 0u, "pad released none while held") != 0) return 1;

    /* Frame 3: release B only → pressed=0, released=B, held=A. */
    bt_pad_update(&pad, BT_PAD_A);
    if (expect_u32(pad.held, BT_PAD_A, "pad held A after partial release") != 0) return 1;
    if (expect_u32(pad.prev, BT_PAD_A | BT_PAD_B, "pad prev before partial") != 0) return 1;
    if (expect_u32(pad.pressed, 0u, "pad pressed none on release") != 0) return 1;
    if (expect_u32(pad.released, BT_PAD_B, "pad released B only") != 0) return 1;

    /* Frame 4: press C while A held → pressed=C only. */
    bt_pad_update(&pad, BT_PAD_A | BT_PAD_C);
    if (expect_u32(pad.held, BT_PAD_A | BT_PAD_C, "pad held A|C") != 0) return 1;
    if (expect_u32(pad.pressed, BT_PAD_C, "pad pressed C rising") != 0) return 1;
    if (expect_u32(pad.released, 0u, "pad released none with C") != 0) return 1;

    /* Frame 5: release all → released=A|C. */
    bt_pad_update(&pad, 0u);
    if (expect_u32(pad.held, 0u, "pad held empty") != 0) return 1;
    if (expect_u32(pad.pressed, 0u, "pad pressed none on full release") != 0) return 1;
    if (expect_u32(pad.released, BT_PAD_A | BT_PAD_C, "pad released A|C") != 0) return 1;

    /* Reset clears again. */
    pad.held = 1u;
    pad.prev = 2u;
    pad.pressed = 3u;
    pad.released = 4u;
    bt_pad_reset(&pad);
    if (pad.held != 0u || pad.prev != 0u || pad.pressed != 0u || pad.released != 0u) {
        return fail("pad_reset second clear");
    }

    /* NULL-safe. */
    bt_pad_reset(NULL);
    bt_pad_update(NULL, BT_PAD_START);
    return 0;
}

static int test_map_hid(void) {
    /* Vendor/product profile selection */
    if (bt_host_input_hid_profile(0x054Cu, 0x0CE6u) != BT_HID_PROFILE_SONY) {
        return fail("hid profile DualSense");
    }
    if (bt_host_input_hid_profile(0x054Cu, 0x09CCu) != BT_HID_PROFILE_SONY) {
        return fail("hid profile DualShock4");
    }
    if (bt_host_input_hid_profile(0x057Eu, 0x2009u) != BT_HID_PROFILE_NINTENDO) {
        return fail("hid profile Switch Pro");
    }
    if (bt_host_input_hid_profile(0x2DC8u, 0x6001u) != BT_HID_PROFILE_GENERIC) {
        return fail("hid profile generic 8BitDo");
    }

    /* Sony DualSense/DS4: Cross (bit 1)->B, Square (bit 0)->A, Circle (bit 2)->C,
       Triangle (bit 3)->Y, Options (bit 9)->START, Share (bit 8)->Z, L1/R1, L2/R2 */
    if (expect_u32(bt_host_input_map_hid(BT_HID_PROFILE_SONY, (1u << 1) | (1u << 9),
                                         8, 0, 7, 128, 0, 255, 128, 0, 255, 0u, 0u),
                   BT_PAD_B | BT_PAD_START, "sony Cross+Options") != 0) return 1;
    if (expect_u32(bt_host_input_map_hid(BT_HID_PROFILE_SONY, (1u << 0) | (1u << 2) | (1u << 3) | (1u << 8),
                                         8, 0, 7, 128, 0, 255, 128, 0, 255, 200u, 200u),
                   BT_PAD_A | BT_PAD_C | BT_PAD_Y | BT_PAD_Z | BT_PAD_L | BT_PAD_R,
                   "sony Square+Circle+Tri+Share+triggers") != 0) return 1;
    if (expect_u32(bt_host_input_map_hid(BT_HID_PROFILE_SONY, (1u << 4) | (1u << 5) | (1u << 10),
                                         8, 0, 7, 128, 0, 255, 128, 0, 255, 0u, 0u),
                   BT_PAD_L | BT_PAD_R | BT_PAD_Z,
                   "sony L1+R1+L3(Z)") != 0) return 1;

    /* Nintendo Switch Pro: B(bit 0)->B, A(bit 1)->C, Y(bit 2)->A, X(bit 3)->Y,
       -/L3(bit 8/10)->Z, +(bit 9)->START */
    if (expect_u32(bt_host_input_map_hid(BT_HID_PROFILE_NINTENDO, (1u << 0) | (1u << 2) | (1u << 9),
                                         8, 0, 7, 32768, 0, 65535, 32768, 0, 65535, 0u, 0u),
                   BT_PAD_B | BT_PAD_A | BT_PAD_START, "nintendo B+Y+Plus") != 0) return 1;
    if (expect_u32(bt_host_input_map_hid(BT_HID_PROFILE_NINTENDO, (1u << 1) | (1u << 3) | (1u << 8),
                                         8, 0, 7, 32768, 0, 65535, 32768, 0, 65535, 0u, 0u),
                   BT_PAD_C | BT_PAD_Y | BT_PAD_Z, "nintendo A+X+Minus") != 0) return 1;
    if (expect_u32(bt_host_input_map_hid(BT_HID_PROFILE_NINTENDO, (1u << 6) | (1u << 7) | (1u << 10),
                                         8, 0, 7, 32768, 0, 65535, 32768, 0, 65535, 0u, 0u),
                   BT_PAD_L | BT_PAD_R | BT_PAD_Z, "nintendo ZL+ZR+L3(Z)") != 0) return 1;

    /* Generic HID: L/R/Z/Start */
    if (expect_u32(bt_host_input_map_hid(BT_HID_PROFILE_GENERIC, (1u << 4) | (1u << 5) | (1u << 8),
                                         8, 0, 7, 128, 0, 255, 128, 0, 255, 0u, 0u),
                   BT_PAD_L | BT_PAD_R | BT_PAD_Z, "generic L+R+Z") != 0) return 1;

    /* Hat switch 0..7 + neutral 8 */
    static const struct { int32_t hat; uint32_t want; } hats07[] = {
        { 0, BT_PAD_UP },
        { 1, BT_PAD_UP | BT_PAD_RIGHT },
        { 2, BT_PAD_RIGHT },
        { 3, BT_PAD_DOWN | BT_PAD_RIGHT },
        { 4, BT_PAD_DOWN },
        { 5, BT_PAD_DOWN | BT_PAD_LEFT },
        { 6, BT_PAD_LEFT },
        { 7, BT_PAD_UP | BT_PAD_LEFT },
        { 8, 0u },
        { -1, 0u },
    };
    for (size_t i = 0; i < sizeof(hats07) / sizeof(hats07[0]); ++i) {
        if (expect_u32(bt_host_input_map_hid(BT_HID_PROFILE_GENERIC, 0u,
                                             hats07[i].hat, 0, 7,
                                             128, 0, 255, 128, 0, 255, 0u, 0u),
                       hats07[i].want, "hid hat 0..7") != 0) return 1;
    }

    /* Hat switch 1..8 (1-based) + neutral 0 */
    if (expect_u32(bt_host_input_map_hid(BT_HID_PROFILE_GENERIC, 0u,
                                         1, 1, 8, 128, 0, 255, 128, 0, 255, 0u, 0u),
                   BT_PAD_UP, "hid hat 1..8 up") != 0) return 1;
    if (expect_u32(bt_host_input_map_hid(BT_HID_PROFILE_GENERIC, 0u,
                                         0, 1, 8, 128, 0, 255, 128, 0, 255, 0u, 0u),
                   0u, "hid hat 1..8 neutral") != 0) return 1;

    /* Axis deadzone on 0..255 and signed -32768..32767 */
    if (expect_u32(bt_host_input_map_hid(BT_HID_PROFILE_GENERIC, 0u,
                                         8, 0, 7, 140, 0, 255, 115, 0, 255, 0u, 0u),
                   0u, "hid axis deadzone 0..255") != 0) return 1;
    if (expect_u32(bt_host_input_map_hid(BT_HID_PROFILE_GENERIC, 0u,
                                         8, 0, 7, 10, 0, 255, 245, 0, 255, 0u, 0u),
                   BT_PAD_LEFT | BT_PAD_DOWN, "hid axis extremes 0..255") != 0) return 1;
    if (expect_u32(bt_host_input_map_hid(BT_HID_PROFILE_GENERIC, 0u,
                                         8, 0, 7, 25000, -32768, 32767, -25000, -32768, 32767, 0u, 0u),
                   BT_PAD_RIGHT | BT_PAD_UP, "hid axis signed") != 0) return 1;

    /* Degenerate axis + NULL lifecycle safety */
    if (expect_u32(bt_host_input_map_hid(BT_HID_PROFILE_GENERIC, 0u,
                                         0, 0, 0, 0, 100, 100, 0, 100, 100, 0u, 0u),
                   0u, "hid degenerate") != 0) return 1;
    bt_host_input_init(NULL);
    if (bt_host_input_process_wm_input(NULL) != 0) return fail("process_wm_input(NULL)");
    bt_host_input_refresh_devices();
    bt_host_input_shutdown();
    return 0;
}

int main(void) {
    if (test_key_button() != 0) return 1;
    if (test_map_xinput() != 0) return 1;
    if (test_map_winmm() != 0) return 1;
    if (test_pad_edges() != 0) return 1;
    if (test_map_hid() != 0) return 1;

    printf("test_host_input: PASS (key maps, xinput bits/triggers/stick, "
           "winmm axes/POV/buttons, hid profiles/hat/axes, pad edge machine)\n");
    return 0;
}
