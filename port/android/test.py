#!/usr/bin/env python3
"""Headless tests of the Android link and its device adapters."""

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "port/compat/not_x86"))
from link_arm import HERE, IMAGE_PAGES, load

HOST = "port/android/host/"
# Both window tests link these parts. The surface test includes window.c and window_draw.c itself.
WINDOW_PARTS = ["port/window/window_%s.c" % part for part in ("counts", "map", "player", "script", "title")]


def headless_driver():
    """Return an environment for headless llvmpipe, or None if it is unavailable.
    Enable synchronization checks when the validation layer is present.
    """
    if not shutil.which("vulkaninfo"):
        return None
    for folder in ("/usr/share", "/usr/local/share", "/etc"):
        for driver in Path(folder, "vulkan/icd.d").glob("lvp*.json"):
            env = dict(PATH=os.environ["PATH"], VK_ICD_FILENAMES=str(driver))
            probe = subprocess.run(["vulkaninfo", "--summary"], env=env, capture_output=True, text=True, timeout=30)
            if probe.returncode or "VK_EXT_headless_surface" not in probe.stdout or "llvmpipe" not in probe.stdout:
                continue
            if "VK_LAYER_KHRONOS_validation" in probe.stdout:
                env.update(VK_INSTANCE_LAYERS="VK_LAYER_KHRONOS_validation",
                           VK_LAYER_ENABLES="VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT")
            return env
    return None


def run_test(out, name, command, env=None):
    """Save the full log and print its results, or exit with the log if the test failed."""
    log = out / (name + ".log")
    with log.open("w") as stream:
        result = subprocess.run(command, env=env or {"PATH": os.environ["PATH"]},
                                stdout=stream, stderr=subprocess.STDOUT, timeout=120)
    lines = log.read_text(errors="replace")
    if result.returncode or "PASS " not in lines:
        sys.exit(lines + "status %d" % result.returncode)
    for line in lines.splitlines():
        if line.startswith(("PASS ", "Bionic page size", "port app: heap")):
            print(line)
    return lines


def run_device_tests(out, common, answers):
    """Build and run the sound, preparation and device stand-ins under ARM64 Linux."""
    _, cc, flags, qemu = answers.KINDS["arm64-32"]
    for name, sources in (
        ("sound", [HOST + "sound_test.c", HOST + "audio_test.c", "port/sound/android/aaudio.c",
                   "port/sound/output.c", "port/sound/wave_file.c",
                   "port/sound/host_output.c", "port/sound/clock_follow.c"]),
        ("preparation", [HOST + "preparation_test.c", "port/graphics/graphics_slow.c", "port/graphics/graphics_code.c",
                         "port/graphics/graphics_files.c"]),
        ("devices", [HOST + "devices_test.c", HOST + "screen.c", HOST + "window.c", HOST + "pads.c", HOST + "tilt.c",
                     HERE + "/app.c", "port/runtime/input.c", "port/runtime/handles.c",
                     "port/window/window.c", *WINDOW_PARTS, "port/window/window_draw.c"])
    ):
        subprocess.run(["clang", *cc, *flags, *common, *sources, "-pthread", "-lm", "-o", out / name], check=True)
        with tempfile.TemporaryDirectory(dir=out) as folder:
            args_for_test = [folder] if name == "preparation" else []
            run_test(out, name, answers.one_processor() + qemu + [out / name] + args_for_test)


def run_surface_test(out, common):
    """Compare the window filters with Vulkan on the build host when a headless driver is available."""
    driver = headless_driver()
    if driver:
        subprocess.run(["clang", *common, HOST + "surface_test.c", HOST + "screen.c", HOST + "window.c", *WINDOW_PARTS,
                        "-pthread", "-lm", "-lvulkan", "-o", out / "surface"], check=True)
        lines = run_test(out, "surface", [out / "surface"], driver)
        if any(not line.startswith("PASS ") for line in lines.splitlines()):
            sys.exit("unexpected output from Vulkan\n" + lines)
        print("PASS llvmpipe headless surface,", driver.get("VK_INSTANCE_LAYERS", "validation layer unavailable"))
    else:
        print("SKIP Vulkan surface test (need vulkaninfo and llvmpipe with VK_EXT_headless_surface)")


def check_exports(tools, base):
    """Require exactly the eleven calls the Android app expects from the game library."""
    exports = subprocess.check_output([tools / "bin/llvm-nm", "-D", "--defined-only", base / "libgame.so"], text=True)
    calls = ("start", "status", "pause", "resume", "stop", "last", "window", "pad", "rumble", "film", "tilt")
    if {line.split()[-1] for line in exports.splitlines()} != {"port_" + name for name in calls}:
        sys.exit("unexpected exports\n" + exports)
    print("PASS eleven app exports")


def compare_bionic_pictures(tools, base, out, answers):
    """Compare pictures from Android's C library (Bionic) with Linux at each page size."""
    # Link the same image.s and imports.s into a static Bionic test program.
    # Stand-ins supply the Android services that QEMU lacks.
    program = out / "bionic"
    subprocess.run([tools / "bin/clang", "--target=aarch64-linux-android30", "-static", "-O2", "-DPORT_APP",
                    "-I" + HERE, "-Wall", "-Wextra", IMAGE_PAGES, "-Xassembler", "-I" + str(base),
                    HERE + "/app.c", HERE + "/loader.c", HOST + "start_test.c", HOST + "audio_test.c",
                    base / "image.s", base / "imports.s", "-lm", "-ldl", "-o", program], check=True)

    # An empty drive gives a reproducible error picture. Compare it with
    # family_test.py's Linux run at the same page size.
    linux = base.parent / "arm64-app/tests"
    for size, name in ((4096, "start"), (16384, "moved")):
        with tempfile.TemporaryDirectory(dir=out) as folder:
            root = Path(folder)
            (root / "d").mkdir()
            frame = out / ("bionic-%d.bmp" % size)
            frame.unlink(missing_ok=True)
            lines = run_test(out, frame.stem, answers.one_processor() +
                             ["qemu-aarch64", "-p", str(size), program, root, root / "d", frame])
            if "Bionic page size %d\n" % size not in lines or "there is no mainmenu.map " not in lines:
                sys.exit("missing page size or disc diagnostic")
            if frame.read_bytes() != (linux / ("link-" + name + ".bmp")).read_bytes():
                sys.exit("picture differs from Linux")
            print("PASS same BMP sha256", hashlib.sha256(frame.read_bytes()).hexdigest())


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

    answers = load("answers", HERE + "/same_answers.py")
    common = ["-O2", "-DPORT_ANDROID_TEST", "-I" + HERE, "-Iport/platform", "-fms-extensions",
              "-Wno-ignored-attributes", "-idirafter", tools / "sysroot/usr/include", "-D__INTRODUCED_IN(x)=",
              "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections"]
    run_device_tests(out, common, answers)
    run_surface_test(out, common)
    if not args.devices:
        check_exports(tools, base)
        compare_bionic_pictures(tools, base, out, answers)


if __name__ == "__main__":
    main()
