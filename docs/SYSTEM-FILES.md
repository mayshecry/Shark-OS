# Real `/System` state files

`/System` is not a collection of hardcoded sample text. The kernel generates
its contents from live state in `src/lib/sysinfo.c` (`sysinfo_init()` and
`sysinfo_refresh()`), called during boot and refreshed whenever a shell
command, plugin state change or SharkAPI DE/framebuffer/input/image call
happens. On installed disks these files are part of the SharkFS snapshot, so
history accumulates and boot count persists across reboots; live ISO sessions
keep them in RAM for the current boot.

## Logs and history

| File | Contents |
| --- | --- |
| `/System/syslog`, `/System/Logs/syslog` | Timestamped system events: boot stages, shell commands, plugin load/unload and registrations |
| `/System/boot.log`, `/System/dmesg`, `/System/Logs/dmesg` | Boot stages with uptime ticks and detected RAM at each stage |
| `/System/kernel_calls`, `/System/Logs/kernel_calls` | Timestamped kernel/SharkAPI call history (DE queries, window framebuffer reads, screenshots, input queries, image lookups/draws, shell commands) |
| `/System/boots` | Boot count, boot mode, RTC date/time, uptime, storage status and the recorded boot stages |
| `/System/Logs/boot_count` | Persisted boot counter used to compute the next boot number |

Timestamps use `uptime_ticks` (`TICKS_PER_SEC = 1000`) as `[seconds.millis]`.
Each ring holds the last 128 entries.

## System specifications

| File | Contents |
| --- | --- |
| `/System/specs` | Consolidated real CPU model, total/free memory, display size, audio backend, NIC status, keyboard/mouse presence, boot count, boot mode, uptime and plugin count |
| `/System/cpuinfo` | CPUID vendor/model/family/stepping/flags and architecture |
| `/System/meminfo` | `MemTotal`, `MemFree`, `MemUsed` from `total_system_memory` and `pmm_free_memory_bytes()` |
| `/System/uptime`, `/System/loadavg`, `/System/stat` | Derived from `uptime_ticks` and `sys_cpu_percent` |
| `/System/devices`, `/System/partitions` | Actual ATA/AHCI device inventory from `ata_drive_count()` / `ata_drive_get()` |
| `/System/interrupts` | Enabled IRQ lines with actual keyboard, mouse and ATA presence |
| `/System/driver_info` | Real load status of keyboard, mouse, ATA, network and audio drivers |
| `/System/modules.info` | Built-in kernel subsystems |
| `/System/sysconfig`, `/System/netconfig`, `/System/security.pol`, `/System/fstab`, `/System/hostname`, `/System/os-release`, `/System/version`, `/System/Kernel.sys` | Live display mode, boot mode, DHCP status, Ring 0 execution model and kernel version |

## Plugins and binaries

* `/System/plugins.info` lists the real count from `plugin_get_list()` plus
  each plugin's ID, name, loaded/disabled state and `/System/Bin/<name>` path.
* `/System/Bin/<name>` contains the actual compiled plugin object bytes,
  generated at build time by `tools/pack_plugin_bins.py` from the plugin
  build outputs (`build/plugin_bins.c`). These are real ELF relocatable
  plugin binaries, not empty stubs or invented payloads.
* `/System/Plugins/` is the auto-detection directory scanned for `.plg`
  files by `plugin_auto_detect()`.

The generated dynamic files have distinct names from the
`/System/Plugins`, `/System/Modules`, `/System/Bin` and `/System/Logs`
directories because SharkFS resolves names case-insensitively.

## Reading them

```sh
cat /System/specs
cat /System/plugins.info
cat /System/kernel_calls
cat /System/boots
ls /System/Bin
```
