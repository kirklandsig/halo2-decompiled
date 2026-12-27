#!/usr/bin/env python3
"""port/macos/bundle.py: makes "Halo 2 Port.app" from a finished build (port/macos/README.md), for this Mac and its owner.

    python3 port/macos/bundle.py [--output "PATH/Halo 2 Port.app"]

The application contains the loader, the compiled game image, the launcher and the disc image extractor.
It includes SDL2, SDL3, MoltenVK, FFmpeg's libavcodec and libavutil, and their non-system dependencies.
The player supplies the game data as a folder or disc image. See port/macos/README.md for what may be shared.

The bundle uses ad hoc signing without the hardened runtime because the loader maps its own code twice
(host/window.c).

The idea of copying a program's libraries in and linking them from there with otool and install_name_tool is that of
port/macos/bundle.py in chupathingy's Halo CE port (GPL-3.0); this is written for libraries opened at run time, and no
code is copied from it."""

import argparse
import os
import plistlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
APP = ROOT / "port/macos/app"
BREW = Path(os.environ.get("HOMEBREW_PREFIX", "/opt/homebrew"))
NAME = "Halo 2 Port"
# the system's own libraries are not copied
SYSTEM = ("/System/", "/usr/lib/")


def run(*command):
    done = subprocess.run([str(word) for word in command], capture_output=True, text=True)
    if done.returncode:
        sys.exit("bundle.py: %s failed:\n%s" % (command[0], done.stderr[-3000:]))
    return done.stdout


def roots():
    """Map each library name needed at run time to its Homebrew file. These loads do not appear in otool's list."""
    found = {
        "libSDL2-2.0.0.dylib": BREW / "lib/libSDL2-2.0.0.dylib",
        # sdl2-compat opens SDL3 from beside itself under this name
        "libSDL3.dylib": BREW / "lib/libSDL3.dylib",
        "libMoltenVK.dylib": BREW / "lib/libMoltenVK.dylib",
    }
    # Pick the newest installed libavcodec supported by movie_decoder.h. Its libavutil major is two lower.
    for number in range(63, 57, -1):
        codec = BREW / "opt/ffmpeg/lib" / ("libavcodec.%d.dylib" % number)
        if codec.exists():
            found[codec.name] = codec
            found["libavutil.%d.dylib" % (number - 2)] = codec.with_name("libavutil.%d.dylib" % (number - 2))
            break
    else:
        sys.exit("bundle.py: no FFmpeg (brew install ffmpeg)")
    for name, path in found.items():
        if not path.exists():
            sys.exit("bundle.py: %s is not there (brew install sdl2-compat molten-vk ffmpeg)" % path)
    return found


def links(library):
    """what a Mach-O file links (its own name aside), and where it looks for @rpath names"""
    commands = run("otool", "-l", library)
    names = [name for command, name in re.findall(r"cmd (LC_\w*DYLIB)\n\s*cmdsize \d+\n\s*name (.+?) \(offset", commands)
             if command != "LC_ID_DYLIB"]
    rpaths = re.findall(r"cmd LC_RPATH\n\s*cmdsize \d+\n\s*path (.+?) \(offset", commands)
    return names, rpaths


def find(name, source, rpaths):
    """Resolve NAME using the original library SOURCE and its search paths, before copying it into the bundle."""
    def expand(path):
        return path.replace("@loader_path", str(source.parent))
    if name.startswith("@rpath/"):
        for folder in [expand(path) for path in rpaths] + [str(source.parent), str(BREW / "lib")]:
            if (Path(folder) / name[7:]).exists():
                return Path(folder) / name[7:]
    else:
        if Path(expand(name)).exists():
            return Path(expand(name))
    sys.exit("bundle.py: %s, which %s links, is not there" % (name, source))


def copy_libraries(frameworks):
    """Copy the libraries and their non-system dependencies into Frameworks.
    Rewrite each copy's references to its neighbours and return the list of bundled files."""
    frameworks.mkdir(parents=True)
    taken = {}  # name in the bundle: the original's real file
    pending = list(roots().items())
    while pending:
        name, path = pending.pop()
        real = path.resolve()
        if name in taken:
            if taken[name] != real:
                sys.exit("bundle.py: two libraries named %s: %s and %s" % (name, taken[name], real))
            continue
        taken[name] = real
        target = frameworks / name
        shutil.copyfile(real, target)
        target.chmod(0o755)
        linked, rpaths = links(real)
        changes = ["-id", "@loader_path/" + name]
        for other in linked:
            if other.startswith(SYSTEM):
                continue
            leaf = Path(other).name
            pending.append((leaf, find(other, real, rpaths)))
            changes += ["-change", other, "@loader_path/" + leaf]
        for rpath in dict.fromkeys(rpaths):
            changes += ["-delete_rpath", rpath]
        run("install_name_tool", *changes, target)
    return sorted(frameworks.iterdir())


def lowest_system(files):
    """Return the highest minimum macOS version required by any of the files."""
    versions = []
    for path in files:
        versions += re.findall(r"^\s*minos (\S+)", run("otool", "-l", path), re.M)
    return max(versions, key=lambda v: [int(part) for part in v.split(".")])


