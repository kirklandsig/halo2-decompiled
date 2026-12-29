"""Check that the mixer's shorter ways give the same samples as the plain ones (same_samples_test.c).
"""


def same_samples_part(bench, check):
    """Compare the loops for both sides at once with plain ones, and three recordings of one play with each other:
    one with no calls between the game's frames, one with calls that change nothing plus status checks and mixing
    every seven milliseconds, one mixed at each millisecond."""
    bench.program("same_samples_test")
    recordings = {mode: bench.record("same_samples_test", ["play", mode]) for mode in ("quiet", "asked", "mixed")}
    sums = bench.start("same_samples_test", ["sums"]).finish()
    for line in [*sums.stdout, *recordings["asked"].lines]:
        if line.startswith(("PASS ", "FAIL ")):
            check(line[5:], ["it is not so"] if line.startswith("FAIL") else [])
    quiet = recordings["quiet"]
    problems = [recording.said for recording in recordings.values() if recording.said]
    if not any(quiet.samples):
        problems.append("nothing is heard")
    for mode in ("asked", "mixed"):
        wrong = sum(a != b for a, b in zip(quiet.samples, recordings[mode].samples))
        if wrong or len(quiet) != len(recordings[mode]):
            problems.append(f"{wrong} of {len(quiet.samples)} samples differ in the play that is {mode}")
    check("a play is the same, sample for sample, with calls that change nothing at each millisecond, and mixed at each", problems)
