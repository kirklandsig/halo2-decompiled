"""Report samples in the game's program by function and source line.
Also count samples across all code, including host libraries, by owner and function
for the thread and scene reports."""
import collections
import os

from measure import symbols
from measure.folders import write
from measure.stages import owner_of
from measure.text_table import share, table


def samples_of(run, span, thread):
    """Select samples in SPAN (start inclusive, end exclusive, in seconds) and for THREAD ("main" or a thread id).
    None leaves the corresponding filter off."""
    out = run.samples
    if span:
        # Keep file order for ties and compare in seconds. Scaling the bounds can shift a sample at the edge.
        out = [s for s in out if span[0] <= s[0] / 1000.0 < span[1]]
    if thread is not None:
        number = run.main_thread if thread == "main" else int(thread)
        out = [s for s in out if s[1] == number]
    return out


def places(program, addresses):
    """Map each instruction address to "filename:line", using the inlined function's line when available."""
    out = {}
    for address, line in zip(addresses, symbols.source_lines(program, addresses) if addresses else ()):
        path, _, number = line.rpartition(":")
        number = number.partition(" ")[0]
        out[address] = "%s:%s" % (os.path.basename(path) or "??", number or "?")
    return out


def count_samples(run, samples):
    """Return readable names and counts by code owner and by (function, stage), breaking ties in sample order."""
    named, readable = run.names(samples)
    owners = collections.Counter(owner_of(named[address][0]) for _, _, address in samples)
    functions = collections.Counter((named[address][1], named[address][0]) for _, _, address in samples)
    return readable, owners, functions


def thread_lines(run, samples, top):
    """One thread's samples by owner and by function, over all its code, the host's libraries too."""
    readable, owners, functions = count_samples(run, samples)
    return ["## The thread's samples by owner", ""] + table(
        ["Owner", "Samples", "Share"],
        [(owner, "%d" % n, share(n, len(samples))) for owner, n in owners.most_common()]) + [
        "", "## The thread's functions, all code (the %d largest)" % top, ""] + table(
        ["Function", "Stage", "Owner", "Samples", "Share"],
        [("`%s`" % readable[name][:symbols.NAME_MOST], stage, owner_of(stage), "%d" % n, share(n, len(samples)))
         for (name, stage), n in functions.most_common(top)]) + [""]


def write_lines(run, span=None, functions=(), top=40, thread=None):
    """Write and return a Markdown report of the program's samples by function and source line.
    Shares use all samples selected by SPAN and THREAD, including libraries, even when FUNCTIONS limits the rows.
    FUNCTIONS are names as nm prints them: a C++ function needs its mangled name, not the readable one in the tables.
    The program has fixed addresses, so a sample's address is looked up among its symbols as it is.
    A single thread also gets an overview of all its code. The lines.md filename includes any span and thread."""
    base = os.path.basename(run.program)
    ranges = [(start, end) for start, end, _, path in run.maps if os.path.basename(path) == base]
    program, samples = symbols.Symbols(run.program), samples_of(run, span, thread)
    counts = collections.Counter()
    for _, _, address in samples:
        if ranges and not any(start <= address < end for start, end in ranges):
            continue
        _, name = program.function(address)
        if name is not None and (not functions or name in functions):
            counts[(name, address)] += 1

    # Resolve each address once, then combine instructions that belong to the same source line.
    place = places(run.program, sorted(set(address for _, address in counts)))
    by_line, by_function = collections.Counter(), collections.Counter()
    for (name, address), n in counts.items():
        by_line[(name, place.get(address, "??:?"))] += n
        by_function[name] += n
    readable = {name: long[:symbols.NAME_MOST] for name, long in symbols.readable(set(by_function)).items()}
    lines = ["# port/speed: %s, samples by source line" % run.name, "",
             "Samples%s%s: %d; in the image's code%s: %d. A line of `?` is code the compiler gave no line." % (
                 " from %g to %g s" % span if span else "", "" if thread is None else " of the %s thread" % thread,
                 len(samples), " (the functions named)" if functions else "", sum(counts.values())), ""]
    if thread is not None and samples:
        lines += thread_lines(run, samples, top)
    lines += ["## Functions", ""] + table(
        ["Function", "Samples", "Share of all"],
        [("`%s`" % readable[name], "%d" % n, share(n, len(samples))) for name, n in by_function.most_common(top)]) + [
        "", "## Lines (the %d largest)" % top, ""] + table(
        ["Function", "Line", "Samples", "Share of all"],
        [("`%s`" % readable[name], line, "%d" % n, share(n, len(samples)))
         for (name, line), n in by_line.most_common(top)])
    text = "\n".join(lines) + "\n"
    write(os.path.join(run.folder, "lines%s%s.md" % ("-%g-%g" % span if span else "",
                                                     "-%s" % thread if thread else "")), text)
    return text
