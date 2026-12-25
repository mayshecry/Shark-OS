#include "kernel.h"
#include "ata.h"
#include "plugin_manager.h"
#include "store.h"
#include "sysinfo.h"

#define RING_MAX 128
#define LINE_MAX 160
#define OUT_CAP  32768

static char syslog_ring[RING_MAX][LINE_MAX];
static int syslog_head = 0, syslog_count = 0;
static char boot_ring[RING_MAX][LINE_MAX];
static int boot_head = 0, boot_count_ring = 0;
static char call_ring[RING_MAX][LINE_MAX];
static int call_head = 0, call_count = 0;

static uint32_t boot_number = 1;
static bool refreshing = false;
static bool initialized = false;

static char out[OUT_CAP];

static void append_str(char* dst, size_t cap, size_t* pos, const char* s) {
    if (!s) return;
    for (size_t i = 0; s[i] && *pos + 1 < cap; i++) dst[(*pos)++] = s[i];
    dst[*pos] = 0;
}

static void append_uint(char* dst, size_t cap, size_t* pos, uint64_t v) {
    char tmp[24];
    int n = 0;
    if (!v) tmp[n++] = '0';
    while (v) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
    while (n > 0 && *pos + 1 < cap) dst[(*pos)++] = tmp[--n];
    dst[*pos] = 0;
}

static void append_char(char* dst, size_t cap, size_t* pos, char c) {
    if (*pos + 1 < cap) dst[(*pos)++] = c;
    dst[*pos] = 0;
}

static void ring_push(char ring[RING_MAX][LINE_MAX], int* head, int* count, const char* line) {
    int slot = (*head + *count) % RING_MAX;
    int i = 0;
    for (; i < LINE_MAX - 1 && line[i]; i++) ring[slot][i] = line[i];
    ring[slot][i] = 0;
    if (*count < RING_MAX) (*count)++;
    else *head = (*head + 1) % RING_MAX;
}

static void prefix_tick(char* line, size_t cap) {
    size_t pos = 0;
    uint32_t ticks = uptime_ticks;
    append_char(line, cap, &pos, '[');
    append_uint(line, cap, &pos, ticks / TICKS_PER_SEC);
    append_char(line, cap, &pos, '.');
    uint32_t frac = ticks % TICKS_PER_SEC;
    if (frac < 100) append_char(line, cap, &pos, '0');
    if (frac < 10) append_char(line, cap, &pos, '0');
    append_uint(line, cap, &pos, frac);
    append_str(line, cap, &pos, "] ");
}

extern int audio_available(void) __attribute__((weak));
extern const char* audio_backend_name(void) __attribute__((weak));
extern int net_has_nic(void) __attribute__((weak));
extern const char* net_dhcp_status(void) __attribute__((weak));
extern bool keyboard_device_present(void) __attribute__((weak));
extern bool mouse_device_present(void) __attribute__((weak));
extern int store_installed(void) __attribute__((weak));
extern const char* store_status(void) __attribute__((weak));
extern int sharkapi_de_available(void) __attribute__((weak));

const char* sysinfo_boot_mode(void) {
    if (store_installed && store_installed()) return "installed disk";
    if (lite_mode) return "lite live ISO";
    if (current_kernel_mode == KERNEL_MODE_DESKTOP) return "desktop live ISO";
    return "live session";
}

uint32_t sysinfo_boot_count(void) {
    return boot_number;
}

void sysinfo_boot_stage(const char* stage) {
    if (!stage) return;
    char line[LINE_MAX];
    size_t pos = 0;
    prefix_tick(line, sizeof(line));
    append_str(line, sizeof(line), &pos, "boot #");
    append_uint(line, sizeof(line), &pos, boot_number);
    append_str(line, sizeof(line), &pos, ": ");
    append_str(line, sizeof(line), &pos, stage);
    append_str(line, sizeof(line), &pos, " (mem ");
    append_uint(line, sizeof(line), &pos, total_system_memory >> 20);
    append_str(line, sizeof(line), &pos, " MiB)");
    ring_push(boot_ring, &boot_head, &boot_count_ring, line);
    ring_push(syslog_ring, &syslog_head, &syslog_count, line);
    sysinfo_refresh();
}

void syslog_write(const char* subsystem, const char* message) {
    if (!subsystem || !message) return;
    char line[LINE_MAX];
    size_t pos = 0;
    prefix_tick(line, sizeof(line));
    append_str(line, sizeof(line), &pos, subsystem);
    append_str(line, sizeof(line), &pos, ": ");
    append_str(line, sizeof(line), &pos, message);
    ring_push(syslog_ring, &syslog_head, &syslog_count, line);
    sysinfo_refresh();
}

