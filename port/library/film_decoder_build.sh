#!/bin/sh
# Build FFmpeg's libavcodec and libavutil for Bink films.
# The Android build also decodes WMA v2 music.
# For Android set NDK to the root of the NDK for Linux.
#
#   film_decoder_build.sh windows|linux|android SOURCE.tar.xz WORK OUT [--jobs N]
#
# Download and verify FFmpeg's release archive before running this script.
# WORK must be new or empty. It holds the source, build and staged installation.
# OUT receives the two libraries, FFmpeg's license text and the build details.
#
# Nothing is fetched and installation stays under WORK.  Only parts under the LGPL,
# version 2.1 or later, are built: the script stops if the source's own
# configure step names another license.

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
        --jobs)
            [ $# -ge 2 ] || stop "--jobs needs a number";
            jobs=$2;
            shift 2
            ;;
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

# Disable standalone x86 assembly without nasm. Android uses AArch64 assembly.
if [ "$target" = android ]; then
    assembly=
    assembly_note="with AArch64 assembly"
elif command -v nasm >/dev/null 2>&1; then
    assembly=
    assembly_note="with nasm's assembly"
else
    assembly=--disable-x86asm
    assembly_note="without nasm, with --disable-x86asm"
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

# Collect the configure arguments in "$@" for the build and film-decoder.txt.
# FFmpeg records the prefix in the libraries. A fixed prefix and DESTDIR
# keep the work folder's name out of them.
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
license=$(sed -n 's/^License: //p' "$work/build/configure.out")
[ "$license" = "LGPL version 2.1 or later" ] || stop "the configure step names the license '$license'"

# Run one make step and show the end of its log on failure.
run_make() {
    step=$1
    log=$2
    shift 2
    make -C "$work/build" "$@" > "$log" 2>&1 || {
        tail -n 20 "$log" >&2
        stop "the $step failed (its output: $log)"
    }
}
run_make build "$work/build/make.out" -j"$jobs"
run_make "install step" "$work/build/install.out" install DESTDIR="$work/install"

# Print the major version from the definition named by $2 in source header $1.
# Print nothing if the definition is missing. Desktop library names include this number.
major_version() {
    sed -n "s/^#define $2  *\\([0-9][0-9]*\\).*/\\1/p" "$work/source/$1" | head -n 1
}
codec=$(major_version libavcodec/version_major.h LIBAVCODEC_VERSION_MAJOR)
util=$(major_version libavutil/version.h LIBAVUTIL_VERSION_MAJOR)
[ -n "$codec" ] && [ -n "$util" ] || stop "the source does not say its libraries' numbers"

case $target in
    windows)
        codec_file=avcodec-$codec.dll
        util_file=avutil-$util.dll
        cp "$installed/bin/$codec_file" "$installed/bin/$util_file" "$out/"
        # Allow only Windows DLLs and the bundled avutil DLL.
        # The player may have none of the compiler's runtime DLLs.
        for file in "$codec_file" "$util_file"; do
            needs=$("${prefix}objdump" -p "$out/$file" | sed -n 's/^[[:space:]]*DLL Name: //p' | tr 'A-Z' 'a-z')
            for need in $needs; do
                case $need in
                    kernel32.dll|msvcrt.dll|bcrypt.dll|user32.dll|advapi32.dll|ole32.dll|"$util_file") ;;
                    api-ms-win-crt-*.dll|ucrtbase.dll) ;;
                    *) stop "$file asks for $need, which is not part of Windows" ;;
                esac
            done
        done
        ;;
    android)
        codec_file=libavcodec.so
        util_file=libavutil.so
        for file in "$codec_file" "$util_file"; do
            dynamic=$(llvm-readelf -d "$installed/lib/$file")
            soname=$(echo "$dynamic" | sed -n 's/.*(SONAME).*\[\(.*\)\]/\1/p')
            [ "$soname" = "$file" ] || stop "$file has SONAME $soname"
            needs=$(echo "$dynamic" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p')
            for need in $needs; do
                case $need in
                    libc.so|libm.so|libdl.so|"$util_file") ;;
                    *) stop "$file asks for $need, which is not part of the app" ;;
                esac
            done
        done
        cp "$installed/lib/$codec_file" "$installed/lib/$util_file" "$out/"
        ;;
    linux)
        codec_file=libavcodec.so.$codec
        util_file=libavutil.so.$util
        cp -L "$installed/lib/$codec_file" "$installed/lib/$util_file" "$out/"
        ;;
esac

for file in "$codec_file" "$util_file"; do
    if grep -aqF "$work" "$out/$file"; then
        stop "$file holds the name of the work folder"
    fi
done
cp "$work/source/COPYING.LGPLv2.1" "$out/film-decoder-licence.txt"
{
    if [ "$target" = android ]; then
        echo "$codec_file and $util_file decode the game's films and music."
    else
        echo "$codec_file and $util_file decode the game's films."
    fi
    echo "They are part of FFmpeg, built unchanged from its release archive"
    echo "$(basename "$archive") (SHA-256 $(sha256sum "$archive" | sed 's/ .*//')),"
    echo "$assembly_note, and are under the GNU Lesser General Public License,"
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

say "film_decoder_build: $codec_file and $util_file are in $out ($assembly_note; license: $license)"
