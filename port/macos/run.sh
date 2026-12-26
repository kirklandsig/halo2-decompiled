#!/bin/sh
# Build the arm64 game image and Mac loader, then start the game.
# Run test/run.sh and link_pc.sh first. Arguments go to link_game.py.
set -e
cd "$(dirname "$0")/../.."
export PATH="$(brew --prefix llvm@22)/bin:$(brew --prefix lld@22)/bin:$PATH"
python3 port/macos/link_game.py "$@" | tail -2
python3 port/macos/build_host.py
build/port/macos/loader build/port/macos/game.elf
