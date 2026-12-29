"""Build or reuse the Windows executables and read the linker's reports and symbol maps.

Start with image_ready() to check for a reusable build or build_image() to make one.
port/link.py builds one executable per C library DLL. A file beside them records the settings for reuse.
Scratch builds can explicitly allow files that fail to compile or undefined symbols that resolve to address 0.

Use read_map() to look up the executable's symbols. load_link() gives the harness access to the script thread
reader in port/link.py. stop_group() stops a command and its process group."""

import json
import os
import re
import signal
import struct
import subprocess
import sys

from winplay.paths import LINK, ROOT, load_script

LIBRARIES = ("msvcrt", "ucrtbase")  # the C library DLLs, the older system library first
DEFAULT_TAG, DEFAULT_GRAPHICS, DEFAULT_PORT_OPT = "winplay", "vulkan", "3"
# Build options the harness shares with port/link/player_folder.py.
AS_PLAYERS_GET_IT = ("--compiler", "clang", "--reuse", "--game-opt", "2", "--no-loops")
IMAGE_BASE = 0x400000               # where the linker puts a 32-bit program: the map's addresses
# The DOS header points to the Portable Executable (PE) signature.
PE_OFFSET = 0x3c
PE_SIGNATURE = b"PE\0\0"
PE_SEARCH_BYTES, PE_HEADER_BYTES = 4096, 60  # how much to search and how much to compare with process memory
# the link's files beside an image: its port files and how each was built, and the names no object defines
PORT_FILES_NAME, NAMES_MISSING_NAME, SETTINGS_NAME = "port-files.tsv", "undefined.tsv", "winplay-build.json"
SCRATCH_SOURCE_TEXT = "in its place (--windows-source)"
# How the link's line begins when its Windows step failed. LINK_NAMES_MISSING: an image lacks names, and MISSING_FLAG lets the
# link go on. LINK_NOT_MADE: no option lets it go on. Any other line that begins as in LINK_FAILED: a port file does not
# compile, and LEFT_OUT_FLAG lets the link go on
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

def image_map_path(image):
    """Return the linker's map path beside the Windows image."""
    return os.path.splitext(image)[0] + ".map"


def image_files(port_out, tag, library):
    """(the image, its map, the note of its settings)"""
    win = os.path.join(port_out, tag, "windows")
    image = os.path.join(win, "image-%s.exe" % library)
    return image, image_map_path(image), os.path.join(win, SETTINGS_NAME)


def build_settings(args):
    """The settings image_ready() compares with the previous build before reusing an image."""
    got = {"port_opt": args.port_opt, "defines": sorted(args.define), "link_args": list(args.link_arg)}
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
    cmd += [word for d in args.define for word in ("--define", d)]
    cmd += [flag for name, flag in (("allow_left_out", LEFT_OUT_FLAG), ("allow_missing", MISSING_FLAG))
            if getattr(args, name, False)]
    return cmd + args.link_arg


def no_display(env):
    """Remove the X11 and Wayland display variables from ENV in place and return it."""
    for name in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(name, None)
    return env


def own_environment():
    """This process's environment for a command: no display, and none of the port's own settings."""
    return no_display(dict((k, v) for k, v in os.environ.items() if not k.startswith("HALO2_PORT_")))


def build_image(args, tag, log_path):
    """Builds the Windows executables and returns the build script's exit status.
    Wine runs only if asked for through --link-arg."""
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
    """The option suggested by this failure line, or None. A required file cannot be left out."""
    if not refusal or refusal.startswith(LINK_NOT_MADE):
        return None
    return MISSING_FLAG if refusal.startswith(LINK_NAMES_MISSING) else LEFT_OUT_FLAG


def link_missing_lines(log_path):
    """The missing names the port's own files refer to: [(image, name, group)]."""
    return [m.groups() for m in map(MISSING_LINE_RE.match, text_lines(log_path)) if m]


def link_summary(log_path, library):
    """The link's own line for one C library's image."""
    return next((line.strip() for line in text_lines(log_path) if line.strip().startswith("%s.dll:" % library)), "")


def image_left_out(image):
    """Return (file, reason) pairs for compilation failures and scratch source replacements.
    Skip files the Windows build excludes by design."""
    got = []
    for line in text_lines(os.path.join(os.path.dirname(image), PORT_FILES_NAME))[1:]:
        name, built, why = ([c.strip() for c in line.split("\t")] + ["", ""])[:3]
        if built == "none" and why.startswith(("does not compile", "needs <")):
            got.append((name, "left out: " + why))
        elif SCRATCH_SOURCE_TEXT in why:
            got.append((name, "built from a scratch form: " + why.split(";")[0]))
    return got


def image_names_missing(image, library):
    """List undefined symbols for this library's image. Each entry has a "name" and a list of
    referring files under "by". References to these symbols resolve to address 0."""
    def words(cell):
        return [w.strip() for w in (cell or "").split(",") if w.strip()]
    rows = [[c.strip() for c in line.split("\t")] for line in text_lines(
        os.path.join(os.path.dirname(image), NAMES_MISSING_NAME))]
    got = [dict(zip(rows[0], cells)) for cells in rows[1:]]
    return [{"name": row["symbol"], "by": words(row.get("referenced by"))} for row in got
            if row.get("symbol") and library in words(row.get("missing with") or library)]


def file_key(name):
    """Give source and object paths a common key for matching map entries to the linker's file lists."""
    return re.sub(r"\.(obj|o|cpp|c)$", "", name.replace("\\", "/").strip()).replace("/", "__")


def names_missing_text(stop, missing):
    """Return a list with one report line if a crash location refers to an undefined symbol.
    Check the file at the fault first, then the callers in stack order. Stop at the first file
    that refers to any of the missing symbols. Return an empty list if there is no match or no crash."""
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


def pe_signature_offset(data):
    """Return the file offset of the PE signature, or None if it is missing."""
    if len(data) < PE_OFFSET + 4:
        return None
    at, = struct.unpack_from("<I", data, PE_OFFSET)
    return at if data.startswith(PE_SIGNATURE, at) else None


def image_header(image):
    """Return the PE header's file offset and its first 60 bytes.
    The memory reader compares these bytes with process memory to find the loaded image.
    Return (None, None) if the file cannot be read or the signatures and all 60 bytes are not found
    within the first 4096 bytes."""
    try:
        with open(image, "rb") as f:
            head = f.read(PE_SEARCH_BYTES)
    except OSError:
        return None, None
    at = pe_signature_offset(head) if head.startswith(b"MZ") else None
    if at is None or at + PE_HEADER_BYTES > len(head):
        return None, None
    return at, head[at:at + PE_HEADER_BYTES]


# ---- port/link.py's reader, and the commands that are started

def load_link(path=LINK):
    """port/link.py as a module, for its reader of the game's script threads; None when the file lacks that."""
    if not os.path.isfile(path):
        return None
    try:
        module = load_script("port_link", path)
    except Exception:
        return None
    return module if all(hasattr(module, name) for name in LINK_NEEDS) else None


class Stopped(BaseException):
    """A request to stop the script. Inherit from BaseException so the player's exception handlers let it through."""


def stop_signal(signum, frame):
    """Stop the script at the first signal and ignore the next ones: the timeout command sends two, and the second would
    cut the end of the run short and leave its program running."""
    signal.signal(signum, signal.SIG_IGN)
    raise Stopped()


def stop_group(proc, wait=20):
    """Stop the command and its process group. Send SIGTERM, wait up to WAIT seconds for the command,
    then send SIGKILL to the group and wait for the command to exit."""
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
