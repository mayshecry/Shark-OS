# SharkOS documentation

Curated guides for the current SharkOS build. Patch-by-patch notes have been
folded into the relevant guides instead of accumulating one file per release.

| Guide | Contents |
| --- | --- |
| [INSTALL-AND-CC.md](INSTALL-AND-CC.md) | Desktop installation, erase/reinstall, Explorer, downloads, in-guest `cc`, build and test commands |
| [DESKTOP.md](DESKTOP.md) | Desktop usage, NemoWM/JawsWM, Settings, wallpapers, live video modes, selections, RAM guidance |
| [PLUGIN-API.md](PLUGIN-API.md) | SharkAPI 2.0 reference: DE API, per-window framebuffer/screenshots, input devices, embedded images (`include_image`), plugin lifecycle |
| [SYSTEM-FILES.md](SYSTEM-FILES.md) | Real `/System` state files: systemlogs, kernel call history, specs, boots, plugin count and plugin binaries |
| [STORAGE-AND-DISKS.md](STORAGE-AND-DISKS.md) | ATA/AHCI disk detection, FAT16 mounts, SharkFS snapshots and host toolchain details |
| [DOOM-PORT.md](DOOM-PORT.md) | DoomGeneric + Freedoom port and licensing |
| [REALTEK.md](REALTEK.md) | Supported Realtek NICs, RTL8821CE notes and hardware tests |
| [SERVER-INSTALL.md](SERVER-INSTALL.md) | CLI installation of the Server and Server32 images |
| [SHARKOS-ROUTER.md](SHARKOS-ROUTER.md) | Router subsystem on Server edition |
| [SHARKOS-FIREWALL.md](SHARKOS-FIREWALL.md) | Stateful IPv4 firewall and commands |
| [SHARKOS-CONTAINERS.md](SHARKOS-CONTAINERS.md) | Server container design and current limits |
| [FREEDOOM-COPYRIGHT](FREEDOOM-COPYRIGHT) | Freedoom Phase 1 copyright and license |

`router_ui.html` is the source for the generated router dashboard in
`src/net/router_ui_html.h`.
