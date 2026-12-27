#!/bin/sh
# Prepare the x86 object and symbol lists that link_game.py reads from build/port/mac.
# link.py links the objects alone and skips the link with the host libraries.
set -e
cd "$(dirname "$0")/../.."
LLVM=$(brew --prefix llvm@22)/bin
tools="$PWD/build/port/macos/tools"
mkdir -p "$tools"
for tool in readelf objcopy nm ar objdump strip; do
    ln -sf "$LLVM/llvm-$tool" "$tools/$tool"
done
ln -sf "$LLVM/llvm-cxxfilt" "$tools/c++filt"
# linker/reuse.py asks ldd for each tool's shared libraries. This Mac build returns an empty list.
printf '#!/bin/sh\nexit 0\n' > "$tools/ldd"
chmod +x "$tools/ldd"

# Clear stale inline function sources. link_game.py compiles every .cpp file in keep.
rm -rf build/port/mac/keep
PATH="$tools:$LLVM:$(brew --prefix lld@22)/bin:$PATH" python3 port/link.py --compiler clang --no-host-link \
    --allow-missing --allow-left-out --tag mac --game-opt 2 --port-opt 3 \
    --flag=-include --flag=port/macos/include/llvm22_x86.h > build/port/macos/link_pc.log 2>&1
grep -m1 '^files:' build/port/mac/summary.txt
