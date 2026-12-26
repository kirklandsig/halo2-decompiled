#!/bin/sh
# Build the LLVM pass that moves game addresses into the Mac's 4 GB memory window.
# Run a small test image through its loader. The game build also uses the resulting guest_bias.dylib.
# Requires Homebrew's llvm@22 and lld@22. Run from any folder.
set -e
cd "$(dirname "$0")/../../.."
LLVM=$(brew --prefix llvm@22)/bin
export PATH="$LLVM:$(brew --prefix lld@22)/bin:$PATH"
out="$PWD/build/port/macos"
mkdir -p "$out"

clang++ $(llvm-config --cxxflags) -shared -fPIC -undefined dynamic_lookup port/macos/pass/guest_bias.cpp \
    -o "$out/guest_bias.dylib"
HALO2_PORT_ARM64_BIAS="$out/guest_bias.dylib" python3 port/probe.py --compiler clang --target arm64-32 --objects \
    --tag macos-test --files port/macos/test/guest_test.cpp > "$out/probe.log"
clang --target=aarch64-linux-gnu -c port/macos/memory.s -o "$out/memory.o"
ld.lld -static -e guest_main --image-base=0x400000 -z max-page-size=0x4000 -z separate-loadable-segments \
    "$out/memory.o" build/port/macos-test/obj/*.o -o "$out/guest_test.elf"
/usr/bin/clang -O2 -Wall port/macos/test/loader.c -o "$out/guest_loader"
"$out/guest_loader" "$out/guest_test.elf"
