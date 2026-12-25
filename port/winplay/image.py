"""port/winplay/image.py: the Windows image: how port/link.py's link makes it, whether one is there that will do, and what
the link says of it.

The link makes two images at once, one for each C library DLL. A note beside them has the settings they were built with, so
that a run with the same ones uses them again. An image can lack things: port files that do not compile for Windows, and
names no object defines, which the link leaves as address 0. Both are for scratch runs only and are asked for by name."""

import importlib.util
import json
import os
import re
import signal
import struct
import subprocess
import sys

from winplay.paths import LINK, ROOT

LIBRARIES = ("msvcrt", "ucrtbase")  # the C library DLLs, the older system library first
DEFAULT_TAG, DEFAULT_GRAPHICS, DEFAULT_PORT_OPT = "winplay", "vulkan", "3"
# what every link of the harness has: the options that a player's program is built with (port/link/player_folder.py)
AS_PLAYERS_GET_IT = ("--compiler", "clang", "--reuse", "--game-opt", "2", "--no-loops")
IMAGE_BASE = 0x400000               # where the linker puts a 32-bit program: the map's addresses
# the link's files beside an image: its port files and how each was built, and the names no object defines
PORT_FILES_NAME, NAMES_MISSING_NAME, SETTINGS_NAME = "port-files.tsv", "undefined.tsv", "winplay-build.json"
SCRATCH_SOURCE_TEXT = "in its place (--windows-source)"
# how the link says that its Windows step failed, for a port file that does not compile, for names an image lacks, or for
# something that no option lets it go on with, and the options for the first two
LINK_NAMES_MISSING, LINK_NOT_MADE = "windows link: failed, names missing", "failed: no Windows program"
LINK_FAILED = ("windows link: failed", LINK_NOT_MADE)
LEFT_OUT_FLAG, MISSING_FLAG = "--allow-left-out", "--allow-missing"
MISSING_LINE_RE = re.compile(r"^\s*missing from (image-\w+\.exe): (\S+) \(([^)]*)\)")
LINK_NEEDS = ("WindowsSampler", "ScriptBodies", "write_samples", "sleep_words")     # what is used of port/link.py's reader


def text_lines(path):
    """The lines of a file; none when it cannot be read."""
    try:
        with open(path, errors="replace") as f:
            return f.read().splitlines()
    except OSError:
        return []


# ---- the build

def image_files(port_out, tag, library):
    """(the image, its map, the note of its settings)"""
    win = os.path.join(port_out, tag, "windows")
    return os.path.join(win, "image-%s.exe" % library), os.path.join(win, "image-%s.map" % library), \
        os.path.join(win, SETTINGS_NAME)


def build_settings(args):
    """What decides the image's bytes."""
    got = {"port_opt": args.port_opt, "stand_ins": sorted(args.stand_in), "defines": sorted(args.define),
           "link_args": list(args.link_arg)}
    got.update((name, True) for name in ("allow_left_out", "allow_missing") if getattr(args, name, False))
    return got


def image_ready(args, tag, library):
    """(whether the tag's image was built with the settings asked for, why or why not)"""
    image, _, note = image_files(args.port_out, tag, library)
    if not os.path.isfile(image):
        return False, "no image yet"
    try:
        with open(note) as f:
            built = json.load(f)
    except (OSError, ValueError):
        return False, "an image with no note of its settings"
    if built != build_settings(args):
        return False, "an image built with other settings"
    return True, "built before with these settings"


def link_command(args, tag):
    """port/link.py's link for the Windows images."""
    cmd = [sys.executable, args.link, *AS_PLAYERS_GET_IT, "--tag", tag, "--jobs", str(args.jobs), "--port-opt", args.port_opt,
           "--windows"]
    cmd += [word for s in args.stand_in for word in ("--stand-in", s)] + [word for d in args.define for word in ("--define", d)]
    cmd += [flag for name, flag in (("allow_left_out", LEFT_OUT_FLAG), ("allow_missing", MISSING_FLAG))
            if getattr(args, name, False)]
    return cmd + args.link_arg


def no_display(env):
    """ENV without a display: no window can open on the user's screen."""
    for name in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(name, None)
    return env


def own_environment():
    """This process's environment for a command: no display, and none of the port's own settings."""
    return no_display(dict((k, v) for k, v in os.environ.items() if not k.startswith("HALO2_PORT_")))


def build_image(args, tag, log_path):
    """The link's exit status. Nothing of Wine runs here."""
    with open(log_path, "w") as log:
        proc = subprocess.Popen(link_command(args, tag), cwd=ROOT, env=dict(own_environment(), PYTHONDONTWRITEBYTECODE="1"),
                                stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, start_new_session=True)
        try:
            status = proc.wait()
        except (KeyboardInterrupt, Stopped):
            stop_group(proc)
            raise
    note = image_files(args.port_out, tag, LIBRARIES[0])[2]
    if status == 0 and os.path.isdir(os.path.dirname(note)):
        with open(note, "w") as f:
            json.dump(build_settings(args), f, indent=1, sort_keys=True)
    return status


# ---- what the link says of an image

def link_refusal(log_path):
    """The link's own line when its Windows step failed, or None."""
    return next((line.strip() for line in text_lines(log_path) if line.startswith(LINK_FAILED)), None)


def refusal_flag(refusal):
    """The option that lets a step go on that failed with this line, or None when none does."""
    if not refusal or refusal.startswith(LINK_NOT_MADE):
        return None
    return MISSING_FLAG if refusal.startswith(LINK_NAMES_MISSING) else LEFT_OUT_FLAG


