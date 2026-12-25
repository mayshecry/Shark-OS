#include "kernel.h"
#include "ata.h"
#include "desktop.h"
#include "sharkapi.h"
#include "plugin_manager.h"
#include "sysinfo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

#define TEST_W 64
#define TEST_H 32
#define TEST_STRIDE 64

uint32_t* lfbptr;
uint32_t* hw_lfbptr;
uint64_t screen_width = TEST_W;
uint64_t screen_height = TEST_H;
uint64_t screen_pitch = TEST_STRIDE * 4;
uint64_t total_system_memory = 128ull * 1024 * 1024;
uint32_t sys_cpu_percent = 7;
volatile uint32_t uptime_ticks = 1234;
kernel_mode_t current_kernel_mode = KERNEL_MODE_DESKTOP;
bool lite_mode = false;
bool shift_pressed = true;
bool ctrl_pressed = false;
mouse_state_t mouse_state = { .x = 12, .y = 9, .dx = 2, .dy = -1, .wheel = 1, .buttons = 3 };
struct fs_node node_pool[MAX_NODES];
int pool_index;
struct fs_node* root;
struct fs_node* current_dir;
uint32_t rtc_seconds, rtc_minutes, rtc_hours, rtc_day, rtc_month, rtc_year;

desktop_state_t desktop;
int desktop_mouse_x, desktop_mouse_y, desktop_drag_window, desktop_resize_window, desktop_resize_edge;
bool desktop_mouse_down;

void* kmalloc(size_t n) { return malloc(n); }
void kfree(void* p) { free(p); }
uint64_t pmm_free_memory_bytes(void) { return 64ull * 1024 * 1024; }
void get_cpu_model(char* b) { strcpy(b, "Test CPU Model"); }
int ata_drive_count(void) { return 1; }
const ata_drive_t* ata_drive_get(int idx) {
    static ata_drive_t d = { .present = true, .ahci = false, .model = "TEST DISK", .bytes = 1024ull * 1024 * 1024 };
    return idx == 0 ? &d : NULL;
}
static plugin_t test_plugins[] = {
    { .id = 0, .name = "python", .loaded = 1 },
    { .id = 1, .name = "desktop_tool", .loaded = 1 }
};
plugin_t* plugin_get_list(int* count) { *count = 2; return test_plugins; }
bool keyboard_device_present(void) { return true; }
bool mouse_device_present(void) { return true; }
void keyboard_last_event(uint8_t* sc, uint8_t* key) { if (sc) *sc = 0x1E; if (key) *key = 'a'; }
int serial_input_ready(void) { return 1; }
int serial_getchar_nonblocking(void) { return 'X'; }
int store_installed(void) { return 0; }
const char* store_status(void) { return "Live session (RAM only)"; }
int audio_available(void) { return 0; }
const char* audio_backend_name(void) { return "none"; }
int net_has_nic(void) { return 0; }
const char* net_dhcp_status(void) { return "inactive"; }
void draw_pixel(int x, int y, uint32_t color) { lfbptr[y * TEST_STRIDE + x] = color; }
void window_focus(int idx) { desktop.windows[idx].has_focus = true; }
void window_close(int idx) { desktop.windows[idx].visible = false; }
void window_minimize(int idx) { desktop.windows[idx].state = WINDOW_STATE_MINIMIZED; }
void window_maximize(int idx) { desktop.windows[idx].state = WINDOW_STATE_MAXIMIZED; }
void window_restore(int idx) { desktop.windows[idx].state = WINDOW_STATE_NORMAL; }
void window_move(int idx, int x, int y) { desktop.windows[idx].rect.x = x; desktop.windows[idx].rect.y = y; }
void window_resize(int idx, int w, int h) { desktop.windows[idx].rect.width = w; desktop.windows[idx].rect.height = h; }
void desktop_invalidate_rect(int x0, int y0, int x1, int y1) { (void)x0; (void)y0; (void)x1; (void)y1; }

static int mouse_cb_count;
static void mouse_cb(int x, int y, int buttons, int wheel) {
    (void)x; (void)y; (void)buttons; (void)wheel;
    mouse_cb_count++;
}

