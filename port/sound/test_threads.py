"""The two threads of the device, the game's long waits for the graphics driver, and the voices of other players."""
import re

from test_bench import c_source_names

# threads_test.c runs its checks on the clock thread through sound_voice_mix
# and on the queue thread through the test output's play callback.
# Each entry gives the thread's name and expected Windows priority (urgent.h).
THREADS = {"clock": ("the mixer's clock thread", 2), "feed": ("the outputs' queue thread", 15)}
NO_FAULT_STACK = {"HALO2_PORT_FAULT_STACK": "0"}
FAULT_STACK_LEAST = 65536
OVERFLOW = re.compile(r"port runtime: stack overflow on thread \d+ \(not the main thread\): at 0x[0-9a-f]+, "
                      r"address 0x[0-9a-f]+, stack pointer 0x[0-9a-f]+; the thread's stack 0x[0-9a-f]+ to "
                      r"0x[0-9a-f]+ \((\d+) KB\), the address \d+ bytes (?:below|above) its bottom")
SEGMENTATION_FAULT = -11


def threads_part(bench, check):
    """On Linux, check each thread's alternate signal stack and whether the runtime reports
    a stack overflow with that stack enabled and disabled (port/runtime/host_faults.h)."""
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
            # An overflow ends the process before DONE, so finish() would reject the expected exit.
            started = run("overflow", **settings)
            code = started.process.wait(timeout=60)
            said = started.paths[1].read_text(errors="replace").splitlines()
            return code, [line for line in said if "stack overflow" in line]

        size = stack_bytes()
        check(f"{name} has an alternate signal stack ({size} bytes)",
              [] if size >= FAULT_STACK_LEAST else ["too small"])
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
    """Check the Windows thread priorities in urgent.h. Omit voice_source.c so threads_test.c
    supplies sound_voice_mix and can read the clock thread's priority inside the mixer."""
    bench.program("threads_test", c_source_names(omit=("voice_source",)))
    for thread, (name, wanted) in THREADS.items():
        found = bench.start("threads_test", [thread, "priority"]).finish()
        priority = int(found.value(f"{thread.upper()}_THREAD")[1])
        check(f"{name} goes before the program's others (priority {priority})",
              [] if priority == wanted else [f"not {wanted}"])


def waits_part(bench, check):
    """Check when the clock thread updates sound while the game waits for the graphics driver.
    waits_test.c supplies the clock ticks and counts calls to a stand-in for the game's update routine."""
    bench.program("waits_test", ("waits",), wrap=("pthread_mutex_lock",) if bench.system == "linux" else ())
    run = bench.start("waits_test", []).finish()
    found = [match for line in run.stdout
             for match in [re.match(r"CHECK (ok|FAIL) (.*?) \(\d+ calls\)\s*$", line)] if match]
    expected = 11 if bench.system == "linux" else 10
    if len(found) != expected or len({match[2] for match in found}) != expected:
        raise RuntimeError(f"expected {expected} distinct checks from waits_test")
    for match in found:
        check(match[2], [] if match[1] == "ok" else ["not so"])


def voices_part(bench, check):
    """Check the talkers' mix directly, then compare an 8 kHz talker with a game buffer playing
    the expected 48 kHz samples on the other speaker in a wave recording."""
    bench.program("voice_source_test")
    wave = bench.folder / "voices.wav"
    unit = bench.start("voice_source_test", ["unit"])
    device = bench.start("voice_source_test", ["device", wave], HALO2_PORT_SOUND_WAV=str(wave))
    for run, expected in ((unit.finish(), 43), (device.finish(), 3)):
        results = [line for line in run.stdout if line.startswith(("PASS ", "FAIL "))]
        if len(results) != expected:
            raise RuntimeError(f"voice_source_test reported {len(results)} checks, expected {expected}")
        for line in results:
            result, name, *detail = line.split(" ", 2)
            problems = (detail or ["failed"]) if result == "FAIL" else []
            check(name.replace("test.voice.", "").replace("_", " "), problems)
    wave.unlink()
