"""A start with nothing changed: the last link's program runs at once, beside the link's own steps."""

import hashlib
import json
import os
import shutil
import subprocess
import time
from pathlib import Path

from .common import ROOT, SAID_MOST, find_tool, gnu_ld, say
from .reuse import COMPILER_SETTINGS, READ, changed_meanwhile, file_mark, tool_files, tools_state
from .run_endings import TIME_GRACE, TIME_SIGNAL
from .run_files import fresh_folder, run_root
from .run_image import InterruptNotes, started_image
from .run_program import run_environment
from .streams import stream_readers


# What a link leaves for the next start: the key of everything the program was made of (start_key), the files outside the
# tree that went into it, the program's own mark and the report's words on the links. A player's start (--reuse --run) that
# finds all of it the same starts the program at once, and the link's own steps go on beside it. --relink links again.
START_RECORD = "start.json"

# Only these options may differ from their defaults on an early start.
START_OPTIONS = ("tag", "jobs", "compiler", "target", "game_opt", "port_opt", "online_native", "no_loops", "short", "reuse",
                 "run", "port_root", "keep_run_files", "relink")
START_SHAPE = ("compiler", "target", "game_opt", "port_opt", "online_native")      # of those, what the image depends on
START_TOOLS = ("clang", "clang++", "g++", "objcopy", "nm", "readelf", "c++filt")   # and gnu_ld, llvm-undname
KEY_LEAVES_OUT = (".md", ".txt", ".pyc")      # endings start_key leaves out: words for people, and Python's own copies


def start_key(asked, defaults, compile_cmd, root=None):
    """Hashes the build inputs to check whether the last program can start before the link runs.
    Includes the compile command, START_SHAPE options, compiler environment, tools and file marks.
    Returns None unless asked requests --reuse and --run and satisfies START_OPTIONS."""
    if any(name in defaults and value != defaults[name] for name, value in asked.items()
           if name not in START_OPTIONS) or \
            not asked.get("reuse") or asked.get("run") is None:
        return None
    root = Path(root) if root is not None else ROOT
    entries = [json.dumps([list(compile_cmd), [asked.get(name) for name in START_SHAPE],
                           [os.environ.get(name) for name in COMPILER_SETTINGS]])]
    for tool in [shutil.which(name) for name in START_TOOLS] + [gnu_ld(), find_tool("llvm-undname")]:
        path = os.path.realpath(shutil.which(tool) or tool) if tool else ""
        entries.append("%s\t%s\t%s" % (tool, path, file_mark(path)))
    for top in ("src", "include", "port"):
        for folder, folders, names in os.walk(root / top):
            folders[:] = sorted(f for f in folders if f != "__pycache__")
            for name in sorted(names):
                if os.path.splitext(name)[1] not in KEY_LEAVES_OUT:
                    path = os.path.join(folder, name)
                    entries.append("%s\t%s" % (os.path.relpath(path, root), file_mark(path)))
    return hashlib.sha256("\n".join(entries).encode("utf-8", "surrogateescape")).hexdigest()


def write_start_record(out, key, image, **notes):
    """Writes the start's record after the program. Flush both to disk before replacing the old record in one step."""
    tools_state()                                 # fills READ for tool_files; marks from before the first compile stay
    with open(image, "rb") as f:
        os.fsync(f.fileno())
    part = out / (START_RECORD + ".part")
    with open(part, "w") as f:
        f.write(json.dumps(dict(notes, key=key, image=file_mark(image), outside=[[p, READ[p]] for p in tool_files()])) +
                "\n")
        f.flush()
        os.fsync(f.fileno())
    os.replace(part, out / START_RECORD)


class EarlyRun(object):
    """A program started before link.py's own steps.
    proc is its process and t0 its start by time.monotonic. drives is run_root's answer: the drives'
    folder, the names it held before and what the report calls it. notes is its InterruptNotes. streams holds the readers
    of its two streams. kept is the start record of the link that made it."""

    def __init__(self, args, out, image, kept):
        self.kept = kept
        folder = out / "run"
        fresh_folder(folder)
        self.drives = run_root(args.port_root, folder)
        self.notes = InterruptNotes()
        try:
            env = run_environment(args, self.drives.root)
            self.proc = started_image([str(image)], folder, env)
        except BaseException:
            self.notes.close()
            raise
        self.t0 = time.monotonic()
        self.streams = stream_readers(self.proc, self.t0)

    def end(self):
        """Ends the program when link.py stops before it: as at the time limit, through exit, and killed if that takes too
        long."""
        if self.proc.poll() is not None:
            return
        self.proc.send_signal(TIME_SIGNAL)
        try:
            self.proc.wait(TIME_GRACE)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait()


EARLY = []                      # this link's EarlyRun, for the end of link.py


def run_from_record(args, out, key):
    """The EarlyRun of the program the tag's last link left, or None if the checks or start fail.
    Starting it deletes the previous run folder."""
    image = out / "image-run.elf"
    try:
        kept = json.loads((out / START_RECORD).read_text())
        if key is None or kept["key"] != key or kept["image"] != file_mark(image) or not (out / "image.elf").exists() or \
                not kept["outside"] or any(mark is None or file_mark(path) != mark for path, mark in kept["outside"]):
            return None
        say("  nothing has changed since the last start: the program starts now")
        EARLY.append(EarlyRun(args, out, image, kept))
    except (OSError, ValueError, KeyError, TypeError):
        return None
    return EARLY[-1]


def start_early(link):
    """Start the previous program if its record matches and --relink is off.
    Delete the record if the program does not start early."""
    args = link.args
    link.start_key = start_key(args.asked, args.defaults, link.compile_cmd)
    link.early = run_from_record(args, link.out, link.start_key) if not args.relink else None
    if link.early is not None:
        link.start_attempted = True
        SAID_MOST[0] = 0            # 0 silences say(): the program's player has no use for the link's steps
    else:
        (link.out / START_RECORD).unlink(missing_ok=True)


def check_early(link):
    """Warn the player and discard the start record if compile_files rebuilds any object after an early start.
    This check runs before the link builds generated objects.
    The running game keeps the previous program until the next start."""
    other = [r["file"] for r in link.everything if not r.get("reused")]
    if link.early is not None and other:
        (link.out / START_RECORD).unlink(missing_ok=True)
        print("port link: %d files were built again beside the program that runs (%s): it is the last link's; start it again for "
              "the new one" % (len(other), ", ".join(other[:3])), flush=True)


def check_changes(link):
    """On a fresh link, check for files that changed during the build.
    changed_meanwhile discards affected object records. Save the changed paths to prevent early reuse."""
    link.changed = changed_meanwhile() if link.early is None else []
    if link.changed:
        print("port link: %s changed while the link ran, so the program may hold the text from before: the next start makes it "
              "again" % (link.changed[0] if len(link.changed) == 1 else "%d files (%s)" % (
                  len(link.changed), ", ".join(link.changed[:3]))), flush=True)


def leave_record(link):
    """Save a successful, unchanged build for an early start.
    Reachable missing names, unresolved symbols and stand-in globals rule out reuse."""
    if link.start_key is not None and link.early is None and not link.changed and link.linked and link.made and \
            not (any(l.reached for l in link.lacks) or link.unanswered or link.stand_in_globals):
        write_start_record(link.out, link.start_key, link.program_file, link_note=link.link_note, host_note=link.host_note,
                           run_note=link.run_note, debug_note=link.debug_note, host_missing=sorted(link.host_missing))
