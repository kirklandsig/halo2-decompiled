"""Where a run's time went per presented frame, from link.py's samples and the graphics device's notes."""
import collections

from harness.outcome import frames_column, place

CALLS = "calls (innermost first; ? a return address that may be stale)"
TOP = 12                    # maximum rows per table


def chain_places(text):
    """A sample's call chain, innermost first, as places, without the return addresses that link.py
    marks as possibly stale."""
    return [place(part) for part in text.split(" <- ") if part.strip() and not part.strip().endswith("?")]


def short_name(p):
    """A function's name without its return type and its arguments."""
    return p.get("function", p.get("text", "?")).partition("(")[0].split(" ")[-1]


def is_game(p):
    return p.get("source", "").startswith("src/")


def frames_at(progress, second):
    """Return the cumulative frame count at or before second, or None if the frame column is missing."""
    column = frames_column(progress)
    if column is None:
        return None
    n = 0
    for r in progress:
        if float(r["seconds"]) > second:
            break
        n = int(r[column] or 0)
    return n


def call_into_port(chain, game):
    """Return a label for the call from game to port and the named stack entries inside that call,
    innermost first. game is the innermost game entry, or None if the stack has none."""
    if game is None:
        return "no game function on the stack", [p for p in chain if "function" in p]
    port = [p for p in chain[:chain.index(game)] if "function" in p]
    caller = "%s+%s" % (short_name(game), game["offset"])
    if not port and chain[0] is game:
        return "%s itself (game code)" % caller, port
    return "%s -> %s" % (caller, short_name(port[-1]) if port else "outside the image's code"), port


def frame_time(samples, progress, start, end=None):
    """Estimate milliseconds per frame from main-thread samples between start and end seconds.
    Group samples by activity, enclosing game function, call into the port and innermost port function.
    Each group's share of samples estimates its share of elapsed time. Return None without samples,
    elapsed time or a positive frame count."""
    rows = [r for r in samples if "(main)" in r.get("thread", "")]
    if end is None:
        end = float(rows[-1]["seconds"]) if rows else 0.0
    rows = [r for r in rows if start <= float(r["seconds"]) <= end]
    before, after = frames_at(progress, start), frames_at(progress, end)
    if not rows or before is None or after <= before or end <= start:
        return None
    under, calls, doing, inner, depth = (collections.Counter() for _ in range(5))
    for r in rows:
        at, chain = place(r.get("at", "")), chain_places(r.get(CALLS, ""))
        chain = ([at] if "function" in at else []) + chain
        # Count each short game function name once per sample, keeping its innermost occurrence for the depth calculation.
        names = {}
        for i, p in enumerate(chain):
            if is_game(p):
                names.setdefault(short_name(p), len(chain) - i)
        under.update(names.keys())
        for name, deep in names.items():
            depth[name] = max(depth[name], deep)
        call, port = call_into_port(chain, next((p for p in chain if is_game(p)), None))
        calls[call] += 1
        if port:
            inner[short_name(port[0])] += 1
        doing[r.get("doing", "?").split(" (")[0]] += 1
    seconds, frames, n = end - start, after - before, len(rows)
    a_frame = 1000.0 * seconds / frames

    def table(counts):
        return [{"name": k, "samples": v, "share": round(100.0 * v / n, 1), "ms per frame": round(a_frame * v / n, 1)}
                for k, v in sorted(counts.items(), key=lambda kv: (-kv[1], kv[0]))[:TOP]]

    # List functions present in at least 95% of samples separately, by increasing maximum depth.
    nearly_always = sorted((k for k, v in under.items() if v >= 0.95 * n), key=lambda k: depth[k])
    for k in nearly_always:
        del under[k]
    return {"from": start, "to": end, "seconds": round(seconds, 2), "frames": frames,
            "frames per second": round(frames / seconds, 2), "ms per frame": round(a_frame, 1), "samples": n,
            "in 95% of the samples or more": nearly_always, "doing": table(doing), "under game function": table(under),
            "game call into the port": table(calls), "innermost port function": table(inner)}


def frame_time_text(ft):
    """Format the result of frame_time as a list of report lines."""
    lines = ["time per frame (the main thread's samples from %.1f to %.1f s of the run: %d frames in %.1f s, %.2f a "
             "second, %.1f ms each; %d samples):" % (
        ft["from"], ft["to"], ft["frames"], ft["seconds"], ft["frames per second"], ft["ms per frame"], ft["samples"])]
    nearly_always = ft["in 95% of the samples or more"]
    if nearly_always:
        lines.append("  in 95%% of the samples or more (outermost first): %s" % " -> ".join(nearly_always))
    for title, group in (("what the main thread was doing", "doing"),
                         ("under each game function (inclusive)", "under game function"),
                         ("the game's call into the port (game function+offset -> port function called)",
                          "game call into the port"),
                         ("the innermost port function", "innermost port function")):
        lines.append("  %s:" % title)
        lines += ["    %5.1f%%  %7.1f ms  %s" % (row["share"], row["ms per frame"], row["name"]) for row in ft[group]]
    return lines


def note_counts(path):
    """The graphics device's counters in a frame's note, as (the frame's number, {label: number})."""
    counts = {}
    try:
        with open(path) as f:
            for line in f:
                label, _, value = line.rstrip("\n").partition("\t")
                if value.isdigit():
                    counts[label] = int(value)
    except OSError:
        return None, {}
    return counts.pop("frame", None), counts


def work_per_frame(notes, start, end=None):
    """Estimate the increase per frame for counters that change between the first and last notes in the interval.
    Use the last all-digit value for each counter present in both notes.
    notes contains (run second, path) pairs. Return None without two readable frame numbers in increasing order."""
    inside = sorted((s, p) for s, p in notes if s >= start and (end is None or s <= end))
    if len(inside) < 2:
        return None
    (first, before), (last, after) = note_counts(inside[0][1]), note_counts(inside[-1][1])
    if first is None or last is None or last <= first:
        return None
    return {"from frame": first, "to frame": last, "frames": last - first,
            "counters": [{"name": k, "per frame": round((n - before[k]) / float(last - first), 1)}
                         for k, n in after.items() if k in before and n != before[k]]}
