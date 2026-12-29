"""Compare two pictures pixel by pixel, or compare the frames saved by two runs.

compare_text() uses the counts and checksums in the reports without opening the pictures."""

FAR_STEP = 16       # two colour values this far apart or more always count as far apart
FAR_TABLES = (bytes(v // FAR_STEP for v in range(256)), bytes((v + FAR_STEP // 2) // FAR_STEP for v in range(256)))
NOT_ZERO = bytes(255 if v else 0 for v in range(256))
FRAMES_PER_SCREEN = 6           # examples per run for each size and lit pixel count
FRAME_MATCHES_SHOWN = 40        # pairs with the same picture, regardless of frame number


def same_size(rows, other):
    return len(rows) == len(other) and all(len(a) == len(b) for a, b in zip(rows, other))


def pixels_changed(rows, other):
    """Count pixels whose first three bytes differ. Ignore the fourth byte of each pixel.
    Return None if the pictures differ in size."""
    if not same_size(rows, other):
        return None
    changed = 0
    for a, b in zip(rows, other):
        if a != b:
            # XOR the row once so each pixel needs only one three-byte slice.
            mixed = (int.from_bytes(a, "little") ^ int.from_bytes(b, "little")).to_bytes(len(a), "little")
            changed += sum(1 for i in range(0, len(mixed), 4) if mixed[i:i + 3] != b"\0\0\0")
    return changed


def values_far(rows, other):
    """Count large changes in individual colour channels, or return None if the pictures differ in size.

    To discount small changes from noise, compare each channel on two scales half a step apart.
    Both scales must detect the change. Differences of FAR_STEP or more always count.
    Differences of half a step or less never count."""
    if not same_size(rows, other):
        return None
    far = 0
    for a, b in zip(rows, other):
        if a == b:
            continue
        # Start with the three colour bytes of each pixel. Each scale clears the bytes it finds equal.
        both = int.from_bytes(b"\xff\xff\xff\0" * (len(a) // 4), "little")
        for scale in FAR_TABLES:
            apart = int.from_bytes(a.translate(scale), "little") ^ int.from_bytes(b.translate(scale), "little")
            both &= int.from_bytes(apart.to_bytes(len(a), "little").translate(NOT_ZERO), "little")
        far += len(a) - both.to_bytes(len(a), "little").count(0)
    return far


def picture(f):
    """What tells one kept frame's picture from another."""
    return f["size"], f["crc"]


def numbers_text(fa, fb):
    """Compare the frames that both runs kept under the same number. Return the report's lines: the counts, then a line for
    each such number. FA and FB map a frame's number to its entry in a run's report."""
    both = sorted(set(fa) & set(fb))
    same = [n for n in both if picture(fa[n]) == picture(fb[n])]
    return ["frames kept: %d and %d; kept under the same number in both: %d, of them the same picture (size and checksum): %d" % (
        len(fa), len(fb), len(both), len(same))] + [
        "  frame %6d: %s  (pixels not black %d and %d, colours %d and %d, checksums %s and %s)" % (
            n, "the same picture" if n in same else "differs", fa[n]["lit"], fb[n]["lit"], fa[n]["colours"], fb[n]["colours"],
            fa[n]["crc"], fb[n]["crc"]) for n in both]


def screens_text(fa, fb, name_a, name_b):
    """Reports which screens the two runs have in common, regardless of frame number.
    Groups non-black frames by picture size and count of lit pixels, then checks for matching checksums
    within each group shared by the runs."""
    def by_lit(frames):
        got = {}
        for n in sorted(frames):
            if frames[n]["lit"]:
                got.setdefault((frames[n]["size"], frames[n]["lit"]), []).append(frames[n])
        return got

    def listed(frames, key):
        return ",".join(str(f[key]) for f in frames[:FRAMES_PER_SCREEN])
    a, b = by_lit(fa), by_lit(fb)
    common = sorted(set(a) & set(b), key=lambda k: a[k][0]["number"])
    equal = [k for k in common if set(f["crc"] for f in a[k]) & set(f["crc"] for f in b[k])]
    return ["screens by their count of pixels not black: %d counts in %s, %d in %s, %d in both; of those, %d with a picture of "
            "the same checksum in both" % (len(a), name_a, len(b), name_b, len(common), len(equal))] + [
        "  %7d pixels: frames %s | %s: %s (colours %s | %s)" % (
            k[1], listed(a[k], "number"), listed(b[k], "number"), "the same picture" if k in equal else "no two alike",
            listed(a[k], "colours"), listed(b[k], "colours")) for k in common]


def compare_text(a, b, name_a, name_b, reached_line):
    """The reports A and B of two runs side by side. REACHED_LINE gives one line for what a report says its run reached."""
    fa, fb = (dict((f["number"], f) for f in report.get("frames", [])) for report in (a, b))
    lines = ["port/winplay: %s against %s" % (name_a, name_b), "", "%s: %s" % (name_a, reached_line(a)),
             "%s: %s" % (name_b, reached_line(b)), ""] + numbers_text(fa, fb)

    # Match each picture in A to its first occurrence in B, regardless of frame number.
    seen = {}
    for n in sorted(fb):
        seen.setdefault(picture(fb[n]), n)
    shared = [(n, seen[picture(fa[n])]) for n in sorted(fa) if picture(fa[n]) in seen]
    lines.append("pictures both runs kept, under any number: %d" % len(shared))
    lines += ["  frame %d of %s is frame %d of %s" % (x, name_a, y, name_b) for x, y in shared[:FRAME_MATCHES_SHOWN]]
    lines += screens_text(fa, fb, name_a, name_b)
    lines += ["", "each run's kept frames in order (number, run second, pixels not black, colours, checksum):"]
    for name, frames in ((name_a, fa), (name_b, fb)):
        lines.append("  %s:" % name)
        lines += ["    %6d  %7.1f s  %7d  %6d  %s" % (n, f.get("second", 0), f["lit"], f["colours"], f["crc"])
                  for n, f in sorted(frames.items())]
    return "\n".join(lines) + "\n"
