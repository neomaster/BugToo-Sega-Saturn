#include "core/saturn_pad.h"
#include "platform/host_input.h"

#include <stdio.h>

static int fail(const char *msg) {
    fprintf(stderr, "test_host_input: FAIL (%s)\n", msg);
    return 1;
}

static int expect_eq_u32(const char *label, uint32_t got, uint32_t want) {
    if (got != want) {
        fprintf(stderr, "test_host_input: FAIL (%s: got=0x%08X want=0x%08X)\n",
                label, (unsigned)got, (unsigned)want);
        return 1;
    }
    return 0;
}

static int test_key_button(void) {
    static const struct {
        unsigned vk;
        uint32_t want;
    } cases[] = {
        { 0x25u, BT_PAD_LEFT },
        { 0x26u, BT_PAD_UP },
        { 0x27u, BT_PAD_RIGHT },
        { 0x28u, BT_PAD_DOWN },
        { (unsigned)'W', BT_PAD_UP },
        { (unsigned)'A', BT_PAD_LEFT },
        { (unsigned)'S', BT_PAD_DOWN },
        { (unsigned)'D', BT_PAD_RIGHT },
        { (unsigned)'Z', BT_PAD_A },
        { (unsigned)'X', BT_PAD_B },
        { 0x20u, BT_PAD_B },
        { (unsigned)'C', BT_PAD_C },
        { 0x0Du, BT_PAD_START },
        { (unsigned)'V', BT_PAD_X },
        { (unsigned)'B', BT_PAD_Y },
        { (unsigned)'N', BT_PAD_Z },
        { (unsigned)'Q', BT_PAD_L },
        { (unsigned)'E', BT_PAD_R },
        { 0u, 0u },
        { (unsigned)'P', 0u },
        { 0x1Bu, 0u },
    };
    for (unsigned i = 0; i < (unsigned)(sizeof(cases) / sizeof(cases[0])); ++i) {
        uint32_t got = bt_host_input_key_button(cases[i].vk);
        if (got != cases[i].want) {
            fprintf(stderr,
                    "test_host_input: FAIL (key_button vk=0x%X: got=0x%08X want=0x%08X)\n",
                    cases[i].vk, (unsigned)got, (unsigned)cases[i].want);
            return 1;
        }
    }
    return 0;
}

static int test_map_xinput(void) {
    static const struct {
        uint16_t buttons;
        uint32_t want;
        const char *label;
    } bits[] = {
        { 0x0001u, BT_PAD_UP, "xinput DPAD_UP" },
        { 0x0002u, BT_PAD_DOWN, "xinput DPAD_DOWN" },
        { 0x0004u, BT_PAD_LEFT, "xinput DPAD_LEFT" },
        { 0x0008u, BT_PAD_RIGHT, "xinput DPAD_RIGHT" },
        { 0x0010u, BT_PAD_START, "xinput START" },
        { 0x0100u, BT_PAD_L, "xinput LB" },
        { 0x0200u, BT_PAD_R, "xinput RB" },
        { 0x1000u, BT_PAD_B, "xinput A->B" },
        { 0x2000u, BT_PAD_C, "xinput B->C" },
        { 0x4000u, BT_PAD_A, "xinput X->A" },
        { 0x8000u, BT_PAD_Y, "xinput Y" },
    };
    for (unsigned i = 0; i < (unsigned)(sizeof(bits) / sizeof(bits[0])); ++i) {
        uint32_t got = bt_host_input_map_xinput(bits[i].buttons, 0u, 0u, 0, 0);
        if (expect_eq_u32(bits[i].label, got, bits[i].want) != 0) return 1;
    }

    if (expect_eq_u32("xinput lt=64 off",
                      bt_host_input_map_xinput(0u, 64u, 0u, 0, 0), 0u) != 0)
        return 1;
    if (expect_eq_u32("xinput lt=65 L",
                      bt_host_input_map_xinput(0u, 65u, 0u, 0, 0), BT_PAD_L) != 0)
        return 1;
    if (expect_eq_u32("xinput rt=64 off",
                      bt_host_input_map_xinput(0u, 0u, 64u, 0, 0), 0u) != 0)
        return 1;
    if (expect_eq_u32("xinput rt=65 R",
                      bt_host_input_map_xinput(0u, 0u, 65u, 0, 0), BT_PAD_R) != 0)
        return 1;

    if (expect_eq_u32("xinput ly=+12000 dead",
                      bt_host_input_map_xinput(0u, 0u, 0u, 0, 12000), 0u) != 0)
        return 1;
    if (expect_eq_u32("xinput ly=-12000 dead",
                      bt_host_input_map_xinput(0u, 0u, 0u, 0, -12000), 0u) != 0)
        return 1;
    if (expect_eq_u32("xinput lx=+12000 dead",
                      bt_host_input_map_xinput(0u, 0u, 0u, 12000, 0), 0u) != 0)
        return 1;
    if (expect_eq_u32("xinput lx=-12000 dead",
                      bt_host_input_map_xinput(0u, 0u, 0u, -12000, 0), 0u) != 0)
        return 1;

    if (expect_eq_u32("xinput ly=+12001 UP",
                      bt_host_input_map_xinput(0u, 0u, 0u, 0, 12001), BT_PAD_UP) != 0)
        return 1;
    if (expect_eq_u32("xinput ly=-12001 DOWN",
                      bt_host_input_map_xinput(0u, 0u, 0u, 0, -12001), BT_PAD_DOWN) != 0)
        return 1;
    if (expect_eq_u32("xinput lx=+12001 RIGHT",
                      bt_host_input_map_xinput(0u, 0u, 0u, 12001, 0), BT_PAD_RIGHT) != 0)
        return 1;
    if (expect_eq_u32("xinput lx=-12001 LEFT",
                      bt_host_input_map_xinput(0u, 0u, 0u, -12001, 0), BT_PAD_LEFT) != 0)
        return 1;

    return 0;
}

