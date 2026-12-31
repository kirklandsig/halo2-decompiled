#!/bin/sh
# port/macos/play.sh FOLDER [--explore]: play the game that port/macos/run.sh has built, with a folder of your own game's
# files (maps, default.xbe). Saves go to build/port/macos/saves. With --explore the
# loader answers 0 for each function that is missing, lists it, and ends after 20 seconds.
data=$(cd "${1:?the folder with your game files}" && pwd) || exit 1
shift
cd "$(dirname "$0")/../.." || exit 1
mkdir -p build/port/macos/saves
# Draw with the graphics chip (MoltenVK). HALO2_PORT_GRAPHICS=software draws with the processor.
export HALO2_PORT_GRAPHICS="${HALO2_PORT_GRAPHICS:-vulkan}"
# The keyboard and the first gamepad belong to one player. Empty: a player for each.
export HALO2_PORT_WINDOW_PLAYER="${HALO2_PORT_WINDOW_PLAYER-first}"
HALO2_PORT_DRIVE_D="$data" HALO2_PORT_XBE="$data/default.xbe" HALO2_PORT_ROOT="$PWD/build/port/macos/saves" \
    exec build/port/macos/loader build/port/macos/game.elf "$@"
