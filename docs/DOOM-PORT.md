# Doom Port

SharkOS builds the DoomGeneric engine into the 64-bit kernel and embeds Freedoom Phase 1 as its IWAD. This is the actual Doom engine and game data, not the former raycaster demo. No proprietary id Software IWAD is included.

The desktop Doom app and the existing `doom` shell command both call the same engine wrapper. The current port renders at 320 × 200 internally and scales the indexed Doom framebuffer into the active SharkOS display. Sound is disabled in the launch arguments; keyboard events are passed into DoomGeneric.

The controls support the Doom defaults and a modern layout: arrow keys turn/move, WASD moves and strafes, mouse movement turns, left mouse fires, Ctrl fires, Space uses, Shift runs, and number keys select weapons. The renderer scales the 320 × 200 engine image to a centered 4:3 viewport using nearest-neighbor sampling.

The kernel build embeds `assets/freedoom1.wad` through `src/doom/freedoom_wad.s`. The data copyright and licensing notes are in `docs/FREEDOOM-COPYRIGHT`. DoomGeneric's upstream GPL-2 license is in `src/doom/engine/LICENSE`. Review both before redistributing a built image.
