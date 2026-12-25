# Plugins and SharkAPI 2.0

SharkOS plugins are freestanding C objects linked into the kernel at build
time or dropped into `/System/Plugins/*.plg` for auto-detection. They run in
Ring 0 in the kernel's address space: only load or run code you trust.

## Build and lifecycle

The Makefile compiles each `plugins/<name>/` source with `-Iinclude` and
links built-in wrappers into `sharkos.bin`; standalone `.plg` objects are
copied into the ISO's `/System/Plugins/`. `plugin_manager_init()` scans
`/System/Plugins` for `.plg` files and registers them as auto-detected
plugins (`loaded = 0`). `plugin_register_builtin()` registers built-in
plugins (`loaded = 1`). `spkg list`, `spkg install <name>`,
`spkg uninstall <name>` and `spkg info <name>` act on this registry.

A plugin exports a `plugin_info_t` descriptor and, for built-ins, an init,
cleanup and command entry point:

```c
#include "sharkapi.h"

plugin_info_t my_plugin_info = {
    .version = SHARKAPI_VERSION,
    .name = "myplugin",
    .author = "You",
    .description = "Example plugin",
    .major = 1, .minor = 0
};

int myplugin_init(void) { return 0; }
void myplugin_cleanup(void) {}
int myplugin_command(int argc, char** argv) {
    sharkapi_println("hello from a plugin");
    return 0;
}
plugin_info_t* myplugin_get_info(void) { return &myplugin_info; }
```

`sharkapi_printf` supports `%s`, `%d`, `%i`, `%c` and `%%`.

## Embedding images with `include_image(path)`

Call `include_image("path/to/image.png")` (or `INCLUDE_IMAGE(...)`) in a
plugin C source, at file scope or inside a function. The macro compiles to
nothing; `tools/pack_images.py` scans the plugin sources during `make`,
decodes the image to 32-bit ARGB (framebuffer byte order) and generates
`build/embedded_images.c`, which is linked into the kernel. PNG decoding is
built into the tool using only the standard library; Pillow enables JPEG,
GIF, WebP and BMP as well.

Paths are resolved relative to the repository root first, then relative to
the plugin source file. The registry name is the string passed to
`include_image`, and lookup also accepts its basename. Maximum size is
1024x1024 pixels per image.

You can also embed images directly from the Makefile:

```sh
make EMBED_IMAGES="assets/photo.png pc/pong.png"
make embedded-images
```

Or add files to `EMBED_IMAGES ?=` in the Makefile. Any image passed to
`EMBED_IMAGES` appears in the same registry.

Runtime image API:

```c
int sharkapi_image_count(void);
int sharkapi_image_name(int index, char* out, int max_len);
int sharkapi_image_get(const char* name, sharkapi_image_t* out);
int sharkapi_image_draw(const char* name, int x, int y);
```

`sharkapi_image_t` contains `name[64]`, `width`, `height` and
`const uint32_t* pixels` (ARGB32, row-major). `image_get` and `image_draw`
return 0 on success, -1 if the image is not found.

## Desktop environment (DE) API

Available when `sharkapi_de_available()` returns 1 (desktop mode active).
All index-based calls return -1 when the desktop is inactive or the index is
out of range; 0 on success for state-changing calls.

```c
typedef struct {
    int index;
    char title[64];
    uint32_t type;
    uint32_t state;
    int visible;
    int focused;
    int x, y, width, height;
    int client_x, client_y, client_width, client_height;
    int z_order;
} sharkapi_window_t;

int sharkapi_de_available(void);
int sharkapi_de_window_count(void);
int sharkapi_de_get_window(int index, sharkapi_window_t* out);
int sharkapi_de_get_active_window(sharkapi_window_t* out);
int sharkapi_de_active_window_index(void);
int sharkapi_de_find_window(const char* title);
int sharkapi_de_focus_window(int index);
int sharkapi_de_close_window(int index);
int sharkapi_de_minimize_window(int index);
int sharkapi_de_maximize_window(int index);
int sharkapi_de_restore_window(int index);
int sharkapi_de_move_window(int index, int x, int y);
int sharkapi_de_resize_window(int index, int w, int h);
```

`sharkapi_de_get_active_window()` fills the currently focused, visible,
non-minimized window and returns 0, or -1 if no window is active. Window
states are `SHARKAPI_WINDOW_STATE_NORMAL`, `_MINIMIZED`, `_MAXIMIZED` and
`_CLOSING`. `sharkapi_de_find_window()` matches titles case-insensitively.

## Framebuffer and screenshot API

Capture raw ARGB32 pixels from the compositor's framebuffer (`lfbptr`, with
runtime pitch), either for a specific window or for the whole desktop.
Window rectangles are clipped to the screen bounds.

