#!/usr/bin/env python3
"""port/speed/test.py: the checks of port/speed (tests/), with no game data.

    python3 port/speed/test.py          # the PC suite (host_checks_test.py runs separately)
    python3 port/speed/test.py -k reads # those whose function's name has "reads"
    python3 port/speed/test.py --arm    # the drawing's, as 64-bit ARM programs in the host's emulator
    python3 port/speed/test.py --graphics HALO2_PORT_PIXEL_WIDE=check   # port/graphics/test.py under a setting of the drawing

Needs clang, nm and addr2line, no game data, no Wine. Exit 0 when every check passes. Except with --graphics, its scratch
files go to a folder of their own under build/speed, which is deleted at the end.
"""
import argparse
import importlib.util
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.append(os.path.dirname(HERE))
sys.dont_write_bytecode = True
import test_settings  # noqa: E402  (port/test_settings.py)
from tests import common, forms, other_tables, programs, quiet_card, run_table, sampled, small_pcs  # noqa: E402
from tests import drawing_order, drawing_pixels, drawing_reads  # noqa: E402

# The drawing tests share compiled objects for each host. Up to programs.JOBS forms run at once.
DRAWING = [drawing_order.named_corners, drawing_order.queued_corners, drawing_pixels.alpha_kill,
           drawing_pixels.unchanged_pixels, drawing_pixels.dark_rows, drawing_pixels.color_programs, drawing_reads.level_bound,
           drawing_reads.wide_reads_by_halves, drawing_pixels.stipple, drawing_reads.water, drawing_reads.shadow_maps,
           drawing_reads.several_reads, drawing_order.hidden_blocks, drawing_order.joined_draws, drawing_order.waiting_bands,
           drawing_pixels.one_color, drawing_reads.row_reads, drawing_pixels.half_rows]
# and those run on the PC alone, or that hold ARM against it
PC_ALONE = [drawing_reads.level_as_bytes, drawing_reads.wide_reads, drawing_pixels.vector_steps]
# Run the sampler before the other tests in this suite.
SAMPLED = [sampled.sampler, sampled.last_samples, sampled.full_disk, quiet_card.quiet_card, quiet_card.quiet_card_windows]
TOOLS = [run_table.harness_command, run_table.main_table, run_table.stages_and_owners, run_table.by_time,
         run_table.threads_busy, run_table.drawing_checks, run_table.kept_log, run_table.queue_notes, run_table.census,
         sampled.code_without_a_file, other_tables.compared, other_tables.compared_parts, other_tables.scene,
         other_tables.slowest, other_tables.lines, forms.words_of_a_form, forms.order_and_windows, forms.processors_of_a_run,
         forms.turn_means_and_summary, forms.names_of_a_program, forms.memory_of_a_run, forms.work_of_the_main_thread,
         forms.way_of_drawing, forms.place_of_the_count, small_pcs.choice_of_processors, small_pcs.processors_of_their_own,
         small_pcs.finding_the_game, small_pcs.frames_in_memory, small_pcs.settings_of_a_run, small_pcs.frames_by_their_times,
         small_pcs.invalid_windows_rejected]


def graphics_with(settings):
    """Run port/graphics/test.py and return its exit status.
    Apply the drawing settings in SETTINGS as NAME=VALUE pairs unless a test sets its own.
    Leave the environment, sys.argv, sys.path and test_settings.without changed."""
    given = dict(setting.partition("=")[::2] for setting in settings)
    wrong = [name for name in given if not name.startswith(("HALO2_PORT_PIXEL_", "HALO2_PORT_RASTER_"))]
    if wrong:
        raise SystemExit("speed test: no setting of the drawing's: %s" % ", ".join(wrong))
    sys.path.insert(0, programs.GRAPHICS)
    spec = importlib.util.spec_from_file_location("graphics_test", os.path.join(programs.GRAPHICS, "test.py"))
    suite = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(suite)
    plain = test_settings.without
    test_settings.without = lambda *a, **k: dict(plain(*a, **k), **given)
    suite.KEPT_SETTINGS = tuple(suite.KEPT_SETTINGS) + tuple(given)
    os.environ.update(given)
    sys.argv = ["test.py"]
    return suite.main()


def run_checks(arm, named):
    if arm:
        programs.CHOSEN[0] = programs.ARM
    # Finish each test before the next starts so their job limits never add up.
    tests = DRAWING if arm else SAMPLED + DRAWING + PC_ALONE + TOOLS
    for test in tests:
        if named in test.__name__:
            test()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-k", default="", metavar="NAME", help="only the checks whose function's name has this")
    ap.add_argument("--arm", action="store_true", help="the drawing's checks as 64-bit ARM programs in the emulator")
    suite = ap.add_mutually_exclusive_group()
    suite.add_argument("--jobs", type=int, default=programs.JOBS,
                       help="drawing files compiled or test programs run at once (default: %(default)s, 0: one per processor)")
    suite.add_argument("--graphics", metavar="NAME=VALUE", nargs="+",
                       help="run port/graphics/test.py under these drawing settings instead")
    args = ap.parse_args()
    if args.graphics:
        return graphics_with(args.graphics)
    programs.JOBS = args.jobs if args.jobs > 0 else os.cpu_count() or 1
    missing = [tool for tool in ("clang", "nm", "addr2line") if not common.have(tool)]
    if missing:
        sys.exit("speed test: missing: %s" % ", ".join(missing))
    if args.arm:
        missing_arm = programs.lacks_arm()
        if missing_arm:
            sys.exit("speed test: --arm: %s (port/compat/not_x86/README.md names the packages)" % missing_arm)
    test_settings.own(common.scratch("root"))
    try:
        run_checks(args.arm, args.k)
    finally:
        for folder in common.SCRATCH:
            shutil.rmtree(folder, ignore_errors=True)
    if not common.RESULTS:
        sys.exit("speed test: no checks ran for %r" % args.k)
    failed = [name for name, ok in common.RESULTS if not ok]
    print("speed test: %d checks, %d pass, %d fail" % (len(common.RESULTS), len(common.RESULTS) - len(failed), len(failed)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