def link_missing_lines(log_path):
    """The names the link says an image lacks: [(image, name, group)]."""
    return [m.groups() for m in map(MISSING_LINE_RE.match, text_lines(log_path)) if m]


def link_summary(log_path, library):
    """The link's own line for one C library's image."""
    return next((line.strip() for line in text_lines(log_path) if line.strip().startswith("%s.dll:" % library)), "")


def image_left_out(image):
    """What makes an image a scratch one, from the list of port files beside it: [(file, why)] for each left out because it
    does not compile for Windows, not by rule, and for each built from a scratch form in its place."""
    got = []
    for line in text_lines(os.path.join(os.path.dirname(image), PORT_FILES_NAME))[1:]:
        name, built, why = ([c.strip() for c in line.split("\t")] + ["", ""])[:3]
        if built == "none" and why.startswith(("does not compile", "needs <")):
            got.append((name, "left out: " + why))
        elif SCRATCH_SOURCE_TEXT in why:
            got.append((name, "built from a scratch form: " + why.split(";")[0]))
    return got


def image_names_missing(image, library):
    """The names the link left with no definition in this library's image, from the list beside it: [{"name", "by"}], the
    files that refer to it. Code that reads through such a name, or calls it, faults."""
    def words(cell):
        return [w.strip() for w in (cell or "").split(",") if w.strip()]
    rows = [[c.strip() for c in line.split("\t")] for line in text_lines(
        os.path.join(os.path.dirname(image), NAMES_MISSING_NAME))]
    got = [dict(zip(rows[0], cells)) for cells in rows[1:]]
    return [{"name": row["symbol"], "by": words(row.get("referenced by"))} for row in got
            if row.get("symbol") and library in words(row.get("missing with") or library)]


def file_key(name):
    """A source or object file's name as one word, by which a place of the map and a file of the link's lists are the same."""
    return re.sub(r"\.(obj|o|cpp|c)$", "", name.replace("\\", "/").strip()).replace("/", "__")


def names_missing_text(stop, missing):
    """The report's line that ties a crash to such names: the faulting place, or a caller, is in a file that refers to one."""
    if not missing or stop.get("kind") != "crash":
        return []
    by = {}
    for row in missing:
        for name in row["by"]:
            by.setdefault(file_key(name), []).append(row["name"])
    places = [("the faulting place", stop.get("at") or {})] + [
        ("caller %d on the stack" % (i + 1), p) for i, p in enumerate(stop.get("stack") or [])]
    for what, place in places:
        key = file_key(place.get("source") or "")
        hit = by.get(key) or [n for k, names in sorted(by.items()) if key and key.endswith("__" + k) for n in names]
        if hit:
            return ["  a likely cause: %s is in %s, which refers to %d of the %d names the link left with no definition in this "
                    "image (%s): a reference to such a name is address 0 in the image" % (
                        what, place.get("source"), len(hit), len(missing), ", ".join(sorted(hit)))]
    return []


# ---- an image's map and head

def read_map(map_file):
    """The linker's map of an image: ([(address, name)] by address, {name: the object that defines it})."""
    rows, owner = [], {}
    for line in text_lines(map_file):
        parts = line.split()
        if len(parts) >= 4 and re.match(r"^[0-9a-f]{4}:[0-9a-f]{8}$", parts[0]) and re.match(r"^[0-9a-f]{8,16}$", parts[2]):
            rows.append((int(parts[2], 16), parts[1]))
            owner.setdefault(parts[1], parts[-1])
    return sorted(rows), owner


def symbol_address(rows, name):
    """A global's address among a map's rows, or None: a C++ name is '?NAME@@...', a C one '_NAME'."""
    return next((address for address, decorated in rows
                 if decorated.startswith("?%s@@" % name) or decorated in ("_" + name, name)), None)


def image_header(image):
    """(where an image's PE header is, its first 60 bytes), or (None, None) for a file that is no image."""
    try:
        with open(image, "rb") as f:
            head = f.read(4096)
    except OSError:
        return None, None
    at = struct.unpack_from("<I", head, 0x3c)[0] if len(head) >= 0x40 and head[:2] == b"MZ" else len(head)
    if at + 60 > len(head) or head[at:at + 4] != b"PE\0\0":
        return None, None
    return at, head[at:at + 60]


# ---- port/link.py's reader, and the commands that are started

def load_link(path=LINK):
    """port/link.py as a module, for its reader of the game's script threads; None when the file lacks that."""
    if not os.path.isfile(path):
        return None
    before = sys.dont_write_bytecode
    sys.dont_write_bytecode = True      # (no __pycache__ left in port/)
    try:
        spec = importlib.util.spec_from_file_location("port_link", path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
    except Exception:
        return None
    finally:
        sys.dont_write_bytecode = before
    return module if all(hasattr(module, name) for name in LINK_NEEDS) else None


class Stopped(BaseException):
    """This script was asked to stop. Not an Exception: the guard round an answer's own faults would take it for one of those."""


def stop_signal(signum, frame):
    raise Stopped()


def stop_group(proc, wait=20):
    """A command and everything it started ended, by its own process group: asked to first, then made to. Nothing else on the
    host is touched."""
    for how in (signal.SIGTERM, signal.SIGKILL):
        try:
            os.killpg(proc.pid, how)
        except (ProcessLookupError, PermissionError):
            pass
        if how == signal.SIGTERM:
            try:
                proc.wait(wait)
            except subprocess.TimeoutExpired:
                pass
    proc.wait()
