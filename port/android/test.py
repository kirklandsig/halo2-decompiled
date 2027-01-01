#!/usr/bin/env python3
"""Headless tests of the Android link and its device adapters."""

import argparse
import contextlib
from concurrent.futures import ThreadPoolExecutor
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
import family_test
import film_in_app
import made_of
from link_arm import HERE, IMAGE_PAGES, load

HOST = "port/android/host/"
# The page sizes a phone can have, each with the name of family_test.py's start whose picture has to be the same.
PAGE_SIZES = ((4096, "start"), (16384, "moved"))
# The compiler option that gives the C tests family_test.py's PICTURE_FRAME, the number of the frame whose picture a
# start writes.
PICTURE_FRAME_OPTION = '-DPICTURE_FRAME="%d"' % family_test.PICTURE_FRAME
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
    """Run a test's command and print its result lines. Return its whole output, which is also kept in out as name.log.
    Exit with the output on a nonzero status or missing PASS. A timeout raises TimeoutExpired."""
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


def run_direct_test(ndk):
    """Compare the two ways a picture reaches the window, once with Vulkan's validation layer and once with ThreadSanitizer."""
    if "VK_LAYER_ENABLES" not in (headless_driver() or {}):
        print("SKIP both ways to the window (need headless llvmpipe and the Vulkan validation layer)")
        return
    for race in ([], ["--tsan"]):
        subprocess.run([sys.executable, "-B", HOST + "direct_test.py", ndk, *race], check=True)
    print("PASS both ways to the window show the same bytes")


def linux_picture(linux, name):
    """Return the path of the picture that family_test.py's start called name left. linux is the Linux library's folder."""
    return linux / "tests" / ("link-%s.bmp" % name)


def require_current_links(base, linux):
    """End the program if either library lacks a source list or a listed source has changed or disappeared.
    Also stop if a comparison picture is missing or its modification time precedes the Linux library's.
    This test compiles its own part from the tree."""
    link = "python3 " + HERE + "/link_arm.py --arm64 --app"
    made_of.require_current(base, link + " --android NDK --tag " + base.name)
    made_of.require_current(linux, link)
    for _, name in PAGE_SIZES:
        picture = linux_picture(linux, name)
        if not picture.is_file() or picture.stat().st_mtime < (linux / "libgame.so").stat().st_mtime:
            sys.exit("%s is missing or of an older library. Run first: python3 %s/family_test.py --app" % (
                os.path.relpath(picture, ROOT), HERE))


def check_exports(tools, base):
    """Require exactly the thirteen calls the Android app expects from the game library."""
    exports = subprocess.check_output([tools / "bin/llvm-nm", "-D", "--defined-only", base / "libgame.so"], text=True)
    calls = ("start", "status", "pause", "resume", "close", "stop", "last", "window", "pad", "rumble", "film", "tilt",
             "surface_times")
    if {line.split()[-1] for line in exports.splitlines()} != {"port_" + name for name in calls}:
        sys.exit("unexpected exports\n" + exports)
    print("PASS thirteen app exports")


def same_picture(frame, linux, name, picture_label):
    """Return the picture that a start has written, or exit if it is not the one of family_test.py's start called name.
    linux is the folder of the Linux library. The message calls the picture picture_label."""
    picture = frame.read_bytes()
    if picture != linux_picture(linux, name).read_bytes():
        sys.exit("%s differs from Linux" % picture_label)
    return picture


@contextlib.contextmanager
def empty_game_root(out):
    """Yield a new folder below out with an empty d: in it. It is deleted afterwards."""
    with tempfile.TemporaryDirectory(dir=out) as folder:
        root = Path(folder)
        (root / "d").mkdir()
        yield root