void syscall_record(const char* call, const char* detail) {
    if (!call) return;
    char line[LINE_MAX];
    size_t pos = 0;
    prefix_tick(line, sizeof(line));
    append_str(line, sizeof(line), &pos, call);
    append_char(line, sizeof(line), &pos, '(');
    if (detail) append_str(line, sizeof(line), &pos, detail);
    append_char(line, sizeof(line), &pos, ')');
    ring_push(call_ring, &call_head, &call_count, line);
    sysinfo_refresh();
}

static struct fs_node* sys_dir(const char* name, struct fs_node* parent) {
    struct fs_node* dir = parent ? parent : root;
    if (!dir) return NULL;
    struct fs_node* node = find_node(dir, name);
    if (node && node->type == FS_DIRECTORY) return node;
    return create_node(name, FS_DIRECTORY, dir);
}

static void set_file(struct fs_node* dir, const char* name, const char* data) {
    if (!dir || !name || !data) return;
    struct fs_node* node = find_node(dir, name);
    if (!node) node = create_node(name, FS_FILE, dir);
    if (!node || node->type != FS_FILE) return;
    uint32_t len = (uint32_t)strlen(data);
    if ((uint32_t)node->content_len == len &&
        node->content && memcmp(node->content, data, len) == 0) return;
    fs_node_write(node, 0, data, len);
}

static void set_binary(struct fs_node* dir, const char* name, const uint8_t* data, uint32_t len) {
    if (!dir || !name || !data || !len) return;
    struct fs_node* node = find_node(dir, name);
    if (!node) node = create_node(name, FS_FILE, dir);
    if (!node || node->type != FS_FILE) return;
    if ((uint32_t)node->content_len == len &&
        node->content && memcmp(node->content, data, len) == 0) return;
    fs_node_write(node, 0, data, len);
}

static void append_ring(char* dst, size_t cap, size_t* pos,
                        char ring[RING_MAX][LINE_MAX], int head, int count) {
    for (int i = 0; i < count; i++) {
        append_str(dst, cap, pos, ring[(head + i) % RING_MAX]);
        append_char(dst, cap, pos, '\n');
    }
}

static void append_cpu(char* dst, size_t cap, size_t* pos) {
    char model[64];
    memset(model, 0, sizeof(model));
    get_cpu_model(model);
    append_str(dst, cap, pos, "processor       : 0\n");
    append_str(dst, cap, pos, "model name      : ");
    append_str(dst, cap, pos, model);
    append_char(dst, cap, pos, '\n');
#ifndef SHARKOS_32BIT
    uint32_t eax = 0, ebx = 0, ecx = 0, edx = 0;
    asm volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(0));
    char vendor[13] = {0};
    memcpy(vendor, &ebx, 4);
    memcpy(vendor + 4, &edx, 4);
    memcpy(vendor + 8, &ecx, 4);
    append_str(dst, cap, pos, "vendor_id       : ");
    append_str(dst, cap, pos, vendor);
    append_char(dst, cap, pos, '\n');
    append_str(dst, cap, pos, "cpuid_max_leaf  : ");
    append_uint(dst, cap, pos, eax);
    append_char(dst, cap, pos, '\n');
    if (eax >= 1) {
        asm volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(1));
        append_str(dst, cap, pos, "cpu family      : ");
        append_uint(dst, cap, pos, (eax >> 8) & 0xF);
        append_char(dst, cap, pos, '\n');
        append_str(dst, cap, pos, "model           : ");
        append_uint(dst, cap, pos, ((eax >> 16) & 0xF) * 16 + ((eax >> 4) & 0xF));
        append_char(dst, cap, pos, '\n');
        append_str(dst, cap, pos, "stepping        : ");
        append_uint(dst, cap, pos, eax & 0xF);
        append_char(dst, cap, pos, '\n');
        append_str(dst, cap, pos, "flags           :");
        static const struct { uint32_t bit; const char* name; } flags[] = {
            {0, " fpu"}, {1, " vme"}, {4, " tsc"}, {5, " msr"}, {8, " apic"},
            {15, " sse"}, {25, " sse2"}, {26, " sse3"}, {28, " hypervisor"}
        };
        for (uint32_t i = 0; i < sizeof(flags) / sizeof(flags[0]); i++)
            if ((edx >> flags[i].bit) & 1) append_str(dst, cap, pos, flags[i].name);
        append_char(dst, cap, pos, '\n');
    }