def icon(target, work):
    """an icon of the port's own: a plain triangle on a dark rounded square"""
    size = 1024
    center = size // 2
    inset, radius = 100, 180
    straight_half_width = center - inset - radius
    radius_squared = radius * radius
    base_x, tip_x, half_height = 390, 710, 200
    triangle_width = tip_x - base_x

    def pixel(x, y):
        dx = max(abs(x - center) - straight_half_width, 0)
        dy = max(abs(y - center) - straight_half_width, 0)
        if dx * dx + dy * dy > radius_squared:
            return b"\0\0\0\0"
        if base_x <= x <= tip_x and abs(y - center) <= (tip_x - x) * half_height // triangle_width:
            return b"\xe8\xee\xf2\xff"
        return bytes((28 + y // 40, 52 + y // 32, 72 + y // 24, 255))

    rows = b"".join(b"\0" + b"".join(pixel(x, y) for x in range(size)) for y in range(size))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    picture = work / "icon.png"
    picture.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)) +
                        chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))
    images = work / "icon.iconset"
    images.mkdir()
    for points in (16, 32, 128, 256, 512):
        for scale, suffix in ((1, ""), (2, "@2x")):
            run("sips", "-z", points * scale, points * scale, picture, "--out",
                images / ("icon_%dx%d%s.png" % (points, points, suffix)))
    run("iconutil", "-c", "icns", images, "-o", target)


def information(minimum):
    reason = "Halo 2 Port reads your copy of the game from the folder you chose."
    return {
        "CFBundleName": NAME,
        "CFBundleDisplayName": NAME,
        "CFBundleIdentifier": "local.halo2-port",
        "CFBundleExecutable": NAME,
        "CFBundleIconFile": "icon",
        "CFBundlePackageType": "APPL",
        "CFBundleInfoDictionaryVersion": "6.0",
        "CFBundleShortVersionString": "0.1",
        "CFBundleVersion": "1",
        "LSMinimumSystemVersion": minimum,
        "LSArchitecturePriority": ["arm64"],
        "LSRequiresNativeExecution": True,
        # the launcher has no Dock icon of its own; the game's window makes one (SDL)
        "LSUIElement": True,
        "NSHighResolutionCapable": True,
        "NSDesktopFolderUsageDescription": reason,
        "NSDocumentsFolderUsageDescription": reason,
        "NSDownloadsFolderUsageDescription": reason,
        "NSRemovableVolumesUsageDescription": reason,
        "NSNetworkVolumesUsageDescription": reason,
        # macOS asks at the first search or game for system link, and may ask again after a new build
        "NSLocalNetworkUsageDescription": "System link finds and joins games on your own network.",
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--output", type=Path, default=ROOT / "build/port/macos" / (NAME + ".app"))
    args = parser.parse_args()
    output = args.output.resolve()
    if output.suffix != ".app":
        sys.exit("bundle.py: --output has to end in .app")
    loader, image = ROOT / "build/port/macos/loader", ROOT / "build/port/macos/game.elf"
    for built in (loader, image):
        if not built.is_file():
            sys.exit("bundle.py: %s is not there: build it first (port/macos/README.md)" % built)
    if b"HALO2_PORT_MACOS_LIBRARIES" not in loader.read_bytes():
        sys.exit("bundle.py: the loader is older than this script: run python3 port/macos/build_host.py")

    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as temporary:
        work = Path(temporary)
        app = work / output.name
        macos, resources = app / "Contents/MacOS", app / "Contents/Resources"
        macos.mkdir(parents=True)
        resources.mkdir()
        libraries = copy_libraries(app / "Contents/Frameworks")
        shutil.copyfile(loader, macos / "loader")
        (macos / "loader").chmod(0o755)
        shutil.copyfile(image, resources / "game.elf")
        shutil.copyfile(APP / "launch.sh", resources / "launch.sh")
        minimum = lowest_system(libraries + [loader])
        for source, executable in (("stub.c", NAME), ("xiso.c", "xiso")):
            run("xcrun", "clang", "-arch", "arm64", "-mmacosx-version-min=" + minimum, "-O2", "-Wall", "-Werror",
                APP / source, "-o", macos / executable)
        icon(resources / "icon.icns", work)
        with open(app / "Contents/Info.plist", "wb") as destination:
            plistlib.dump(information(minimum), destination)

        # Sign the nested libraries and executables before signing the application.
        for path in libraries + [macos / "loader", macos / "xiso", app]:
            run("codesign", "--force", "--sign", "-", path)
        run("codesign", "--verify", "--deep", "--strict", app)
        if output.exists():
            os.rename(output, work / "old")  # the old bundle goes with the temporary folder
        os.rename(app, output)
    print("%s: %d libraries, for macOS %s or later" % (output, len(libraries), minimum))
    print("For testers, make a disk image of it with port/macos/dmg.sh.")


if __name__ == "__main__":
    main()