```c
int sharkapi_window_framebuffer_size(int index, int* width, int* height);
int sharkapi_window_framebuffer(int index, uint32_t* pixels, int max_pixels);
int sharkapi_screenshot_pixels(uint32_t* pixels, int max_pixels);
int sharkapi_screenshot(int window_index, const char* path);
```

Pass `index >= 0` for a specific window (its full frame, including title
bar and borders) or `-1` for the whole screen. `image_get()`-style lookup
uses window indices from the DE API; `sharkapi_de_active_window_index()` is
the usual way to get one. `sharkapi_window_framebuffer()` returns the number
of pixels written, or a negative error (-1 inactive, -2 bad index, -3 hidden
window, -4 buffer too small). `sharkapi_screenshot()` writes a 32-bit BMP
file at `path` (creating the file if needed) and returns its byte count or a
negative error.

## Input devices API

```c
#define SHARKAPI_INPUT_KEYBOARD 1u
#define SHARKAPI_INPUT_MOUSE    2u
#define SHARKAPI_INPUT_SERIAL   3u

typedef struct {
    uint32_t id, type, present;
    char name[48];
    char description[96];
} sharkapi_input_device_t;

typedef struct {
    uint32_t present;
    int x, y, dx, dy, wheel;
    uint8_t buttons;
} sharkapi_mouse_state_t;

typedef struct {
    uint32_t present;
    uint8_t shift, ctrl, alt, extended, scancode, key;
} sharkapi_keyboard_state_t;

int sharkapi_input_count(void);
int sharkapi_input_list(sharkapi_input_device_t* out, int max);
int sharkapi_input_get(uint32_t type, uint32_t index, sharkapi_input_device_t* out);
int sharkapi_input_mouse(sharkapi_mouse_state_t* out);
int sharkapi_input_keyboard(sharkapi_keyboard_state_t* out);
int sharkapi_input_serial_ready(void);
int sharkapi_input_serial_getchar(void);
void sharkapi_register_mouse_handler(mouse_callback_t callback);
void sharkapi_unregister_mouse_handler(void);
```

The device list reports the PS/2 keyboard, PS/2 mouse and serial console
with their real detection status. Mouse `buttons` uses bit 0 = left, 1 =
right, 2 = middle. Keyboard `scancode` and `key` hold the most recent
scancode and mapped character; `alt` is always 0 because there is no Alt
modifier tracking in the PS/2 driver. Key callbacks registered with
`sharkapi_register_key_handler()` receive `(char key, uint8_t scancode)`;
mouse callbacks registered with `sharkapi_register_mouse_handler()` receive
`(int x, int y, int buttons, int wheel)`.

## Complete example

`plugins/desktop_tool/desktop_tool.c` is a working plugin that uses all of
the above:

```c
#include "sharkapi.h"

include_image("pc/filemanager.png");

int desktop_tool_command(int argc, char** argv) {
    sharkapi_window_t active;
    if (sharkapi_de_get_active_window(&active) == 0) {
        sharkapi_screenshot(active.index, "/User/shot.bmp");
    }
    sharkapi_input_device_t devs[8];
    int n = sharkapi_input_list(devs, 8);
    sharkapi_printf("Input devices: %d\n", n);
    return sharkapi_image_draw("filemanager.png", 20, 20);
}
```

Run it from a desktop terminal:

```text
desktop_tool windows
desktop_tool shot
desktop_tool shot all /User/desktop.bmp
desktop_tool input
desktop_tool image
```

## Other SharkAPI groups

Console (`print`, `println`, `printf`, `putchar`, `clear_screen`), memory
(`malloc`, `free`, `realloc`, `calloc`), strings (`strlen`, `strcpy`,
`strcat`, `strcmp`, `strdup`), files (`fopen`, `fclose`, `fread`, `fwrite`,
`fseek`, `ftell`, `list_directory`, `mkdir`, `rmdir`, `file_exists`,
`file_size`, `free_file_list`), graphics (`draw_pixel`, `draw_rect`,
`draw_line`, `draw_text`, `get_screen_size`), timing (`get_ticks`,
`delay_ms`, `sleep_ms`, `yield`), tasks (`create_task`, `kill_task`,
`get_current_task_id`) and audio (`audio_play`, `audio_play_wav`, `audio_stop`,
`audio_stop_all`, `audio_set_volume`, `audio_set_master`, `audio_available`,
`audio_backend`, `beep`) remain available as before.

Every DE, framebuffer/screenshot, input-device and image call is recorded in
the kernel call history (`/System/kernel_calls`), and shell commands are
recorded in `/System/syslog`. See [SYSTEM-FILES.md](SYSTEM-FILES.md).
