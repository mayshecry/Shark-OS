#include "kernel.h"

#define FS_CACHE_SIZE 16
typedef struct {
    struct fs_node* parent;
    char name[32];
    struct fs_node* result;
} fs_cache_entry_t;

static fs_cache_entry_t fs_cache[FS_CACHE_SIZE];
static int fs_cache_idx = 0;

void fs_cache_clear(void) {
    for (int i = 0; i < FS_CACHE_SIZE; i++) {
        fs_cache[i].parent = NULL;
        fs_cache[i].name[0] = 0;
        fs_cache[i].result = NULL;
    }
    fs_cache_idx = 0;
}

struct fs_node* find_node(struct fs_node* parent, const char* name) {
    if (!parent) return NULL;

    for (int i = 0; i < FS_CACHE_SIZE; i++) {
        if (fs_cache[i].parent == parent && strcasecmp(fs_cache[i].name, name) == 0) {
            return fs_cache[i].result;
        }
    }

    for (int i = 0; i < parent->num_children; i++) {
        if (strcasecmp(parent->children[i]->name, name) == 0) {
            if (strlen(name) < sizeof(fs_cache[0].name)) {
                fs_cache[fs_cache_idx].parent = parent;
                strcpy(fs_cache[fs_cache_idx].name, name);
                fs_cache[fs_cache_idx].result = parent->children[i];
                fs_cache_idx = (fs_cache_idx + 1) % FS_CACHE_SIZE;
            }
            return parent->children[i];
        }
    }
    return NULL;
}

struct fs_node* fs_resolve_path(const char* path) {
    if (!path || !path[0]) return NULL;
    struct fs_node* node = path[0] == '/' ? root : current_dir;
    char part[32];
    int i = 0;
    const char* p = path;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        i = 0;
        while (*p && *p != '/') {
            if (i < 31) part[i++] = *p;
            p++;
        }
        part[i] = 0;
        if (strcmp(part, ".") == 0) continue;
        if (strcmp(part, "..") == 0) {
            if (node && node->parent) node = node->parent;
            continue;
        }
        struct fs_node* next = NULL;
        if (node && node->type == FS_DIRECTORY) {
            for (int child = 0; child < node->num_children; child++) {
                if (strcasecmp(node->children[child]->name, part) == 0) {
                    next = node->children[child];
                    break;
                }
            }
        }
        node = next;
        if (!node) return NULL;
    }
    return node;
}

struct fs_node* search_path(const char* name) {
    struct fs_node* n = fs_resolve_path(name);
    if (n && n->type == FS_FILE) return n;
    n = find_node(current_dir, name);
    if (n && n->type == FS_FILE) return n;

    struct fs_node* sys = find_node(root, "System");
    if (sys) {
        struct fs_node* bin = find_node(sys, "Bin");
        if (bin) {
            n = find_node(bin, name);
            if (n && n->type == FS_FILE) return n;
        }
    }

    return NULL;
}

struct fs_node* create_node(const char* name, node_type_t type, struct fs_node* parent) {
    if (!name || !name[0] || strlen(name) >= sizeof node_pool[0].name)
        return NULL;
    if (parent && parent->num_children >= MAX_CHILDREN) return NULL;
    uint32_t index = 0;
    while (index < (uint32_t)pool_index && node_pool[index].allocated) index++;
    if (index >= MAX_NODES) return NULL;
    struct fs_node* node = &node_pool[index];
    char* content = node->content;
    uint32_t capacity = node->content_capacity;
    if (type == FS_FILE && (!content || capacity < MAX_FILE_CONTENT_SIZE)) {
        content = (char*)kmalloc(MAX_FILE_CONTENT_SIZE);
        if (!content) return NULL;
        capacity = MAX_FILE_CONTENT_SIZE;
    }
    memset(node, 0, sizeof(*node));
    strcpy(node->name, name);
    node->type = type;
    node->parent = parent;
    node->content = content;
    node->content_capacity = capacity;
    node->content_len = 0;
    node->permissions = 0777u;
    if (node->content) node->content[0] = 0;
    node->disk_backed = 0;
    node->disk_drive = 0;
    node->disk_entry_offset = 0;
    node->disk_cluster = 0;
    node->disk_size = 0;
    node->disk_capacity = 0;
    node->disk_entry_lba = 0;
    node->allocated = 1;
    if (index == (uint32_t)pool_index) pool_index++;
    if (parent) parent->children[parent->num_children++] = node;
    fs_cache_clear();
    return node;
}

