"""A run's main table: frames a second at each screen and by time, and where the processor time went, by thread, stage
and function."""
import collections
import json
import os
import re

from measure import drawing_log, folders, run_files
from measure.symbols import NAME_MOST
from measure.text_table import share, table
from measure.threads import TICKS_PER_SECOND, busy_groups, device_processors, group_of, threads_busy

FRAME_NOTES = "frame.bmp.txt"           # the graphics device's counts at the last frame it wrote
FRAME_NOTE = re.compile(r"software path|drawing backend|backend's pixel stage|draws|frame")
FRAME_NOTE_MOST = 160                   # characters
THREAD_ROWS = 12
STAGE_SHARE_DENOMINATOR = 1000          # Show a group and stage with at least 1/1000 of all samples.
KEPT_FUNCTIONS = 200                    # in speed.json
SPEED_JSON = "speed.json"

# a window's columns, after its name
WINDOW_HEAD = ["Run seconds", "Frames", "Frames a second", "Draw calls a frame", "Triangles a frame", "Main thread busy",
               "Other sampled threads (processors)", "Host device threads (processors)", "Main thread's largest stage"]


def screens(presses, end):
    """The run's windows between the gamepad script's presses: [(label, start, end)]. A window ends at a press and is
    named by the press's comment, the screen it is meant for; the one after the last press runs to the end."""
    out, previous = [], 0.0
    presses = [p for p in presses if p.get("run second") is not None and
               re.search(r"(^|\s)(down|press|tap)(\s|$)", p.get("what", ""))]
    for number, p in enumerate(sorted(presses, key=lambda p: p["run second"]), 1):
        second = float(p["run second"])
        if second > previous:
            label = (p.get("note") or p.get("what") or "press %d" % number).split(":")[0].strip()
            out.append(("%s (to press %d)" % (label, number), previous, second))
            previous = second
    if end > previous:
        out.append(("after the last press" if presses else "the whole run", previous, end))
    return out


