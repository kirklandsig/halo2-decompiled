"""--run: the program run once, with what the options ask of it, and its report."""

import os
from pathlib import Path

from .common import SAID_MOST, SHORT_LINE, find_tool, say
from .objects import STRONG_TYPES, WEAK_TYPES
from .progress import progress_fields
from .run_endings import INTERRUPT_STATUS
from .run_files import fresh_folder, run_root, write_run_log
from .run_image import InterruptNotes, Run
from .run_report import Report
from .run_settings import joined_presses, off_the_network, runtime_pad_script
from .run_threads import thread_table
from .samples import SAMPLE_MODULE_LOG, WATCH_ADDED_FILE, Sampler
from .scripts import script_bodies
from .watches import watch_file_of


def gamepad_script(args, folder):
    """(the script's file, what the report calls it) for the port runtime's scripted gamepad, or (None, None): --pad-script's
    file, or one made of --press."""
    if args.pad_script:
        return Path(args.pad_script).resolve(), Path(args.pad_script).name
    presses = joined_presses(args.press)
    if not presses:
        return None, None
    file = folder / "gamepad-script.txt"
    file.write_text(runtime_pad_script(presses))
    return file, presses


def run_environment(args, root, script=None, picture=None):
    """Return the environment changes for a normal or early start.
    A scripted run defaults HALO2_PORT_GAMEPADS to "0". The runtime skips gamepad discovery with a script
    even if HALO2_PORT_GAMEPADS is "1"."""
    env = dict(off_the_network(os.environ), HALO2_PORT_ROOT=str(root))
    if script is not None:
        env["HALO2_PORT_GAMEPAD_SCRIPT"] = str(script)
        env["HALO2_PORT_GAMEPADS"] = os.environ.get("HALO2_PORT_GAMEPADS", "0")
    if picture is not None:
        env["HALO2_PORT_FRAME_FILE"] = str(picture)
        if args.frame > 0:
            env["HALO2_PORT_FRAME_NUMBER"] = str(args.frame)
    return env


def trace_file(link):
    """Return the trace path after removing any old trace, or None if tracing is off or strace is missing."""
    if not link.args.trace_files:
        return None
    if not find_tool("strace"):
        say("--trace-files: strace is not installed; the run goes without the file trace")
        return None
    trace = link.out / "files-trace.txt"
    trace.unlink(missing_ok=True)
    return trace


def sources_of_names(link):
    """{a name an object defines: the source file}, for the places in the report. (nm has "t" for a function that the
    file keeps to itself. Its "w" is a name that is only asked for, and may be missing.)"""
    found = {}
    for obj, symbols in link.tables.items():
        for name, kind, _ in symbols:
            if kind in STRONG_TYPES or kind in WEAK_TYPES or kind == "t":
                found.setdefault(name, link.file_of(obj))
    return found


def sampler_of(link, sources, picture):
    """--sample's Sampler, or None."""
    args, out = link.args, link.out
    return Sampler(link.program_file, args.sample, link.unlink, sources, picture, args.watch, script_bodies(args),
                   args.sample_module_loaded, out / SAMPLE_MODULE_LOG, watch_file_of(args), out / WATCH_ADDED_FILE) \
        if args.sample else None


def run_program(link):
    """Run the Linux program or follow an early start, then write run.log and run.txt.
    Ctrl+C during the run stops it. If the program exits on its own, a late interrupt gets a separate note.
    An interrupt while writing the report still makes link.py exit with INTERRUPT_STATUS."""
    args, early = link.args, link.early
    if args.run is None or not link.program_file.exists():
        return
    if link.interrupted:
        link.run_note += "; not run: Ctrl+C ended %s first" % ", ".join(link.interrupted)
        return
    folder = link.out / "run"
    if early is None:
        fresh_folder(folder)
    drives = early.drives if early is not None else run_root(args.port_root, folder)
    script, script_name = gamepad_script(args, folder)
    picture = folder / "frame.bmp" if args.frame is not None else None
    fields, unread = progress_fields(link.program_file, link.out)
    sources = sources_of_names(link)
    notes = early.notes if early is not None else InterruptNotes()
    run = Run(link.program_file, folder, args.run,
              env=run_environment(args, drives.root, script, picture), trace=trace_file(link),
              fields=fields, sampler=sampler_of(link, sources, picture),
              stack_limit=args.stack_limit * 1024 if args.stack_limit else None, table=thread_table(link.program_file),
              notes=notes, early=early)
    if early is None:
        say("  the program is linked and starts now, %.0f s" % link.seconds())
        link.start_attempted = True
    else:
        SAID_MOST[0] = SHORT_LINE if args.short else None       # start_early silenced say() for the link's steps
    run.go()
    report = Report(link, run, folder, drives)
    if run.status is None and not run.ended:
        notes.close()
        if notes.take():
            link.interrupted.append("link.py (Ctrl+C while starting the program)")
        report.end("start failed", "the program could not start: " + run.err)
        report.row("ended", report.kind, report.ending)
        write_run_log(link.out, report.ending, "", "")
        link.run_note = report.write()
        say(report.ending)
        return
    late = notes.take()
    if args.stack_limit:
        report.row("stack limit", "%d KB" % args.stack_limit, "the run's soft stack limit (--stack-limit): the main thread's "
                   "stack, and the C library's threads started without a size of their own")
        report.notes.append("the run's stack limit %d KB (--stack-limit)" % args.stack_limit)
    if "interrupted" in run.ended or run.ended.get("again"):
        link.interrupted.append("the run (%s)" % (
            report.stopped_by if "interrupted" in run.ended else "Ctrl+C after the time limit"))

    log_note = report.write_log()
    report.name_addresses(sources)
    report.say_end()
    report.notes += [log_note] if log_note else []
    report.say_files()
    report.say_progress(unread)
    report.say_gamepad(script_name)
    report.say_samples()
    report.say_picture(picture)
    report.say_drives(picture)
    if late and not link.interrupted:
        came = max(0.0, late[0] - run.began)
        words = "Ctrl+C came %.1f s after the run's start, as the run ended: the report is of the run's own end, and link.py " \
            "exits with %d" % (came, INTERRUPT_STATUS)
        report.notes.append(words)
        report.row("interrupt", "Ctrl+C", words)
        link.interrupted.append("link.py (Ctrl+C %.1f s after the run's start, as the run ended)" % came)
    link.run_note = report.write()
    notes.close()
    if notes.take() and not link.interrupted:
        link.interrupted.append("link.py (Ctrl+C while the run's report was written)")
