#include "kernel.h"
#include "desktop.h"
#include "sharkapi.h"
#include "sysinfo.h"

static bool de_ready(void) {
    return desktop.initialized && current_kernel_mode == KERNEL_MODE_DESKTOP;
}

static bool window_valid(int index) {
    return de_ready() && index >= 0 && index < desktop.window_count;
}

static void fill_window_info(int index, const window_t* w, sharkapi_window_t* out) {
    memset(out, 0, sizeof(*out));
    out->index = index;
    int i = 0;
    for (; i < 63 && w->title[i]; i++) out->title[i] = w->title[i];
    out->title[i] = 0;
    out->type = (uint32_t)w->type;
    out->state = (uint32_t)w->state;
    out->visible = w->visible ? 1 : 0;
    out->focused = w->has_focus ? 1 : 0;
    out->x = w->rect.x;
    out->y = w->rect.y;
    out->width = w->rect.width;
    out->height = w->rect.height;
    out->client_x = w->rect.client_x;
    out->client_y = w->rect.client_y;
    out->client_width = w->rect.client_w;
    out->client_height = w->rect.client_h;
    out->z_order = w->z_order;
}

int sharkapi_de_available(void) {
    return de_ready() ? 1 : 0;
}

int sharkapi_de_window_count(void) {
    if (!de_ready()) return -1;
    return desktop.window_count;
}

int sharkapi_de_get_window(int index, sharkapi_window_t* out) {
    if (!window_valid(index) || !out) return -1;
    fill_window_info(index, &desktop.windows[index], out);
    syscall_record("de_get_window", out->title);
    return 0;
}

int sharkapi_de_active_window_index(void) {
    if (!de_ready()) return -1;
    for (int i = 0; i < desktop.window_count; i++) {
        if (desktop.windows[i].has_focus && desktop.windows[i].visible &&
            desktop.windows[i].state != WINDOW_STATE_MINIMIZED) {
            return i;
        }
    }
    return -1;
}

int sharkapi_de_get_active_window(sharkapi_window_t* out) {
    int index = sharkapi_de_active_window_index();
    if (index < 0 || !out) return -1;
    fill_window_info(index, &desktop.windows[index], out);
    syscall_record("de_get_active_window", out->title);
    return 0;
}

int sharkapi_de_find_window(const char* title) {
    if (!de_ready() || !title) return -1;
    for (int i = 0; i < desktop.window_count; i++) {
        if (strcasecmp(desktop.windows[i].title, (char*)title) == 0) return i;
    }
    return -1;
}

int sharkapi_de_focus_window(int index) {
    if (!window_valid(index)) return -1;
    window_focus(index);
    syscall_record("de_focus_window", desktop.windows[index].title);
    return 0;
}

int sharkapi_de_close_window(int index) {
    if (!window_valid(index)) return -1;
    char title[WINDOW_TITLE_MAX];
    strcpy(title, desktop.windows[index].title);
    window_close(index);
    syscall_record("de_close_window", title);
    return 0;
}

int sharkapi_de_minimize_window(int index) {
    if (!window_valid(index)) return -1;
    window_minimize(index);
    syscall_record("de_minimize_window", desktop.windows[index].title);
    return 0;
}

int sharkapi_de_maximize_window(int index) {
    if (!window_valid(index)) return -1;
    window_maximize(index);
    syscall_record("de_maximize_window", desktop.windows[index].title);
    return 0;
}

int sharkapi_de_restore_window(int index) {
    if (!window_valid(index)) return -1;
    window_restore(index);
    syscall_record("de_restore_window", desktop.windows[index].title);
    return 0;
}

int sharkapi_de_move_window(int index, int x, int y) {
    if (!window_valid(index)) return -1;
    window_move(index, x, y);
    syscall_record("de_move_window", desktop.windows[index].title);
    return 0;
}

int sharkapi_de_resize_window(int index, int w, int h) {
    if (!window_valid(index)) return -1;
    window_resize(index, w, h);
    syscall_record("de_resize_window", desktop.windows[index].title);
    return 0;
}

typedef struct {
    int x0, y0, x1, y1;
} capture_rect_t;

static int capture_target(int index, capture_rect_t* r) {
    if (!de_ready() || !lfbptr || !screen_width || !screen_height) return -1;
    if (index < 0) {
        r->x0 = 0;
        r->y0 = 0;
        r->x1 = (int)screen_width;
        r->y1 = (int)screen_height;
        return 0;
    }
    if (index >= desktop.window_count) return -2;
    const window_t* w = &desktop.windows[index];
    if (!w->visible || w->state == WINDOW_STATE_MINIMIZED || w->state == WINDOW_STATE_CLOSING) return -3;
    r->x0 = w->rect.x;
    r->y0 = w->rect.y;
    r->x1 = w->rect.x + w->rect.width;
    r->y1 = w->rect.y + w->rect.height;
    return 0;
}

