#ifndef SYSINFO_H
#define SYSINFO_H

#include <stdint.h>

void sysinfo_init(void);
void sysinfo_boot_stage(const char* stage);
void syslog_write(const char* subsystem, const char* message);
void syscall_record(const char* call, const char* detail);
void sysinfo_refresh(void);
uint32_t sysinfo_boot_count(void);
const char* sysinfo_boot_mode(void);

typedef struct {
    const char* name;
    uint32_t size;
    const uint8_t* data;
} sysinfo_plugin_bin_t;

extern const sysinfo_plugin_bin_t sysinfo_plugin_bins[];
extern const int sysinfo_plugin_bin_count;

#endif