class MainTable:
    """The table of a run (run_files.KeptRun) and what speed.json keeps of it."""

    def __init__(self, run):
        self.run = run
        self.sample_seconds = run.header["interval_us"] / 1e6
        self.named, self.readable = run.names(run.samples)
        self.end = max([run.last_progress_second] + [ms / 1000.0 for ms, _, _ in run.samples])

    def stage(self, sample):
        return self.named[sample[2]][0]

    def group(self, sample):
        name = self.run.threads[sample[1]]["name"] if sample[1] in self.run.threads else "?"
        return group_of(sample[1], name, self.run.main_thread)

    # ---- the frames

    def window(self, label, a, b):
        """Return frame counts, rates and processor use for the window from A to B seconds.
        "main busy" and "others" come from samples. "device" comes from the host's
        processor tick counts for device threads. Samples from those threads also count in "others"."""
        frames, draws, triangles = self.run.added(a, b)
        samples = self.run.between(a, b)
        main = [s for s in samples if s[1] == self.run.main_thread]
        stages = collections.Counter(self.stage(s) for s in main)
        seconds = b - a
        return {"window": label, "from": a, "to": b, "frames": frames, "fps": frames / seconds if seconds else 0,
                "draws per frame": draws / frames if frames else 0,
                "triangles per frame": triangles / frames if frames else 0,
                "main busy": len(main) * self.sample_seconds / seconds if seconds else 0,
                "others": (len(samples) - len(main)) * self.sample_seconds / seconds if seconds else 0,
                "device": device_processors(self.run.threads, a, b),
                "main stages": {stage: n * self.sample_seconds for stage, n in stages.items()}}

    def windows(self, title, first_column, cuts):
        """Tabulate frame rates and processor use for each window in CUTS.
        Return the Markdown lines and the window records. Each cut is (label, start second, end second)."""
        windows = [self.window(*cut) for cut in cuts]
        rows = []
        for w in windows:
            stage, seconds = max(w["main stages"].items(), key=lambda item: item[1], default=(None, 0))
            rows.append((w["window"], "%.0f-%.0f" % (w["from"], w["to"]), "%d" % w["frames"], "%.2f" % w["fps"],
                         "%.0f" % w["draws per frame"], "%.0f" % w["triangles per frame"],
                         "%.0f%%" % (100 * w["main busy"]),
                         "%.2f" % w["others"], "%.2f" % w["device"],
                         "%s %s" % (stage, share(seconds, sum(w["main stages"].values()))) if stage else "-"))
        return [title, ""] + table([first_column] + WINDOW_HEAD, rows) + [""], windows

    # ---- the processor time, of some of the samples

    def by_thread(self, samples, groups):
        return ["## Processor time by thread", ""] + table(
            ["Threads", "Samples", "Share", "Processor-seconds"],
            [(group, "%d" % n, share(n, len(samples)), "%.1f" % (n * self.sample_seconds))
             for group, n in groups.most_common()]) + [""]

    def by_stage(self, samples, groups, stages):
        order = sorted(stages.items(), key=lambda item: (-groups[item[0][0]], -item[1]))
        return ["## Processor time by stage", ""] + table(
            ["Threads", "Stage", "Samples", "Share of the threads'", "Share of all"],
            [(group, stage, "%d" % n, share(n, groups[group]), share(n, len(samples)))
             for (group, stage), n in order if n * STAGE_SHARE_DENOMINATOR >= len(samples)]) + [""]

    def by_function(self, samples, groups, functions, top):
        return ["## Functions (the %d largest)" % top, ""] + table(
            ["Threads", "Function", "Stage", "Samples", "Share of the threads'", "Share of all"],
            [(group, "`%s`" % self.readable[function][:NAME_MOST], stage, "%d" % n, share(n, groups[group]),
              share(n, len(samples))) for (group, function, stage), n in functions.most_common(top)]) + [""]

    def host_counts(self, a, b):
        """Show the busiest threads by total CPU time for the whole run, then group their activity from A to B seconds.
        The waiting column shows the mean share of that time in which a thread at work waited for a processor."""
        threads, main = self.run.threads, self.run.main_thread
        if not threads:
            return []
        most = sorted(((t["rows"][-1][1] / TICKS_PER_SECOND, thread, t["name"]) for thread, t in threads.items() if t["rows"]),
                      reverse=True)
        lines = ["## Threads' processor time in the whole run (the host's counts)", ""] + table(
            ["Thread", "Name", "Processor-seconds"],
            [("main" if thread == main else "%s" % thread, name, "%.1f" % seconds)
             for seconds, thread, name in most[:THREAD_ROWS]]) + [""]
        groups = busy_groups(threads_busy(threads, a, b), main)
        if groups:
            lines += ["## Threads busy, %g to %g s" % (a, b), "",
                      "Each thread's processor time over the time it covers (the host's counts); the threads at "
                      "work are those busy above 1%. Waiting: the mean share of that time a thread at work was "
                      "ready to run but had no processor (the host's scheduler counts; - where the run has "
                      "none).", ""] + table(
                          ["Threads", "At work (of all)", "Processors in all", "Least busy", "Mean", "Most busy", "Waiting"],
                          [(group, "%d (%d)" % (at_work, of), "%.2f" % processors, "%.0f%%" % (100 * least),
                            "%.0f%%" % (100 * mean), "%.0f%%" % (100 * most),
                            "-" if waiting is None else "%.0f%%" % (100 * waiting))
                           for group, at_work, of, processors, least, mean, most, waiting in groups]) + [""]
        return lines

    # ---- the whole of it

    def heading(self, settings):
        """Report the run settings and sample totals. The interval counts CPU time separately for each sampled thread."""
        header = self.run.header
        return ["# port/speed: %s" % self.run.name, "",
                "Settings: script %s, %s, %s s; samples every %d us of each sampled thread's processor time: %d taken "
                "(%d dropped), %.1f processor-seconds." % (
                    settings.get("script"), settings.get("graphics"), settings.get("seconds"), header["interval_us"],
                    header["taken"], header["dropped"], len(self.run.samples) * self.sample_seconds), ""]

    def frame_notes(self):
        path = os.path.join(self.run.folder, FRAME_NOTES)
        if not os.path.exists(path):
            return []
        with open(path, errors="replace") as f:
            notes = ["    " + line.rstrip("\n")[:FRAME_NOTE_MOST] for line in f if FRAME_NOTE.search(line)]
        return ["## The graphics device's notes at the last frame written (counts)", ""] + notes + [""]

    def make(self, top, span, every):
        """Build the report and return its Markdown lines and the data for speed.json.
        SPAN limits the sample tables, grouped thread activity and queue notes.
        The queue measures SPAN from its own start. SPAN does not limit the screen and time windows,
        individual thread totals, frame notes, drawing checks or census.
        The last saved counts can precede the end of the run."""
        run, report = self.run, self.run.report()
        settings = report.get("settings", {})
        lines = self.heading(settings)
        text, windows = self.windows("## Frames a second at each screen", "Window",
                                     screens(report.get("summary", {}).get("gamepad", []), self.end))
        lines += text
        text, slices = self.windows("## Frames a second by time (every %g s)" % every, "Seconds",
                                    run_files.slices(self.end, every))
        lines += text if slices else []
        samples = run.samples
        if span:
            # File order breaks ties. Compare in milliseconds as in run.between. Converting each
            # sample to seconds as source_lines does can round a boundary differently.
            start, end = span[0] * 1000, span[1] * 1000
            samples = [s for s in samples if start <= s[0] < end]
            lines += ["The tables below are of %g to %g s of the run alone (%d samples). The host's count for each thread, "
                      "the drawing's checks and the draws by shape are of the whole run." % (span + (len(samples),)), ""]

        groups, stages, functions = collections.Counter(), collections.Counter(), collections.Counter()
        for sample in samples:
            group = self.group(sample)
            stage, function, _ = self.named[sample[2]]
            groups[group] += 1
            stages[group, stage] += 1
            functions[group, function, stage] += 1
        checks, census = drawing_log.read_checks(run.folder), drawing_log.read_census(run.folder)
        lines += self.by_thread(samples, groups) + self.by_stage(samples, groups, stages)
        lines += self.by_function(samples, groups, functions, top) + self.host_counts(*(span or (0.0, self.end)))
        lines += self.frame_notes() + drawing_log.check_lines(checks)
        lines += drawing_log.note_lines(drawing_log.read_notes(run.folder), span) + drawing_log.census_lines(census)
        return lines, {"settings": settings, "header": run.header, "windows": windows, "slices": slices,
                       "groups": dict(groups), "stages": [[*key, n] for key, n in stages.items()],
                       "functions": [[*key, n] for key, n in functions.most_common(KEPT_FUNCTIONS)],
                       "checks": checks, "census": census}


def write_tables(folder, program=None, top=25, span=None, every=30.0):
    """Write table.md and speed.json and return the Markdown text.
    TOP limits the function table. EVERY sets the time window in seconds, with zero disabling that table.
    SPAN is a pair of start and end times in seconds. It limits the sample tables, grouped thread activity
    and queue notes. The queue counts seconds from its own start.
    With SPAN, write only table-START-END.md."""
    lines, kept = MainTable(run_files.KeptRun(folder, program)).make(top, span, every)
    text = "\n".join(lines)
    folders.write(os.path.join(folder, "table-%g-%g.md" % span if span else "table.md"), text)
    if not span:
        folders.write(os.path.join(folder, SPEED_JSON), json.dumps(kept, indent=1, sort_keys=True))
    return text
