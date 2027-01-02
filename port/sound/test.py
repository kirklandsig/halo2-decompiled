"""Builds the sound device, holds its calls against the game's, and checks what it plays: the calls by small programs in the
game's own build (startup_test.cpp and the others), everything else by the parts in the modules test_*.py beside this one.

    python3 port/sound/test.py                      everything
    python3 port/sound/test.py --only echo numbers  the parts whose names have one of these words
"""
import argparse
import functools
import os
from pathlib import Path
import re
import subprocess
import sys

SOUND = Path(__file__).resolve().parent
sys.path += [str(SOUND.parent), str(SOUND)]
import test_settings  # noqa: E402  (port/test_settings.py)
from test_bench import OBSERVED, Bench, c_source_names, linux_link_command  # noqa: E402
from test_build import (  # noqa: E402
    GAME_CXX, GAME_SUPPORT, OUT, RESET_COUNTER, ROOT, RUNTIME_CC, STAND_IN_CC, compile_one, game_support, inventory,
    link_objects, llvm_nm, prepare_header, run, startup_constants, symbols)
from test_clock import clock_edges_part, clock_part, order_part, order_wave_part  # noqa: E402
from test_levels import levels_part  # noqa: E402
from test_music import music_part  # noqa: E402
from test_numbers import echo_part, full_scale_part, numbers_part  # noqa: E402
from test_outputs import linux_outputs, windows_outputs  # noqa: E402
from test_positions import inherited_voice_part, moving_part, positions_part, room_sends_part  # noqa: E402
from test_reference import mixer_part, processing_part  # noqa: E402
from test_runs import Checks, NotRun  # noqa: E402
from test_same_samples import same_samples_part, windows_samples_part  # noqa: E402
from test_speakers import host_speakers_part, speaker_files_part, speakers_part  # noqa: E402
from test_threads import priorities_part, threads_part, voices_part, waits_part  # noqa: E402
from test_windows import WindowsBench  # noqa: E402
from test_witness import Witness  # noqa: E402  (port/test_witness.py)
import source_tree  # noqa: E402  (tools/source_tree.py, which test_build.py puts in reach)

# the game's files that call the device
CALLERS = ("sound_driver_initialization", "sound_driver_channels", "sound_driver_voices_and_fades", "sound_effects_image",
           "sound_driver_channel_properties", "sound_playback", "sound_stream_codecs", "sound_stream_flush")
# the programs that check the calls (NAME_test.cpp), each with the device alone or with the game's own driver
FAMILIES = ("startup", "frame", "buffer", "stream", "decoder", "effects", "game", "samples", "mixer", "processing")
LINUX, WINDOWS = "", " (Windows, under Wine)"
# The parts in the order of the report. The mixer's is first: it leaves the two captures the Windows output plays.
# The Linux outputs check against mix-check.wav.
PARTS = (
    ("mixer", mixer_part, LINUX), ("host outputs", linux_outputs, LINUX), ("host outputs", windows_outputs, WINDOWS),
    ("device clock", clock_part, LINUX), ("device clock", clock_part, WINDOWS), ("clock edges", clock_edges_part, LINUX),
    ("device order", order_part, LINUX), ("device order", order_part, WINDOWS), ("order in a wave file", order_wave_part, LINUX),
    ("six speakers", speakers_part, LINUX), ("six speakers", speakers_part, WINDOWS),
    ("speakers in wave files", speaker_files_part, LINUX),
    ("host speakers", host_speakers_part, LINUX), ("host speakers", host_speakers_part, WINDOWS),
    ("positions", positions_part, LINUX), ("room sends", room_sends_part, LINUX), ("gliding gains", moving_part, LINUX),
    ("a voice taken over", inherited_voice_part, LINUX),
    ("gliding levels", levels_part, LINUX), ("the same samples", same_samples_part, LINUX),
    ("the same samples", windows_samples_part, WINDOWS), ("full scale", full_scale_part, LINUX), ("the rooms' echo", echo_part, LINUX),
    ("the game's numbers", numbers_part, LINUX), ("music", music_part, LINUX), ("music", music_part, WINDOWS),
    ("voices", voices_part, LINUX), ("sound threads", threads_part, LINUX), ("thread priorities", priorities_part, WINDOWS),
    ("the game's waits", waits_part, LINUX), ("the game's waits", waits_part, WINDOWS),
    ("processing", processing_part, LINUX))


