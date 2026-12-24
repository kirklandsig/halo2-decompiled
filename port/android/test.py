#!/usr/bin/env python3
"""Headless tests of the Android link and its device adapters."""

import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "port/compat/not_x86"))
from link_arm import HERE, IMAGE_PAGES, load

HOST = "port/android/host/"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ndk", type=Path)
    parser.add_argument("--tag", default="arm64-android")
    parser.add_argument("--devices", action="store_true", help="only the Linux stand-ins")
    args = parser.parse_args()
    tools = args.ndk.resolve() / "toolchains/llvm/prebuilt/linux-x86_64"
    os.chdir(ROOT)
    base = ROOT / "build/port" / args.tag
    out = base / "tests"
    out.mkdir(parents=True, exist_ok=True)

    def run(name, command):
        log = out / (name + ".log")
        with log.open("w") as stream:
            result = subprocess.run(command, env={"PATH": os.environ["PATH"]}, stdout=stream, stderr=subprocess.STDOUT,
                                    timeout=120)
        lines = log.read_text(errors="replace")
        if result.returncode or "PASS " not in lines:
            sys.exit(lines + "status %d" % result.returncode)
        for line in lines.splitlines():
            if line.startswith(("PASS ", "Bionic page size", "port app: heap")):
                print(line)
        return lines

    answers = load("answers", HERE + "/same_answers.py")
    _, cc, flags, qemu = answers.KINDS["arm64-32"]
    for name, sources in (
        ("sound", [HOST + "sound_test.c", HOST + "audio_test.c", "port/sound/android/aaudio.c",
                   "port/sound/output.c", "port/sound/wave_file.c",
                   "port/sound/host_output.c"]),
        ("devices", [HOST + "devices_test.c", HOST + "screen.c", HOST + "window.c", HOST + "pads.c",
                     HERE + "/app.c", "port/runtime/input.c", "port/runtime/handles.c", "port/window/window.c"])
    ):
        subprocess.run(["clang", *cc, *flags, "-O2", "-DPORT_ANDROID_TEST", "-I" + HERE, "-Iport/platform",
                        "-fms-extensions", "-Wno-ignored-attributes", "-idirafter", tools / "sysroot/usr/include",
                        "-D__INTRODUCED_IN(x)=", "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
                        *sources, "-pthread", "-lm", "-o", out / name], check=True)
        run(name, qemu + [out / name])
    if args.devices:
        return

    exports = subprocess.check_output([tools / "bin/llvm-nm", "-D", "--defined-only", base / "libgame.so"], text=True)
    calls = ("start", "status", "pause", "resume", "stop", "last", "window", "pad", "rumble", "film")
    if {line.split()[-1] for line in exports.splitlines()} != {"port_" + name for name in calls}:
        sys.exit("unexpected exports\n" + exports)
    print("PASS ten app exports")

    # This is the exact embedded image from libgame.so, including its
    # import table. Only the outer program and its service stand-ins differ.
    program = out / "bionic"
    subprocess.run([tools / "bin/clang", "--target=aarch64-linux-android30", "-static", "-O2", "-DPORT_APP",
                    "-I" + HERE, "-Wall", "-Wextra", IMAGE_PAGES, "-Xassembler", "-I" + str(base),
                    HERE + "/app.c", HERE + "/loader.c", HOST + "start_test.c", HOST + "audio_test.c",
                    base / "image.s", base / "imports.s", "-lm", "-ldl", "-o", program], check=True)
    linux = base.parent / "arm64-app/tests"
    for size, name in ((4096, "start"), (16384, "moved")):
        with tempfile.TemporaryDirectory(dir=out) as folder:
            root = Path(folder)
            (root / "d").mkdir()
            frame = out / ("bionic-%d.bmp" % size)
            frame.unlink(missing_ok=True)
            lines = run(frame.stem, answers.one_processor() +
                        ["qemu-aarch64", "-p", str(size), program, root, root / "d", frame])
            if "Bionic page size %d\n" % size not in lines or "there is no mainmenu.map " not in lines:
                sys.exit("missing page size or disc diagnostic")
            if frame.read_bytes() != (linux / ("link-" + name + ".bmp")).read_bytes():
                sys.exit("picture differs from Linux")
            print("PASS same BMP sha256", hashlib.sha256(frame.read_bytes()).hexdigest())


if __name__ == "__main__":
    main()
