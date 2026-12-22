// input.c - GameMaker keyboard/gamepad queries on top of a per-frame button mask supplied by the front-end.
// Mask bit i = gamepad button (32769 + i): face1..4, shoulderl/r, shoulderlb/rb, select, start, stickl/r, padu/d/l/r.
#include "dw.h"

#define NF(name) static Value nf_##name(Frame *f, int argc, Value *a)
#define A(i) ((i) < argc ? v_num(a[i]) : 0.0)
#define UNUSED (void)f; (void)argc; (void)a

static uint32_t held = 0, pressed = 0, released = 0;
static real axis[4];

void input_set(uint32_t mask, real lh, real lv, real rh, real rv) {
    pressed = mask & ~held; released = ~mask & held; held = mask;
    axis[0] = lh; axis[1] = lv; axis[2] = rh; axis[3] = rv;
}

// virtual key -> button mask (keyboard fallbacks the game checks: space, A/Q, D)
static uint32_t key_mask(int vk) {
    switch (vk) {
    case 32: return 1u << 0;                  // vk_space -> face1
    case 'A': case 'Q': return 1u << 14;      // padl
    case 'D': return 1u << 15;                // padr
    case 13: return 1u << 9;                  // vk_enter -> start
    default: return 0;
    }
}
static uint32_t btn_mask(int b) { return (b >= 32769 && b <= 32784) ? 1u << (b - 32769) : 0; }

NF(gamepad_button_check) { UNUSED; return v_real(A(0) == 0 && (held & btn_mask((int)A(1))) != 0); }
NF(gamepad_button_check_pressed) { UNUSED; return v_real(A(0) == 0 && (pressed & btn_mask((int)A(1))) != 0); }
NF(gamepad_button_check_released) { UNUSED; return v_real(A(0) == 0 && (released & btn_mask((int)A(1))) != 0); }
NF(gamepad_axis_value) { UNUSED; int ax = (int)A(1) - 32785; return v_real(A(0) == 0 && ax >= 0 && ax < 4 ? axis[ax] : 0); }
NF(keyboard_check) { UNUSED; return v_real((held & key_mask((int)A(0))) != 0); }
NF(keyboard_check_pressed) { UNUSED; return v_real((pressed & key_mask((int)A(0))) != 0); }
NF(keyboard_check_released) { UNUSED; return v_real((released & key_mask((int)A(0))) != 0); }
NF(gamepad_is_connected) { UNUSED; return v_real(A(0) == 0); }
NF(gamepad_get_device_count) { UNUSED; return v_real(1); }

typedef struct { const char *name; NativeFn fn; } ITab;
static const ITab itab[] = {
    {"gamepad_button_check", nf_gamepad_button_check}, {"gamepad_button_check_pressed", nf_gamepad_button_check_pressed},
    {"gamepad_button_check_released", nf_gamepad_button_check_released}, {"gamepad_axis_value", nf_gamepad_axis_value},
    {"keyboard_check", nf_keyboard_check}, {"keyboard_check_pressed", nf_keyboard_check_pressed}, {"keyboard_check_released", nf_keyboard_check_released},
    {"gamepad_is_connected", nf_gamepad_is_connected}, {"gamepad_get_device_count", nf_gamepad_get_device_count}, {NULL, NULL}
};
NativeFn input_native_lookup(const char *name) {
    for (int i = 0; itab[i].name; i++) if (!strcmp(itab[i].name, name)) return itab[i].fn;
    return NULL;
}
