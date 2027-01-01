"""Compare the Android window's two paths on 64-bit Linux with a headless Vulkan driver."""
import argparse
from pathlib import Path
import subprocess
import sys

HOST = Path(__file__).resolve().parent
PORT = HOST.parents[1]
sys.path[:0] = [str(HOST.parent), str(PORT / "graphics"), str(PORT)]

from test import headless_driver
import card_tests
import test_settings


def build(headers, race):
    folder = card_tests.OUT / ("window-race" if race else "window-direct")
    test_settings.own(folder / "root")
    flags = ["-fsanitize=thread"] if race else []
    log = []
    _, why = card_tests.build_layer_tests(log, tests=(), place=folder.name, more=flags)
    if why:
        sys.stderr.write("".join(log))
        sys.exit(why)

    # The two test files include the presenter, renderer and window. Use the Android backend.
    included = {"graphics_graphics_vulkan", "graphics_graphics_present", "window_window", "window_window_draw"}
    objects = sorted(obj for obj in (folder / "obj").glob("*.o")
                     if obj.stem not in included and not obj.stem.startswith("window_window_library"))
    sources = [HOST / name for name in ("direct_test.c", "surface_direct_test.c", "screen.c", "window.c")]
    program = folder / "direct_test"
    subprocess.run(["clang", *card_tests.LAYER_TARGET, *flags, "-no-pie", "-DPORT_ANDROID_TEST",
                    "-iquote", PORT / "compat/not_x86", "-I", folder / "platform", "-fms-extensions",
                    "-idirafter", headers, "-D__INTRODUCED_IN(x)=", *sources, *objects,
                    "-lm", "-ldl", "-lpthread", "-lvulkan", "-o", program], check=True)
    return program


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ndk", type=Path)
    parser.add_argument("--tsan", action="store_true", help="check both threads with ThreadSanitizer")
    args = parser.parse_args()
    driver = headless_driver()
    if not driver or "VK_LAYER_ENABLES" not in driver:
        sys.exit("This test needs headless llvmpipe and the Vulkan validation layer.")
    if args.tsan:
        # The Vulkan implementation and validation layer are outside the instrumented program.
        driver.pop("VK_INSTANCE_LAYERS")
        driver.pop("VK_LAYER_ENABLES")
        driver.update(TSAN_OPTIONS="ignore_noninstrumented_modules=1", HALO2_PORT_VERTEX_CODE="0",
                      HALO2_PORT_PIXEL_CODE="0", HALO2_PORT_DRIVER_CODE="0")
    program = build(args.ndk / "toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include", args.tsan)

    # The first value sets HALO2_PORT_SECOND_THREAD (0 draws on the game thread, 1 adds a drawing thread).
    # The TEST_ settings select cases in direct_test.c and surface_direct_test.c.
    # SUBMIT rejects a submission that reuses a window fence for other work.
    # RESET rejects the reset of that fence before submission.
    # SLOW makes a fence for the renderer's other work appear late while the app removes the window.
    # HANG marks the device as unresponsive during window removal.
    # QUEUE finds no graphics queue that can present when the renderer opens.
    # FAMILY rejects the renderer's queue at the first direct picture.
    # FORMAT rejects its image format at the first direct picture.
    # DETACH requests removal while the renderer is busy, then closes the renderer.
    # TEMPORARY lets the queue check fail, then succeed on the same window.
    # With no setting, compare direct pictures with uploads byte for byte and test recovery.
    # LOSS adds a lost device at the end of that comparison.
    # WATCH runs the comparison with a Vulkan loader that checks the renderer's calls.
    # ORDINARY leaves HALO2_PORT_WINDOW_DIRECT unset or sets it to 0.
    # REFUSE rejects the swapchain extension when the renderer opens its device.
    # SETUP fails to create the framebuffer for a direct picture.
    cases = [("0", {"TEST_" + name: "1"}) for name in ("SUBMIT", "RESET", "SLOW", "HANG", "QUEUE", "FAMILY", "FORMAT", "DETACH")]
    cases.extend([("1", {"TEST_TEMPORARY": "1"}), ("0", {}), ("1", {"TEST_LOSS": "1"})])
    if not args.tsan:
        watch = program.parent / "watch.so"
        report = program.parent / "watch.log"
        report.unlink(missing_ok=True)
        sources = sorted((PORT / "graphics/host").glob("vulkan_watch*.c"))
        subprocess.run(["clang", "-std=gnu99", "-O1", "-shared", "-fPIC", *sources,
                        "-ldl", "-lpthread", "-o", watch], check=True)
        cases.append(("1", {"TEST_WATCH": str(watch), "WATCH_LOG": str(report)}))
        cases.extend([("0", {"TEST_ORDINARY": "unset"}), ("0", {"TEST_ORDINARY": "0"}),
                      ("0", {"TEST_REFUSE": "1"}), ("1", {"TEST_SETUP": "1"})])
    # An inherited TEST_ switch can send every run down the same branch.
    for second, case in cases:
        print("HALO2_PORT_SECOND_THREAD=" + second, *case, flush=True)
        env = test_settings.fresh(**driver, **case, HALO2_PORT_GRAPHICS="vulkan",
                                  HALO2_PORT_WINDOW="1", HALO2_PORT_SECOND_THREAD=second, LP_NUM_THREADS="2")
        env = {key: value for key, value in env.items() if not key.startswith("TEST_") or key in case}
        if case.get("TEST_ORDINARY") != "unset":
            env["HALO2_PORT_WINDOW_DIRECT"] = case.get("TEST_ORDINARY", "1")
        result = subprocess.run([program], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                timeout=90, text=True)
        print(result.stdout, end="")
        if result.returncode or "PASS end" not in result.stdout or any(
                not line.startswith(("PASS ", "window:", "graphics:", "port window:"))
                for line in result.stdout.splitlines()):
            sys.exit("Window comparison failed or the checking layer reported a problem.")
        refused = "TEST_FAMILY" in case or "TEST_FORMAT" in case
        if result.stdout.count("using uploads until the window changes") != int(refused):
            sys.exit("Expected one notice for a permanent surface refusal and none for temporary errors.")
        if "TEST_WATCH" in case:
            totals = report.read_text()
            if "TOTAL reports 0," not in totals:
                sys.exit(totals)
            print(totals, end="")


if __name__ == "__main__":
    main()
