"""Check the mixer's shorter ways against plain ones, and the Windows mixer against the Linux one
(same_samples_test.c and busy_test.c)."""
import array

from test_bench import wave_data

# the calls that busy_test.c counts
BUSY_WRAP = ("sound_output_write", "sound_mix_span", "sound_filter_apply", "sound_sum_add_sides")


def same_samples_part(bench, check):
    """Compare the loops for both sides at once with plain ones, and three recordings of one play with each other:
    one with no calls between the game's frames, one with calls that change nothing plus status checks and mixing
    every seven milliseconds, one mixed at each millisecond."""
    bench.program("same_samples_test")
    recordings = {mode: bench.record("same_samples_test", ["play", mode]) for mode in ("quiet", "asked", "mixed")}
    sums = bench.start("same_samples_test", ["sums"]).finish()
    for source, lines, count in (("sums", sums.stdout, 9), ("asked", recordings["asked"].lines, 3)):
        results = [line for line in lines if line.startswith(("PASS ", "FAIL "))]
        if len(results) != count or len({line[5:] for line in results}) != count:
            raise RuntimeError(f"expected {count} distinct checks from {source}")
        for line in results:
            check(line[5:], ["it is not so"] if line.startswith("FAIL") else [])
    quiet = recordings["quiet"]
    problems = [recording.said for recording in recordings.values() if recording.said]
    if len(quiet) != 3 * 48000:
        problems.append(f"{len(quiet)} frames for three seconds")
    if not any(quiet.samples):
        problems.append("nothing is heard")
    for mode in ("asked", "mixed"):
        wrong = sum(a != b for a, b in zip(quiet.samples, recordings[mode].samples))
        if wrong or len(quiet) != len(recordings[mode]):
            problems.append(f"{wrong} of {len(quiet.samples)} samples differ in the play that is {mode}")
    check("a play is the same, sample for sample, with calls that change nothing at each millisecond, and mixed at each", problems)

    busy_scene(bench, check)


def busy_scene(bench, check):
    """Compare one second of 48 voices with the same play resampled one frame at a time.
    Check that the counts of loop blocks and passes over the four corners agree."""
    bench.program("busy_test", wrap=BUSY_WRAP)
    busy, plain = (bench.record("busy_test", [mode]) for mode in ("count", "plain"))
    problems = [run.said for run in (busy, plain) if run.said]
    if len(busy) != 48000 or not any(busy.samples):
        problems.append(f"{len(busy)} frames, expected one second of sound")
    if busy.samples != plain.samples:
        first = next((i for i, (a, b) in enumerate(zip(busy.samples, plain.samples)) if a != b), None)
        problems.append(f"first difference at sample {first}" if first is not None else "different recording lengths")
    check("48 voices with loops, packets, oscillators, filters and echo against one frame at a time", problems)
    calls = {}
    for line in busy.lines:
        if line.startswith(("BLOCKS loops ", "BLOCKS corners ")):
            _, name, blocks, *_ = line.split()
            calls[name] = int(blocks)
    once = calls.get("loops") and calls["loops"] == calls.get("corners")
    check("one resampler call per audible loop block", [] if once else [f"block counts {calls}"])


def windows_samples_part(bench, check):
    """Play two of these scenes as Windows programs and as Linux ones. Each sample has to be the same.
    The C files are the same too, but each program takes its sines and powers from its own system's library."""
    for name, arguments, wrap in (("busy_test", ["count"], BUSY_WRAP), ("same_samples_test", ["play", "quiet"], ())):
        bench.program(name, wrap=wrap)
        bench.linux.program(name, wrap=wrap)
        wave = bench.folder / (name + ".wav")
        run = bench.start(name, arguments, HALO2_PORT_SOUND_WAV=f"{bench.drive}{wave}").finish()
        here, there = array.array("h", wave_data(wave)), bench.linux.record(name, arguments).samples
        wrong = sum(a != b for a, b in zip(here, there))
        problems = [f"said {line}" for line in run.stderr]
        if wrong or len(here) != len(there) or not any(here):
            problems.append(f"{wrong} samples differ, of {len(here)} here and {len(there)} on Linux")
        check(f"{name}.c plays the same samples as on Linux", problems)
