#include "sharkapi.h"

include_image("pc/filemanager.png");

plugin_info_t desktop_tool_plugin_info = {
    .version = SHARKAPI_VERSION,
    .name = "desktop_tool",
    .author = "SharkOS",
    .description = "Desktop API demo: window list, active window, screenshots, input devices and embedded images.",
    .major = 1,
    .minor = 0
};

static void print_window(const sharkapi_window_t* w) {
    sharkapi_printf("  [%d] %s  %dx%d at (%d,%d) client %dx%d state=%d%s\n",
                    w->index, w->title, w->width, w->height, w->x, w->y,
                    w->client_width, w->client_height, (int)w->state,
                    w->focused ? " ACTIVE" : "");
}

int desktop_tool_init(void) {
    return 0;
}

void desktop_tool_cleanup(void) {
}

int desktop_tool_command(int argc, char** argv) {
    const char* sub = (argc > 1) ? argv[1] : "help";

    if (sharkapi_strcmp(sub, "windows") == 0 || sharkapi_strcmp(sub, "win") == 0) {
        int count = sharkapi_de_window_count();
        if (count < 0) {
            sharkapi_println("Desktop is not active.");
            return 1;
        }
        sharkapi_printf("Windows: %d\n", count);
        for (int i = 0; i < count; i++) {
            sharkapi_window_t w;
            if (sharkapi_de_get_window(i, &w) == 0) print_window(&w);
        }
        sharkapi_window_t active;
        if (sharkapi_de_get_active_window(&active) == 0) {
            sharkapi_print("Active window: ");
            print_window(&active);
        } else {
            sharkapi_println("No active window.");
        }
        return 0;
    }

    if (sharkapi_strcmp(sub, "shot") == 0 || sharkapi_strcmp(sub, "screenshot") == 0) {
        const char* path = (argc > 2 && argc < 4) ? argv[2] : "/User/screenshot.bmp";
        int index = -1;
        if (argc > 3 && sharkapi_strcmp(argv[2], "all") == 0) path = argv[3];
        else index = sharkapi_de_active_window_index();
        if (index < 0 && argc > 2 && sharkapi_strcmp(argv[2], "all") != 0) {
            sharkapi_println("No active window; use 'desktop_tool shot all <path>'.");
            return 1;
        }
        int bytes = sharkapi_screenshot(index, path);
        if (bytes < 0) {
            sharkapi_printf("Screenshot failed: %d\n", bytes);
            return 1;
        }
        sharkapi_printf("Saved %d bytes to %s\n", bytes, path);
        return 0;
    }

    if (sharkapi_strcmp(sub, "input") == 0) {
        sharkapi_input_device_t devices[8];
        int n = sharkapi_input_list(devices, 8);
        sharkapi_printf("Input devices: %d\n", n);
        for (int i = 0; i < n; i++) {
            sharkapi_printf("  [%d] %s (%s) %s\n", (int)devices[i].id, devices[i].name,
                            devices[i].description,
                            devices[i].present ? "present" : "absent");
        }
        sharkapi_mouse_state_t mouse;
        if (sharkapi_input_mouse(&mouse) == 0) {
            sharkapi_printf("Mouse: x=%d y=%d dx=%d dy=%d wheel=%d buttons=%d\n",
                            mouse.x, mouse.y, mouse.dx, mouse.dy, mouse.wheel,
                            (int)mouse.buttons);
        }
        sharkapi_keyboard_state_t kb;
        if (sharkapi_input_keyboard(&kb) == 0) {
            sharkapi_printf("Keyboard: shift=%d ctrl=%d scancode=%d key=%d\n",
                            (int)kb.shift, (int)kb.ctrl,
                            (int)kb.scancode, (int)kb.key);
        }
        return 0;
    }

    if (sharkapi_strcmp(sub, "image") == 0) {
        sharkapi_printf("Embedded images: %d\n", sharkapi_image_count());
        sharkapi_image_t img;
        if (sharkapi_image_get("filemanager.png", &img) != 0) {
            sharkapi_println("Embedded image not found.");
            return 1;
        }
        sharkapi_printf("Drawing %s (%dx%d) at (20,20)\n", img.name, img.width, img.height);
        return sharkapi_image_draw(img.name, 20, 20) == 0 ? 0 : 1;
    }

    sharkapi_println("Usage: desktop_tool windows | shot [all] [path] | input | image");
    return 0;
}

plugin_info_t* desktop_tool_plugin_get_info(void) {
    return &desktop_tool_plugin_info;
}
