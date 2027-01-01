"""port/winplay/files_opened.py: summarize file open attempts from Wine's file channel (--trace-files).

Requests and replies can interleave. Match them by thread ID and call name, including any failure status.
The trace contains file names and access requests without file contents."""

import os
import re

# Match the call name after the thread ID and channel. The same name must appear in the reply.
OPEN_RE = re.compile(r'^([0-9a-f]{4}):trace:file:(\w+) L"((?:[^"\\]|\\.)*)" (.*?) ?creation (\d+) attributes')
OPEN_FAILED_RE = re.compile(r"^([0-9a-f]{4}):warn:file:(\w+) Unable to create file .* \(status ([0-9a-f]+)\)")
OPEN_RESULT_RE = re.compile(r"^([0-9a-f]{4}):trace:file:(\w+) returning ([0-9A-Fa-f]+)")
OPEN_EXISTING = 3               # the "creation" of an open that makes nothing
OPEN_FAILURES = {"c0000034": "no such file", "c000003a": "no such folder", "c0000022": "access denied",
                 "c0000043": "in use by another open", "c0000035": "there already", "c00000ba": "a folder",
                 "c0000033": "a name the system refuses"}
WINE_LINE_RE = re.compile(r"^[0-9a-f]{4}:(?:trace|warn|fixme|err):")


def is_wine_line(line):
    """Whether a line is of one of Wine's debug channels."""
    return bool(WINE_LINE_RE.match(line))


def host_path(name, prefix):
    """Convert a Wine trace name to a host path, undoing doubled backslashes.
    Unix paths and drive Z: start at the host root. Resolve other drives through PREFIX's dosdevices links.
    Return None for other kinds of names."""
    name = name.replace("\\\\", "\\")
    if name.startswith("\\??\\"):
        name = name[4:]
    if name.lower().startswith("unix\\"):
        return "/" + name[5:].replace("\\", "/").lstrip("/")
    if len(name) < 2 or name[1] != ":" or not name[0].isalpha():
        return None
    rest = name[2:].replace("\\", "/").lstrip("/")
    drive = "" if name[0].lower() == "z" else os.path.realpath(
        os.path.join(prefix, "dosdevices", name[0].lower() + ":")).rstrip("/")
    return os.path.normpath(drive + "/" + rest)


def any_case(folder, rel):
    """The host's path of a drive path whose letters may be in another case; None when no such file is there."""
    here = folder
    for part in [p for p in rel.replace("\\", "/").split("/") if p and p != "."]:
        if not os.path.lexists(os.path.join(here, part)):
            try:
                part = next((n for n in sorted(os.listdir(here)) if n.lower() == part.lower()), None)
            except OSError:
                part = None
            if part is None:
                return None
        here = os.path.join(here, part)
    return here if os.path.lexists(here) else None


def answered_opens(lines):
    """Yield (name, access, creation, status or "", failed) on reply. Keep one request per thread and call.
    A handle with all bits set means failure, even if no warning supplies a status."""
    pending = {}
    for line in lines:
        asked, failed, answer = OPEN_RE.match(line), OPEN_FAILED_RE.match(line), OPEN_RESULT_RE.match(line)
        if asked:
            thread, call, name, access, creation = asked.groups()
            pending[thread, call] = [name, access, int(creation), ""]
        elif failed and failed.groups()[:2] in pending:
            pending[failed.groups()[:2]][3] = failed.group(3)
        elif answer and answer.groups()[:2] in pending:
            yield tuple(pending.pop(answer.groups()[:2])) + (set(answer.group(3).lower()) == {"f"},)


def traced_files(lines, drives, prefix):
    """Return (rows by path in order of first answered open, number of opens outside the drives).
    DRIVES maps letters to host folders. The longest matching folder wins. Group paths regardless of case
    and count failed attempts as well as successful ones."""
    folders = sorted(((d, os.path.realpath(f)) for d, f in drives.items()), key=lambda kv: -len(kv[1]))
    rows, other = {}, 0
    for name, access, creation, status, failed in answered_opens(lines):
        full = host_path(name, prefix)
        drive, folder = next(((d, f) for d, f in folders if full and (full + os.sep).lower().startswith(f.lower() + os.sep)),
                             (None, None))
        if drive is None:
            other += 1
            continue
        path = full[len(folder) + 1:] or "."
        row = rows.setdefault((drive, path.lower()), {
            "drive": drive, "path": path, "opens": 0, "failed": 0, "writes": 0, "first failure": ""})
        row["opens"] += 1
        if failed:
            row["failed"] += 1
            row["first failure"] = row["first failure"] or OPEN_FAILURES.get(status, "status 0x" + status if status else "?")
        if "GENERIC_WRITE" in access or creation != OPEN_EXISTING:
            row["writes"] += 1
    for (drive, _), row in rows.items():
        host = any_case(dict(folders)[drive], row["path"])
        row["kind"] = "missing" if host is None else "folder" if os.path.isdir(host) else "file"
    return list(rows.values()), other
