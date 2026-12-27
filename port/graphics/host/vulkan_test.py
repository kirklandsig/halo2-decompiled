"""Run the Vulkan table and draw tests on 64-bit Linux without a Vulkan driver."""

import pathlib
import subprocess
import sys

GRAPHICS = pathlib.Path(__file__).resolve().parents[1]
sys.path[:0] = [str(GRAPHICS), str(GRAPHICS.parent)]

import card_tests
import test_settings


def main():
    # Use the same 32-bit console words and host objects as the validation layer tests.
    folder = card_tests.OUT / "vulkan-unit"
    test_settings.own(folder / "root")
    log = []
    _, why = card_tests.build_layer_tests(log, tests=(), place=folder.name)
    if why:
        sys.stderr.write("".join(log))
        sys.exit(why)

    # The test includes the backend and supplies two calls to exercise failure and count requests.
    # The texture room check below uses 5 slots and 4099 MB. The backend
    # raises the slot count to 8 and keeps the low 12 bits of 4099, giving 3 MB.
    objects = sorted(obj for obj in (folder / "obj").glob("*.o") if obj.name != "graphics_graphics_vulkan.o")
    program = folder / "vulkan_test"
    subprocess.run([*card_tests.LAYER_CC, "-I", folder / "platform", GRAPHICS / "host/vulkan_test.c",
                    *objects, "-Wl,--wrap=port_pixel_push_words,--wrap=pthread_create",
                    "-no-pie", "-lm", "-ldl", "-lpthread", "-o", program], check=True)
    requested_slots = 5
    requested_megabytes = 4096 + 3  # Only the low twelve bits survive.
    env = test_settings.fresh(HALO2_PORT_VULKAN_TEXTURE_ROOM=f"{requested_slots},{requested_megabytes}")
    result = subprocess.run([program], env=env, stderr=subprocess.PIPE, text=True)
    if result.returncode or "most apart (0 depth steps) at 4, 2: 00123400 against 00123401" not in result.stderr:
        sys.stderr.write(result.stderr)
        sys.exit("Vulkan tests failed or the stencil report did not identify the differing pixel")


if __name__ == "__main__":
    main()
