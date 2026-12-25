#ifndef SHARKAPI_H
#define SHARKAPI_H

#include <stdint.h>
#include <stddef.h>

#define SHARKAPI_VERSION 0x00020000

typedef struct {
    uint32_t version;
    char name[64];
    char author[64];
    char description[256];
    uint16_t major;
    uint16_t minor;
} plugin_info_t;

void sharkapi_print(const char* text);
void sharkapi_println(const char* text);
void sharkapi_printf(const char* fmt, ...);
void sharkapi_putchar(char c);
void sharkapi_clear_screen(void);

void* sharkapi_malloc(size_t size);
void  sharkapi_free(void* ptr);
void* sharkapi_realloc(void* ptr, size_t size);
void* sharkapi_calloc(size_t count, size_t size);

size_t sharkapi_strlen(const char* str);
char*  sharkapi_strcpy(char* dst, const char* src);
char*  sharkapi_strcat(char* dst, const char* src);
int    sharkapi_strcmp(const char* a, const char* b);
char*  sharkapi_strdup(const char* str);

typedef void* file_handle_t;

file_handle_t sharkapi_fopen(const char* path, const char* mode);
void          sharkapi_fclose(file_handle_t file);
size_t        sharkapi_fread(void* buffer, size_t size, size_t count, file_handle_t file);
size_t        sharkapi_fwrite(const void* buffer, size_t size, size_t count, file_handle_t file);
int           sharkapi_fseek(file_handle_t file, long offset, int whence);
long          sharkapi_ftell(file_handle_t file);

typedef struct {
    uint32_t color;
    int x;
    int y;
    int width;
    int height;
} rect_t;

void sharkapi_draw_pixel(int x, int y, uint32_t color);
void sharkapi_draw_rect(rect_t rect, uint32_t color);
void sharkapi_draw_line(int x1, int y1, int x2, int y2, uint32_t color);
void sharkapi_draw_text(int x, int y, const char* text, uint32_t color);
void sharkapi_get_screen_size(int* width, int* height);

typedef void (*key_callback_t)(char key, uint8_t scancode);

char  sharkapi_getchar(void);
void  sharkapi_register_key_handler(key_callback_t callback);
void  sharkapi_unregister_key_handler(void);

uint32_t sharkapi_get_ticks(void);
void     sharkapi_delay_ms(uint32_t ms);

typedef struct {
    char name[256];
    uint32_t size;
    uint8_t is_directory;
} file_info_t;

file_info_t* sharkapi_list_directory(const char* path, int* count);
int          sharkapi_mkdir(const char* path);
int          sharkapi_rmdir(const char* path);
int          sharkapi_file_exists(const char* path);
uint32_t     sharkapi_file_size(const char* path);
void         sharkapi_free_file_list(file_info_t* list, int count);

typedef void (*task_func_t)(void);

uint32_t sharkapi_create_task(task_func_t func, const char* name);
void     sharkapi_kill_task(uint32_t task_id);
uint32_t sharkapi_get_current_task_id(void);
void     sharkapi_yield(void);
void     sharkapi_sleep_ms(uint32_t ms);

int      sharkapi_audio_play(const void* data, uint32_t bytes, uint32_t sample_rate, uint16_t channels, uint16_t bits, uint32_t volume);
int      sharkapi_audio_play_wav(const void* wav_data, uint32_t wav_len, uint32_t volume);
void     sharkapi_audio_stop(int handle);
void     sharkapi_audio_stop_all(void);
void     sharkapi_audio_set_volume(int handle, uint32_t vol);
void     sharkapi_audio_set_master(uint32_t vol);
int      sharkapi_audio_available(void);
const char* sharkapi_audio_backend(void);
void     sharkapi_beep(uint32_t freq_hz, uint32_t ms);

#define SHARKAPI_INPUT_KEYBOARD 1u
#define SHARKAPI_INPUT_MOUSE    2u
#define SHARKAPI_INPUT_SERIAL   3u

typedef struct {
    uint32_t id;
    uint32_t type;
    uint32_t present;
    char name[48];
    char description[96];
} sharkapi_input_device_t;

typedef struct {
    uint32_t present;
    int x;
    int y;
    int dx;
    int dy;
    int wheel;
    uint8_t buttons;
} sharkapi_mouse_state_t;