#endif
    append_str(dst, cap, pos, "architecture    : ");
#ifdef SHARKOS_32BIT
    append_str(dst, cap, pos, "i386 (32-bit)\n");
#else
    append_str(dst, cap, pos, "x86-64 (64-bit)\n");
#endif
}

static void append_uptime(char* dst, size_t cap, size_t* pos) {
    uint32_t sec = uptime_ticks / TICKS_PER_SEC;
    append_uint(dst, cap, pos, sec);
    append_char(dst, cap, pos, '.');
    uint32_t frac = uptime_ticks % TICKS_PER_SEC;
    if (frac < 100) append_char(dst, cap, pos, '0');
    if (frac < 10) append_char(dst, cap, pos, '0');
    append_uint(dst, cap, pos, frac);
}

void sysinfo_refresh(void) {
    if (!initialized || refreshing || !root) return;
    refreshing = true;

    struct fs_node* system = sys_dir("System", NULL);
    struct fs_node* logs = sys_dir("Logs", system);
    struct fs_node* bin = sys_dir("Bin", system);

    size_t pos = 0;
    out[0] = 0;
    append_ring(out, sizeof(out), &pos, syslog_ring, syslog_head, syslog_count);
    set_file(system, "syslog", out);
    set_file(logs, "syslog", out);

    pos = 0;
    out[0] = 0;
    append_ring(out, sizeof(out), &pos, boot_ring, boot_head, boot_count_ring);
    set_file(system, "boot.log", out);
    set_file(logs, "boot.log", out);
    set_file(logs, "dmesg", out);
    set_file(system, "dmesg", out);

    pos = 0;
    out[0] = 0;
    append_ring(out, sizeof(out), &pos, call_ring, call_head, call_count);
    set_file(system, "kernel_calls", out);
    set_file(logs, "kernel_calls", out);

    pos = 0;
    out[0] = 0;
    append_str(out, sizeof(out), &pos, "SharkOS boot records\n");
    append_str(out, sizeof(out), &pos, "boot_count=");
    append_uint(out, sizeof(out), &pos, boot_number);
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "boot_mode=");
    append_str(out, sizeof(out), &pos, sysinfo_boot_mode());
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "rtc=");
    append_uint(out, sizeof(out), &pos, rtc_year + 2000);
    append_char(out, sizeof(out), &pos, '-');
    if (rtc_month < 10) append_char(out, sizeof(out), &pos, '0');
    append_uint(out, sizeof(out), &pos, rtc_month);
    append_char(out, sizeof(out), &pos, '-');
    if (rtc_day < 10) append_char(out, sizeof(out), &pos, '0');
    append_uint(out, sizeof(out), &pos, rtc_day);
    append_char(out, sizeof(out), &pos, ' ');
    if (rtc_hours < 10) append_char(out, sizeof(out), &pos, '0');
    append_uint(out, sizeof(out), &pos, rtc_hours);
    append_char(out, sizeof(out), &pos, ':');
    if (rtc_minutes < 10) append_char(out, sizeof(out), &pos, '0');
    append_uint(out, sizeof(out), &pos, rtc_minutes);
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "uptime_seconds=");
    append_uptime(out, sizeof(out), &pos);
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "storage=");
    append_str(out, sizeof(out), &pos, store_status ? store_status() : "RAM only");
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "\nBoot stages (uptime seconds):\n");
    append_ring(out, sizeof(out), &pos, boot_ring, boot_head, boot_count_ring);
    set_file(system, "boots", out);
    {
        char countbuf[24];
        size_t cpos = 0;
        append_uint(countbuf, sizeof(countbuf), &cpos, boot_number);
        append_char(countbuf, sizeof(countbuf), &cpos, '\n');
        set_file(logs, "boot_count", countbuf);
    }

    pos = 0;
    out[0] = 0;
    append_cpu(out, sizeof(out), &pos);
    set_file(system, "cpuinfo", out);

    pos = 0;
    out[0] = 0;
    uint64_t total_kb = total_system_memory >> 10;
    uint64_t free_kb = pmm_free_memory_bytes() >> 10;
    uint64_t used_kb = total_kb > free_kb ? total_kb - free_kb : 0;
    append_str(out, sizeof(out), &pos, "MemTotal:       ");
    append_uint(out, sizeof(out), &pos, total_kb);
    append_str(out, sizeof(out), &pos, " kB\nMemFree:        ");
    append_uint(out, sizeof(out), &pos, free_kb);
    append_str(out, sizeof(out), &pos, " kB\nMemUsed:        ");
    append_uint(out, sizeof(out), &pos, used_kb);
    append_str(out, sizeof(out), &pos, " kB\nSwapTotal:            0 kB\nSwapFree:             0 kB\n");
    set_file(system, "meminfo", out);

    pos = 0;
    out[0] = 0;
    append_uptime(out, sizeof(out), &pos);
    append_char(out, sizeof(out), &pos, '\n');
    set_file(system, "uptime", out);

    pos = 0;
    out[0] = 0;
    append_uint(out, sizeof(out), &pos, sys_cpu_percent / 100);
    append_char(out, sizeof(out), &pos, '.');
    append_uint(out, sizeof(out), &pos, sys_cpu_percent % 100);
    append_char(out, sizeof(out), &pos, ' ');
    append_uint(out, sizeof(out), &pos, sys_cpu_percent / 100);
    append_char(out, sizeof(out), &pos, '.');
    append_uint(out, sizeof(out), &pos, (sys_cpu_percent * 7u / 100u) % 100u);
    append_char(out, sizeof(out), &pos, ' ');
    append_uint(out, sizeof(out), &pos, sys_cpu_percent / 100);
    append_str(out, sizeof(out), &pos, " 1/1 -\n");
    set_file(system, "loadavg", out);

    pos = 0;
    out[0] = 0;
    append_str(out, sizeof(out), &pos, "cpu  0 0 0 ");
    append_uint(out, sizeof(out), &pos, uptime_ticks);
    append_str(out, sizeof(out), &pos, " 0 0 0 0 0 0 0 0\nintr ");
    append_uint(out, sizeof(out), &pos, uptime_ticks);
    append_str(out, sizeof(out), &pos, " 0 0 0\nctxt 0\nbtime 0\nprocesses 1\n");
    set_file(system, "stat", out);

    pos = 0;
    out[0] = 0;
    append_str(out, sizeof(out), &pos, "  0:  timer (enabled)\n");
    if (keyboard_device_present && keyboard_device_present())
        append_str(out, sizeof(out), &pos, "  1:  keyboard (enabled)\n");
    append_str(out, sizeof(out), &pos, "  8:  rtc (enabled)\n");
    if (mouse_device_present && mouse_device_present())
        append_str(out, sizeof(out), &pos, " 12:  mouse (enabled)\n");
    int drives = ata_drive_count();
    for (int i = 0; i < drives; i++)
        append_str(out, sizeof(out), &pos, " 14:  ata (enabled)\n");
    set_file(system, "interrupts", out);

    pos = 0;
    out[0] = 0;
    append_str(out, sizeof(out), &pos, "ATA devices detected: ");
    append_uint(out, sizeof(out), &pos, (uint64_t)drives);
    append_char(out, sizeof(out), &pos, '\n');
    for (int i = 0; i < drives; i++) {
        const ata_drive_t* d = ata_drive_get(i);
        if (!d || !d->present) continue;
        append_str(out, sizeof(out), &pos, "ata");
        append_uint(out, sizeof(out), &pos, (uint64_t)i);
        append_str(out, sizeof(out), &pos, " - ");
        append_str(out, sizeof(out), &pos, d->model);
        append_str(out, sizeof(out), &pos, " (");
        append_uint(out, sizeof(out), &pos, d->bytes >> 20);
        append_str(out, sizeof(out), &pos, " MiB, ");
        append_str(out, sizeof(out), &pos, d->ahci ? "AHCI" : "ATA PIO");
        append_str(out, sizeof(out), &pos, ")\n");
    }
    set_file(system, "devices", out);
    set_file(system, "partitions", out);

    pos = 0;
    out[0] = 0;
    append_str(out, sizeof(out), &pos, "Driver            Status\n");
    append_str(out, sizeof(out), &pos, "shkbd             ");
    append_str(out, sizeof(out), &pos, (keyboard_device_present && keyboard_device_present()) ? "loaded" : "absent");
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "shmouse           ");
    append_str(out, sizeof(out), &pos, (mouse_device_present && mouse_device_present()) ? "loaded" : "absent");
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "shata             ");
    append_str(out, sizeof(out), &pos, drives > 0 ? "loaded" : "absent");
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "shnet             ");
    append_str(out, sizeof(out), &pos, (net_has_nic && net_has_nic()) ? "loaded" : "absent");
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "shaudio           ");
    append_str(out, sizeof(out), &pos, (audio_available && audio_available()) ? "loaded" : "absent");
    append_char(out, sizeof(out), &pos, '\n');
    set_file(system, "driver_info", out);

    pos = 0;
    out[0] = 0;
    append_str(out, sizeof(out), &pos, "Subsystem         Type\n");
    append_str(out, sizeof(out), &pos, "sharkfs           built-in\n");
    append_str(out, sizeof(out), &pos, "shproc            built-in\n");
    append_str(out, sizeof(out), &pos, "shnet             built-in\n");
    append_str(out, sizeof(out), &pos, "shinput           built-in\n");
    append_str(out, sizeof(out), &pos, "shaudio           built-in\n");
    append_str(out, sizeof(out), &pos, "sharkapi          built-in\n");
    set_file(system, "modules.info", out);

    pos = 0;
    out[0] = 0;
    append_str(out, sizeof(out), &pos, "# System configuration\nhostname=shark\n");
    append_str(out, sizeof(out), &pos, "boot_mode=");
    append_str(out, sizeof(out), &pos, sysinfo_boot_mode());
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "display=");
    append_uint(out, sizeof(out), &pos, screen_width);
    append_char(out, sizeof(out), &pos, 'x');
    append_uint(out, sizeof(out), &pos, screen_height);
    append_str(out, sizeof(out), &pos, "@32bpp\n");
    append_str(out, sizeof(out), &pos, "desktop=");
    append_str(out, sizeof(out), &pos, (sharkapi_de_available && sharkapi_de_available()) ? "active" : "inactive");
    append_char(out, sizeof(out), &pos, '\n');
    set_file(system, "sysconfig", out);

    pos = 0;
    out[0] = 0;
    append_str(out, sizeof(out), &pos, "# Network status\nnic=");
    append_str(out, sizeof(out), &pos, (net_has_nic && net_has_nic()) ? "present" : "none");
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "dhcp=");
    append_str(out, sizeof(out), &pos, (net_dhcp_status && net_dhcp_status()) ? net_dhcp_status() : "inactive");
    append_char(out, sizeof(out), &pos, '\n');
    set_file(system, "netconfig", out);

    pos = 0;
    out[0] = 0;
    append_str(out, sizeof(out), &pos, "# Ring 0 execution model\nprivilege_level=ring0\n");
    append_str(out, sizeof(out), &pos, "process_isolation=none\naudit_log=/System/syslog\n");
    set_file(system, "security.pol", out);

    set_file(system, "fstab", "ram0  /  sharkfs  defaults  0 0\n");
    set_file(system, "hostname", "shark\n");

    pos = 0;
    out[0] = 0;
    append_str(out, sizeof(out), &pos, "NAME=\"SharkOS\"\nVERSION=\"2\"\nID=sharkos\n");
    append_str(out, sizeof(out), &pos, "PRETTY_NAME=\"SharkOS 2\"\nHOME_URL=\"https://sharkos.lol\"\n");
    set_file(system, "os-release", out);

    set_file(system, "version",
             "SharkOS 2\nCodename: Shark\nKernel: SHKRNL 2\n"
#ifdef SHARKOS_32BIT
             "Arch: i386\n"
#else
             "Arch: x86-64\n"
#endif
             "Shell: nemo-shell\nAPI: SharkAPI 2.0\n");

    pos = 0;
    out[0] = 0;
    append_str(out, sizeof(out), &pos, "SHKRNL version 2 (gcc)\nArchitecture: ");
