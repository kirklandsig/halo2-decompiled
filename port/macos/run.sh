#!/bin/sh
# port/macos/run.sh: link the image and run it as far as it comes (after test/run.sh and link_pc.sh).
set -e
cd "$(dirname "$0")/../.."
export PATH="$(brew --prefix llvm@22)/bin:$(brew --prefix lld@22)/bin:$PATH"
python3 port/macos/link_game.py "$@" | tail -2
python3 port/macos/build_host.py
build/port/macos/loader build/port/macos/game.elf
