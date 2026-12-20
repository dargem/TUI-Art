# Terminal Art

A procedural, animated wallpaper for Linux, drawn in the terminal. It runs inside a full screen
[kitty](https://sw.kovidgoyal.net/kitty/) panel that sits behind your windows, so the desktop
background is a terminal program.

Work in progress. The renderer and the engine underneath are in place.
The project aims to support multiple scenes, the first being an endless procedurally generated tree
with the camera slowly climbing it which is in development.

## How it works

- **Pixels into half cells.** The game draws into a pixel buffer which is twice the terminal's height.
  Each terminal cell prints two pixels via half-block characters. This gives square pixels + double
  vertical resolution.
- **Only changes are printed.** The backend keeps the previous frame as cells and prints only the
  cells that differ, skipping colour escapes that are already loaded. When the camera rises a whole
  number of cells, it scrolls the terminal additionally instead of redrawing to minimize diffing required.
- **Custom compile time ECS runs the scene.** Entities, queries and resources live in
  [cpp/include/ecs](cpp/include/ecs/README.md): archetype tables, SIMD lane queries, stages, and
  commands for adding and removing entities while queries run. Its a custom heavily metaprogrammed ECS with some
  very interesting features like queries matching with archetypes at compile time and very strong intuitive
  SIMD support baked in. More info at that link.

## Building

Needs CMake 3.10 or newer, a C++23 compiler (developed with GCC 16) and oneTBB. GoogleTest is
downloaded when CMake configures.

```sh
cpp/scripts/run.sh          # build and run in the current terminal
cpp/scripts/run_tests.sh    # build and run the unit tests
```

The ECS uses the widest SIMD instruction set the building machine supports by default. To build
for other machines, pick one explicitly:

```sh
cmake -B cpp/build -S cpp -DSIMD_MODE=AVX256   # NATIVE, AVX512, AVX256, AVX128, NONE or DEFAULT
```

## Running as a wallpaper

```sh
cpp/scripts/run_panel_kitty.sh -o font_size=4
```

This builds, then runs the program in a full screen kitty panel on the bottom layer, behind your
windows. The script turns off kitty's window margin and padding for the panel only, so your other
terminals keep theirs. Any `-o` options you pass are given to the panel, and a smaller font size
gives a finer image. Font size 4 recommended for good fidelity.

**Hyprland with a shell that draws its own wallpaper** (e.g. quickshell): the panel and the shell's
wallpaper share the bottom layer, and the wallpaper is recreated on top whenever you leave
fullscreen. A layer rule keeps the panel in front:

```lua
-- ~/.config/hypr/custom/rules.lua, or wherever your config loads rules from
hl.layer_rule({ match = { namespace = "^kitty-panel$" }, order = -10 })
```
