"""A start with nothing changed: the last link's program runs at once, beside the link's own steps."""

import hashlib
import json
import os
import shutil
import subprocess
import time
from pathlib import Path

from .common import ROOT, SAID_MOST, find_tool, gnu_ld, say
from .reuse import COMPILER_SETTINGS, READ, changed_meanwhile, file_mark, made_of, tool_files, tools_state
from .run_endings import TIME_GRACE, TIME_SIGNAL
from .run_files import run_root
from .run_image import InterruptNotes, started_image
from .run_settings import off_the_network
from .streams import stream_readers


# What a link leaves for the next start: the key of everything the program was made of (start_key), the files outside the
# tree that went into it, the program's own mark and the report's words on the links. A player's start (--reuse --run) that
# finds all of it the same starts the program at once, and the link's own steps go on beside it. --relink links again.
START_RECORD = "start.json"

# a start with another option than these links the program again: the key does not hold them
START_OPTIONS = ("tag", "jobs", "compiler", "target", "game_opt", "port_opt", "online_native", "no_loops", "short", "reuse",
                 "run", "port_root", "keep_run_files", "relink")
START_SHAPE = ("compiler", "target", "game_opt", "port_opt", "online_native")      # of those, what the image depends on
START_TOOLS = ("clang", "clang++", "g++", "objcopy", "nm", "readelf", "c++filt")   # and gnu_ld, llvm-undname
START_TEXTS = (".md", ".txt", ".pyc")                              # words for people, and Python's own copies


def start_key(asked, defaults, compile_cmd, root=None):
    """The digest of what the program is made of: the compile command, the options that shape it, the tools and what they read
    of the environment, and the name and mark (file_mark) of every file under src/, include/ and port/ but the texts for
    people. None where the options (asked, with their defaults) are not a player's start."""
    if any(name in defaults and value != defaults[name] for name, value in asked.items()
           if name not in START_OPTIONS) or \
            not asked.get("reuse") or asked.get("run") is None:
        return None
    root = Path(root) if root is not None else ROOT
    made_of = [json.dumps([list(compile_cmd), [asked.get(name) for name in START_SHAPE],
                           [os.environ.get(name) for name in COMPILER_SETTINGS]])]
    for tool in [shutil.which(name) for name in START_TOOLS] + [gnu_ld(), find_tool("llvm-undname")]:
        path = os.path.realpath(shutil.which(tool) or tool) if tool else ""
        made_of.append("%s\t%s\t%s" % (tool, path, file_mark(path)))
    for top in ("src", "include", "port"):
        for folder, folders, names in os.walk(root / top):
            folders[:] = sorted(f for f in folders if f != "__pycache__")
            for name in sorted(names):
                if os.path.splitext(name)[1] not in START_TEXTS:
                    path = os.path.join(folder, name)
                    made_of.append("%s\t%s" % (os.path.relpath(path, root), file_mark(path)))
    return hashlib.sha256("\n".join(made_of).encode("utf-8", "surrogateescape")).hexdigest()


def write_start_record(out, key, image, **notes):
    """Writes the start's record, last of all and in one step: the program is on the disk before it, so neither a link that is
    cut off nor a power cut leaves a record of another program."""
    tools_state()                                 # the tools' marks from before the first compile (READ)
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
    """A program started before link.py's own steps: its process, its start, its folder, its drives (run_root's answer), its
    interrupt notes, the readers of its streams, and the record of the link that made it."""

    def __init__(self, args, out, image, kept):
        self.kept = kept
        self.rdir = out / "run"
        if self.rdir.exists():
            shutil.rmtree(self.rdir)
        self.rdir.mkdir()
        self.root = run_root(args.port_root, self.rdir)
        self.notes = InterruptNotes()
        try:
            self.proc = started_image([str(image)], self.rdir, dict(off_the_network(os.environ), HALO2_PORT_ROOT=str(self.root[0])))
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


def early_start(args, out, key):
    """The EarlyRun of the program the tag's last link left, or None when that is not made of what is here now."""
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
    """Starts the program of the tag's last link where nothing has changed since; otherwise its record goes."""
    args = link.args
    link.start_key = start_key(args.asked, args.defaults, link.compile_cmd)
    link.early = early_start(args, link.out, link.start_key) if not args.relink else None
    if link.early is not None:
        link.started = True
        SAID_MOST[0] = 0            # its player has no use for the link's steps
    else:
        (link.out / START_RECORD).unlink(missing_ok=True)


def check_early(link):
    """A file that was built again beside the program that runs already: the program is the last link's, and the next start
    links anew."""
    other = [r["file"] for r in link.everything if not r.get("reused")]
    if link.early is not None and other:
        (link.out / START_RECORD).unlink(missing_ok=True)
        print("port link: %d files were built again beside the program that runs (%s): it is the last link's; start it again for "
              "the new one" % (len(other), ", ".join(other[:3])), flush=True)


def check_changes(link):
    """A file changed after this link read it: the objects made of it may hold either text, so their records go and no start
    takes this program for the one of what is there now."""
    link.changed = changed_meanwhile() if link.early is None else []
    if link.changed:
        print("port link: %s changed while the link ran, so the program may hold the text from before: the next start makes it "
              "again" % (link.changed[0] if len(link.changed) == 1 else "%d files (%s)" % (
                  len(link.changed), ", ".join(link.changed[:3]))), flush=True)


def leave_record(link):
    """Leaves the start's record of a whole program: one with a stand-in, or that lacks what it can come to, is linked again."""
    if link.start_key is not None and link.early is None and not link.changed and link.linked and link.made and \
            not (any(l.reached for l in link.lacks) or link.unanswered or link.stand_in_globals or link.args.stand_in):
        write_start_record(link.out, link.start_key, link.program_file, link_note=link.link_note, host_note=link.host_note,
                           run_note=link.run_note, debug_note=link.debug_note, host_missing=sorted(link.host_missing))