def play_on_loan(out, linux, answers):
    """Play the game's start in addresses on loan from a stand-in Java heap, at both page sizes at once.
    The pictures have to be family_test.py's, which lie in the folder of the Linux library, linux.
    """
    _, cc, flags, qemu = answers.KINDS["arm64-32"]
    program = out / "heap-loan"
    subprocess.run(["clang", *cc, *flags, IMAGE_PAGES, PICTURE_FRAME_OPTION, "-O2", "-Wall", "-Wextra", "-fPIE", "-pie",
                    "-I" + HERE, HOST + "heap_loan_game_test.c", "port/android/app/heap_loan.c",
                    "port/android/app/low_map.c", "-pthread", "-ldl", "-o", program], check=True)

    def play(page_size):
        """Play at one page size and compare the picture."""
        size, name = page_size
        with empty_game_root(out) as root:
            frame = root / "frame.bmp"
            run_test(out, "heap-loan-%d" % size, answers.one_processor() + qemu +
                     ["-p", str(size), program, linux / "libgame.so", root, root / "d", frame])
            same_picture(frame, linux, name, "the picture on loan")

    with ThreadPoolExecutor() as pool:
        list(pool.map(play, PAGE_SIZES))
    print("PASS the picture in addresses on loan, at both page sizes")


def compare_bionic_pictures(tools, base, out, linux, answers):
    """Compare pictures from Android's C library (Bionic) with Linux at each page size, and listen to a film."""
    # Link the same image.s and imports.s into a static Bionic test program.
    # Stand-ins supply the Android services that QEMU lacks, and the films' decoder.
    program = out / "bionic"
    subprocess.run([tools / "bin/clang", "--target=aarch64-linux-android30", "-static", "-O2", "-DPORT_APP",
                    "-I" + HERE, "-Wall", "-Wextra", IMAGE_PAGES, PICTURE_FRAME_OPTION, "-Xassembler", "-I" + str(base),
                    HERE + "/app.c", HERE + "/loader.c", HOST + "start_test.c", HOST + "audio_test.c",
                    "-DPORT_TEST_FILM_LINKED", "port/library/film_test_decoder.c",
                    base / "image.s", base / "imports.s", "-lm", "-ldl", "-o", program], check=True)

    # An empty drive gives a reproducible error picture. Compare it with
    # family_test.py's Linux run at the same page size.
    for size, name in PAGE_SIZES:
        with empty_game_root(out) as root:
            film_in_app.make_drive(root / "film")
            frame, wave = out / ("bionic-%d.bmp" % size), root / "film.wav"
            frame.unlink(missing_ok=True)
            lines = run_test(out, frame.stem, answers.one_processor() +
                             ["qemu-aarch64", "-p", str(size), program, root, root / "d", frame, root / "film", wave])
            if "Bionic page size %d\n" % size not in lines or "there is no mainmenu.map " not in lines:
                sys.exit("missing page size or disc diagnostic")
            picture = same_picture(frame, linux, name, "the picture")
            print("PASS same BMP sha256", hashlib.sha256(picture).hexdigest())
            wrong = film_in_app.heard(wave)
            if wrong:
                sys.exit("the film's sound does not arrive: " + wrong)
            print("PASS the film's own tones arrive on both sides")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ndk", type=Path)
    parser.add_argument("--tag", default="arm64-android")
    parser.add_argument("--devices", action="store_true",
                        help="only the parts that need no game library: the device stand-ins and the window on this PC")
    args = parser.parse_args()
    tools = args.ndk.resolve() / "toolchains/llvm/prebuilt/linux-x86_64"
    os.chdir(ROOT)
    base = ROOT / "build/port" / args.tag
    out, linux = base / "tests", base.parent / "arm64-app"
    if not args.devices:
        require_current_links(base, linux)
    out.mkdir(parents=True, exist_ok=True)

    answers = load("answers", HERE + "/same_answers.py")
    common = ["-O2", "-DPORT_ANDROID_TEST", "-I" + HERE, "-Iport/platform", "-fms-extensions",
              "-Wno-ignored-attributes", "-idirafter", tools / "sysroot/usr/include", "-D__INTRODUCED_IN(x)=",
              "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections"]
    run_device_tests(out, common, answers)
    run_surface_test(out, common)
    run_direct_test(args.ndk.resolve())
    if not args.devices:
        check_exports(tools, base)
        play_on_loan(out, linux, answers)
        compare_bionic_pictures(tools, base, out, linux, answers)


if __name__ == "__main__":
    main()
