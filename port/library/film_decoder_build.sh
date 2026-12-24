#!/bin/sh
# The films' picture and sound decoders, plus WMA v2 for Android.
# For Android set NDK to the root of the NDK for Linux.
#
#   film_decoder_build.sh windows|linux|android SOURCE.tar.xz WORK OUT [--jobs N]
#
# SOURCE.tar.xz is FFmpeg's release archive, as downloaded and checked by
# whoever runs this; WORK is a folder that is new or empty (the source is
# unpacked and built there); OUT gets the two libraries under the names the
# program looks for, FFmpeg's licence text and a note of how they were made.
#
# Nothing is fetched and nothing is installed.  Only parts under the LGPL,
# version 2.1 or later, are built: the script stops if the source's own
# configure step names another licence.

set -eu

say() { printf '%s\n' "$*" >&2; }
stop() { say "film_decoder_build: $*"; exit 1; }

[ $# -ge 4 ] || stop "usage: film_decoder_build.sh windows|linux|android SOURCE.tar.xz WORK OUT [--jobs N]"
target=$1
archive=$2
work=$3
out=$4
shift 4
jobs=2
while [ $# -gt 0 ]; do
    case $1 in
        --jobs) [ $# -ge 2 ] || stop "--jobs needs a number"; jobs=$2; shift 2 ;;
        *) stop "unknown argument: $1" ;;
    esac
done
case $jobs in ''|*[!0-9]*) stop "--jobs needs a number" ;; esac

case $target in
    windows)
        prefix=i686-w64-mingw32-
        tools="${prefix}gcc ${prefix}ar ${prefix}nm ${prefix}strip ${prefix}dlltool ${prefix}windres ${prefix}objdump"
        ;;
    linux)
        prefix=
        tools="gcc ar nm strip"
        ;;
    android)
        [ -n "${NDK:-}" ] || stop "set NDK to the Android NDK directory"
        bin=$(cd "$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin" && pwd)
        PATH=$bin:$PATH
        cc=aarch64-linux-android30-clang
        tools="$cc llvm-ar llvm-nm llvm-ranlib llvm-strip llvm-readelf"
        ;;
    *) stop "the first argument is windows, linux or android" ;;
esac

missing=
for tool in tar xz make sed grep sha256sum $tools; do
    command -v "$tool" >/dev/null 2>&1 || missing="$missing $tool"
done
[ -z "$missing" ] || stop "these programs are not installed:$missing"
[ -f "$archive" ] || stop "the source archive is not there: $archive"

# The x86 assembly needs nasm; without it the C forms are built,
# which are slower and give the same pictures and sound.
if [ "$target" = android ]; then
    assembly=
    assembly_note="with AArch64 assembly"
elif command -v nasm >/dev/null 2>&1; then
    assembly=
    assembly_note="with nasm's assembly"
else
    assembly=--disable-x86asm
    assembly_note="without nasm, so in C alone"
fi

mkdir -p "$work" "$out"
[ -z "$(ls -A "$work")" ] || stop "the work folder is not empty: $work"
work=$(cd "$work" && pwd)
out=$(cd "$out" && pwd)
archive_folder=$(cd "$(dirname "$archive")" && pwd)
archive=$archive_folder/$(basename "$archive")

mkdir "$work/source" "$work/build" "$work/install"
prefix_folder=/film-decoder
installed=$work/install$prefix_folder
tar -xJf "$archive" -C "$work/source" --strip-components=1
[ -x "$work/source/configure" ] || stop "the archive holds no configure script"
[ -f "$work/source/COPYING.LGPLv2.1" ] || stop "the archive holds no LGPL text"

# Everything is switched off, then only the decoders the game needs are switched on.
# No program, no document, no network, no reader or writer of files, no
# other library of FFmpeg's than its codecs and its utilities, nothing
# found on the build machine by itself, and no GPL or nonfree switch. The
# libraries keep the words they were configured with, so the folder named
# here is a made-up one and not the builder's own.
set -- \
    --prefix="$prefix_folder" \
    --disable-everything \
    --disable-autodetect \
    --disable-programs \
    --disable-doc \
    --disable-network \
    --disable-avdevice \
    --disable-avformat \
    --disable-avfilter \
    --disable-swscale \
    --disable-swresample \
    --disable-debug \
    --disable-static \
    --enable-shared \
    --enable-decoder=bink \
    --enable-decoder=binkaudio_dct \
    --enable-decoder=binkaudio_rdft
