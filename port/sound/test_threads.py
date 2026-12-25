"""The two threads of the device, the game's long waits for the graphics driver, and the voices of other players."""
import re

from test_build import SOUND

# Every thread of the port takes the runtime's alternate signal stack first thing (port/runtime/host_faults.h). Without it a
# stack overflow there ends the program with nothing said. threads_test.c stands on each thread, in front of the mixer's
# call to the talkers and as the queue's output, and tells of the stack or uses the thread's own up.
THREADS = {"clock": ("the mixer's clock thread", 2), "feed": ("the outputs' queue thread", 15)}     # (name, Windows's priority)
NO_FAULT_STACK = {"HALO2_PORT_FAULT_STACK": "0"}
FAULT_STACK_LEAST = 65536
OVERFLOW = re.compile(r"port runtime: stack overflow on thread \d+ \(not the main thread\): at 0x[0-9a-f]+, "
                      r"address 0x[0-9a-f]+, stack pointer 0x[0-9a-f]+; the thread's stack 0x[0-9a-f]+ to "
                      r"0x[0-9a-f]+ \((\d+) KB\), the address \d+ bytes (?:below|above) its bottom")
SEGMENTATION_FAULT = -11


def threads_part(bench, check):
    bench.program("threads_test", wrap=("sound_voice_mix",))
    for thread, (name, _) in THREADS.items():
        def run(what, **settings):
            return bench.start("threads_test", [thread, what], HALO2_PORT_SOUND_OUTPUT="alsa", **settings)

        def stack_bytes(**settings):
            ended = run("stack", **settings).finish()
            if thread == "clock" and ended.value("LIVE") != ["1"]:
                raise RuntimeError("no host output was open")
            return int(ended.value(f"{thread.upper()}_THREAD")[1])

        def overflow_lines(**settings):
            started = run("overflow", **settings)
            code = started.process.wait(timeout=60)
            said = started.paths[1].read_text(errors="replace").splitlines()
            return code, [line for line in said if "stack overflow" in line]

        size = stack_bytes()
        check(f"{name} has an alternate signal stack ({size} bytes)", [] if size >= FAULT_STACK_LEAST else ["too small"])
        size = stack_bytes(**NO_FAULT_STACK)
        check(f"{name} has none with HALO2_PORT_FAULT_STACK=0", [f"{size} bytes"] if size else [])
        code, lines = overflow_lines()
        kept = OVERFLOW.match(lines[0]) if len(lines) == 1 else None
        check(f"a stack overflow on {name} is reported, then the program ends by the fault",
              [] if kept and code == SEGMENTATION_FAULT else [f"status {code}, said {lines[:2]}"])
        code, lines = overflow_lines(**NO_FAULT_STACK)
        check(f"with HALO2_PORT_FAULT_STACK=0 the same overflow on {name} says nothing",
              [] if not lines and code == SEGMENTATION_FAULT else [f"status {code}, said {lines[:2]}"])


def priorities_part(bench, check):
    """Windows: each thread goes before the program's others (urgent.h). The device is linked without voice_source.c, whose
    one call of the mixer's threads_test.c then has"""
    bench.program("threads_test", [path.stem for path in sorted(SOUND.glob("*.c"))
                                   if "_test" not in path.stem and path.stem != "voice_source"])
    for thread, (name, wanted) in THREADS.items():
        found = bench.start("threads_test", [thread, "priority"]).finish()
        priority = int(found.value(f"{thread.upper()}_THREAD")[1])
        check(f"{name} goes before the program's others (priority {priority})", [] if priority == wanted else [f"not {wanted}"])


def waits_part(bench, check):
    """The game's thread in a long call of the graphics driver (waits.h). waits_test.c makes the clock's ticks itself and
    stands in for the game's routine, so no load of the machine changes a count"""
    bench.program("waits_test", ("waits",))
    run = bench.start("waits_test", []).finish()
    found = [match for line in run.stdout for match in [re.match(r"CHECK (ok|FAIL) (.*?) \(\d+ calls\)\s*$", line)] if match]
    if not found:
        raise RuntimeError("waits_test made no check")
    for match in found:
        check(match[2], [] if match[1] == "ok" else ["not so"])


def voices_part(bench, check):
    """Other players' voices on the speakers (voice_source.c): the talkers' own mix, then one talker beside a game's sound
    in the whole device's capture"""
    bench.program("voice_source_test")
    wave = bench.folder / "voices.wav"
    for started in (bench.start("voice_source_test", ["unit"]),
                    bench.start("voice_source_test", ["device", wave], HALO2_PORT_SOUND_WAV=str(wave))):
        run = started.finish()
        for line in run.stdout:
            if line.startswith(("PASS ", "FAIL ")):
                result, name, *detail = line.split(" ", 2)
                check(name.replace("test.voice.", "").replace("_", " "), detail if result == "FAIL" else [])
    wave.unlink()