#ifdef SHARKOS_32BIT
    append_str(out, sizeof(out), &pos, "i386\n");
#else
    append_str(out, sizeof(out), &pos, "x86-64\n");
#endif
    append_str(out, sizeof(out), &pos, "Kernel type: Monolithic\nPreemption: Voluntary\n");
    set_file(system, "Kernel.sys", out);

    pos = 0;
    out[0] = 0;
    append_str(out, sizeof(out), &pos, "SharkOS system specifications\n");
    append_str(out, sizeof(out), &pos, "=============================\n");
    append_str(out, sizeof(out), &pos, "CPU: ");
    {
        char model[64];
        memset(model, 0, sizeof(model));
        get_cpu_model(model);
        append_str(out, sizeof(out), &pos, model);
        append_char(out, sizeof(out), &pos, '\n');
    }
    append_str(out, sizeof(out), &pos, "Memory total: ");
    append_uint(out, sizeof(out), &pos, total_kb);
    append_str(out, sizeof(out), &pos, " kB\nMemory free:  ");
    append_uint(out, sizeof(out), &pos, free_kb);
    append_str(out, sizeof(out), &pos, " kB\nDisplay:      ");
    append_uint(out, sizeof(out), &pos, screen_width);
    append_char(out, sizeof(out), &pos, 'x');
    append_uint(out, sizeof(out), &pos, screen_height);
    append_str(out, sizeof(out), &pos, " @32bpp\nAudio:        ");
    append_str(out, sizeof(out), &pos, (audio_available && audio_available())
               ? (audio_backend_name ? audio_backend_name() : "available") : "unavailable");
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "Network:      ");
    append_str(out, sizeof(out), &pos, (net_has_nic && net_has_nic()) ? "NIC detected" : "no NIC");
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "Keyboard:     ");
    append_str(out, sizeof(out), &pos, (keyboard_device_present && keyboard_device_present()) ? "PS/2 present" : "absent");
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "Mouse:        ");
    append_str(out, sizeof(out), &pos, (mouse_device_present && mouse_device_present()) ? "PS/2 present" : "absent");
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "Boot count:   ");
    append_uint(out, sizeof(out), &pos, boot_number);
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "Boot mode:    ");
    append_str(out, sizeof(out), &pos, sysinfo_boot_mode());
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "Uptime:       ");
    append_uptime(out, sizeof(out), &pos);
    append_str(out, sizeof(out), &pos, " s\n");
    int pcount = 0;
    plugin_t* plist = plugin_get_list ? plugin_get_list(&pcount) : NULL;
    append_str(out, sizeof(out), &pos, "Plugins:      ");
    append_uint(out, sizeof(out), &pos, (uint64_t)(plist ? pcount : 0));
    append_char(out, sizeof(out), &pos, '\n');
    set_file(system, "specs", out);

    pos = 0;
    out[0] = 0;
    append_str(out, sizeof(out), &pos, "Plugins registered: ");
    append_uint(out, sizeof(out), &pos, (uint64_t)(plist ? pcount : 0));
    append_char(out, sizeof(out), &pos, '\n');
    append_str(out, sizeof(out), &pos, "ID  Name                 State    Binary\n");
    for (int i = 0; i < pcount && plist; i++) {
        append_uint(out, sizeof(out), &pos, plist[i].id);
        append_str(out, sizeof(out), &pos, "   ");
        append_str(out, sizeof(out), &pos, plist[i].name);
        for (int k = (int)strlen(plist[i].name); k < 20; k++) append_char(out, sizeof(out), &pos, ' ');
        append_str(out, sizeof(out), &pos, plist[i].loaded ? "loaded  " : "disabled");
        append_str(out, sizeof(out), &pos, "  /System/Bin/");
        append_str(out, sizeof(out), &pos, plist[i].name);
        append_char(out, sizeof(out), &pos, '\n');
    }
    set_file(system, "plugins.info", out);

    if (bin) {
        for (int i = 0; i < sysinfo_plugin_bin_count; i++) {
            set_binary(bin, sysinfo_plugin_bins[i].name,
                       sysinfo_plugin_bins[i].data, sysinfo_plugin_bins[i].size);
        }
    }

    refreshing = false;
}

void sysinfo_init(void) {
    if (initialized) return;
    initialized = true;

    struct fs_node* system = find_node(root, "System");
    struct fs_node* logs = sys_dir("Logs", system);
    struct fs_node* counter = logs ? find_node(logs, "boot_count") : NULL;
    if (counter && counter->content && counter->content_len > 0) {
        uint32_t prev = 0;
        for (int i = 0; i < counter->content_len; i++) {
            char c = counter->content[i];
            if (c >= '0' && c <= '9') prev = prev * 10u + (uint32_t)(c - '0');
        }
        if (prev >= 1 && prev < 1000000) boot_number = prev + 1;
    }

    char line[LINE_MAX];
    size_t pos = 0;
    prefix_tick(line, sizeof(line));
    append_str(line, sizeof(line), &pos, "boot #");
    append_uint(line, sizeof(line), &pos, boot_number);
    append_str(line, sizeof(line), &pos, " started (");
    append_str(line, sizeof(line), &pos, sysinfo_boot_mode());
    append_str(line, sizeof(line), &pos, ")");
    ring_push(boot_ring, &boot_head, &boot_count_ring, line);
    ring_push(syslog_ring, &syslog_head, &syslog_count, line);

    sysinfo_refresh();
}