typedef struct {
    uint32_t present;
    uint8_t shift;
    uint8_t ctrl;
    uint8_t alt;
    uint8_t extended;
    uint8_t scancode;
    uint8_t key;
} sharkapi_keyboard_state_t;

typedef void (*mouse_callback_t)(int x, int y, int buttons, int wheel);

int      sharkapi_input_count(void);
int      sharkapi_input_list(sharkapi_input_device_t* out, int max);
int      sharkapi_input_get(uint32_t type, uint32_t index, sharkapi_input_device_t* out);
int      sharkapi_input_mouse(sharkapi_mouse_state_t* out);
int      sharkapi_input_keyboard(sharkapi_keyboard_state_t* out);
int      sharkapi_input_serial_ready(void);
int      sharkapi_input_serial_getchar(void);
void     sharkapi_register_mouse_handler(mouse_callback_t callback);
void     sharkapi_unregister_mouse_handler(void);
void     sharkapi_dispatch_mouse_event(int x, int y, int buttons, int wheel);

#define SHARKAPI_WINDOW_STATE_NORMAL    0u
#define SHARKAPI_WINDOW_STATE_MINIMIZED 1u
#define SHARKAPI_WINDOW_STATE_MAXIMIZED 2u
#define SHARKAPI_WINDOW_STATE_CLOSING   3u

typedef struct {
    int index;
    char title[64];
    uint32_t type;
    uint32_t state;
    int visible;
    int focused;
    int x;
    int y;
    int width;
    int height;
    int client_x;
    int client_y;
    int client_width;
    int client_height;
    int z_order;
} sharkapi_window_t;

int      sharkapi_de_available(void);
int      sharkapi_de_window_count(void);
int      sharkapi_de_get_window(int index, sharkapi_window_t* out);
int      sharkapi_de_get_active_window(sharkapi_window_t* out);
int      sharkapi_de_active_window_index(void);
int      sharkapi_de_find_window(const char* title);
int      sharkapi_de_focus_window(int index);
int      sharkapi_de_close_window(int index);
int      sharkapi_de_minimize_window(int index);
int      sharkapi_de_maximize_window(int index);
int      sharkapi_de_restore_window(int index);
int      sharkapi_de_move_window(int index, int x, int y);
int      sharkapi_de_resize_window(int index, int w, int h);

int      sharkapi_window_framebuffer_size(int index, int* width, int* height);
int      sharkapi_window_framebuffer(int index, uint32_t* pixels, int max_pixels);
int      sharkapi_screenshot_pixels(uint32_t* pixels, int max_pixels);
int      sharkapi_screenshot(int window_index, const char* path);

typedef struct {
    char name[64];
    int width;
    int height;
    const uint32_t* pixels;
} sharkapi_image_t;

typedef struct {
    const char* name;
    int width;
    int height;
    const uint32_t* pixels;
} sharkapi_embedded_image_t;

extern const sharkapi_embedded_image_t shark_embedded_images[];
extern const int shark_embedded_image_count;

int      sharkapi_image_count(void);
int      sharkapi_image_name(int index, char* out, int max_len);
int      sharkapi_image_get(const char* name, sharkapi_image_t* out);
int      sharkapi_image_draw(const char* name, int x, int y);

#define include_image(path)
#define INCLUDE_IMAGE(path)

typedef int (*plugin_init_t)(void);
typedef void (*plugin_cleanup_t)(void);
typedef int (*plugin_command_t)(int argc, char** argv);

#define SHARKAPI_COLOR_BLACK       0xFF000000
#define SHARKAPI_COLOR_WHITE       0xFFFFFFFF
#define SHARKAPI_COLOR_RED         0xFFFF0000
#define SHARKAPI_COLOR_GREEN       0xFF00FF00
#define SHARKAPI_COLOR_BLUE        0xFF0000FF
#define SHARKAPI_COLOR_YELLOW      0xFFFFFF00
#define SHARKAPI_COLOR_CYAN        0xFF00FFFF
#define SHARKAPI_COLOR_MAGENTA     0xFFFF00FF
#define SHARKAPI_COLOR_LIGHT_GREY  0xFFCCCCCC
#define SHARKAPI_COLOR_DARK_GREY   0xFF333333

#endif
