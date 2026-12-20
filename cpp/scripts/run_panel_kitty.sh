# Runs tui_art as a kitty panel behind your windows, like a wallpaper
# Extra arguments go to kitten panel, e.g. scripts/run_panel_kitty.sh -o font_size=4
# Needs a Hyprland layer rule to stay above the quickshell wallpaper:
#   hl.layer_rule({ match = { namespace = "^kitty-panel$" }, order = -10 })

# Fail on any errors
set -e

# Go a directory up
cd "$(dirname "$0")/.."

# Create and enter build
mkdir -p build
cd build

# Compile
cmake .. && make

# Run as a full screen panel on the bottom layer. No margin or padding, so the art fills the
# screen whatever kitty.conf sets for normal windows. Arguments after these can still override them
kitten panel --edge=center --layer=bottom -o window_margin_width=0 -o window_padding_width=0 \
    "$@" ./tui_art
