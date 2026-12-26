"""port/winplay/pad_library.py: the stand-in gamepad library of --pad live, built from port/runtime's own source.

port/runtime tests its gamepad with a library that answers in place of Windows's own; its four gamepads are records in memory
that the library exports. What the library is called and exports is read from that test's table, and the record's layout from
the source, so nothing of either is kept here twice."""

import ast
import json
import os
import re
import shutil
import subprocess

from winplay.paths import ROOT, refuse, tidy

PAD_SOURCE = os.path.join(ROOT, "port", "runtime", "gamepad_windows_test.cpp")
RUNTIME_TEST = os.path.join(ROOT, "port", "runtime", "test.py")
PAD_TABLE = "WINDOWS_TEST_LIBRARIES"    # that test's table: {source: (library, define, {export: symbol})}
PAD_RECORDS = "port_fake_gamepads"      # the four records, as the library exports them
PAD_STRUCT = "fake_gamepad"
PAD_TYPES = {"long": ("i", 4), "unsigned long": ("I", 4), "short": ("h", 2), "unsigned short": ("H", 2),
             "char": ("b", 1), "unsigned char": ("B", 1)}
PAD_FIELDS = ("plugged_in", "buttons", "left_trigger", "right_trigger", "left_x", "left_y", "right_x", "right_y")
# the game's button names and the library's bit names; the triggers are bytes of their own
PAD_BUTTONS = {"a-button": "A", "b-button": "B", "x-button": "X", "y-button": "Y",
               "black-button": "RIGHT_BUMPER", "white-button": "LEFT_BUMPER", "dpad-up": "UP",
               "dpad-down": "DOWN", "dpad-left": "LEFT", "dpad-right": "RIGHT", "start-button": "START",
               "back-button": "BACK", "left-thumb": "LEFT_THUMB", "right-thumb": "RIGHT_THUMB"}
PAD_TARGET = "i686-pc-windows-msvc"
PAD_FOLDER = "pad-library"      # build/winplay/pad-library: the library, built once and kept


def pad_library_table(path=RUNTIME_TEST, test=os.path.basename(PAD_SOURCE)):
    """The library's entry in port/runtime/test.py: (file name, define, {export: symbol}), read without running the file;
    None when it has none."""
    try:
        with open(path) as f:
            tree = ast.parse(f.read())
        table = next(ast.literal_eval(node.value) for node in tree.body if isinstance(node, ast.Assign) and
                     any(getattr(t, "id", None) == PAD_TABLE for t in node.targets))
    except (OSError, SyntaxError, ValueError, StopIteration):
        return None
    entry = table.get(test)
    return entry if isinstance(entry, tuple) and len(entry) == 3 and isinstance(entry[2], dict) else None


def pad_layout(text):
    """The gamepad record by the library's source: {"fields": {name: (offset, struct form)}, "size", "bits": {button: bit}}.
    ValueError when a field that is written, or a button's bit, is missing."""
    m = re.search(r"struct\s+%s\s*\{(.*?)\};" % PAD_STRUCT, text, re.S)
    if not m:
        raise ValueError("no struct %s" % PAD_STRUCT)
    fields, at, widest = {}, 0, 1
    for raw in m.group(1).splitlines():
        f = re.match(r"^(?:volatile\s+)?((?:unsigned\s+)?(?:long|short|char))\s+(\w+)\s*;", raw.split("//")[0].strip())
        if f:
            form, size = PAD_TYPES[" ".join(f.group(1).split())]
            at = (at + size - 1) // size * size
            fields[f.group(2)] = (at, "<" + form)
            at, widest = at + size, max(widest, size)
    missing = [n for n in PAD_FIELDS if n not in fields]
    if missing:
        raise ValueError("struct %s has no %s" % (PAD_STRUCT, ", ".join(missing)))
    bits = dict((n, int(v, 16)) for n, v in re.findall(r"\bFAKE_(\w+)\s*=\s*0x([0-9A-Fa-f]+)", text))
    missing = sorted(set(PAD_BUTTONS.values()) - set(bits))
    if missing:
        raise ValueError("no button bit for %s" % ", ".join(missing))
    return {"fields": fields, "size": (at + widest - 1) // widest * widest, "bits": bits}


def pad_library_commands(out_dir, entry, clang, lld):
    """(the compile, the link, the library's path), as port/runtime/test.py makes them for its test."""
    library, define, exports = entry
    obj, dll = os.path.join(out_dir, os.path.splitext(library)[0] + ".obj"), os.path.join(out_dir, library)
    return [clang, "--target=" + PAD_TARGET, "-O1", "-x", "c++", define, "-c", PAD_SOURCE, "-o", obj], \
        [lld, "/NOLOGO", "/MACHINE:X86", "/DLL", "/NOENTRY", "/NODEFAULTLIB", "/SAFESEH:NO", "/OUT:" + dll] + [
            "/EXPORT:%s=%s" % (n, s) for n, s in sorted(exports.items())] + [obj], dll


def pad_library(args, dry=False):
    """(the library's file for a run, a note on it): --pad-library, or built, kept while its source time and build commands
    match the saved note. DRY: nothing is built."""
    if args.pad_library:
        path = os.path.abspath(args.pad_library)
        if not dry and not os.path.isfile(path):
            refuse("--pad-library names no file")
        return path, "the file named"
    entry = pad_library_table()
    if not entry:
        refuse("--pad live: port/runtime/test.py has no %s entry for %s" % (PAD_TABLE, os.path.basename(PAD_SOURCE)))
    if PAD_RECORDS not in entry[2]:
        refuse("--pad live: the stand-in library exports no %s" % PAD_RECORDS)
    out_dir = os.path.join(args.out, PAD_FOLDER)
    clang, lld = (shutil.which(name) or shutil.which(name + "-18") for name in ("clang", "lld-link"))
    compiled, linked, dll = pad_library_commands(out_dir, entry, clang or "clang", lld or "lld-link")
    note = {"compile": compiled, "link": linked,
            "source mtime": os.path.getmtime(PAD_SOURCE) if os.path.isfile(PAD_SOURCE) else None}
    note_path = dll + ".built.json"
    try:
        with open(note_path) as f:
            same = json.load(f) == note and os.path.isfile(dll)
    except (OSError, ValueError):
        same = False
    if dry:
        return dll, "kept" if same else "to build: %s; %s" % tuple(" ".join(tidy(c) for c in cmd) for cmd in (compiled, linked))
    if same:
        return dll, "built before"
    if not clang or not lld:
        refuse("--pad live needs clang and lld-link to build the stand-in gamepad library (or --pad-library FILE)")
    os.makedirs(out_dir, exist_ok=True)
    log_path = os.path.join(out_dir, "build.log")
    with open(log_path, "w") as log:
        for cmd in (compiled, linked):
            log.write(" ".join(cmd) + "\n")
            log.flush()
            if subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT).returncode != 0:
                refuse("the stand-in gamepad library does not build (%s)" % os.path.relpath(log_path, ROOT))
    with open(note_path, "w") as f:
        json.dump(note, f)
    return dll, "built for this run"
