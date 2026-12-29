"""The end of a link: its summary, results.json and the status link.py exits with."""

import json
import sys

from .commands import port_c_note
from .common import (
    APART_STATUS, DIFFER_STATUS, LEFT_OUT_FLAG, LEFT_OUT_STATUS, MISSING_STATUS, WINDOWS_STATUS, from_root, plural, say
)
from .joined_names import join_refused
from .port_files import (
    LEFT_OUT_COLUMNS, LEFT_OUT_LINKS, LeftOut, files_left_out_by_rule, left_out_failing, left_out_line, left_out_named,
    left_out_unbuilt, scratch_lines, write_left_out
)
from .run_endings import INTERRUPT_STATUS

# The subjects of Link.tell in the order the summary prints them. Lines told under a subject that is not listed here
# never reach the summary.
ORDER = ("files", "port files", "linux names", "replaced", "doubled", "own copies", "runtime calls", "links",
         "alignment", "joined", "past", "inline units", "shadows", "undefined", "duplicates", "bodies", "types", "platform", "loops",
         "compare", "windows", "left out", "windows missing", "apart", "end", "differ", "unanswered", "unfilled", "not whole",
         "no windows program")


def note_left_out(link):
    """Adds the Linux link's rows for port-left-out.tsv to link.left_out: the port files that do not compile, and those
    left out by rule. Prints the summary's line on them at once if a failed compile counts against the link,
    unless an early start silences progress messages."""
    link.left_out.extend(left_out_unbuilt(r, link.args.compiler) for r in link.port_results if r["status"] != "built")
    link.left_out.extend(LeftOut("linux", file, why, fails="no") for file, why in files_left_out_by_rule())
    if left_out_failing(link.left_out, "linux"):
        say(left_out_line(link.left_out, "linux", link.args.allow_left_out))


def say_port_files(link):
    """The summary's lines on the port's own files."""
    results = link.port_results
    if not results:
        return
    link.tell("port files", "port sources: %d built of %d%s (%s); they define %d names game objects need (port-resolved.tsv)" % (
        sum(1 for r in results if r["status"] == "built"), len(results), port_c_note(link.args),
        ", ".join(r["file"] + ("" if r["status"] == "built" else " FAILED: " + r["error"]) for r in results),
        link.record["port_resolved"]), *scratch_lines(results))
    link.tell("port files", left_out_line(link.left_out, "linux", link.args.allow_left_out))


def say_left_out(link):
    """Write port-left-out.tsv and return whether omitted files fail the link.
    --allow-left-out cannot excuse a file required by every Windows program."""
    failing = left_out_failing(link.left_out)
    write_left_out(link.out / "port-left-out.tsv", link.left_out)
    if not failing:
        return False
    fails = not link.args.allow_left_out or bool(link.needed_left_out)
    links, files = sorted({r.link for r in failing}), len({r.file for r in failing})
    named = left_out_named(failing) if len(links) == 1 else "; ".join(
        "%s link: %s" % (LEFT_OUT_LINKS[l], left_out_named(left_out_failing(link.left_out, l))) for l in links)
    why = "" if not fails else "; link.py exits with %d (%s)" % (
        LEFT_OUT_STATUS, "every Windows image needs %s" % ", ".join(link.needed_left_out) if link.args.allow_left_out else
        "%s lets a link go on without them" % LEFT_OUT_FLAG)
    link.tell("left out", "%s: %d port file%s left out of the %s link%s: %s (port-left-out.tsv)%s" % (
        "failed" if fails else "port files left out (%s lets the link go on)" % LEFT_OUT_FLAG, files,
        plural(files, " is", "s are"), " and the ".join(LEFT_OUT_LINKS[l] for l in links), plural(len(links)), named, why))
    return fails


def end_status(link, left_out_fails):
    """Return (missing_fails, exit status) before finish handles Ctrl+C.
    missing_fails covers missing names and cases where the program keeps the wrong definition of a name."""
    missing_fails = link.lack_refused or bool(link.doubled_wrong) or not link.args.allow_missing and (
        bool(link.windows_missing) or bool(link.windows_lacking) and link.must_be_whole)
    if left_out_fails:
        status = LEFT_OUT_STATUS
    elif missing_fails:
        status = MISSING_STATUS
    elif join_refused(link):
        status = APART_STATUS
    elif link.windows_not_made:
        status = WINDOWS_STATUS
    elif link.differ:
        status = DIFFER_STATUS
    else:
        status = 0
    return missing_fails, status


def say_ending(link, status):
    if link.interrupted:
        link.tell("end", "interrupted (Ctrl+C): %s; the lists above are whole, link.py exits with %d" % (
            "; ".join(link.interrupted), INTERRUPT_STATUS))
    link.tell("end", "time: compile %.0f s, total %.0f s" % (link.compiled_after, link.seconds()))
    if link.differ:
        link.tell("differ", "NOT THE SAME GAME ON BOTH SYSTEMS: a network game between a Linux and a Windows PC can drift apart "
                  "(each program is good by itself): %s%s. A flag in port/probe.py or a name in compat's headers mends it "
                  "(port/link/docs/program.md, \"The Windows image\")%s" % (
                      "; ".join(link.differ[:4]), "" if len(link.differ) < 5 else "; and %d more" % (len(link.differ) - 4),
                      "; link.py exits with %d" % status if status == DIFFER_STATUS else ""))


def finish(link):
    """Write summary.txt and results.json and return link.py's exit status.
    With --short and a zero link status, print only the summary path and line count
    if the linker tried to start the Linux program."""
    left_out_fails = say_left_out(link)
    missing_fails, status = end_status(link, left_out_fails)
    say_ending(link, status)
    if status == WINDOWS_STATUS:
        link.tell("no windows program", "failed: no Windows program: %s; link.py exits with %d" % (link.windows_not_made, status))
    lines = ["port link (%s), tag %s: %s" % (" ".join(word for word in (link.args.compiler, link.record["target"]) if word),
                                             link.args.tag, link.flags_source)]
    lines += [line for subject in ORDER for line in link.lines[subject]]
    summary = "\n".join(lines) + "\n"
    (link.out / "summary.txt").write_text(summary)
    link.record.update(
        flags=link.flags_source, command=link.syntax_cmd, files=link.results, port_sources=link.port_results,
        interrupted=link.interrupted,
        left_out=[dict(zip(LEFT_OUT_COLUMNS, row)) for row in link.left_out], left_out_fails=left_out_fails,
        windows_missing=link.windows_missing, missing_fails=missing_fails, two_programs=link.differ,
        past=[[p.name, p.size, p.at] for p in link.past])
    (link.out / "results.json").write_text(json.dumps(link.record, indent=1))
    if link.args.short and link.start_attempted and not status:
        say("port link: the whole report (%d lines) is in %s" % (
            len(lines), from_root(link.out / "summary.txt")))
    elif link.args.short:
        say(*lines)
    else:
        sys.stdout.write(summary)
    return INTERRUPT_STATUS if link.interrupted else status