static int fs_node_ensure_capacity(struct fs_node* node, uint32_t needed) {
    if (!node || node->type != FS_FILE || needed > FS_MAX_FILE_SIZE + 1u) return -1;
    if (needed <= node->content_capacity) return 0;
    uint32_t capacity = node->content_capacity ? node->content_capacity : MAX_FILE_CONTENT_SIZE;
    while (capacity < needed) {
        if (capacity > (FS_MAX_FILE_SIZE + 1u) / 2u) {
            capacity = FS_MAX_FILE_SIZE + 1u;
            break;
        }
        capacity *= 2u;
    }
    char* expanded = (char*)kmalloc(capacity);
    if (!expanded) return -1;
    if (node->content_len > 0) memcpy(expanded, node->content, (uint32_t)node->content_len);
    if ((uint32_t)node->content_len < capacity) expanded[node->content_len] = 0;
    node->content = expanded;
    node->content_capacity = capacity;
    return 0;
}

const char* fs_node_data(const struct fs_node* node) {
    return node && node->type == FS_FILE ? node->content : NULL;
}

int fs_node_write(struct fs_node* node, uint32_t offset, const void* data, uint32_t length) {
    if (!node || node->type != FS_FILE || offset > FS_MAX_FILE_SIZE || length > FS_MAX_FILE_SIZE - offset) return -1;
    uint32_t old_length = (uint32_t)node->content_len;
    uint32_t end = offset + length;
    uint32_t new_length = end > old_length ? end : old_length;
    if (fs_node_ensure_capacity(node, new_length + 1u) != 0) return -1;
    if (offset > old_length) memset(node->content + old_length, 0, offset - old_length);
    if (length) memcpy(node->content + offset, data, length);
    node->content[new_length] = 0;
    node->content_len = (int)new_length;
    node->disk_backed = 0;
    return 0;
}

int fs_node_truncate(struct fs_node* node, uint32_t length) {
    if (!node || node->type != FS_FILE || length > FS_MAX_FILE_SIZE || fs_node_ensure_capacity(node, length + 1u) != 0) return -1;
    if (length > (uint32_t)node->content_len) memset(node->content + node->content_len, 0, length - (uint32_t)node->content_len);
    node->content[length] = 0;
    node->content_len = (int)length;
    node->disk_backed = 0;
    return 0;
}

int fs_node_remove(struct fs_node* node) {
    if (!node || !node->allocated || !node->parent || (node->type == FS_DIRECTORY && node->num_children)) return -1;
    struct fs_node* parent = node->parent;
    uint32_t i = 0;
    while (i < (uint32_t)parent->num_children && parent->children[i] != node) i++;
    if (i >= (uint32_t)parent->num_children) return -1;
    while (i + 1 < (uint32_t)parent->num_children) {
        parent->children[i] = parent->children[i + 1];
        i++;
    }
    parent->num_children--;
    if (node->content) node->content[0] = 0;
    node->content_len = 0;
    node->parent = NULL;
    node->num_children = 0;
    node->name[0] = 0;
    node->allocated = 0;
    node->disk_backed = 0;
    fs_cache_clear();
    return 0;
}

static void set_content(struct fs_node* node, const char* data) {
    if (!node || node->type != FS_FILE || !node->content || !data) return;
    uint32_t length = (uint32_t)strlen(data);
    if (length > FS_MAX_FILE_SIZE || fs_node_write(node, 0, data, length) != 0) return;
}

