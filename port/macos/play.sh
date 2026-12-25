#!/bin/sh
# port/macos/play.sh FOLDER [loader options]: run the image with a folder of your own game's files (maps, default.xbe).
# Run port/macos/run.sh once first. Saves go to build/port/macos/saves.
data=${1:?the folder with your game files}
shift
cd "$(dirname "$0")/../.."
mkdir -p build/port/macos/saves
# the graphics chip (MoltenVK); HALO2_PORT_GRAPHICS=software draws on the processor
export HALO2_PORT_GRAPHICS="${HALO2_PORT_GRAPHICS:-vulkan}"
# the keyboard and the first gamepad are one player's (empty: a player each)
export HALO2_PORT_WINDOW_PLAYER="${HALO2_PORT_WINDOW_PLAYER-first}"
HALO2_PORT_DRIVE_D="$data" HALO2_PORT_XBE="$data/default.xbe" HALO2_PORT_ROOT="$PWD/build/port/macos/saves" \
    exec build/port/macos/loader build/port/macos/game.elf "$@"
