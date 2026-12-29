"""Decide which earlier build results --reuse can keep.

Start with made_of for the digest of the build inputs and reusable for the check against an object's
saved record. refused_for_source decides when a compiler's rejection can also be kept.
changed_meanwhile discards affected records if files change during the build."""

import hashlib
import json
import os
import re
import shutil
import subprocess
from pathlib import Path

import source_tree

from .common import ROOT, environment
from .compiler_errors import ERROR_RE
from .host import Host, host_file


# the headers any compile may read; port/compat's headers without a suffix (the C++ library's names it stands in for) are
# added by headers_state
REUSE_HEADER_GLOBS = ("include/**/*.h", "port/**/*.h", "src/**/*.h")
INCLUDE_NAMED_RE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*"([^"\n]+)"', re.M)
REUSE_TAG_WORD = "<tag>"            # the tag's folder in a command as --reuse compares it

# This line immediately precedes MADE_LINE when --reuse can keep a compiler's rejection of the source.
REFUSED_LINE = "# --reuse: refused for its source"
PROBE_LINE = "\n# the probe (syntax only)\n"
# the log's last line: what the object, or the refusal, was made of (made_of)
MADE_LINE = "# --reuse: made of "

# a line that says the compiler was at fault (killed, out of memory, its own error), or that a header is missing
NOT_THE_SOURCE_RE = re.compile(r"^(?:\S*/)?(?:g\+\+|gcc|clang(?:\+\+)?(?:-\d+)?|cc1(?:plus)?|collect2|as)(?:\.\w+)?: |"
                               r"\bfatal error: |internal compiler error|PLEASE (?:submit|ATTACH)", re.M)


def refused_for_source(codes, logs, root=None):
    """Return whether --reuse can treat the failure as a source error.
    Both the object compile and the syntax probe must exit with 1 and name an existing file.
    A missing header or a compiler failure rules out reuse."""
    root = Path(root) if root is not None else ROOT
    for code, log in zip(codes, logs):
        m = ERROR_RE.search(log)
        if code != 1 or not m or NOT_THE_SOURCE_RE.search(log) or not (root / m.group("file")).is_file():
            return False
    return True


def made_before(text):
    """Split a compile log at the last occurrence of MADE_LINE.
    The log normally ends with this marker and the digest of the object's inputs.
    Return the text before the marker and everything after it with surrounding whitespace removed.
    Return the original log and None if the marker is absent, does not start a line, or the log lacks a final newline."""
    at = text.rfind(MADE_LINE)
    if at < 0 or (at and text[at - 1] != "\n") or not text.endswith("\n"):
        return text, None
    return text[:at], text[at + len(MADE_LINE):].strip()


def refused_before(text):
    """Returns the syntax probe's output from an earlier compile log marked as a source failure, or None.
    Leaves out the probe's command, the first line after PROBE_LINE.
    Takes the log after made_before removes its digest line."""
    if not text.endswith("\n" + REFUSED_LINE + "\n") or PROBE_LINE not in text:
        return None
    said = text[:-len(REFUSED_LINE) - 1].split(PROBE_LINE, 1)[1]
    return said.split("\n", 1)[1]


# what this link has read of the tree for --reuse: each file's mark, taken before its text was read; the digests; and the
# record of each object made here, with the files it was made of (changed_meanwhile)
READ, STATES, WRITTEN = {}, {}, {}


def text_state(path):
    """Return the digest of the file's original bytes and its text decoded as UTF-8.
    Replace invalid sequences in the text. They still count toward the digest."""
    READ.setdefault(str(path), file_mark(path))
    data = Path(path).read_bytes()
    return hashlib.sha1(data).hexdigest(), data.decode("utf-8", "replace")


def shown_path(path, root=ROOT):
    """Return a path relative to root, keeping the supplied path if the relative one starts with '..'."""
    rel = os.path.relpath(path, root)
    return str(path) if rel.startswith("..") else rel


def included_sources(path, text, root=ROOT):
    """Yield the files named by quoted includes with a suffix other than .h, in source order: each beside the file that
    includes it, or a game file by its name."""
    for name in INCLUDE_NAMED_RE.findall(text):
        if os.path.splitext(name)[1] in ("", ".h"):
            continue
        if (path.parent / name).is_file():
            yield path.parent / name
        elif name in (game_files := source_tree.by_name(root)):
            yield root / game_files[name]


def digest_lines(lines):
    """Hash the lines in order, with a newline between them and undecodable path bytes preserved."""
    return hashlib.sha1("\n".join(lines).encode("utf-8", "surrogateescape")).hexdigest()


def headers_state(root=None):
    """Return one digest for the names and contents of the readable headers matched by REUSE_HEADER_GLOBS
    and the files without a suffix directly under port/compat. Skip headers that cannot be read.
    Include the source files these headers name in quoted includes, following the same rules as source_files."""
    root = Path(root) if root is not None else ROOT
    key = (str(root), "headers")
    if key in STATES:
        return STATES[key]
    paths = [p for pat in REUSE_HEADER_GLOBS for p in root.glob(pat)]
    compat = root / "port" / "compat"
    if compat.is_dir():
        paths += [p for p in compat.iterdir() if p.is_file() and not p.suffix]
    made = []
    for p in sorted(set(paths)):
        try:
            digest, text = text_state(p)
        except OSError:
            continue
        made.append("%s\t%s" % (os.path.relpath(p, root), digest))
        made.extend(str(source_state(q)) for q in included_sources(p, text, root))
    STATES[key] = digest_lines(made)
    return STATES[key]