void fs_initialize() {
    root = create_node("/", FS_DIRECTORY, NULL);

    struct fs_node* user = create_node("User", FS_DIRECTORY, root);
    current_dir = user;

    create_node("Documents", FS_DIRECTORY, user);
    create_node("Photos", FS_DIRECTORY, user);
    struct fs_node* readme = create_node("readme.txt", FS_FILE, user);
    set_content(readme,
        "Welcome to SharkOS!\n"
        "=================\n\n"
        "SharkOS is a hobby operating system built from scratch.\n"
        "It features a custom boot process, elf executable support,\n"
        "a graphical terminal with themes, mouse support, and more.\n\n"
        "Commands: help, ls, cd, cat, edit, touch, mkdir, calc, echo\n"
        "Shortcuts: ? (FAQ), + (split pane), - (close pane), Tab (switch pane)\n");

    struct fs_node* system = create_node("System", FS_DIRECTORY, root);
    create_node("Bin", FS_DIRECTORY, system);
    create_node("Drivers", FS_DIRECTORY, system);
    create_node("Config", FS_DIRECTORY, system);
    create_node("Logs", FS_DIRECTORY, system);
    create_node("Modules", FS_DIRECTORY, system);
    create_node("Proc", FS_DIRECTORY, system);
    create_node("Security", FS_DIRECTORY, system);
    create_node("Network", FS_DIRECTORY, system);
    create_node("Plugins", FS_DIRECTORY, system);
    create_node("Boot", FS_DIRECTORY, system);
    (void)system;

    struct fs_node* mount_dir = create_node("mnt", FS_DIRECTORY, root);
    (void)mount_dir;

    struct fs_node* pc_dir = create_node("pc", FS_DIRECTORY, root);
    static const uint8_t photo[] = {
        137, 80,  78,  71,  13,  10,  26,  10,  0,   0,   0,   13,  73,  72,  68,  82,  0,   0,   0,   100, 0,
        0,   0,   60,  8,   2,   0,   0,   0,   31,  93,  136, 153, 0,   0,   2,   17,  73,  68,  65,  84,  120,
        156, 237, 208, 69,  115, 27,  65,  20,  4,   224, 62,  228, 44,  102, 214, 31,  12,  51,  51,  51,  57,
        28,  163, 108, 135, 153, 153, 25,  29,  244, 159, 137, 82,  163, 138, 21,  193, 186, 245, 100, 251, 237,
        225, 85,  125, 167, 217, 153, 218, 238, 70,  96,  118, 175, 33,  33,  48,  167, 207, 144, 16,  152, 219,
        111, 72,  8,   206, 27,  48,  36,  4,   231, 15,  26,  18,  130, 11,  134, 12,  9,   161, 133, 21,  67,
        66,  104, 209, 176, 33,  33,  180, 120, 196, 144, 16,  94,  50,  106, 72,  8,   47,  61,  99,  72,  8,
        47,  59,  107, 72,  136, 44,  63,  103, 72,  136, 172, 56,  111, 72,  136, 172, 188, 96,  72,  136, 174,
        186, 168, 174, 50,  54,  174, 158, 129, 129, 232, 234, 75,  234, 170, 99,  57,  234, 73,  188, 33,  186,
        230, 178, 186, 127, 99,  213, 38,  211, 206, 211, 14,  98,  107, 175, 168, 107, 24,  203, 81,  79,  213,
        12,  177, 117, 87,  213, 181, 28,  171, 54,  153, 118, 182, 122, 136, 173, 191, 166, 206, 99,  172, 218,
        100, 218, 9,   29,  196, 55,  92,  23,  168, 22,  144, 61,  116, 111, 167, 131, 56,  15,  15,  241, 141,
        55,  4,   106, 249, 58,  185, 60,  195, 100, 189, 188, 33,  190, 233, 166, 192, 68,  166, 201, 46,  248,
        129, 172, 99,  51,  36,  54,  223, 18,  168, 143, 226, 241, 201, 87,  100, 77,  235, 33,  177, 229, 182,
        64,  99,  142, 86,  135, 254, 36,  235, 235, 32,  177, 245, 142, 128, 122, 103, 111, 179, 98,  37,  167,
        237, 100, 162, 214, 72,  110, 187, 43,  160, 62,  71,  151, 99,  85,  9,   90,  35,  185, 253, 158, 128,
        250, 28,  83,  48,  86,  231, 173, 145, 220, 113, 95,  64,  125, 142, 238, 9,   90,  35,  181, 243, 129,
        128, 122, 213, 238, 9,   90,  35,  181, 235, 161, 128, 122, 213, 41,  24,  171, 243, 214, 72,  237, 126,
        36,  160, 94,  181, 219, 165, 68,  173, 145, 222, 243, 88,  160, 225, 223, 45,  15,  253, 73,  214, 215,
        65,  122, 239, 19,  129, 255, 126, 223, 254, 147, 175, 200, 154, 214, 67,  122, 223, 83,  129, 137, 4,
        147, 93,  240, 3,   89,  199, 102, 200, 236, 127, 38,  224, 66,  116, 116, 121, 134, 201, 122, 121, 67,
        230, 192, 115, 129, 191, 105, 68,  15,  221, 219, 105, 89,  71,  154, 135, 135, 204, 193, 23,  134, 132,
        236, 161, 151, 134, 132, 236, 225, 87,  134, 132, 108, 207, 107, 67,  66,  238, 200, 27,  67,  66,  238,
        232, 91,  67,  66,  238, 216, 59,  67,  66,  254, 248, 123, 67,  66,  254, 196, 7,   67,  66,  254, 228,
        71,  67,  66,  225, 212, 39,  67,  66,  225, 244, 103, 67,  66,  161, 247, 139, 33,  161, 216, 247, 213,
        144, 80,  236, 31,  51,  36,  20,  7,   190, 25,  18,  74,  131, 223, 13,  9,   165, 161, 31,  134, 132,
        82,  229, 167, 33,  161, 60,  252, 203, 144, 80,  30,  249, 109, 72,  40,  143, 142, 27,  210, 31,  98,
        124, 210, 102, 103, 122, 183, 114, 0,   0,   0,   0,   73,  69,  78,  68,  174, 66,  96,  130,
    };
    struct fs_node *wallpaper = create_node("wallpaper.png", FS_FILE, pc_dir);
    if (wallpaper)
        fs_node_write(wallpaper, 0, photo, sizeof photo);
    create_node("Downloads", FS_DIRECTORY, root);
    fs_cache_clear();
}
