"""Check the device and the Vulkan backend on 64-bit Linux without a Vulkan driver."""

import pathlib
import subprocess
import sys
import tempfile

GRAPHICS = pathlib.Path(__file__).resolve().parents[1]
sys.path[:0] = [str(GRAPHICS), str(GRAPHICS.parent)]

import card_tests
import test_settings


def captures(folder, device, env):
    program = folder / "capture_test"
    subprocess.run([*card_tests.LAYER_CC, "-I", folder / "platform", GRAPHICS / "host/capture_test.c", *device,
                    "-Wl,--wrap=port_window_wanted,--wrap=port_vulkan_on,--wrap=port_vulkan_present",
                    "-Wl,--wrap=port_vulkan_sync,--wrap=port_vulkan_loss_counts,--wrap=port_raster_copy",
                    "-no-pie", "-lm", "-ldl", "-lpthread", "-o", program], check=True)
    failed = []
    for case, picture, warning in (("retry", False, "file"), ("notes", False, "notes"), ("long", False, "notes"),
                                   ("both", True, "notes"), ("writer", True, "notes"), ("loss", True, "file")):
        with tempfile.TemporaryDirectory(dir=folder) as root:
            settings = dict(env, HALO2_PORT_FRAME_FILE="x" * 1020 if case == "long" else "frame.bmp",
                            HALO2_PORT_FRAME_FILE_QUEUE="0",
                            HALO2_PORT_FRAME_FILE_SECONDS="60" if case == "retry" else "0",
                            HALO2_PORT_FRAME_FILE_THREAD=str(int(case == "writer")),
                            HALO2_PORT_FRAME_NOTES=str(int(case in ("notes", "long"))))
            result = subprocess.run([program, case], cwd=root, env=settings, stderr=subprocess.PIPE, text=True, timeout=20)
            bmp = pathlib.Path(root) / "frame.bmp"
            if result.returncode or bmp.is_file() != picture or result.stderr.count(
                    f"the frame {warning} could not be written") != 1:
                sys.stderr.write(result.stderr)
                failed.append(case)
            if case == "loss":
                if bmp.read_bytes()[54:58] != bytes([0x27] * 4):
                    failed.append("last picture")
                notes = bmp.with_suffix(".bmp.txt").read_text()
                for line in ("frame\t1\n", "cube-map and dot-product lookups under the minifying filter",
                             "draws left to the software path: shader refused, texture, depth buffer, other"):
                    if line not in notes:
                        failed.append(line.strip())
    if failed:
        sys.exit("Frame capture failed for " + ", ".join(failed))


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
    captures(folder, device, env)
    for name in ("boundaries_test", "stream_test", "decode_test", "stages_test"):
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
                    "-Wl,--wrap=port_window_wanted,--wrap=port_window_present",
                    "-no-pie", "-lm", "-ldl", "-lpthread", "-o", program], check=True)
    requested_slots = 5  # The backend raises this to 8, its minimum.
    requested_megabytes = 4096 + 3  # The backend keeps the low twelve bits, which give 3 MB.
    env = test_settings.fresh(HALO2_PORT_VULKAN_TEXTURE_ROOM=f"{requested_slots},{requested_megabytes}")
    for case in ("compilers", "failures"):
        subprocess.run([program, case], env=env, check=True, timeout=12)
    with tempfile.TemporaryDirectory(dir=folder) as root:
        subprocess.run([program, "cache"], env=test_settings.fresh(HALO2_PORT_ROOT=root), check=True, timeout=20)
        picture = pathlib.Path(root) / "frame.bmp"
        for wait, capture in ((1, False), (2, False), (1, True), (2, True), (0, True)):
            settings = dict(env, HALO2_PORT_VULKAN_AGAIN="0", HALO2_PORT_RASTER_QUEUE="0")
            if capture:
                settings.update(HALO2_PORT_FRAME_FILE=str(picture), HALO2_PORT_FRAME_NUMBER="1")
            subprocess.run([program, "readback", str(wait)], env=settings, check=True, timeout=10)
            if wait and picture.exists():
                sys.exit("a lost frame reached the picture file")
        if picture.read_bytes()[54:] != bytes([0x44]) * 128:
            sys.exit("a complete frame lost its drawn pixels")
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