int main(void) {
    lfbptr = (uint32_t*)calloc(TEST_H * TEST_STRIDE, sizeof(uint32_t));
    assert(lfbptr);
    for (int y = 0; y < TEST_H; y++)
        for (int x = 0; x < TEST_W; x++)
            lfbptr[y * TEST_STRIDE + x] = 0xFF000000u | ((uint32_t)y << 8) | (uint32_t)x;

    fs_initialize();
    sysinfo_init();

    assert(sharkapi_image_count() == 1);
    sharkapi_image_t img;
    assert(sharkapi_image_get("filemanager.png", &img) == 0);
    assert(img.width == 64 && img.height == 64 && img.pixels);
    assert(sharkapi_image_draw("filemanager.png", 0, 0) == 0);

    desktop.initialized = true;
    desktop.window_count = 2;
    strcpy(desktop.windows[0].title, "Terminal");
    desktop.windows[0].type = WINDOW_TYPE_TERMINAL;
    desktop.windows[0].rect.x = 4;
    desktop.windows[0].rect.y = 3;
    desktop.windows[0].rect.width = 20;
    desktop.windows[0].rect.height = 10;
    desktop.windows[0].visible = true;
    strcpy(desktop.windows[1].title, "Settings");
    desktop.windows[1].type = WINDOW_TYPE_SETTINGS;
    desktop.windows[1].rect.x = 26;
    desktop.windows[1].rect.y = 4;
    desktop.windows[1].rect.width = 16;
    desktop.windows[1].rect.height = 12;
    desktop.windows[1].visible = true;
    desktop.windows[1].has_focus = true;

    assert(sharkapi_de_available() == 1);
    assert(sharkapi_de_window_count() == 2);
    assert(sharkapi_de_active_window_index() == 1);
    sharkapi_window_t active;
    assert(sharkapi_de_get_active_window(&active) == 0);
    assert(active.index == 1 && strcmp(active.title, "Settings") == 0);
    assert(sharkapi_de_find_window("terminal") == 0);
    assert(sharkapi_de_focus_window(0) == 0);
    assert(sharkapi_de_active_window_index() == 0);
    assert(sharkapi_de_move_window(0, 7, 8) == 0);
    assert(sharkapi_de_resize_window(0, 22, 11) == 0);
    assert(sharkapi_de_get_window(0, &active) == 0);
    assert(active.x == 7 && active.y == 8 && active.width == 22 && active.height == 11);

    int w = 0, h = 0;
    assert(sharkapi_window_framebuffer_size(0, &w, &h) == 0);
    assert(w == 22 && h == 11);
    uint32_t pix[22 * 11];
    assert(sharkapi_window_framebuffer(0, pix, 22 * 11) == 22 * 11);
    assert(pix[0] == lfbptr[8 * TEST_STRIDE + 7]);
    uint32_t full[TEST_W * TEST_H];
    assert(sharkapi_screenshot_pixels(full, TEST_W * TEST_H) == TEST_W * TEST_H);
    assert(full[TEST_W * TEST_H - 1] == lfbptr[(TEST_H - 1) * TEST_STRIDE + (TEST_W - 1)]);

    sharkapi_input_device_t devs[8];
    int n = sharkapi_input_list(devs, 8);
    assert(n == 3);
    assert(devs[0].type == SHARKAPI_INPUT_KEYBOARD && devs[0].present);
    assert(devs[1].type == SHARKAPI_INPUT_MOUSE && devs[1].present);
    sharkapi_mouse_state_t ms;
    assert(sharkapi_input_mouse(&ms) == 0);
    assert(ms.x == 12 && ms.buttons == 3);
    sharkapi_keyboard_state_t ks;
    assert(sharkapi_input_keyboard(&ks) == 0);
    assert(ks.shift == 1 && ks.key == 'a');
    assert(sharkapi_input_serial_ready() == 1);
    assert(sharkapi_input_serial_getchar() == 'X');
    sharkapi_register_mouse_handler(mouse_cb);
    sharkapi_dispatch_mouse_event(12, 9, 3, 1);
    assert(mouse_cb_count == 1);
    sharkapi_unregister_mouse_handler();
    sharkapi_dispatch_mouse_event(12, 9, 3, 1);
    assert(mouse_cb_count == 1);

    int bytes = sharkapi_screenshot(0, "/User/window.bmp");
    assert(bytes == 54 + 22 * 11 * 4);
    struct fs_node* bmp = fs_resolve_path("/User/window.bmp");
    assert(bmp && bmp->content_len == bytes);
    assert(bmp->content[0] == 'B' && bmp->content[1] == 'M');
    uint32_t bmp_w = (uint8_t)bmp->content[18] | ((uint8_t)bmp->content[19] << 8);
    uint32_t bmp_h = (uint8_t)bmp->content[22] | ((uint8_t)bmp->content[23] << 8);
    assert(bmp_w == 22 && bmp_h == 11);

    syslog_write("test", "user action recorded");
    syscall_record("de_get_window", "Settings");

    struct fs_node* specs = fs_resolve_path("/System/specs");
    struct fs_node* plugins = fs_resolve_path("/System/plugins.info");
    struct fs_node* syslog = fs_resolve_path("/System/syslog");
    struct fs_node* calls = fs_resolve_path("/System/kernel_calls");
    struct fs_node* boots = fs_resolve_path("/System/boots");
    struct fs_node* pybin = fs_resolve_path("/System/Bin/python");
    assert(specs && plugins && syslog && calls && boots && pybin);
    assert(strstr(specs->content, "Test CPU Model"));
    assert(strstr(specs->content, "Boot count:   1"));
    assert(strstr(plugins->content, "Plugins registered: 2"));
    assert(strstr(plugins->content, "desktop_tool"));
    assert(strstr(syslog->content, "user action recorded"));
    assert(strstr(calls->content, "de_get_window(Settings)"));
    assert(strstr(boots->content, "boot_count=1"));
    assert(pybin->content_len > 0);
    assert(!strstr(specs->content, "GenuineIntel"));
    assert(!strstr(boots->content, "SHKRNL version 0.5"));

    free(lfbptr);
    printf("sharkapi/sysinfo host test: OK\n");
    return 0;
}
