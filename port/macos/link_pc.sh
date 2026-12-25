#!/bin/sh
# port/macos/link_pc.sh: port/link.py's x86 pass on a Mac, without a link, for the lists port/macos/link_game.py takes
# (build/port/mac). LLVM's tools stand for the GNU ones. The port's C files need Linux headers and are left out.
set -e
cd "$(dirname "$0")/../.."
LLVM=$(brew --prefix llvm@22)/bin
tools="$PWD/build/port/macos/tools"
mkdir -p "$tools"
for t in readelf objcopy nm ar objdump strip; do ln -sf "$LLVM/llvm-$t" "$tools/$t"; done
ln -sf "$LLVM/llvm-cxxfilt" "$tools/c++filt"
printf '#!/bin/sh\nexit 0\n' > "$tools/ldd"
chmod +x "$tools/ldd"
# link.py writes the units it still needs and leaves the others, and link_game.py builds every one it finds: a unit
# for a file that has since moved would fail the build.
rm -rf build/port/mac/keep
PATH="$tools:$LLVM:$(brew --prefix lld@22)/bin:$PATH" python3 port/link.py --compiler clang --no-host-link \
    --allow-missing --allow-left-out --tag mac --game-opt 2 --port-opt 3 \
    --flag=-include --flag=port/macos/include/llvm22_x86.h > build/port/macos/link_pc.log 2>&1
grep -m1 '^files:' build/port/mac/summary.txt
