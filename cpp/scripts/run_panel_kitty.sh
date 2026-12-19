# Runs tui_art as a kitty panel behind your windows, like a wallpaper
# Extra arguments go to kitten panel, e.g. scripts/run_panel.sh -o font_size=4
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

# Run as a full screen panel on the bottom layer
kitten panel --edge=center --layer=bottom "$@" ./tui_art