static int test_map_winmm(void) {
    const uint32_t xmin = 0u;
    const uint32_t xmax = 65535u;
    const uint32_t ymin = 0u;
    const uint32_t ymax = 65535u;
    const uint32_t xspan = xmax - xmin;
    const uint32_t yspan = ymax - ymin;
    const uint32_t x_left = xmin + xspan / 3u - 1u;
    const uint32_t x_center = xmin + xspan / 2u;
    const uint32_t x_right = xmax - xspan / 3u + 1u;
    const uint32_t y_up = ymin + yspan / 3u - 1u;
    const uint32_t y_center = ymin + yspan / 2u;
    const uint32_t y_down = ymax - yspan / 3u + 1u;

    if (expect_eq_u32("winmm axis X left third",
                      bt_host_input_map_winmm(0u, 0xFFFFu, x_left, xmin, xmax,
                                              y_center, ymin, ymax),
                      BT_PAD_LEFT) != 0)
        return 1;
    if (expect_eq_u32("winmm axis X center dead",
                      bt_host_input_map_winmm(0u, 0xFFFFu, x_center, xmin, xmax,
                                              y_center, ymin, ymax),
                      0u) != 0)
        return 1;
    if (expect_eq_u32("winmm axis X right third",
                      bt_host_input_map_winmm(0u, 0xFFFFu, x_right, xmin, xmax,
                                              y_center, ymin, ymax),
                      BT_PAD_RIGHT) != 0)
        return 1;
    if (expect_eq_u32("winmm axis Y up third",
                      bt_host_input_map_winmm(0u, 0xFFFFu, x_center, xmin, xmax,
                                              y_up, ymin, ymax),
                      BT_PAD_UP) != 0)
        return 1;
    if (expect_eq_u32("winmm axis Y down third",
                      bt_host_input_map_winmm(0u, 0xFFFFu, x_center, xmin, xmax,
                                              y_down, ymin, ymax),
                      BT_PAD_DOWN) != 0)
        return 1;

    if (expect_eq_u32("winmm degenerate X range",
                      bt_host_input_map_winmm(0u, 0xFFFFu, 0u, 100u, 100u,
                                              y_center, ymin, ymax),
                      0u) != 0)
        return 1;
    if (expect_eq_u32("winmm degenerate Y range",
                      bt_host_input_map_winmm(0u, 0xFFFFu, x_center, xmin, xmax,
                                              0u, 200u, 100u),
                      0u) != 0)
        return 1;
    if (expect_eq_u32("winmm degenerate both ranges",
                      bt_host_input_map_winmm(0u, 0xFFFFu, 50u, 10u, 5u,
                                              50u, 10u, 5u),
                      0u) != 0)
        return 1;

    if (expect_eq_u32("winmm POV centered FFFF",
                      bt_host_input_map_winmm(0u, 0xFFFFu, x_center, xmin, xmax,
                                              y_center, ymin, ymax),
                      0u) != 0)
        return 1;
    if (expect_eq_u32("winmm POV centered 36000",
                      bt_host_input_map_winmm(0u, 36000u, x_center, xmin, xmax,
                                              y_center, ymin, ymax),
                      0u) != 0)
        return 1;

    static const struct {
        uint32_t pov;
        uint32_t want;
        const char *label;
    } povs[] = {
        { 0u, BT_PAD_UP, "winmm POV N" },
        { 9000u, BT_PAD_RIGHT, "winmm POV E" },
        { 18000u, BT_PAD_DOWN, "winmm POV S" },
        { 27000u, BT_PAD_LEFT, "winmm POV W" },
        { 4500u, BT_PAD_UP | BT_PAD_RIGHT, "winmm POV NE" },
        { 13500u, BT_PAD_RIGHT | BT_PAD_DOWN, "winmm POV SE" },
        { 22500u, BT_PAD_DOWN | BT_PAD_LEFT, "winmm POV SW" },
        { 31500u, BT_PAD_LEFT | BT_PAD_UP, "winmm POV NW" },
    };
    for (unsigned i = 0; i < (unsigned)(sizeof(povs) / sizeof(povs[0])); ++i) {
        uint32_t got = bt_host_input_map_winmm(0u, povs[i].pov, x_center, xmin, xmax,
                                               y_center, ymin, ymax);
        if (expect_eq_u32(povs[i].label, got, povs[i].want) != 0) return 1;
    }

    static const struct {
        uint32_t buttons;
        uint32_t want;
        const char *label;
    } btns[] = {
        { 0x01u, BT_PAD_A, "winmm btn A" },
        { 0x02u, BT_PAD_B, "winmm btn B" },
        { 0x04u, BT_PAD_C, "winmm btn C" },
        { 0x08u, BT_PAD_X, "winmm btn X" },
        { 0x10u, BT_PAD_L, "winmm btn L" },
        { 0x20u, BT_PAD_R, "winmm btn R" },
        { 0x80u, BT_PAD_START, "winmm btn START" },
    };
    for (unsigned i = 0; i < (unsigned)(sizeof(btns) / sizeof(btns[0])); ++i) {
        uint32_t got = bt_host_input_map_winmm(btns[i].buttons, 0xFFFFu, x_center,
                                               xmin, xmax, y_center, ymin, ymax);
        if (expect_eq_u32(btns[i].label, got, btns[i].want) != 0) return 1;
    }

    return 0;
}

