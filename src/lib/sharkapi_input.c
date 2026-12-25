#include "kernel.h"
#include "sharkapi.h"
#include "sysinfo.h"

extern bool keyboard_device_present(void);
extern void keyboard_last_event(uint8_t* scancode, uint8_t* key);
extern bool mouse_device_present(void);

static mouse_callback_t g_mouse_handler = NULL;

void sharkapi_register_mouse_handler(mouse_callback_t callback) {
    g_mouse_handler = callback;
}

void sharkapi_unregister_mouse_handler(void) {
    g_mouse_handler = NULL;
}

void sharkapi_dispatch_mouse_event(int x, int y, int buttons, int wheel) {
    if (g_mouse_handler) g_mouse_handler(x, y, buttons, wheel);
}

static void fill_device(uint32_t id, uint32_t type, uint32_t present,
                        const char* name, const char* desc,
                        sharkapi_input_device_t* out) {
    memset(out, 0, sizeof(*out));
    out->id = id;
    out->type = type;
    out->present = present ? 1u : 0u;
    int i = 0;
    for (; i < 47 && name[i]; i++) out->name[i] = name[i];
    out->name[i] = 0;
    i = 0;
    for (; i < 95 && desc[i]; i++) out->description[i] = desc[i];
    out->description[i] = 0;
}

int sharkapi_input_count(void) {
    return 3;
}

int sharkapi_input_list(sharkapi_input_device_t* out, int max) {
    if (!out || max <= 0) return -1;
    int n = 0;
    if (n < max) {
        fill_device(0, SHARKAPI_INPUT_KEYBOARD, keyboard_device_present(),
                    "ps2keyboard", "PS/2 keyboard (port 0x60)", &out[n++]);
    }
    if (n < max) {
        fill_device(1, SHARKAPI_INPUT_MOUSE, mouse_device_present(),
                    "ps2mouse", "PS/2 mouse (wheel optional)", &out[n++]);
    }
    if (n < max) {
        fill_device(2, SHARKAPI_INPUT_SERIAL, 1,
                    "serial0", "Serial console (COM1)", &out[n++]);
    }
    syscall_record("input_list", "devices");
    return n;
}

int sharkapi_input_get(uint32_t type, uint32_t index, sharkapi_input_device_t* out) {
    sharkapi_input_device_t list[3];
    int n = sharkapi_input_list(list, 3);
    for (int i = 0; i < n; i++) {
        if (list[i].type == type && list[i].id == index) {
            *out = list[i];
            syscall_record("input_get", out->name);
            return 0;
        }
    }
    return -1;
}

int sharkapi_input_mouse(sharkapi_mouse_state_t* out) {
    if (!out) return -1;
    memset(out, 0, sizeof(*out));
    out->present = mouse_device_present() ? 1u : 0u;
    out->x = mouse_state.x;
    out->y = mouse_state.y;
    out->dx = mouse_state.dx;
    out->dy = mouse_state.dy;
    out->wheel = mouse_state.wheel;
    out->buttons = mouse_state.buttons;
    syscall_record("input_mouse", "state");
    return 0;
}

int sharkapi_input_keyboard(sharkapi_keyboard_state_t* out) {
    if (!out) return -1;
    memset(out, 0, sizeof(*out));
    out->present = keyboard_device_present() ? 1u : 0u;
    out->shift = shift_pressed ? 1u : 0u;
    out->ctrl = ctrl_pressed ? 1u : 0u;
    keyboard_last_event(&out->scancode, &out->key);
    syscall_record("input_keyboard", "state");
    return 0;
}

int sharkapi_input_serial_ready(void) {
    return serial_input_ready();
}

int sharkapi_input_serial_getchar(void) {
    return serial_getchar_nonblocking();
}
