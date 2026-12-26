#!/bin/sh
# Test the Mac gamepad mapping with an SDL virtual joystick. Pass real to read a connected pad
# and run its rumble motors for 0.3 seconds. Requires Homebrew's llvm@22 and sdl2-compat.
set -e
cd "$(dirname "$0")/../../.."
out=build/port/macos/test
mkdir -p $out
clang=$(brew --prefix llvm@22)/bin/clang
flags="-isysroot $(xcrun --show-sdk-path) -std=gnu11 -O1 -g -w -D_DARWIN_C_SOURCE -fsigned-char"
ported="$flags -Iport/platform -Iport/runtime -Iport/compat/not_x86 -include port/compat/not_x86/x86_names.h"
$clang $ported -c port/runtime/input.c -o $out/input.o
$clang $ported -I"$(brew --prefix)/include/SDL2" -c port/macos/test/gamepad_test.c -o $out/gamepad_test.o
$clang $flags -c port/macos/host/gamepad_mac.c -o $out/gamepad_mac.o
$clang $flags $out/input.o $out/gamepad_test.o $out/gamepad_mac.o "$(brew --prefix)/lib/libSDL2-2.0.0.dylib" \
    -framework CoreFoundation -o $out/gamepad_test
exec $out/gamepad_test "$@"