static int test_pad_state_machine(void) {
    bt_saturn_pad pad;

    bt_pad_reset(&pad);
    if (pad.held != 0u || pad.prev != 0u || pad.pressed != 0u || pad.released != 0u)
        return fail("pad_reset did not zero all fields");

    bt_pad_update(&pad, BT_PAD_A);
    if (expect_eq_u32("frame1 held", pad.held, BT_PAD_A) != 0) return 1;
    if (expect_eq_u32("frame1 prev", pad.prev, 0u) != 0) return 1;
    if (expect_eq_u32("frame1 pressed", pad.pressed, BT_PAD_A) != 0) return 1;
    if (expect_eq_u32("frame1 released", pad.released, 0u) != 0) return 1;

    bt_pad_update(&pad, BT_PAD_A);
    if (expect_eq_u32("frame2 held", pad.held, BT_PAD_A) != 0) return 1;
    if (expect_eq_u32("frame2 prev", pad.prev, BT_PAD_A) != 0) return 1;
    if (expect_eq_u32("frame2 pressed (no rising)", pad.pressed, 0u) != 0) return 1;
    if (expect_eq_u32("frame2 released", pad.released, 0u) != 0) return 1;

    bt_pad_update(&pad, BT_PAD_A | BT_PAD_B | BT_PAD_START);
    if (expect_eq_u32("frame3 held multi", pad.held, BT_PAD_A | BT_PAD_B | BT_PAD_START) != 0)
        return 1;
    if (expect_eq_u32("frame3 prev", pad.prev, BT_PAD_A) != 0) return 1;
    if (expect_eq_u32("frame3 pressed rising B|START", pad.pressed, BT_PAD_B | BT_PAD_START) != 0)
        return 1;
    if (expect_eq_u32("frame3 released", pad.released, 0u) != 0) return 1;

    bt_pad_update(&pad, BT_PAD_A | BT_PAD_START);
    if (expect_eq_u32("frame4 held partial", pad.held, BT_PAD_A | BT_PAD_START) != 0)
        return 1;
    if (expect_eq_u32("frame4 prev", pad.prev, BT_PAD_A | BT_PAD_B | BT_PAD_START) != 0)
        return 1;
    if (expect_eq_u32("frame4 pressed", pad.pressed, 0u) != 0) return 1;
    if (expect_eq_u32("frame4 released B only", pad.released, BT_PAD_B) != 0) return 1;

    bt_pad_update(&pad, 0u);
    if (expect_eq_u32("frame5 held clear", pad.held, 0u) != 0) return 1;
    if (expect_eq_u32("frame5 prev", pad.prev, BT_PAD_A | BT_PAD_START) != 0) return 1;
    if (expect_eq_u32("frame5 pressed", pad.pressed, 0u) != 0) return 1;
    if (expect_eq_u32("frame5 released A|START", pad.released, BT_PAD_A | BT_PAD_START) != 0)
        return 1;

    pad.held = 0xFFFFFFFFu;
    pad.prev = 0xEEEEEEEEu;
    pad.pressed = 0xDDDDDDDDu;
    pad.released = 0xCCCCCCCCu;
    bt_pad_reset(&pad);
    if (pad.held != 0u || pad.prev != 0u || pad.pressed != 0u || pad.released != 0u)
        return fail("pad_reset after dirty state did not zero all fields");

    bt_pad_reset(NULL);
    bt_pad_update(NULL, BT_PAD_A);

    return 0;
}

int main(void) {
    if (test_key_button() != 0) return 1;
    if (test_map_xinput() != 0) return 1;
    if (test_map_winmm() != 0) return 1;
    if (test_pad_state_machine() != 0) return 1;

    printf("test_host_input: PASS (key_button + xinput + winmm + pad edges)\n");
    return 0;
}