class Device:
    """The device's objects and the game's, and what the two must have in common"""

    def __init__(self, args, log):
        self.log, self.nm = log, llvm_nm()
        header = prepare_header(args.platform)
        # The last two words of RUNTIME_CC are its include folders. The two folders given here take their place.
        self.host = RUNTIME_CC[:-2] + [f"-I{OUT / 'include'}", f"-I{args.platform}", "-Wall", "-Wextra", "-Werror",
                                       "-Wno-unused-parameter"]
        self.game = GAME_CXX + ["-include", args.compat / "msvc.h", f"-I{args.compat}", f"-I{args.platform}",
                                *(f"-I{ROOT / folder}" for folder in source_tree.include_folders())]
        self.callers = {name: compile_one(self.game, ROOT / source_tree.path_of(name + ".cpp"), "game_", log) for name in CALLERS}
        self.direct, virtual = inventory(header, self.nm, self.callers.values(), log)
        self.expected = set(self.direct) | virtual
        self.census = (f"{len(self.direct)} named calls from {len(self.callers)} game objects and {len(virtual)} virtual "
                       "methods")

    def build(self, args):
        """Build the device and runtime, check the device's exports and link the C++ test programs."""
        def files(folder, prefix):
            return [compile_one(self.host, folder / (name + ".c"), prefix, self.log) for name in c_source_names(folder)]
        self.native = files(SOUND, "sound_")
        self.check_exports()
        everything = self.native + files(args.runtime, "runtime_")
        everything.append(compile_one(self.host, args.compat / "msvc_runtime.c", "compat_", self.log))
        everything.append(compile_one(self.host, SOUND / "observe_test.c", "inspect_", self.log))
        tests = {family: compile_one(self.game, SOUND / f"{family}_test.cpp", "test_", self.log) for family in FAMILIES}
        driver = [self.callers[name] for name in ("sound_driver_initialization", "sound_driver_voices_and_fades",
                                                  "sound_effects_image", "sound_stream_flush")]
        driver += [game_support(self.game, name, self.log) for name in (*GAME_SUPPORT, "sound_stream_codecs")]
        more = {"game": driver + [self.callers["sound_driver_channels"]],
                "processing": driver + [compile_one(self.game, SOUND / f"{name}_test.cpp", "test_", self.log)
                                        for name in ("parameters", "velocity")] +
                [game_support(self.game, name, self.log) for name in ("sound_random_parameters", "sound_gain_curves",
                                                                      "sound_level_constants")] +
                [startup_constants(self.game, self.log)]}
        # Rename symbols once per object, including objects shared by the game and processing tests.
        linked = link_objects(
            list(dict.fromkeys([*everything, *tests.values(), *more["game"], *more["processing"]])),
            self.nm, self.log)
        self.objects = {obj.stem: linked[obj] for obj in everything}
        self.programs = {}
        for family, test in tests.items():
            # game_test.cpp stands in front of the game's sound_effects_reload_image and stops the program if it is called.
            # This is its compiled name after link_objects, which turns each @ into ~.
            wrap = OBSERVED + (("?sound_effects_reload_image~~YIXXZ",) if family == "game" else ())
            program = self.programs[family + "_test"] = OUT / (family + "_test")
            objects = [linked[test], *self.objects.values()]
            objects.extend(linked[obj] for obj in more.get(family, []))
            run(linux_link_command(program, objects, wrap), self.log)

    def check_exports(self):
        """Require exactly the game's named calls and the reset counter. Other exports must start with sound_."""
        defined = set().union(*(symbols(self.nm, obj, "--defined-only", self.log) for obj in self.native))
        exports = {name for name in defined if re.fullmatch(r"[_@]\w+@\d+", name)}
        unexpected = {name for name in defined - exports - {RESET_COUNTER} if not name.startswith("sound_")}
        if unexpected:
            raise RuntimeError("unexpected device exports: " + ", ".join(sorted(unexpected)))
        if exports != set(self.direct.values()) or RESET_COUNTER not in defined:
            raise RuntimeError("game and device differ in " + ", ".join(sorted(exports ^ set(self.direct.values()))) +
                               ("" if RESET_COUNTER in defined else ", and the reset counter is missing"))


def call_checks(device, bench):
    """Run the call tests and return each program's Checks and the expected calls that pass at least once and never fail."""
    checks, passed, failed = [], set(), set()
    for family in FAMILIES:
        check = Checks("sources" if family == "samples" else family)  # keep the report label
        checks.append(check)
        p = subprocess.run([bench.programs[family + "_test"]], cwd=OUT, env=bench.settings(), capture_output=True, text=True,
                           timeout=600)
        bench.log.write(p.stdout + p.stderr)
        for line in p.stdout.splitlines():
            if line.startswith(("PASS ", "FAIL ")):
                result, name, place = line.split(" ", 2)
                check(f"{name} {place}", ["failed"] if result == "FAIL" else [])
                (failed if result == "FAIL" else passed).add(name)
        if "DONE" not in p.stdout.splitlines() or p.returncode and not check.failed:
            check("the program", [f"stopped with exit {p.returncode}"])
    unknown = {name for name in passed if not name.startswith("test.")} - device.expected
    if unknown:
        raise RuntimeError("checks of calls that the game does not make: " + ", ".join(sorted(unknown)))
    return checks, device.expected & passed - failed


