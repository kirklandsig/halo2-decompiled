"""The end of a link: its summary, results.json and the status link.py exits with."""

import json
import sys

from .commands import port_c_note
from .common import (
    APART_STATUS, LEFT_OUT_FLAG, LEFT_OUT_STATUS, MISSING_STATUS, NOT_MADE_STATUS, from_root, plural, say
)
from .joined_names import join_refused
from .port_files import (
    LEFT_OUT_COLUMNS, LEFT_OUT_LINKS, left_out_failing, left_out_line, left_out_named, left_out_unbuilt,
    port_files_by_rule, scratch_lines, write_left_out
)
from .run_endings import INTERRUPT_STATUS
from .stand_ins import STAND_INS_FILE

# the summary's subjects in its order (Link.tell)
ORDER = ("files", "port files", "linux names", "replaced", "doubled", "runtime calls", "stand-ins", "links", "alignment", "joined",
         "past", "inline units", "shadows", "undefined", "duplicates", "bodies", "types", "platform", "loops", "compare", "windows",
         "left out", "windows missing", "apart", "end", "differ", "not whole")


def note_left_out(link):
    """port-left-out.tsv's rows for the Linux link: the port files that do not compile, and those left out by rule."""
    link.left_out.extend(left_out_unbuilt(r, link.args.compiler) for r in link.port_results if r["status"] != "built")
    link.left_out.extend(("linux", file, why, "no", "", "", "") for file, why in port_files_by_rule())
    if left_out_failing(link.left_out, "linux"):
        say(left_out_line(link.left_out, "linux", link.args.allow_left_out))


def say_port_files(link):
    """The summary's lines on the port's own files and the stand-ins asked for."""
    results = link.port_results
    if not results:
        return
    link.tell("port files", "port sources: %d built of %d%s (%s); they define %d names game objects need (port-resolved.tsv)" % (
        sum(1 for r in results if r["status"] == "built"), len(results), port_c_note(link.args),
        ", ".join(r["file"] + ("" if r["status"] == "built" else " FAILED: " + r["error"]) for r in results),
        link.record["port_resolved"]), *scratch_lines(results))
    link.tell("port files", left_out_line(link.left_out, "linux", link.args.allow_left_out))
    if link.args.stand_in:
        link.tell("stand-ins", "stand-ins asked (%s): %s" % (STAND_INS_FILE, ", ".join(link.args.stand_in)))
    if link.args.stand_in_left:
        link.tell("stand-ins", "stand-ins asked but left out (each one's reason is in the words before the build and run.txt's "
                  "stand-in rows): %s" % ", ".join(link.args.stand_in_left))


def say_left_out(link):
    """The files that do not compile and are left out; returns whether that fails the link. One that every Windows program
    needs fails it whatever the option says."""
    failing = left_out_failing(link.left_out)
    write_left_out(link.out / "port-left-out.tsv", link.left_out)
    fails = bool(failing) and (not link.args.allow_left_out or bool(link.needed_left_out))
    if not failing:
        return False
    links, files = sorted(set(r[0] for r in failing)), len(set(r[1] for r in failing))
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
    """(whether a name is missing that fails the link, the status link.py exits with, but for Ctrl+C)"""
    missing_fails = link.lack_refused or bool(link.doubled_wrong) or not link.args.allow_missing and (
        bool(link.windows_missing) or bool(link.windows_lacking) and link.must_be_whole)
    return missing_fails, LEFT_OUT_STATUS if left_out_fails else MISSING_STATUS if missing_fails else \
        APART_STATUS if join_refused(link) else NOT_MADE_STATUS if link.windows_not_made else 0


def say_ending(link, status):
    if status == NOT_MADE_STATUS:
        link.tell("windows missing", "windows link: failed, not made: %s (the lines above say why); link.py exits with %d" % (
            ", ".join(link.windows_not_made), status))
    if link.interrupted:
        link.tell("end", "interrupted (Ctrl+C): %s; the lists above are whole, link.py exits with %d" % (
            "; ".join(link.interrupted), INTERRUPT_STATUS))
    link.tell("end", "time: compile %.0f s, total %.0f s" % (link.compiled_after, link.seconds()))
    if link.differ:
        link.tell("differ", "NOT THE SAME GAME ON BOTH SYSTEMS: a network game between a Linux and a Windows PC can drift apart "
                  "(each program is good by itself): %s%s. A flag in port/probe.py or a name in compat's headers mends it "
                  "(port/link/README.md)" % ("; ".join(link.differ[:4]), "" if len(link.differ) < 5 else
                                             "; and %d more" % (len(link.differ) - 4)))


def finish(link):
    """Writes summary.txt and results.json, prints the summary (after a player's run one line that names it) and returns
    link.py's exit status."""
    left_out_fails = say_left_out(link)
    missing_fails, status = end_status(link, left_out_fails)
    say_ending(link, status)
    lines = ["port link (%s), tag %s: %s" % (" ".join(word for word in (link.args.compiler, link.record["target"]) if word),
                                             link.args.tag, link.flags)]
    lines += [line for subject in ORDER for line in link.lines[subject]]
    (link.out / "summary.txt").write_text("\n".join(lines) + "\n")
    link.record.update(
        flags=link.flags, command=link.syntax_cmd, files=link.results, port_sources=link.port_results, interrupted=link.interrupted,
        left_out=[dict(zip(LEFT_OUT_COLUMNS, row)) for row in link.left_out], left_out_fails=left_out_fails,
        windows_missing=link.windows_missing, windows_missing_fails=missing_fails, two_programs=link.differ,
        past=[[p.name, p.size, p.at] for p in link.past])
    (link.out / "results.json").write_text(json.dumps(link.record, indent=1))
    if link.args.short and link.started and not status:
        say("port link: the program has ended; the link's whole report (%d lines) is in %s" % (
            len(lines), from_root(link.out / "summary.txt")))
    else:
        sys.stdout.write("\n".join(lines) + "\n")
    return INTERRUPT_STATUS if link.interrupted else status
