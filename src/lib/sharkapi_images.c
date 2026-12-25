#include "kernel.h"
#include "sharkapi.h"
#include "sysinfo.h"

int sharkapi_image_count(void) {
    return shark_embedded_image_count;
}

int sharkapi_image_name(int index, char* out, int max_len) {
    if (index < 0 || index >= shark_embedded_image_count || !out || max_len <= 0) return -1;
    const char* name = shark_embedded_images[index].name;
    int i = 0;
    for (; i < max_len - 1 && name[i]; i++) out[i] = name[i];
    out[i] = 0;
    return 0;
}

static const sharkapi_embedded_image_t* find_image(const char* name) {
    if (!name || !name[0]) return NULL;
    for (int i = 0; i < shark_embedded_image_count; i++) {
        const char* candidate = shark_embedded_images[i].name;
        if (strcmp(candidate, (char*)name) == 0 || strcasecmp(candidate, (char*)name) == 0)
            return &shark_embedded_images[i];
        const char* slash = NULL;
        for (const char* p = candidate; *p; p++) if (*p == '/') slash = p;
        if (slash && strcasecmp(slash + 1, (char*)name) == 0)
            return &shark_embedded_images[i];
    }
    return NULL;
}

int sharkapi_image_get(const char* name, sharkapi_image_t* out) {
    const sharkapi_embedded_image_t* img = find_image(name);
    if (!img || !out) return -1;
    int i = 0;
    for (; i < 63 && img->name[i]; i++) out->name[i] = img->name[i];
    out->name[i] = 0;
    out->width = img->width;
    out->height = img->height;
    out->pixels = img->pixels;
    syscall_record("image_get", out->name);
    return 0;
}

int sharkapi_image_draw(const char* name, int x, int y) {
    const sharkapi_embedded_image_t* img = find_image(name);
    if (!img || !img->pixels) return -1;
    int sw = (int)screen_width, sh = (int)screen_height;
    for (int py = 0; py < img->height; py++) {
        int dy = y + py;
        if (dy < 0 || dy >= sh) continue;
        for (int px = 0; px < img->width; px++) {
            int dx = x + px;
            if (dx < 0 || dx >= sw) continue;
            uint32_t color = img->pixels[py * img->width + px];
            if ((color >> 24) == 0) continue;
            draw_pixel(dx, dy, color);
        }
    }
    syscall_record("image_draw", img->name);
    return 0;
}
