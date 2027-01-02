"""Check the device and the Vulkan backend on 64-bit Linux without a Vulkan driver."""

import pathlib
import subprocess
import sys
import tempfile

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

    # These host tests normally link the 32-bit device. Run them here too
    # so a host without 32-bit libraries can check vertices and texture data.
    device = sorted((folder / "obj").glob("*.o"))
    env = test_settings.fresh(MALLOC_ARENA_MAX="1", MALLOC_MMAP_MAX_="0", HALO2_PORT_RASTER_THREADS="2")
    for name in ("boundaries_test", "stream_test", "decode_test"):
        subprocess.run([*card_tests.LAYER_CC, "-I", folder / "platform", GRAPHICS / "host" / (name + ".c"),
                        *device, "-no-pie", "-lm", "-ldl", "-lpthread", "-o", folder / name], check=True)
        subprocess.run([folder / name], env=env, check=True, timeout=60)

    # vulkan_test.c includes graphics_vulkan.c itself, so the backend's own object stays out of the link.
    # The test counts calls to the pixel and perspective helpers and can make pthread_create fail.
    objects = [obj for obj in device if obj.name != "graphics_graphics_vulkan.o"]
    program = folder / "vulkan_test"
    subprocess.run([*card_tests.LAYER_CC, "-I", folder / "platform", GRAPHICS / "host/vulkan_test.c",
                    *objects, "-Wl,--wrap=port_pixel_push_words,--wrap=port_triangle_perspective,--wrap=pthread_create",
                    "-Wl,--wrap=fopen,--wrap=fwrite,--wrap=fclose,--wrap=fsync,--wrap=port_file_replace",
                    "-Wl,--wrap=pthread_cond_wait,--wrap=pthread_cond_clockwait,--wrap=port_window_room_driver",
                    "-no-pie", "-lm", "-ldl", "-lpthread", "-o", program], check=True)
    requested_slots = 5  # The backend raises this to 8, its minimum.
    requested_megabytes = 4096 + 3  # The backend keeps the low twelve bits, which give 3 MB.
    env = test_settings.fresh(HALO2_PORT_VULKAN_TEXTURE_ROOM=f"{requested_slots},{requested_megabytes}")
    with tempfile.TemporaryDirectory(dir=folder) as root:
        subprocess.run([program, "cache"], env=test_settings.fresh(HALO2_PORT_ROOT=root), check=True, timeout=20)
    orders = subprocess.run([program, "orders"], env=dict(env, HALO2_PORT_SECOND_THREAD="late"),
                            stderr=subprocess.PIPE, text=True)
    if orders.returncode:
        sys.stderr.write(orders.stderr[-2000:])
        sys.exit("Vulkan order search failed")
    result = subprocess.run([program], env=env, stderr=subprocess.PIPE, text=True)
    # The two stencil differences have distinct coordinates. Only the eighth difference
    # should produce a report. The ninth should produce none.
    stencil = "most apart (0 depth steps) at 4, 2: 00123400 against 00123401"
    if result.returncode or result.stderr.count("most apart (0 depth steps)") != 1 or stencil not in result.stderr:
        sys.stderr.write(result.stderr)
        sys.exit("Vulkan tests failed or the stencil report did not identify the differing pixel")


if __name__ == "__main__":
    main()
