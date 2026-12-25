PREFIX = 
CC = gcc
HOSTCC ?= gcc
PYTHON ?= python3
AS = as
OBJCOPY = $(PREFIX)objcopy

.DEFAULT_GOAL := all
.SILENT:
$(info [MAKE] Goal: $(if $(strip $(MAKECMDGOALS)),$(MAKECMDGOALS),all))

CFLAGS = -m64 -std=gnu99 -ffreestanding -Os -Wall -Wextra -fno-pie -fno-stack-protector \
         -fno-asynchronous-unwind-tables -mno-red-zone -mgeneral-regs-only \
         -fomit-frame-pointer -fmerge-all-constants -fno-unwind-tables -fno-exceptions \
         -mcmodel=kernel -Iinclude -w
ASFLAGS = --64
LDFLAGS = -m64 -ffreestanding -Os -nostdlib -no-pie -Wl,-m,elf_x86_64 -Wl,-gc-sections -Wl,--strip-all

DIRS = arch drivers drivers/audio fs ui shell lib sharkscript doom flappybird smb pong geometrydash fnaf desktop net browser

all: sharkos.iso.xz

$(DIRS):
	mkdir -p $@

plugins:
	mkdir -p plugins

build:
	mkdir -p build

EMBED_IMAGES ?=
EMBEDDED_IMAGE_SOURCES = $(wildcard plugins/*/*.c)
PLUGIN_BIN_INPUTS = python=plugins/python-interp.o doom=plugins/doom/doom_plugin.o flappybird=plugins/flappybird/flappybird_plugin.o pong=plugins/pong/pong_plugin.o smb=plugins/smb/smb_plugin.o gdash=plugins/geometrydash/geometrydash_plugin.o sharkcube=plugins/sharkcube/sharkcube.plg sharkcraft=plugins/sharkcraft/sharkcraft.plg fnaf=plugins/fnaf/fnaf.plg desktop_tool=plugins/desktop_tool/desktop_tool.o
PLUGIN_BIN_OBJECTS = plugins/python-interp.o plugins/doom/doom_plugin.o plugins/flappybird/flappybird_plugin.o plugins/pong/pong_plugin.o plugins/smb/smb_plugin.o plugins/geometrydash/geometrydash_plugin.o plugins/sharkcube/sharkcube.plg plugins/sharkcraft/sharkcraft.plg plugins/fnaf/fnaf.plg plugins/desktop_tool/desktop_tool.o

plugins/sharkcube:
	mkdir -p plugins/sharkcube

plugins/sharkcraft:
	mkdir -p plugins/sharkcraft

plugins/fnaf:
	mkdir -p plugins/fnaf

boot.o: boot.s
	@printf "  AS  %s\n" "$<"; $(AS) $(ASFLAGS) boot.s -o boot.o

arch/early.o: src/arch/early.c include/kernel.h | arch
	@printf "  CC  %s\n" "$<"; $(CC) -c src/arch/early.c -o arch/early.o $(CFLAGS)

arch/io.o: src/arch/io.c include/kernel.h | arch
	@printf "  CC  %s\n" "$<"; $(CC) -c src/arch/io.c -o arch/io.o $(CFLAGS)

arch/interrupts.o: src/arch/interrupts.c include/kernel.h | arch
	@printf "  CC  %s\n" "$<"; $(CC) -c src/arch/interrupts.c -o arch/interrupts.o $(CFLAGS)

arch/cpu.o: src/arch/cpu.c include/kernel.h | arch
	@printf "  CC  %s\n" "$<"; $(CC) -c src/arch/cpu.c -o arch/cpu.o $(CFLAGS)

arch/mtrr.o: src/arch/mtrr.c include/kernel.h | arch
	@printf "  CC  %s\n" "$<"; $(CC) -c src/arch/mtrr.c -o arch/mtrr.o $(CFLAGS)

drivers/keyboard.o: src/drivers/keyboard.c include/kernel.h | drivers
	@printf "  CC  %s\n" "$<"; $(CC) -c src/drivers/keyboard.c -o drivers/keyboard.o $(CFLAGS)

drivers/pci.o: src/drivers/pci.c include/kernel.h | drivers
	@printf "  CC  %s\n" "$<"; $(CC) -c src/drivers/pci.c -o drivers/pci.o $(CFLAGS)


drivers/audio/audio.o: src/drivers/audio/audio.c include/kernel.h include/audio.h | drivers/audio
	@printf "  CC  %s\n" "$<"; $(CC) -c src/drivers/audio/audio.c -o drivers/audio/audio.o $(CFLAGS)
drivers/audio/mixer.o: src/drivers/audio/mixer.c include/kernel.h include/audio.h | drivers/audio
	@printf "  CC  %s\n" "$<"; $(CC) -c src/drivers/audio/mixer.c -o drivers/audio/mixer.o $(CFLAGS)
drivers/audio/ac97.o: src/drivers/audio/ac97.c include/kernel.h include/audio.h | drivers/audio
	@printf "  CC  %s\n" "$<"; $(CC) -c src/drivers/audio/ac97.c -o drivers/audio/ac97.o $(CFLAGS)
drivers/audio/hda.o: src/drivers/audio/hda.c include/kernel.h include/audio.h | drivers/audio
	@printf "  CC  %s\n" "$<"; $(CC) -c src/drivers/audio/hda.c -o drivers/audio/hda.o $(CFLAGS)
drivers/audio/pcspkr.o: src/drivers/audio/pcspkr.c include/kernel.h include/audio.h | drivers/audio
	@printf "  CC  %s\n" "$<"; $(CC) -c src/drivers/audio/pcspkr.c -o drivers/audio/pcspkr.o $(CFLAGS)
drivers/audio/wav.o: src/drivers/audio/wav.c include/kernel.h include/audio.h | drivers/audio
	@printf "  CC  %s\n" "$<"; $(CC) -c src/drivers/audio/wav.c -o drivers/audio/wav.o $(CFLAGS)


net/r8169.o: src/net/drivers/r8169.c include/kernel.h include/drivers/r8169.h | net
	$(CC) -c $< -o $@ $(CFLAGS)

net/net.o: src/net/net.c include/drivers/r8169.h include/kernel.h include/net.h include/tls.h include/firewall.h | net
	@printf "  CC  %s\n" "$<"; $(CC) -c src/net/net.c -o net/net.o $(CFLAGS)

net/vnic.o: src/net/vnic.c include/kernel.h include/net.h | net
	@printf "  CC  %s\n" "$<"; $(CC) -c src/net/vnic.c -o net/vnic.o $(CFLAGS)

net/firewall.o: src/net/firewall.c include/firewall.h | net
	@printf "  CC  %s\n" "$<"; $(CC) -c src/net/firewall.c -o net/firewall.o $(CFLAGS)

net/crypto.o: src/net/crypto.c include/tls.h | net
	@printf "  CC  %s\n" "$<"; $(CC) -c src/net/crypto.c -o net/crypto.o $(CFLAGS)

net/tls.o: src/net/tls.c include/tls.h | net
	@printf "  CC  %s\n" "$<"; $(CC) -c src/net/tls.c -o net/tls.o $(CFLAGS)

net/httpd.o: src/net/httpd.c include/httpd.h include/ssh.h include/kernel.h include/net.h | net
	@printf "  CC  %s\n" "$<"; $(CC) -c src/net/httpd.c -o net/httpd.o $(CFLAGS)

net/router.o: src/net/router.c include/kernel.h include/net.h include/firewall.h include/router.h | net
	@printf "  CC  %s\n" "$<"; $(CC) -c src/net/router.c -o net/router.o $(CFLAGS)

net/router_http.o: src/net/router_http.c include/kernel.h include/net.h include/httpd.h include/ssh.h include/router.h src/net/router_ui_html.h | net
	@printf "  CC  %s\n" "$<"; $(CC) -c src/net/router_http.c -o net/router_http.o $(CFLAGS)

net/router_cli.o: src/net/router_cli.c include/kernel.h include/net.h include/firewall.h include/router.h | net
	@printf "  CC  %s\n" "$<"; $(CC) -c src/net/router_cli.c -o net/router_cli.o $(CFLAGS)

net/ed25519.o: src/net/ed25519.c include/tls.h include/kernel.h | net
	@printf "  CC  %s\n" "$<"; $(CC) -c src/net/ed25519.c -o net/ed25519.o $(CFLAGS)

net/ssh.o: src/net/ssh.c include/ssh.h include/httpd.h include/server_cli.h include/sftp.h include/kernel.h include/net.h include/tls.h | net
	@printf "  CC  %s\n" "$<"; $(CC) -c src/net/ssh.c -o net/ssh.o $(CFLAGS)

net/sftp.o: src/net/sftp.c include/sftp.h include/kernel.h | net
	@printf "  CC  %s\n" "$<"; $(CC) -c src/net/sftp.c -o net/sftp.o $(CFLAGS)

server-build:
	mkdir -p server-build

server-build/main.o: src/server/main.c include/httpd.h include/ssh.h include/server_console.h include/server_cli.h include/containers.h include/firewall.h include/kernel.h include/net.h | server-build
	@printf "  CC  %s\n" "$<"; $(CC) -c src/server/main.c -o server-build/main.o $(CFLAGS)

server-build/console.o: src/server/console.c include/server_console.h include/term_font16_data.h include/kernel.h | server-build
	@printf "  CC  %s\n" "$<"; $(CC) -c src/server/console.c -o server-build/console.o $(CFLAGS)

server-build/commands.o: src/shell/commands.c include/kernel.h include/sharkscript.h include/imgfetch_data.h include/plugin_manager.h include/doom.h include/net.h include/firewall.h include/router.h include/desktop.h include/theme.h include/ata.h | server-build
	@printf "  CC  %s\n" "$<"; $(CC) -c src/shell/commands.c -o server-build/commands.o $(CFLAGS) -DSERVER_IMAGE -ffunction-sections -fdata-sections

server-build/command_stubs.o: src/server/command_stubs.c include/kernel.h include/desktop.h include/theme.h include/audio.h include/ata.h include/plugin_manager.h include/browser.h | server-build
	@printf "  CC  %s\n" "$<"; $(CC) -c src/server/command_stubs.c -o server-build/command_stubs.o $(CFLAGS)

server-build/containers.o: src/server/containers.c include/containers.h include/kernel.h | server-build
	@printf "  CC  %s\n" "$<"; $(CC) -c src/server/containers.c -o server-build/containers.o $(CFLAGS)

server-build/globals.o: src/server/globals.c include/kernel.h | server-build
	@printf "  CC  %s\n" "$<"; $(CC) -c src/server/globals.c -o server-build/globals.o $(CFLAGS)

server-build/lib.o: src/server/lib.c include/kernel.h | server-build
	@printf "  CC  %s\n" "$<"; $(CC) -c src/server/lib.c -o server-build/lib.o $(CFLAGS)

server-build/interrupts.o: src/server/interrupts.c include/kernel.h | server-build
	@printf "  CC  %s\n" "$<"; $(CC) -c src/server/interrupts.c -o server-build/interrupts.o $(CFLAGS)

drivers/mouse.o: src/drivers/mouse.c include/kernel.h | drivers
	@printf "  CC  %s\n" "$<"; $(CC) -c src/drivers/mouse.c -o drivers/mouse.o $(CFLAGS)

drivers/rtc.o: src/drivers/rtc.c include/kernel.h | drivers
	@printf "  CC  %s\n" "$<"; $(CC) -c src/drivers/rtc.c -o drivers/rtc.o $(CFLAGS)

drivers/ata.o: src/drivers/ata.c src/drivers/ata_identify.h include/kernel.h include/ata.h | drivers
	@printf "  CC  %s\n" "$<"; $(CC) -c src/drivers/ata.c -o drivers/ata.o $(CFLAGS)

fs/fs.o: src/fs/fs.c include/kernel.h | fs
	@printf "  CC  %s\n" "$<"; $(CC) -c src/fs/fs.c -o fs/fs.o $(CFLAGS)

fs/fat16.o: src/fs/fat16.c include/kernel.h include/ata.h | fs
	@printf "  CC  %s\n" "$<"; $(CC) -c src/fs/fat16.c -o fs/fat16.o $(CFLAGS)

ui/terminal.o: src/ui/terminal.c include/kernel.h include/term_font16_data.h include/hot_image_data.h | ui
	@printf "  CC  %s\n" "$<"; $(CC) -c src/ui/terminal.c -o ui/terminal.o $(CFLAGS)

ui/ui.o: src/ui/ui.c include/kernel.h | ui
	@printf "  CC  %s\n" "$<"; $(CC) -c src/ui/ui.c -o ui/ui.o $(CFLAGS)

ui/fastfetch.o: src/ui/fastfetch.c include/kernel.h | ui
	@printf "  CC  %s\n" "$<"; $(CC) -c src/ui/fastfetch.c -o ui/fastfetch.o $(CFLAGS)

ui/mouse.o: src/ui/mouse.c include/kernel.h | ui
	@printf "  CC  %s\n" "$<"; $(CC) -c src/ui/mouse.c -o ui/mouse.o $(CFLAGS)

desktop/bootscreen.o: src/desktop/bootscreen.c include/kernel.h include/desktop.h | desktop
	@printf "  CC  %s\n" "$<"; $(CC) -c src/desktop/bootscreen.c -o desktop/bootscreen.o $(CFLAGS)

desktop/windowmanager.o: src/desktop/windowmanager.c include/kernel.h include/desktop.h | desktop
	@printf "  CC  %s\n" "$<"; $(CC) -c src/desktop/windowmanager.c -o desktop/windowmanager.o $(CFLAGS)

fs/store.o: src/fs/store.c include/store.h include/ata.h include/kernel.h | fs
	$(CC) $(CFLAGS) -O2 -c $< -o $@

fs/install.o: src/fs/install.c include/install.h include/ata.h | fs
	$(CC) $(CFLAGS) -O2 -c $< -o $@

ui/installer.o: src/ui/installer.c include/install.h include/ata.h include/kernel.h | ui
	$(CC) $(CFLAGS) -c $< -o $@

shell/main.o ui/setup.o: include/install.h

ui/setup.o: src/ui/setup.c include/kernel.h include/desktop.h include/theme.h | ui
	@printf "  CC  %s\n" "$<"; $(CC) -c src/ui/setup.c -o ui/setup.o $(CFLAGS)

desktop/tiling.o: src/desktop/tiling.c include/kernel.h include/desktop.h | desktop
	@printf "  CC  %s\n" "$<"; $(CC) -c src/desktop/tiling.c -o desktop/tiling.o $(CFLAGS)

desktop/appwindows.o: src/desktop/appwindows.c include/kernel.h include/desktop.h | desktop
	@printf "  CC  %s\n" "$<"; $(CC) -c src/desktop/appwindows.c -o desktop/appwindows.o $(CFLAGS)

desktop/startmenu.o: src/desktop/startmenu.c include/kernel.h include/desktop.h | desktop
	@printf "  CC  %s\n" "$<"; $(CC) -c src/desktop/startmenu.c -o desktop/startmenu.o $(CFLAGS)

desktop/desktop.o: src/desktop/desktop.c include/kernel.h include/desktop.h include/wallpaper_data.h include/kawaii_wallpaper_data.h include/wallpaper_cottage_data.h include/wallpaper_sakura_data.h include/wallpaper_neko_data.h include/wallpaper_thumbs_data.h | desktop
	@printf "  CC  %s\n" "$<"; $(CC) -c src/desktop/desktop.c -o desktop/desktop.o $(CFLAGS)

desktop/icons.o: src/desktop/icons.c include/kernel.h include/desktop.h include/icon_data.h | desktop
	@printf "  CC  %s\n" "$<"; $(CC) -c src/desktop/icons.c -o desktop/icons.o $(CFLAGS)

desktop/png.o: src/desktop/png.c include/kernel.h | desktop
	@printf "  CC  %s\n" "$<"; $(CC) -c src/desktop/png.c -o desktop/png.o $(CFLAGS)

desktop/gif.o: src/desktop/gif.c include/kernel.h | desktop
	@printf "  CC  %s\n" "$<"; $(CC) -c src/desktop/gif.c -o desktop/gif.o $(CFLAGS)

desktop/jpeg.o: src/desktop/jpeg.c include/kernel.h | desktop
	@printf "  CC  %s\n" "$<"; $(CC) -c src/desktop/jpeg.c -o desktop/jpeg.o $(CFLAGS)

desktop/webp.o: src/desktop/webp.c include/kernel.h | desktop
	@printf "  CC  %s\n" "$<"; $(CC) -c src/desktop/webp.c -o desktop/webp.o $(CFLAGS)

BROWSER_HDRS = include/browser.h include/browser_internal.h include/font.h include/kernel.h include/desktop.h include/win98_theme.h include/theme.h include/net.h

browser/svg.o: src/browser/svg.c $(BROWSER_HDRS) | browser
	@printf "  CC  %s\n" "$<"; $(CC) -c src/browser/svg.c -o browser/svg.o $(CFLAGS)

browser/font.o: src/browser/font.c $(BROWSER_HDRS) include/font_data.h | browser
	@printf "  CC  %s\n" "$<"; $(CC) -c src/browser/font.c -o browser/font.o $(CFLAGS)

browser/html.o: src/browser/html.c $(BROWSER_HDRS) | browser
	@printf "  CC  %s\n" "$<"; $(CC) -c src/browser/html.c -o browser/html.o $(CFLAGS)

browser/css.o: src/browser/css.c $(BROWSER_HDRS) | browser
	@printf "  CC  %s\n" "$<"; $(CC) -c src/browser/css.c -o browser/css.o $(CFLAGS)

browser/layout.o: src/browser/layout.c $(BROWSER_HDRS) | browser
	@printf "  CC  %s\n" "$<"; $(CC) -c src/browser/layout.c -o browser/layout.o $(CFLAGS)

browser/js.o: src/browser/js.c src/browser/js_pool.h $(BROWSER_HDRS) | browser
	@printf "  CC  %s\n" "$<"; $(CC) -c src/browser/js.c -o browser/js.o $(CFLAGS)

browser/browser.o: src/browser/browser.c $(BROWSER_HDRS) | browser
	@printf "  CC  %s\n" "$<"; $(CC) -c src/browser/browser.c -o browser/browser.o $(CFLAGS)

desktop/win98_widgets.o: src/desktop/win98_widgets.c include/kernel.h include/win98_theme.h include/theme.h | desktop
	@printf "  CC  %s\n" "$<"; $(CC) -c src/desktop/win98_widgets.c -o desktop/win98_widgets.o $(CFLAGS)

desktop/theme.o: src/desktop/theme.c include/kernel.h include/desktop.h include/theme.h | desktop
	@printf "  CC  %s\n" "$<"; $(CC) -c src/desktop/theme.c -o desktop/theme.o $(CFLAGS)

desktop/diskmgmt.o: src/desktop/diskmgmt.c include/kernel.h include/desktop.h include/ata.h | desktop
	@printf "  CC  %s\n" "$<"; $(CC) -c src/desktop/diskmgmt.c -o desktop/diskmgmt.o $(CFLAGS)

shell/commands.o: src/shell/commands.c include/kernel.h include/sharkscript.h include/imgfetch_data.h include/ata.h include/desktop.h include/firewall.h include/router.h | shell
	@printf "  CC  %s\n" "$<"; $(CC) -c src/shell/commands.c -o shell/commands.o $(CFLAGS)

shell/spkg.o: src/shell/spkg.c include/kernel.h include/plugin_manager.h | shell
	@printf "  CC  %s\n" "$<"; $(CC) -c src/shell/spkg.c -o shell/spkg.o $(CFLAGS)

shell/main.o: src/shell/main.c include/kernel.h include/desktop.h include/plugin_manager.h include/geometrydash.h include/net.h | shell
	@printf "  CC  %s\n" "$<"; $(CC) -c src/shell/main.c -o shell/main.o $(CFLAGS)

shell/lite.o: src/shell/lite.c include/kernel.h include/net.h | shell
	@printf "  CC  %s\n" "$<"; $(CC) -c src/shell/lite.c -o shell/lite.o $(CFLAGS)

lib/lib.o: src/lib/lib.c include/kernel.h | lib
	@printf "  CC  %s\n" "$<"; $(CC) -c src/lib/lib.c -o lib/lib.o $(CFLAGS)

lib/globals.o: src/lib/globals.c include/kernel.h | lib
	@printf "  CC  %s\n" "$<"; $(CC) -c src/lib/globals.c -o lib/globals.o $(CFLAGS)

lib/pmm.o: src/lib/pmm.c include/kernel.h | lib
	@printf "  CC  %s\n" "$<"; $(CC) -c src/lib/pmm.c -o lib/pmm.o $(CFLAGS)

lib/elf.o: src/lib/elf.c include/kernel.h | lib
	@printf "  CC  %s\n" "$<"; $(CC) -c src/lib/elf.c -o lib/elf.o $(CFLAGS)

lib/sharkapi.o: src/lib/sharkapi.c include/kernel.h include/sharkapi.h | lib
	@printf "  CC  %s\n" "$<"; $(CC) -c src/lib/sharkapi.c -o lib/sharkapi.o $(CFLAGS)

lib/plugin_manager.o: src/lib/plugin_manager.c include/kernel.h include/plugin_manager.h | lib
	@printf "  CC  %s\n" "$<"; $(CC) -c src/lib/plugin_manager.c -o lib/plugin_manager.o $(CFLAGS)

plugins/python-interp.o: plugins/python-interp/python.c include/sharkapi.h include/plugin_manager.h | plugins
	@printf "  CC  %s\n" "$<"; $(CC) -c plugins/python-interp/python.c -o plugins/python-interp.o $(CFLAGS)

plugins/doom/doom_plugin.o: plugins/doom/doom_plugin.c include/sharkapi.h include/plugin_manager.h include/doom.h | plugins/doom
	@printf "  CC  %s\n" "$<"; $(CC) -c plugins/doom/doom_plugin.c -o plugins/doom/doom_plugin.o $(CFLAGS)

plugins/flappybird/flappybird_plugin.o: plugins/flappybird/flappybird_plugin.c include/sharkapi.h include/plugin_manager.h include/flappybird.h | plugins/flappybird
	@printf "  CC  %s\n" "$<"; $(CC) -c plugins/flappybird/flappybird_plugin.c -o plugins/flappybird/flappybird_plugin.o $(CFLAGS)

plugins/pong/pong_plugin.o: plugins/pong/pong_plugin.c include/sharkapi.h include/plugin_manager.h include/pong.h | plugins/pong
	@printf "  CC  %s\n" "$<"; $(CC) -c plugins/pong/pong_plugin.c -o plugins/pong/pong_plugin.o $(CFLAGS)

plugins/smb/smb_plugin.o: plugins/smb/smb_plugin.c include/sharkapi.h include/plugin_manager.h include/smb.h | plugins/smb
	@printf "  CC  %s\n" "$<"; $(CC) -c plugins/smb/smb_plugin.c -o plugins/smb/smb_plugin.o $(CFLAGS)

plugins/geometrydash/geometrydash_plugin.o: plugins/geometrydash/geometrydash_plugin.c include/sharkapi.h include/plugin_manager.h include/geometrydash.h | plugins/geometrydash
	@printf "  CC  %s\n" "$<"; $(CC) -c plugins/geometrydash/geometrydash_plugin.c -o plugins/geometrydash/geometrydash_plugin.o $(CFLAGS)

plugins/sharkcube/sharkcube_plugin.o: plugins/sharkcube/sharkcube_plugin.c include/sharkapi.h include/desktop.h | plugins/sharkcube
	@printf "  CC  %s\n" "$<"; $(CC) -DSHARKCUBE_BUILTIN -c plugins/sharkcube/sharkcube_plugin.c -o plugins/sharkcube/sharkcube_plugin.o $(CFLAGS)

plugins/sharkcube/sharkcube.plg: plugins/sharkcube/sharkcube_plugin.c include/sharkapi.h | plugins/sharkcube
	@printf "  CC  %s\n" "$<"; $(CC) -c plugins/sharkcube/sharkcube_plugin.c -o plugins/sharkcube/sharkcube.plg $(CFLAGS)

plugins/sharkcraft/sharkcraft_plugin.o: plugins/sharkcraft/sharkcraft_plugin.c include/sharkapi.h include/desktop.h | plugins/sharkcraft
	@printf "  CC  %s\n" "$<"; $(CC) -DSHARKCRAFT_BUILTIN -c plugins/sharkcraft/sharkcraft_plugin.c -o plugins/sharkcraft/sharkcraft_plugin.o $(CFLAGS) -O2 -fwrapv

plugins/sharkcraft/sharkcraft.plg: plugins/sharkcraft/sharkcraft_plugin.c include/sharkapi.h include/desktop.h | plugins/sharkcraft
	@printf "  CC  %s\n" "$<"; $(CC) -c plugins/sharkcraft/sharkcraft_plugin.c -o plugins/sharkcraft/sharkcraft.plg $(CFLAGS) -O2 -fwrapv

plugins/fnaf/fnaf_plugin.o: plugins/fnaf/fnaf_plugin.c include/sharkapi.h include/plugin_manager.h include/fnaf.h | plugins/fnaf
	@printf "  CC  %s\n" "$<"; $(CC) -DFNAF_BUILTIN -c plugins/fnaf/fnaf_plugin.c -o plugins/fnaf/fnaf_plugin.o $(CFLAGS)

plugins/fnaf/fnaf.plg: plugins/fnaf/fnaf_plugin.c include/sharkapi.h include/fnaf.h | plugins/fnaf
	@printf "  CC  %s\n" "$<"; $(CC) -c plugins/fnaf/fnaf_plugin.c -o plugins/fnaf/fnaf.plg $(CFLAGS)


lib/sharkapi_de.o: src/lib/sharkapi_de.c include/kernel.h include/desktop.h include/sharkapi.h include/sysinfo.h | lib
	@printf "  CC  %s\n" "$<"; $(CC) -c $< -o $@ $(CFLAGS)

lib/sharkapi_input.o: src/lib/sharkapi_input.c include/kernel.h include/sharkapi.h include/sysinfo.h | lib
	@printf "  CC  %s\n" "$<"; $(CC) -c $< -o $@ $(CFLAGS)

lib/sharkapi_images.o: src/lib/sharkapi_images.c include/kernel.h include/sharkapi.h include/sysinfo.h | lib
	@printf "  CC  %s\n" "$<"; $(CC) -c $< -o $@ $(CFLAGS)

lib/sysinfo.o: src/lib/sysinfo.c include/kernel.h include/ata.h include/plugin_manager.h include/store.h include/sysinfo.h | lib
	@printf "  CC  %s\n" "$<"; $(CC) -c $< -o $@ $(CFLAGS)

plugins/desktop_tool/desktop_tool.o: plugins/desktop_tool/desktop_tool.c include/sharkapi.h | plugins/desktop_tool
	@printf "  CC  %s\n" "$<"; $(CC) -c $< -o $@ $(CFLAGS)

plugins/desktop_tool/desktop_tool.plg: plugins/desktop_tool/desktop_tool.c include/sharkapi.h | plugins/desktop_tool
	@printf "  CC  %s\n" "$<"; $(CC) -c $< -o $@ $(CFLAGS)

plugins/desktop_tool:
	mkdir -p plugins/desktop_tool

build/embedded_images.c: FORCE tools/pack_images.py $(EMBEDDED_IMAGE_SOURCES) $(EMBED_IMAGES) Makefile | build host-python
	"$(PYTHON)" tools/pack_images.py $@ $(EMBEDDED_IMAGE_SOURCES) $(EMBED_IMAGES)

build/embedded_images.o: build/embedded_images.c include/sharkapi.h | build
	@printf "  CC  %s\n" "$<"; $(CC) -c $< -o $@ $(CFLAGS)

build/plugin_bins.c: FORCE tools/pack_plugin_bins.py $(PLUGIN_BIN_OBJECTS) Makefile | build host-python
	"$(PYTHON)" tools/pack_plugin_bins.py $@ $(PLUGIN_BIN_INPUTS)

build/plugin_bins.o: build/plugin_bins.c include/sysinfo.h | build
	@printf "  CC  %s\n" "$<"; $(CC) -c $< -o $@ $(CFLAGS)

DOOM_ENGINE_SOURCES = $(wildcard src/doom/engine/*.c)
DOOM_ENGINE_OBJECTS = $(patsubst src/doom/engine/%.c,doom/engine/%.o,$(DOOM_ENGINE_SOURCES))
DOOM_ENGINE_HEADERS = $(wildcard src/doom/engine/*.h)
DOOM_OBJECTS = doom/doom.o doom/sharkos_system.o doom/doom_stdio.o doom/jump.o doom/freedoom_wad.o $(DOOM_ENGINE_OBJECTS)
DOOM_CFLAGS = $(filter-out -mgeneral-regs-only,$(CFLAGS)) -ffunction-sections -fdata-sections -fno-builtin -Isrc/doom/engine -DNORMALUNIX -DLINUX -DSNDSERV -D_DEFAULT_SOURCE -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200

doom/doom.o: src/doom/doom.c include/kernel.h include/doom.h include/desktop.h $(DOOM_ENGINE_HEADERS) | doom
	@printf "  CC  %s\n" "$<"; $(CC) -c $< -o $@ $(DOOM_CFLAGS)

doom/sharkos_system.o: src/doom/sharkos_system.c include/doom.h $(DOOM_ENGINE_HEADERS) | doom
	@printf "  CC  %s\n" "$<"; $(CC) -c $< -o $@ $(DOOM_CFLAGS)

doom/doom_stdio.o: src/doom/doom_stdio.c | doom
	@printf "  CC  %s\n" "$<"; $(CC) -c $< -o $@ $(DOOM_CFLAGS)

doom/engine/%.o: src/doom/engine/%.c $(DOOM_ENGINE_HEADERS) Makefile
	mkdir -p $(dir $@)
	@printf "  CC  %s\n" "$<"; $(CC) -c $< -o $@ $(DOOM_CFLAGS)

doom/jump.o: src/doom/doom_jump.s | doom
	@printf "  AS  %s\n" "$<"; $(AS) $(ASFLAGS) $< -o $@

doom/data.wz: assets/freedoom1.wad tools/pack_wad.py | doom host-python
	"$(PYTHON)" tools/pack_wad.py $< $@

doom/freedoom_wad.o: src/doom/freedoom_wad.s doom/data.wz | doom
	@printf "  AS  %s\n" "$<"; $(AS) $(ASFLAGS) $< -o $@

flappybird/flappybird.o: src/flappybird/flappybird.c include/kernel.h include/flappybird.h | flappybird
	@printf "  CC  %s\n" "$<"; $(CC) -c src/flappybird/flappybird.c -o flappybird/flappybird.o $(CFLAGS)

pong/pong.o: src/pong/pong.c include/kernel.h include/pong.h | pong
	@printf "  CC  %s\n" "$<"; $(CC) -c src/pong/pong.c -o pong/pong.o $(CFLAGS)

smb/smb.o: src/smb/smb.c include/kernel.h include/smb.h | smb
	@printf "  CC  %s\n" "$<"; $(CC) -c src/smb/smb.c -o smb/smb.o $(CFLAGS)

geometrydash/geometrydash.o: src/geometrydash/geometrydash.c include/kernel.h include/geometrydash.h | geometrydash
	@printf "  CC  %s\n" "$<"; $(CC) -c src/geometrydash/geometrydash.c -o geometrydash/geometrydash.o $(CFLAGS)

fnaf/fnaf.o: src/fnaf/fnaf.c include/kernel.h include/fnaf.h | fnaf
	@printf "  CC  %s\n" "$<"; $(CC) -c src/fnaf/fnaf.c -o fnaf/fnaf.o $(CFLAGS)

sharkscript/shs.o: src/sharkscript/shs.c include/kernel.h include/sharkscript.h | sharkscript
	@printf "  CC  %s\n" "$<"; $(CC) -c src/sharkscript/shs.c -o sharkscript/shs.o $(CFLAGS)

cc-build/native.o: src/cc/compiler.c src/cc/port.c src/cc/port.h src/cc/sections.ld tools/build_native_cc.sh vendor/SHA256SUMS vendor/tinycc.tar.bz2 vendor/musl.tar.gz
	+CC="$(CC)" /bin/sh tools/build_native_cc.sh

cc-build/headers.inc: cc-build/native.o tools/cc_headers.py include/sharkapi.h
	"$(PYTHON)" tools/cc_headers.py

cc-build/driver.o: src/cc/driver.c src/cc/port.h cc-build/headers.inc
	$(CC) $(CFLAGS) -Icc-build -c $< -o $@

cc-build/app.o: src/cc/app.c src/cc/app.h
	mkdir -p cc-build
	$(CC) $(CFLAGS) -c $< -o $@

shell/commands.o: src/cc/port.h src/cc/app.h

sharkos.bin sharkos-uefi.bin: cc-build/native.o cc-build/driver.o cc-build/app.o Makefile boot.o arch/early.o arch/io.o arch/interrupts.o arch/cpu.o arch/mtrr.o drivers/keyboard.o drivers/pci.o \
             drivers/mouse.o drivers/rtc.o drivers/ahci.o drivers/ata.o drivers/audio/audio.o drivers/audio/mixer.o drivers/audio/ac97.o drivers/audio/hda.o drivers/audio/pcspkr.o drivers/audio/wav.o fs/fs.o fs/fat16.o fs/install.o fs/store.o ui/installer.o ui/terminal.o ui/ui.o ui/setup.o ui/fastfetch.o ui/mouse.o \
             shell/commands.o shell/spkg.o shell/main.o shell/lite.o \
             lib/lib.o lib/globals.o lib/pmm.o lib/elf.o lib/sharkapi.o lib/sharkapi_de.o lib/sharkapi_input.o lib/sharkapi_images.o lib/sysinfo.o lib/plugin_manager.o build/embedded_images.o build/plugin_bins.o \
             plugins/python-interp.o plugins/doom/doom_plugin.o plugins/flappybird/flappybird_plugin.o plugins/pong/pong_plugin.o plugins/smb/smb_plugin.o plugins/geometrydash/geometrydash_plugin.o plugins/sharkcube/sharkcube_plugin.o plugins/sharkcraft/sharkcraft_plugin.o plugins/fnaf/fnaf_plugin.o plugins/desktop_tool/desktop_tool.o sharkscript/shs.o $(DOOM_OBJECTS) flappybird/flappybird.o pong/pong.o smb/smb.o geometrydash/geometrydash.o fnaf/fnaf.o \
             desktop/bootscreen.o desktop/windowmanager.o desktop/appwindows.o desktop/tiling.o desktop/startmenu.o desktop/desktop.o desktop/icons.o desktop/win98_widgets.o desktop/theme.o desktop/diskmgmt.o desktop/png.o desktop/gif.o desktop/jpeg.o desktop/webp.o browser/svg.o net/net.o net/r8169.o net/vnic.o net/firewall.o net/router.o net/router_http.o net/router_cli.o net/crypto.o net/tls.o \
             browser/html.o browser/css.o browser/layout.o browser/js.o browser/browser.o browser/font.o linker.ld
	@printf "  LD  %s\n" "$@"; $(CC) $(if $(filter sharkos-uefi.bin,$@),-Xlinker --defsym=shark_load_base=0x1000000) -T linker.ld -o $@ $(LDFLAGS) cc-build/native.o cc-build/driver.o cc-build/app.o boot.o arch/early.o arch/io.o arch/interrupts.o arch/cpu.o arch/mtrr.o \
		drivers/keyboard.o drivers/pci.o drivers/mouse.o drivers/rtc.o drivers/ahci.o drivers/ata.o drivers/audio/audio.o drivers/audio/mixer.o drivers/audio/ac97.o drivers/audio/hda.o drivers/audio/pcspkr.o drivers/audio/wav.o fs/fs.o fs/fat16.o fs/install.o fs/store.o ui/installer.o ui/terminal.o ui/ui.o ui/setup.o \
		ui/fastfetch.o ui/mouse.o shell/commands.o shell/spkg.o shell/main.o shell/lite.o lib/lib.o lib/globals.o lib/pmm.o lib/elf.o lib/sharkapi.o lib/sharkapi_de.o lib/sharkapi_input.o lib/sharkapi_images.o lib/sysinfo.o lib/plugin_manager.o build/embedded_images.o build/plugin_bins.o plugins/python-interp.o plugins/doom/doom_plugin.o plugins/flappybird/flappybird_plugin.o plugins/pong/pong_plugin.o plugins/smb/smb_plugin.o plugins/geometrydash/geometrydash_plugin.o plugins/sharkcube/sharkcube_plugin.o plugins/sharkcraft/sharkcraft_plugin.o plugins/fnaf/fnaf_plugin.o plugins/desktop_tool/desktop_tool.o sharkscript/shs.o $(DOOM_OBJECTS) flappybird/flappybird.o pong/pong.o smb/smb.o geometrydash/geometrydash.o fnaf/fnaf.o \
		desktop/bootscreen.o desktop/windowmanager.o desktop/appwindows.o desktop/tiling.o desktop/startmenu.o desktop/desktop.o desktop/icons.o desktop/win98_widgets.o desktop/theme.o desktop/diskmgmt.o desktop/png.o desktop/gif.o desktop/jpeg.o desktop/webp.o browser/svg.o net/net.o net/r8169.o net/vnic.o net/firewall.o net/router.o net/router_http.o net/router_cli.o net/crypto.o net/tls.o \
		browser/html.o browser/css.o browser/layout.o browser/js.o browser/browser.o browser/font.o -lgcc

LIMINE_DIR ?= limine
LIMINE_BIOS_ASSETS = $(LIMINE_DIR)/limine $(LIMINE_DIR)/limine-bios.sys $(LIMINE_DIR)/limine-bios-cd.bin
LIMINE_UEFI_ASSETS = $(LIMINE_DIR)/limine-uefi-cd.bin $(LIMINE_DIR)/BOOTX64.EFI $(LIMINE_DIR)/BOOTIA32.EFI

SERVER32_C_SOURCES = src/drivers/ahci.c src/drivers/ata.c src/fs/install.c src/fs/store.c src/arch/early.c src/arch/cpu.c src/arch/io32.c src/arch/div64.c src/drivers/pci.c src/fs/fs.c src/lib/pmm.c src/server/main.c src/server/containers.c src/server/globals.c src/server/lib.c src/server/interrupts.c src/server/console.c src/server/command_stubs.c src/shell/commands.c src/net/net.c src/net/drivers/r8169.c src/net/crypto.c src/net/tls.c src/net/httpd.c src/net/ed25519.c src/net/ssh.c src/net/sftp.c src/net/vnic.c src/net/firewall.c src/net/router.c src/net/router_http.c src/net/router_cli.c
SERVER32_OBJECTS = $(patsubst src/%.c,server32-build/%.o,$(SERVER32_C_SOURCES))
SERVER32_CFLAGS = -m32 -march=i386 -std=gnu99 -ffreestanding -Os -Wall -Wextra -fno-pie -fno-pic -fno-stack-protector -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-exceptions -fomit-frame-pointer -fno-builtin -mno-sse -mno-mmx -Iinclude -DSERVER_IMAGE -DSHARKOS_32BIT -ffunction-sections -fdata-sections -w
SERVER32_LDFLAGS = -m32 -ffreestanding -Os -nostdlib -no-pie -Wl,-m,elf_i386 -Wl,-gc-sections -Wl,--strip-all

server32-build/%.o: src/%.c include/kernel.h Makefile
	mkdir -p $(dir $@)
	@printf "  CC  %s\n" "$<"; $(CC) -c $< -o $@ $(SERVER32_CFLAGS)

server32-build/server/main.o server32-build/server/containers.o: include/containers.h
server32-build/server/main.o: include/firewall.h include/router.h
server32-build/shell/commands.o: include/firewall.h include/router.h
server32-build/net/router.o server32-build/net/router_http.o server32-build/net/router_cli.o: include/router.h
server32-build/net/router_http.o: src/net/router_ui_html.h
server32-build/net/drivers/r8169.o server32-build/net/net.o: include/drivers/r8169.h
server32-build/net/net.o: include/firewall.h
server32-build/server/console.o: include/term_font16_data.h

server32-build/boot.o: boot32.s
	mkdir -p server32-build
	@printf "  AS  %s\n" "$<"; $(AS) --32 boot32.s -o $@

sharkos-server32.bin: Makefile boot32.s linker32.ld $(SERVER32_OBJECTS) server32-build/boot.o
	@printf "  LD  %s\n" "$@"; $(CC) -m32 -T linker32.ld -o $@ $(SERVER32_LDFLAGS) server32-build/boot.o $(SERVER32_OBJECTS)

sharkos-server32.iso: tools/server_image.py tools/install_image.py sharkos-server32.bin limine-server32.conf Makefile $(LIMINE_BIOS_ASSETS) | host-python host-limine
	mkdir -p isodir-server32/boot/limine
	cp sharkos-server32.bin isodir-server32/boot/sharkos-server32.bin
	cp $(LIMINE_DIR)/limine-bios.sys isodir-server32/boot/limine/
	cp $(LIMINE_DIR)/limine-bios-cd.bin isodir-server32/boot/limine/
	"$(PYTHON)" tools/server_image.py limine-server32.conf isodir-server32 $(LIMINE_DIR)/limine install-build-server32
	@printf "  ISO %s\n" "$@"; xorriso -as mkisofs -quiet -R -r -J -b boot/limine/limine-bios-cd.bin -no-emul-boot -boot-load-size 4 -boot-info-table -partition_offset 16 --protective-msdos-label isodir-server32 -o sharkos-server32.iso
	$(LIMINE_DIR)/limine bios-install sharkos-server32.iso

server32: sharkos-server32.iso.xz

sharkos-server.bin sharkos-server-uefi.bin: Makefile boot.o arch/early.o arch/io.o arch/cpu.o drivers/pci.o drivers/ahci.o drivers/ata.o fs/install.o fs/store.o fs/fs.o lib/pmm.o server-build/main.o server-build/globals.o server-build/lib.o server-build/interrupts.o server-build/console.o server-build/commands.o server-build/command_stubs.o server-build/containers.o net/net.o net/r8169.o net/vnic.o net/firewall.o net/router.o net/router_http.o net/router_cli.o net/crypto.o net/tls.o net/httpd.o net/ed25519.o net/ssh.o net/sftp.o linker.ld
	@printf "  LD  %s\n" "$@"; $(CC) $(if $(filter sharkos-server-uefi.bin,$@),-Xlinker --defsym=shark_load_base=0x1000000) -T linker.ld -o $@ $(LDFLAGS) boot.o arch/early.o arch/io.o arch/cpu.o drivers/pci.o drivers/ahci.o drivers/ata.o fs/install.o fs/store.o fs/fs.o lib/pmm.o server-build/main.o server-build/globals.o server-build/lib.o server-build/interrupts.o server-build/console.o server-build/commands.o server-build/command_stubs.o server-build/containers.o net/net.o net/r8169.o net/vnic.o net/firewall.o net/router.o net/router_http.o net/router_cli.o net/crypto.o net/tls.o net/httpd.o net/ed25519.o net/ssh.o net/sftp.o -lgcc

sharkos-server.iso: tools/server_image.py tools/install_image.py sharkos-server-uefi.bin sharkos-server.bin limine-server.conf Makefile $(LIMINE_BIOS_ASSETS) $(LIMINE_UEFI_ASSETS) | host-python host-limine
	mkdir -p isodir-server/boot/limine
	mkdir -p isodir-server/EFI/BOOT
	cp sharkos-server.bin isodir-server/boot/sharkos-server.bin
	cp sharkos-server-uefi.bin isodir-server/boot/
	cp $(LIMINE_DIR)/limine-bios.sys isodir-server/boot/limine/
	cp $(LIMINE_DIR)/limine-bios-cd.bin isodir-server/boot/limine/
	cp $(LIMINE_DIR)/limine-uefi-cd.bin isodir-server/boot/limine/
	cp $(LIMINE_DIR)/BOOTX64.EFI isodir-server/EFI/BOOT/BOOTX64.EFI
	cp $(LIMINE_DIR)/BOOTIA32.EFI isodir-server/EFI/BOOT/BOOTIA32.EFI
	"$(PYTHON)" tools/server_image.py limine-server.conf isodir-server $(LIMINE_DIR)/limine install-build-server
	@printf "  ISO %s\n" "$@"; xorriso -as mkisofs -quiet -R -r -J \
		-b boot/limine/limine-bios-cd.bin \
		-no-emul-boot -boot-load-size 4 -boot-info-table \
		--efi-boot boot/limine/limine-uefi-cd.bin \
		-efi-boot-part --efi-boot-image --protective-msdos-label \
		isodir-server -o sharkos-server.iso
	$(LIMINE_DIR)/limine bios-install sharkos-server.iso

server: sharkos-server.iso.xz

sharkos.iso: tools/pack_install_refs.py licenses/TinyCC-LGPL-2.1.txt licenses/musl-COPYRIGHT.txt tools/live_config.py tools/install_image.py Makefile sharkos.bin sharkos-uefi.bin limine.conf $(LIMINE_BIOS_ASSETS) $(LIMINE_UEFI_ASSETS) plugins/sharkcube/sharkcube.plg plugins/sharkcraft/sharkcraft.plg plugins/fnaf/fnaf.plg plugins/desktop_tool/desktop_tool.plg
	mkdir -p isodir/boot/limine
	mkdir -p isodir/boot
	mkdir -p isodir/EFI/BOOT
	mkdir -p isodir/licenses
	cp licenses/TinyCC-LGPL-2.1.txt licenses/musl-COPYRIGHT.txt isodir/licenses/
	mkdir -p isodir/System/Plugins
	mkdir -p isodir/pc
	rm -f isodir/boot/sharkos.gz isodir/boot/sharkos.bin
	cp limine.conf isodir/boot/limine/limine.conf
	cp limine.conf isodir/limine.conf
	cp limine.conf isodir/boot/limine/limine.cfg
	cp limine.conf isodir/limine.cfg
	cp limine.conf isodir/boot/limine.cfg
	cp $(LIMINE_DIR)/limine-bios.sys isodir/boot/limine/
	cp $(LIMINE_DIR)/limine-bios-cd.bin isodir/boot/limine/
	cp $(LIMINE_DIR)/limine-uefi-cd.bin isodir/boot/limine/
	cp $(LIMINE_DIR)/BOOTX64.EFI isodir/EFI/BOOT/BOOTX64.EFI
	cp $(LIMINE_DIR)/BOOTIA32.EFI isodir/EFI/BOOT/BOOTIA32.EFI
	@echo "# SharkOS Plugins Directory" > isodir/System/Plugins/README.txt
	@echo "Place plugin binaries here" >> isodir/System/Plugins/README.txt
	cp plugins/flappybird/flappybird_plugin.o isodir/System/Plugins/flappybird.plg
	cp plugins/doom/doom_plugin.o isodir/System/Plugins/doom.plg
	cp plugins/pong/pong_plugin.o isodir/System/Plugins/pong.plg
	cp plugins/smb/smb_plugin.o isodir/System/Plugins/smb.plg
	cp plugins/geometrydash/geometrydash_plugin.o isodir/System/Plugins/gdash.plg
	cp plugins/sharkcube/sharkcube.plg isodir/System/Plugins/sharkcube.plg
	cp plugins/sharkcraft/sharkcraft.plg isodir/System/Plugins/sharkcraft.plg
	cp plugins/fnaf/fnaf.plg isodir/System/Plugins/fnaf.plg
	cp plugins/desktop_tool/desktop_tool.plg isodir/System/Plugins/desktop_tool.plg
	cp pc/9fc3fc59d52dc24748feb8836feded7e.png isodir/pc/
	mkdir -p install-build
	rm -f isodir/boot/install.pack.gz isodir/boot/install.pack isodir/boot/sharkos.bin
	rm -f isodir/boot/sharkos-uefi.gz
	cp sharkos-uefi.bin isodir/boot/desktop.bin
	"$(PYTHON)" tools/live_config.py limine.conf isodir disk
	"$(PYTHON)" tools/install_image.py isodir $(LIMINE_DIR)/limine install-build/install.pack
	gzip -n -6 -c isodir/boot/desktop.bin > isodir/boot/sharkos-uefi.gz
	rm -f isodir/boot/desktop.bin
	"$(PYTHON)" tools/pack_install_refs.py install-build/install.pack sharkos-uefi.bin isodir/boot/install.pack.gz
	"$(PYTHON)" tools/live_config.py limine.conf isodir live
	@printf "  ISO %s\n" "$@"; xorriso -as mkisofs -quiet -R -r -J \
		-b boot/limine/limine-bios-cd.bin \
		-no-emul-boot -boot-load-size 4 -boot-info-table \
		--efi-boot boot/limine/limine-uefi-cd.bin \
		-efi-boot-part --efi-boot-image --protective-msdos-label \
		isodir -o sharkos.iso
	$(LIMINE_DIR)/limine bios-install sharkos.iso

clean:
	@printf "[CLEAN] Removing generated build outputs\n"
	rm -rf build cc-build install-build-server install-build-server32 install-build isodir isodir-server isodir-server32 server server-build server32-build arch drivers fs ui shell lib sharkscript doom flappybird pong smb geometrydash fnaf desktop net browser
	rm -f *.iso.xz *.iso.xz.tmp *.o sharkos-server-uefi.bin sharkos-uefi.bin sharkos.bin sharkos.iso sharkos-server.bin sharkos-server.iso sharkos-server32.bin sharkos-server32.iso sharkscript plugins/*.o plugins/flappybird/*.o plugins/pong/*.o plugins/smb/*.o plugins/geometrydash/*.o plugins/sharkcube/*.o plugins/sharkcube/*.plg plugins/sharkcraft/*.o plugins/sharkcraft/*.plg plugins/fnaf/*.o plugins/fnaf/*.plg plugins/desktop_tool/*.o plugins/desktop_tool/*.plg

.PHONY: all clean server server32 $(DIRS)
gcc-info:
	$(HOSTCC) --version
	$(HOSTCC) -dumpmachine

sharkcc: gcc-info
	tools/sharkcc tools/gcc_smoke.c /tmp/sharkos-gcc-smoke.o
	readelf -h /tmp/sharkos-gcc-smoke.o
	rm -f /tmp/sharkos-gcc-smoke.o

test-vnic:
	@printf "  TEST %s\n" "$@"; $(HOSTCC) -fno-builtin -std=gnu99 -Iinclude tests/net_vnic_test.c src/net/vnic.c -o /tmp/sharkos-vnic-test
	/tmp/sharkos-vnic-test
	rm -f /tmp/sharkos-vnic-test

test-firewall:
	@printf "  TEST %s\n" "$@"; $(HOSTCC) -fno-builtin -std=gnu99 -Iinclude tests/firewall_test.c src/net/firewall.c -o /tmp/sharkos-firewall-test
	/tmp/sharkos-firewall-test
	rm -f /tmp/sharkos-firewall-test

test-sftp:
	@printf "  TEST %s\n" "$@"; $(HOSTCC) -fno-builtin -std=gnu99 -Iinclude tests/sftp_test.c src/net/sftp.c src/fs/fs.c -o /tmp/sharkos-sftp-test
	/tmp/sharkos-sftp-test
	rm -f /tmp/sharkos-sftp-test

test-router:
	@printf "  TEST %s\n" "$@"; $(HOSTCC) -fno-builtin -std=gnu99 -Iinclude tests/router_test.c src/net/router.c src/net/router_cli.c src/net/firewall.c -o /tmp/sharkos-router-test
	/tmp/sharkos-router-test
	"$(PYTHON)" -c "import json; json.load(open('/tmp/sharkos-router-status.json')); print('  JSON status payload is valid')"
	rm -f /tmp/sharkos-router-test /tmp/sharkos-router-status.json

router-ui:
	@printf "  GEN src/net/router_ui_html.h\n"
	"$(PYTHON)" tools/gen_router_ui.py

.PHONY: gcc-info sharkcc test-vnic test-firewall test-sftp test-router router-ui

test-native-cc: cc-build/driver.o cc-build/native.o
	$(HOSTCC) -no-pie -Isrc/cc tests/native_cc.c $^ -o cc-build/test-native
	cc-build/test-native cc-build/test-object.o
	$(HOSTCC) -no-pie cc-build/test-object.o -o cc-build/test-object
	cc-build/test-object

.PHONY: test-native-cc

test-install:
	mkdir -p install-build
	$(HOSTCC) -O2 -Iinclude tests/install_disk.c src/fs/install.c -o install-build/test-install
	install-build/test-install

test-sharkcraft:
	mkdir -p cc-build
	$(HOSTCC) -O2 -fno-builtin -fwrapv -mgeneral-regs-only -ffunction-sections -fdata-sections -Wl,--gc-sections -Iinclude tests/sharkcraft_frames.c -o cc-build/test-craft
	test "$$(cc-build/test-craft)" = 884125f8cd7e2516

.PHONY: test-install test-sharkcraft

test-framebuffer:
	mkdir -p cc-build
	$(HOSTCC) -Os -ffreestanding -fno-builtin -ffunction-sections -fdata-sections -Wl,--gc-sections -Iinclude tests/framebuffer.c src/ui/terminal.c -o cc-build/test-framebuffer
	test "$$(cc-build/test-framebuffer)" = 1a45c19a45c62de5

test-installed-boot: sharkos.iso
	"$(PYTHON)" tests/qemu_install.py

.PHONY: test-framebuffer test-installed-boot

.PHONY: test-desktop-memory
test-sharkapi: build/embedded_images.c build/plugin_bins.c
	mkdir -p cc-build
	$(HOSTCC) -std=gnu99 -fno-builtin -Iinclude tests/sharkapi_test.c src/lib/lib.c src/fs/fs.c src/lib/sysinfo.c src/lib/sharkapi_de.c src/lib/sharkapi_input.c src/lib/sharkapi_images.c build/embedded_images.c build/plugin_bins.c -o cc-build/test-sharkapi
	cc-build/test-sharkapi

.PHONY: test-sharkapi
test-desktop-memory:
	mkdir -p cc-build
	$(HOSTCC) -O2 -Wall -Wextra tests/js_pool.c -o cc-build/test-js-pool
	cc-build/test-js-pool
	$(HOSTCC) -O2 -ffreestanding -fno-builtin -Iinclude tests/pmm_regions.c src/lib/pmm.c -o cc-build/test-pmm-regions
	cc-build/test-pmm-regions

.PHONY: test-realtek
test-realtek:
	mkdir -p cc-build
	$(HOSTCC) -no-pie -fno-builtin -Iinclude tests/realtek.c -o cc-build/test-realtek
	cc-build/test-realtek

.PHONY: test-native-link
test-native-link: cc-build/driver.o cc-build/native.o cc-build/app.o
	$(HOSTCC) -no-pie -Isrc/cc tests/native_link.c $^ -o cc-build/test-native-link
	cc-build/test-native-link

.PHONY: test-identify
test-identify:
	mkdir -p cc-build
	$(HOSTCC) -Iinclude tests/identify.c -o cc-build/test-identify
	cc-build/test-identify

server32-build/drivers/ata.o: include/ata.h src/drivers/ata_identify.h
server-build/main.o server32-build/server/main.o: include/install.h include/store.h include/ata.h

drivers/ahci.o: src/drivers/ahci.c src/drivers/ahci.h src/drivers/ata_identify.h include/ata.h include/kernel.h | drivers
	$(CC) $(CFLAGS) -c $< -o $@
drivers/ata.o server32-build/drivers/ata.o server32-build/drivers/ahci.o: src/drivers/ahci.h include/ata.h
server32-build/drivers/ahci.o: src/drivers/ata_identify.h
%.iso.xz: %.iso
	xz -T2 -3c $< > $@.tmp && mv $@.tmp $@

desktop/desktop.o: src/desktop/preferences.inc

desktop/desktop.o: src/desktop/video.inc

.PHONY: host-python host-limine embedded-images FORCE
embedded-images: build/embedded_images.c
host-python:
	@"$(PYTHON)" -c 'import sys; sys.exit(sys.version_info < (3, 8))' || { echo "Build needs host Python 3.8+. Install Python 3 or use make PYTHON=/absolute/path/to/python3" >&2; exit 1; }

host-limine: $(LIMINE_DIR)/limine
	@test -x "$<" || chmod u+x "$<"

sharkos.iso: | host-python host-limine
cc-build/native.o cc-build/headers.inc: | host-python

desktop/desktop.o: src/desktop/jaws.inc src/desktop/jaws_tiles.inc
desktop/appwindows.o: src/desktop/settings.inc

WP_SOURCES = include/wallpaper_data.h include/kawaii_wallpaper_data.h include/wallpaper_cottage_data.h include/wallpaper_sakura_data.h include/wallpaper_neko_data.h include/wallpaper_suzuna_data.h
desktop/wp_pack.h: tools/pack_wallpapers.py $(WP_SOURCES) | desktop host-python
	"$(PYTHON)" $< $@ $(WP_SOURCES)

desktop/desktop.o: desktop/wp_pack.h