def guarded(check, function, *arguments):
    """Run one part or its final checks. Record a skip or failure here so the remaining parts can run."""
    try:
        return function(*arguments)
    except NotRun as why:
        check.not_run = str(why)
    except (OSError, RuntimeError, ValueError, LookupError, TypeError, subprocess.TimeoutExpired) as error:
        check(type(error).__name__, [str(error)[-2000:]])


# The parts that can be retried after a delay, and the maximum number of attempts in all
BY_THE_CLOCK, RUNS = ("host outputs", "device clock", "device order", "six speakers", "host speakers"), 5


def part_checks(parts, bench, windows):
    """Run the parts in order. A part can return a function to check its long runs.
    Call these functions last so the long runs overlap the other tests.

    A delay longer than the output's reserve can interrupt playback even when the output works.
    If Witness detects a delay, retry each failed part in BY_THE_CLOCK on its own, up to RUNS attempts in all.
    A check that passes on a later attempt counts as passed.
    """
    def begin(name, part, system):
        check = Checks(name + system)
        return check, guarded(check, lambda: part(windows() if system == WINDOWS else bench, check))
    with Witness() as witness:
        started = [begin(*part) for part in parts]
        for check, end in started:
            if end:
                guarded(check, end)
    for part, (check, _) in zip(parts, started):
        held_up = witness
        for _ in range(RUNS - 1):
            if not check.failed or part[0] not in BY_THE_CLOCK or not held_up.saw_a_hold_up():
                break
            before = held_up.longest
            with Witness() as held_up:
                later, end = begin(*part)
                if end:
                    guarded(later, end)
            check.take(later, before)
    return [check for check, _ in started]


def options():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for folder in ("platform", "compat", "runtime"):
        parser.add_argument("--" + folder, type=lambda path: Path(path).resolve(), default=SOUND.parent / folder,
                            help=f"another port/{folder}, to try a changed copy")
    parser.add_argument("--only", nargs="+", metavar="WORD", help="only the parts whose names have one of these words")
    parser.add_argument("--baseline", action="store_true", help="count the calls in the game's objects, and build no device")
    parser.add_argument("--prepare", action="store_true", help="prepare the platform's header for a C build, and no more")
    args = parser.parse_args()
    names = list(dict.fromkeys(name + system for name, _, system in PARTS))
    unknown = [word for word in args.only or () if not any(word in name for name in names)]
    if unknown:
        parser.error("--only: no part's name has %s. The parts: %s" % (" or ".join(unknown), ", ".join(names)))
    return args


def chosen_parts(words):
    """The parts whose names have one of WORDS, or every part. "host outputs" brings the mixer's part for its captures."""
    parts = [part for part in PARTS if not words or any(word in part[0] + part[2] for word in words)]
    plays = any(part[0] == "host outputs" for part in parts)
    return [PARTS[0], *parts] if plays and PARTS[0] not in parts else parts


def measure(args, log):
    """Build the device, run the checks and return the report's lines and whether everything checked passed.
    Skipped parts do not count against it. With --baseline only count the game's calls."""
    device = Device(args, log)
    if args.baseline:
        return [device.census], True
    device.build(args)
    env = dict(os.environ, HALO2_PORT_GAMEPADS="0", HALO2_PORT_SOUND_MUSIC_LIBRARY=str(OUT / "stand_in_music.so"))
    run(STAND_IN_CC + ["-o", env["HALO2_PORT_SOUND_MUSIC_LIBRARY"], SOUND / "music_test_linux.c"], log)
    bench = Bench(device.host, device.nm, device.objects, env, log)
    bench.programs.update(device.programs)
    checks, calls = call_checks(device, bench) if not args.only else ([], device.expected)
    checks += part_checks(chosen_parts(args.only), bench, functools.cache(lambda: WindowsBench(log, bench)))
    report = [device.census] + [line for check in checks for line in check.report()]
    report += [f"calls: {len(calls)} of {len(device.expected)} pass" +
               "".join("; not " + name for name in sorted(device.expected - calls))] if not args.only else []
    report.append(f"Total: {sum(len(check.passed) for check in checks)} checks passed, "
                  f"{sum(len(check.failed) for check in checks)} failed")
    return report, calls == device.expected and not any(check.failed for check in checks)


def main():
    args = options()
    test_settings.own(OUT / "host")
    for name in [name for name in os.environ if name.startswith("SOUND_")]:     # the stand-ins' and test programs' settings
        del os.environ[name]
    if args.prepare:
        prepare_header(args.platform)
        return 0
    for folder in ("obj", "link", "host"):
        (OUT / folder).mkdir(parents=True, exist_ok=True)
    with (OUT / "test.log").open("w") as log:
        try:
            report, ok = measure(args, log)
        except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
            report, ok = [str(error)], False
    summary = "\n".join(report) + "\n"
    (OUT / "summary.txt").write_text(summary)
    print(summary, end="")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