static void clamp_rect(capture_rect_t* r) {
    if (r->x0 < 0) r->x0 = 0;
    if (r->y0 < 0) r->y0 = 0;
    if (r->x1 > (int)screen_width) r->x1 = (int)screen_width;
    if (r->y1 > (int)screen_height) r->y1 = (int)screen_height;
    if (r->x1 < r->x0) r->x1 = r->x0;
    if (r->y1 < r->y0) r->y1 = r->y0;
}

static int capture_pixels(const capture_rect_t* r, uint32_t* pixels, int max_pixels) {
    int w = r->x1 - r->x0;
    int h = r->y1 - r->y0;
    if (w <= 0 || h <= 0 || !pixels || max_pixels < w * h) return -4;
    uint32_t stride = (uint32_t)(screen_pitch / 4);
    int out = 0;
    for (int y = r->y0; y < r->y1; y++) {
        const uint32_t* src = lfbptr + (uint32_t)y * stride + (uint32_t)r->x0;
        memcpy(pixels + out, src, (size_t)w * sizeof(uint32_t));
        out += w;
    }
    return out;
}

int sharkapi_window_framebuffer_size(int index, int* width, int* height) {
    capture_rect_t r;
    int rc = capture_target(index, &r);
    if (rc != 0) return rc;
    clamp_rect(&r);
    if (width) *width = r.x1 - r.x0;
    if (height) *height = r.y1 - r.y0;
    return 0;
}

int sharkapi_window_framebuffer(int index, uint32_t* pixels, int max_pixels) {
    capture_rect_t r;
    int rc = capture_target(index, &r);
    if (rc != 0) return rc;
    clamp_rect(&r);
    int count = capture_pixels(&r, pixels, max_pixels);
    if (count > 0) {
        if (index >= 0) syscall_record("window_framebuffer", desktop.windows[index].title);
        else syscall_record("window_framebuffer", "desktop");
    }
    return count;
}

int sharkapi_screenshot_pixels(uint32_t* pixels, int max_pixels) {
    return sharkapi_window_framebuffer(-1, pixels, max_pixels);
}

static void bmp_put32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static void bmp_put16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}

int sharkapi_screenshot(int window_index, const char* path) {
    if (!path || !path[0]) return -1;
    capture_rect_t r;
    int rc = capture_target(window_index, &r);
    if (rc != 0) return rc;
    clamp_rect(&r);
    int w = r.x1 - r.x0;
    int h = r.y1 - r.y0;
    if (w <= 0 || h <= 0 || (uint64_t)w * h * 4ull > 0x7FFFFFFFu) return -4;

    struct fs_node* node = fs_resolve_path(path);
    if (!node) {
        const char* base = path;
        const char* sep = NULL;
        for (const char* p = path; *p; p++) {
            if (*p == '/' || *p == '\\') { sep = p; base = p + 1; }
        }
        if (!*base) return -5;
        struct fs_node* target = current_dir;
        if (sep) {
            char dirbuf[128];
            size_t plen = (size_t)(sep - path);
            if (plen >= sizeof(dirbuf)) return -5;
            memcpy(dirbuf, path, plen);
            dirbuf[plen] = 0;
            target = fs_resolve_path(dirbuf);
            if (!target || target->type != FS_DIRECTORY) return -5;
        }
        char part[32];
        int len = (int)strlen(base);
        if (len >= (int)sizeof(part)) return -5;
        strcpy(part, base);
        node = create_node(part, FS_FILE, target);
        if (!node) return -5;
    }
    if (node->type != FS_FILE) return -5;

    uint32_t row_bytes = (uint32_t)w * 4u;
    uint32_t data_bytes = row_bytes * (uint32_t)h;
    uint8_t header[54];
    memset(header, 0, sizeof(header));
    header[0] = 'B';
    header[1] = 'M';
    bmp_put32(header + 2, 54u + data_bytes);
    bmp_put32(header + 10, 54u);
    bmp_put32(header + 14, 40u);
    bmp_put32(header + 18, (uint32_t)w);
    bmp_put32(header + 22, (uint32_t)h);
    bmp_put16(header + 26, 1u);
    bmp_put16(header + 28, 32u);
    bmp_put32(header + 34, data_bytes);
    if (fs_node_write(node, 0, header, sizeof(header)) != 0) return -6;

    uint32_t stride = (uint32_t)(screen_pitch / 4);
    uint8_t* rowbuf = (uint8_t*)kmalloc(row_bytes);
    if (!rowbuf) return -6;
    for (int y = 0; y < h; y++) {
        const uint32_t* src = lfbptr + (uint32_t)(r.y1 - 1 - y) * stride + (uint32_t)r.x0;
        for (int x = 0; x < w; x++) bmp_put32(rowbuf + (uint32_t)x * 4u, src[x]);
        uint32_t offset = 54u + (uint32_t)y * row_bytes;
        if (fs_node_write(node, offset, rowbuf, row_bytes) != 0) {
            kfree(rowbuf);
            return -6;
        }
    }
    kfree(rowbuf);
    node->permissions = 0644u;
    if (window_index >= 0) syscall_record("screenshot", node->name);
    else syscall_record("screenshot", "desktop");
    return (int)(54u + data_bytes);
}
