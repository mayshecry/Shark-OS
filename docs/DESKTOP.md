# SharkOS desktop

## Packages and persistence

Fresh disk installs show system tools; games and Shark IDE are optional. Use
`spkg list`, `spkg install ide`, `spkg install pong`, or `spkg uninstall pong`
to activate bundled packages offline. The icon and Start menu update
immediately. The live ISO still exposes the bundled apps for trying them
without installing.

Theme, wallpaper image, color, mode and fit, global desktop-icon visibility,
Navigator's JavaScript setting, window-manager preference and installed app
choices are saved to the installed SharkFS filesystem. Run `sync` before
switching off; live changes are temporary. `appearance` reports the theme;
`appearance 0` through `appearance 3` select Classic, Modern, Kawaii or
Window Maker.

## Window managers and Settings

`wmprefer` prints the active manager. `wmprefer JawsWM` and
`wmprefer NemoWM` switch immediately without closing apps. Names are
case-insensitive. Installed sessions commit the choice to `/System/wm.pref`
in SharkFS; live ISO sessions only change in memory. A missing or
unrecognized record defaults to NemoWM. `wm` controls window layout
(tiling or floating), not the manager preference. Both managers are built
into the same SharkOS compositor, not X11 or a port of Window Maker.

NemoWM has the icon desktop, Start menu, taskbar, wallpaper, palette and
optional packages. JawsWM starts floating with a slate-violet background,
black title bars and three 64-pixel dock tiles. Click the top-right tile, the
`Main` clip, or right-click the background for Applications. Hover over a
branch and move across into its submenu to choose an item; Escape dismisses
the menu. The second dock tile opens Terminal and the third opens
Preferences. `Windows` lists running windows, including minimized ones. Main
is a single workspace.

Settings has five pages: **Manager**, **Style**, **Backdrop**, **Video** and
**System**. Use the +/- buttons to page through long lists in a smaller
window. JawsWM's palette and backdrop are independent of NemoWM. In
**Backdrop**, choose one of the four solid colors or one of the six bundled
wallpaper images; the + button pages forward to Fill, Fit and Stretch.

Hold **F2** and tap **G** to toggle tiling/floating from the desktop.

## Live video modes

Open **Settings → Video...**, choose a mode and click **Keep** within 15
seconds. Revert or let the preview expire to return to the previous mode.
An installed session restores the kept mode; the live ISO does not write a
preference. The shell equivalent is `video 1920x1080`, then `video keep` or
`video revert`. In QEMU use `-vga std` and 512 MiB for the live installer.

The display driver changes the hardware scanout, not just the canvas size.
It only enables switching for PCI 1234:1111 (QEMU/Bochs standard VGA) when
BAR0 matches the boot framebuffer, the DISPI registers describe the current
32-bit mode, and the requested mode fits the reported video memory. Other
adapters retain their boot framebuffer. Intel/AMD/NVIDIA, QXL and virtio-gpu
native modesetting are not implemented. Output modes: 800x600, 1024x768,
1280x720, 1600x900, 1920x1080. Scaling a VM viewer is a separate host
setting.

## Selections and clipboard

* **IDE:** drag over text, Shift+arrow to extend, Ctrl+A for the document.
  Copy with Ctrl+C. Typing, Backspace or paste replaces an active selection.
* **Terminal:** drag across output or input. Ctrl+C copies the highlighted
  bytes; Ctrl+A selects the editable command. Replacing a selection never
  edits prior output.
* **Navigator:** drag across rendered page text, or Ctrl+A with the page
  focused, then Ctrl+C. Ctrl+L focuses the address for pasting.
* **Explorer:** click one item, Ctrl+click to toggle, Shift+click or
  Shift+arrow for a range, Ctrl+A for all. Copy/paste supports batches of
  files (256 KiB total) without recursive folder copy. Paste uses numbered
  names on collisions. Rename/delete remain single-item operations.

In Terminal copy the input line; in the IDE copy the current line; in
Navigator copy the address or focused non-password field. Paste inserts text,
not keyboard commands, so it never presses Enter for you. The clipboard is
session-local and holds up to 4095 bytes.

## Explorer, Navigator and downloads

Explorer has a quick-access pane in wider windows, an address display and a
name/size details list. Double-click or press Enter to open; Backspace goes
up; N, F, R, D are the toolbar shortcuts. Text opens in Shark IDE. Images
open in Shark Navigator; try `/pc/wallpaper.png`. PNG, JPEG, GIF, WebP and
SVG use the existing decoders with a 256 KiB input limit. Navigator can save
a direct image with **Save** or **Ctrl+S**; **Ctrl+click** saves a displayed
inline image while its original bytes are cached (1 MiB per page). Downloads
go in `/Downloads`; repeat saves get numbered names.

Navigator treats `noscript` as inactive whenever scripting is enabled and
does not redirect on a blank layout. It is not a modern browser engine; live
JavaScript-heavy sites are not guaranteed to work.

## RAM budget and tested VM sizes

The RAM metric is *configured guest RAM minus the free bytes reported by the
guest physical allocator*. It includes kernel code, boot structures, reserved
guest RAM and rendering buffers, not Linux host RSS or VRAM. The steady
sample is taken ten seconds after first render with no apps open, after
desktop preference capture and periodic storage sync. `memstat` in Terminal
reports allocator-free KiB; `/System/meminfo` and Task Manager expose memory
information too.

| QEMU guest (one qemu64 vCPU, std VGA) | Nonfree RAM |
|---|---:|
| Installed NemoWM, 1024x768, SeaBIOS, 128 MiB, first frame | 35.99 MiB |
| Installed NemoWM, 1024x768, SeaBIOS, 128 MiB, steady idle | 36.05 MiB |
| Installed NemoWM, 1024x768, OVMF, 192 MiB, steady idle | 41.79 MiB |
| Live ISO with installer, OVMF 192 MiB, desktop idle | 44.22 MiB |
| Installed JawsWM, saved 1920x1080, OVMF 192 MiB, steady idle | 46.82 MiB |

After the first desktop render, free allocator space went from **148,689 KiB**
to **173,645 KiB** on the same 256 MiB BIOS installed-disk configuration:
**24.37 MiB more headroom** before opening an application. Allocated browser
parser pools are reused on navigation, not returned when a tab or window
closes, so the startup saving is not a promise of identical savings on a
large script.

Tested minimums (not universal hardware requirements):

* **Installed BIOS:** 48 MiB rendered, opened Terminal, compiled and ran
  `hello`, switched to JawsWM and saved the choice. Use **96 MiB or more**
  for Navigator or FreeDoom.
* **Installed UEFI:** 168 MiB passed with the tested OVMF image; 160 MiB did
  not reach the kernel. Use **192 MiB or more** for UEFI.
* **Booting the full installation ISO:** **96 MiB BIOS or 192 MiB UEFI**
  (512 MiB recommended for live installs). Live-only ISO entries use less.
* **VM disk:** a blank 128 MiB disk; 74 MiB sufficed for the tested image.

To inspect an installed disk without writing back test changes:

```sh
qemu-system-x86_64 -m 256 -drive file=install-build/disk.img,if=ide,format=raw,snapshot=on -nic user,model=rtl8139 -display none -serial stdio
```

Read `[desktop] free KiB=` in the serial output.

## Desktop regression checks

```sh
make -j2
make test-sharkapi
qemu-system-x86_64 -m 512 -cdrom sharkos.iso -serial stdio
```