def source_files(path, own=True):
    """Return (path, digest) pairs for the source and its nested quoted includes with a suffix other than .h.
    own=False omits the source itself but still follows its includes. Return None if a file cannot be read."""
    path = Path(path)
    if not path.is_absolute():
        path = ROOT / path
    key = (str(path), own)
    if key in STATES:
        return STATES[key]
    found, seen, stack = [], set(), [(path, own)]
    while stack:
        p, counted = stack.pop()
        try:
            rp = p.resolve()
            if rp in seen:
                continue
            seen.add(rp)
            digest, text = text_state(rp)
        except OSError:
            found = None
            break
        if counted:
            found.append((str(rp), digest))
        stack.extend((q, True) for q in included_sources(rp, text))
    STATES[key] = found
    return found


def source_state(path, own=True):
    """source_files in one digest; None when a file cannot be read."""
    files = source_files(path, own)
    if files is None:
        return None
    return digest_lines("%s\t%s" % (shown_path(f), digest) for f, digest in files)


def made_of(path, own=True):
    """What an object is made of, in one digest: the compilers, headers and source files. own=False omits the source
    itself. None when the source cannot be read, and the object is then never kept."""
    source = source_state(path, own)
    return None if source is None else digest_lines((tools_state(), headers_state(), source))


def write_record(path, text, source, own=True):
    """Writes the record of an object made here, and notes what it was made of, so that it goes if a file changed while the
    link ran."""
    Path(path).write_text(text)
    WRITTEN[str(path)] = set(f for f, digest in source_files(source, own) or ())


def changed_meanwhile():
    """Return the paths that changed during the link and delete affected reuse records written by this link.
    A changed source invalidates its own records. A change outside the recorded sources invalidates all of them."""
    changed = set(p for p, mark in list(READ.items()) if file_mark(p) != mark)
    if changed:
        sources = set(f for files in WRITTEN.values() for f in files)
        outside_sources = bool(changed - sources)
        for record, files in list(WRITTEN.items()):
            if outside_sources or files & changed:
                Path(record).unlink(missing_ok=True)
    return sorted(shown_path(p) for p in changed)


def shared_libraries(program):
    """The files of the shared libraries a program of the host's loads (a compiler's own code is in them), as ldd lists them."""
    p = subprocess.run(["ldd", program], capture_output=True, text=True, env=environment())
    return re.findall(r"^\s*(?:\S+ => )?(/\S+) \(0x", p.stdout, re.M) if p.returncode == 0 else []


HOST_COMPILERS = ("clang", "clang++", "gcc", "g++")
TOOL_FILES = []


def tool_files():
    """The files outside the tree that --reuse checks for objects. These include the compilers, selected programs
    and libraries they use, and the host's 32-bit libraries and start-up objects, whose packages bring the headers too."""
    if not TOOL_FILES:
        found = []
        for name in HOST_COMPILERS:
            path = shutil.which(name)
            if path:
                found += [path] + shared_libraries(path)
        if shutil.which("g++"):
            for name in ("cc1", "cc1plus", "as"):
                p = subprocess.run(["g++", "-m32", "-print-prog-name=" + name], capture_output=True, text=True, env=environment())
                found.append(shutil.which(p.stdout.strip()) or "")
            found += [host_file(name) or "" for name in Host.SHARED + Host.STATIC + ("libstdc++.a", "libc.a")]
        TOOL_FILES.extend(sorted(set(os.path.realpath(f) for f in found if f)))
    return list(TOOL_FILES)


# what the compilers read of the environment beside their command
COMPILER_SETTINGS = ("CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH", "LIBRARY_PATH", "COMPILER_PATH", "GCC_EXEC_PREFIX",
                     "CCC_OVERRIDE_OPTIONS")


def tools_state():
    """The digest of tool_files, by name, size and times, and of the compilers' settings in the environment."""
    if "tools" not in STATES:
        lines = ["%s\t%s" % (f, READ.setdefault(f, file_mark(f))) for f in tool_files()]
        lines.extend("%s=%s" % (n, os.environ.get(n, "")) for n in COMPILER_SETTINGS)
        STATES["tools"] = digest_lines(lines)
    return STATES["tools"]


def command_key(words, tag_dir=None):
    """A compile command as --reuse compares it: without the object's path, and with a path under the tag's folder written
    from there, so that an object copied from another tag counts."""
    key, skip = [], False
    base = str(tag_dir) + os.sep if tag_dir is not None else None
    for w in words:
        w = str(w)
        if skip:
            skip = False
            continue
        if w == "-o":
            skip = True
        elif base and w.startswith(base):
            w = REUSE_TAG_WORD + os.sep + w[len(base):]
        key.append(w)
    return key


def reuse_record(cmd, tag_dir, kind="", digest="", made=None):
    """The text of the record beside an object: its command, how it was built, a digest, and what it was made of.
    kind says in words how it was built, or is empty. digest is that of the text of a source file the link generates
    (inline_units.py). It is stored under "text" and is empty for a file of the tree. made is made_of's digest."""
    return json.dumps({"command": command_key(cmd, tag_dir), "kind": kind, "text": digest, "made": made}) + "\n"


def reusable(obj, candidates, made, tag_dir):
    """Return the existing object's record if its input digest matches made and one (command, digest) pair
    in candidates matches the record. Otherwise return None."""
    try:
        data = json.loads(obj.with_suffix(".cmd").read_text())
        if made is None or data.get("made") != made or not obj.exists():
            return None
    except (OSError, ValueError):
        return None
    for cmd, digest in candidates:
        if data.get("command") == command_key(cmd, tag_dir) and data.get("text", "") == digest:
            return data
    return None


def file_mark(path):
    """Return [size in bytes, modification time in ns, status change time in ns], or None if stat fails.
    The status change time can reveal a rewrite even when the modification time is restored."""
    try:
        s = os.stat(path)
    except OSError:
        return None
    return [s.st_size, s.st_mtime_ns, s.st_ctime_ns]
