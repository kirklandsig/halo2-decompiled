#!/bin/sh
# port/macos/dmg.sh VERSION: the disk image testers download, from the application bundle.py made
# (build/port/macos/Halo 2 Port.app). The image holds no game files. Build in a folder whose path says nothing about
# you: paths can end up inside programs.
set -e
cd "$(dirname "$0")/../.."
version=${1:?usage: dmg.sh VERSION}
app="build/port/macos/Halo 2 Port.app"
llvm=$(brew --prefix llvm@22)/bin
stage=build/port/macos/dmg
image=build/port/macos/halo2-port-mac-arm64-$version.dmg
rm -rf "$stage"
mkdir -p "$stage"
cp -R "$app" "$stage/"
copy="$stage/Halo 2 Port.app"
# debug information is large and names the folders of the Mac that built it
"$llvm/llvm-strip" --strip-debug "$copy/Contents/Resources/game.elf"
for f in "$copy/Contents/MacOS/loader" "$copy/Contents/MacOS/xiso" "$copy/Contents/MacOS/Halo 2 Port"; do
    strip -S "$f"
done
for f in "$copy"/Contents/Frameworks/*.dylib "$copy/Contents/MacOS/loader" "$copy/Contents/MacOS/xiso" "$copy"; do
    codesign --force --sign - "$f" 2>/dev/null
done
codesign --verify --deep --strict "$copy"
# no path with the builder's name in it: a source file's own path (__FILE__) lies in the game's texts, and in the names
# the compiler gives those texts
named=$(LC_ALL=C grep -rlaF -e "$HOME/" -e "Users?1$(id -un)?1" "$copy" || true)
if [ -n "$named" ]; then
    echo "dmg.sh: these hold the path of your home folder; build in another one, such as /Users/Shared/halo2-port:" >&2
    echo "$named" >&2
    exit 1
fi
ln -s /Applications "$stage/Applications"
cp LICENSE "$stage/LICENSE.txt"
system=$(plutil -extract LSMinimumSystemVersion raw "$copy/Contents/Info.plist")
cat > "$stage/READ ME FIRST.txt" <<END
Halo 2 Port for Mac, test build $version. Very early: expect faults.

WHAT YOU NEED
- An Apple Silicon Mac (M1 or later) with macOS $system or later.
- Your own copy of Halo 2 for the original Xbox: the disc image (ISO), or a folder with default.xbe and maps.
  Nothing of the game is in this download, and we can't help anyone find it.
- About 5 GB of free room if you use an ISO (the game is copied out of it once).

HOW TO START
1. Drag "Halo 2 Port" onto Applications.
2. Open it. macOS will refuse the first time, because the app is not notarised by Apple. Then open
   System Settings, Privacy & Security, scroll down and choose "Open Anyway".
   If it still will not start: in Terminal, xattr -dr com.apple.quarantine "/Applications/Halo 2 Port.app"
3. Choose your disc image or game folder when it asks.

CONTROLS
A DualSense over USB works (cross = A, circle = B, Options = Start), or keyboard and mouse.
Full screen: Option+Return.

WHAT TO EXPECT
It has been played past the first level on one Mac (M3 Pro). Most later levels are untried.
System link is new: it has not been tried between two computers.
The first visit to a place can stutter while shaders are made. The first start can take half a minute.

REPORTING
Say your Mac's model and macOS version, and attach
~/Library/Application Support/Halo 2 Port/logs/halo2.log
(read it first: it holds the path of your game folder, which may include your user name).

SOURCE AND LICENCES
The port is GPL-3.0-or-later (LICENSE.txt). It is not affiliated with Microsoft or Bungie.
Source: https://github.com/Scarlet-Noble/halo2-decompiled (tag port-test-mac-$version)
The app carries these libraries, built by Homebrew, under their own licences (FFmpeg, x264 and x265: GPL;
LAME and mpg123: LGPL). Their source is attached to the same release.
END
for l in "$copy"/Contents/Frameworks/*.dylib; do basename "$l"; done >> "$stage/READ ME FIRST.txt"
rm -f "$image"
hdiutil create -quiet -volname "Halo 2 Port" -srcfolder "$stage" -format UDZO "$image"
echo "$image"
shasum -a 256 "$image"