[ -z "$assembly" ] || set -- "$@" "$assembly"
case $target in
    windows)
        # The compiler's own helpers are linked in, so the two files need
        # nothing but Windows itself.
        set -- "$@" \
            --arch=x86_32 \
            --target-os=mingw32 \
            --cross-prefix="$prefix" \
            --enable-cross-compile \
            --disable-pthreads \
            --enable-w32threads \
            --extra-ldflags=-static-libgcc
        ;;
    linux)
        set -- "$@" \
            --arch=x86_32 \
            --target-os=linux \
            --cc="gcc -m32" \
            --enable-pthreads
        ;;
    android)
        # FFmpeg's Android target uses libNAME.so for both the installed
        # file and its SONAME. The APK loader needs both without numbers.
        set -- "$@" \
            --arch=aarch64 \
            --target-os=android \
            --enable-cross-compile \
            --cc="$cc" \
            --cross-prefix=llvm- \
            --pkg-config=false \
            --disable-iconv \
            --enable-pic \
            --extra-ldflags=-Wl,-z,text,-z,max-page-size=16384 \
            --enable-decoder=wmav2
        ;;
esac

(
    cd "$work/build"
    ../source/configure "$@" > configure.out 2>&1 || {
        tail -n 20 configure.out >&2
        stop "the configure step failed (its log: $work/build/ffbuild/config.log)"
    }
)
licence=$(sed -n 's/^License: //p' "$work/build/configure.out")
[ "$licence" = "LGPL version 2.1 or later" ] || stop "the configure step names the licence '$licence'"

make -C "$work/build" -j"$jobs" > "$work/build/make.out" 2>&1 || {
    tail -n 20 "$work/build/make.out" >&2
    stop "the build failed (its output: $work/build/make.out)"
}
make -C "$work/build" install DESTDIR="$work/install" > "$work/build/install.out" 2>&1 || {
    tail -n 20 "$work/build/install.out" >&2
    stop "the install step failed (its output: $work/build/install.out)"
}

# On the desktop the file names include each library's major version.
number() {
    sed -n "s/^#define $2  *\\([0-9][0-9]*\\).*/\\1/p" "$work/source/$1" | head -n 1
}
codec=$(number libavcodec/version_major.h LIBAVCODEC_VERSION_MAJOR)
util=$(number libavutil/version.h LIBAVUTIL_VERSION_MAJOR)
[ -n "$codec" ] && [ -n "$util" ] || stop "the source does not say its libraries' numbers"

case $target in
    windows)
        first=avcodec-$codec.dll
        second=avutil-$util.dll
        cp "$installed/bin/$first" "$installed/bin/$second" "$out/"
        # Each of the two may ask only for the other and for Windows' own
        # files; a file of the compiler's would be missing on the player's
        # machine.
        for file in "$first" "$second"; do
            needs=$("${prefix}objdump" -p "$out/$file" | sed -n 's/^[[:space:]]*DLL Name: //p' | tr 'A-Z' 'a-z')
            for need in $needs; do
                case $need in
                    kernel32.dll|msvcrt.dll|bcrypt.dll|user32.dll|advapi32.dll|ole32.dll|"$second") ;;
                    api-ms-win-crt-*.dll|ucrtbase.dll) ;;
                    *) stop "$file asks for $need, which is not part of Windows" ;;
                esac
            done
        done
        ;;
    android)
        first=libavcodec.so
        second=libavutil.so
        for file in "$first" "$second"; do
            dynamic=$(llvm-readelf -d "$installed/lib/$file")
            soname=$(echo "$dynamic" | sed -n 's/.*(SONAME).*\[\(.*\)\]/\1/p')
            [ "$soname" = "$file" ] || stop "$file has SONAME $soname"
            needs=$(echo "$dynamic" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p')
            for need in $needs; do
                case $need in
                    libc.so|libm.so|libdl.so|"$second") ;;
                    *) stop "$file asks for $need, which is not part of the app" ;;
                esac
            done
        done
        cp "$installed/lib/$first" "$installed/lib/$second" "$out/"
        ;;
    linux)
        first=libavcodec.so.$codec
        second=libavutil.so.$util
        cp -L "$installed/lib/$first" "$installed/lib/$second" "$out/"
        ;;
esac

for file in "$first" "$second"; do
    if grep -aqF "$work" "$out/$file"; then
        stop "$file holds the name of the work folder"
    fi
done
cp "$work/source/COPYING.LGPLv2.1" "$out/film-decoder-licence.txt"
{
    if [ "$target" = android ]; then
        echo "$first and $second decode the game's films and music."
    else
        echo "$first and $second decode the game's films."
    fi
    echo "They are part of FFmpeg, built unchanged from its release archive"
    echo "$(basename "$archive") (SHA-256 $(sha256sum "$archive" | sed 's/ .*//')),"
    echo "$assembly_note, and are under the GNU Lesser General Public Licence,"
    echo "version 2.1 or later: its text is in film-decoder-licence.txt."
    echo "Either file may be replaced by another build of the same library."
    echo "FFmpeg's source is at https://ffmpeg.org/; these two files were"
    echo "configured with:"
    echo
    for word in "$@"; do
        case $word in
            --prefix=*) ;;
            *) echo "    $word" ;;
        esac
    done
} > "$out/film-decoder.txt"

say "film_decoder_build: $first and $second are in $out ($assembly_note; licence: $licence)"
