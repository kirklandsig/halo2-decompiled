"""What every step uses: the tree, the lines a link prints, the tools it runs, tables, and the statuses it ends with."""

import glob
import importlib.util
import os
import shutil
import subprocess

import source_tree

from . import ROOT

SHORT_LINE = 118                # Maximum characters in a progress or summary line printed with --short.
SAID_MOST = [None]              # Shared line limit for say(). None prints full lines, 0 silences progress.


def environment():
    """The environment of the tools: the caller's, with their messages in English whatever the caller's language is."""
    return dict(os.environ, LC_ALL="C", LANG="C")


def said(text, most):
    """Return the full line or shorten it to fit most characters, including the trailing ' ...'."""
    return text if most is None or len(text) <= most else text[:most - 4].rstrip() + " ..."


def say(*lines):
    """What a link prints while it goes, a line each."""
    for line in lines if SAID_MOST[0] != 0 else ():
        print(said(line, SAID_MOST[0]), flush=True)


def plural(n, one="", more="s"):
    return one if n == 1 else more


def load_file(path, name):
    """A Python file as a module of this name (for a file whose own name is taken, as test.py's is)."""
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def from_root(path):
    """A path as it is written from the tree's root, where run() starts its tools."""
    return os.path.relpath(path, ROOT)


def write_table(path, columns, rows):
    """One of a link's .tsv lists: the columns' names, then a line a row."""
    with open(path, "w") as f:
        f.write("\t".join(columns) + "\n")
        for row in rows:
            f.write("\t".join(str(x) for x in row) + "\n")


def delete(*paths):
    """Deletes what an earlier link left at these paths."""
    for path in paths:
        path.unlink(missing_ok=True)


def file_size(path):
    """The bytes of a file of the tree, 0 where there is none."""
    try:
        return (ROOT / path).stat().st_size
    except OSError:
        return 0


def expand_files(patterns):
    """The files that names or globs from the tree's root stand for, each once."""
    files = []
    for pat in patterns:
        hits = sorted(glob.glob(pat if os.path.isabs(pat) else str(ROOT / pat)))
        for h in hits:
            rel = from_root(h)
            if rel not in files:
                files.append(rel)
    return files


def stem_of(src):
    """The name of a source file's object, without its ending: a game file's own name, any other file's path."""
    name = os.path.basename(src) if source_tree.is_source(src) else src
    return os.path.splitext(name)[0].replace(os.sep, "__")


def run(cmd, **kw):
    """A tool run from the tree's root, its output kept as text."""
    return subprocess.run(cmd, cwd=ROOT, env=environment(), capture_output=True, text=True,
                          errors="replace", **kw)


NM_BATCH_SIZE = 200


def nm_records(tool, objects, run, step=NM_BATCH_SIZE, flags=()):
    """Yield (object, record) for each symbol that nm lists.
    The -A option prefixes each line with the object's path. Read up to
    step objects per call because starting nm takes longer than reading one object."""
    by_path = {str(obj): obj for obj in objects}
    paths = list(by_path)
    for first in range(0, len(paths), step):
        for line in run([tool, "-A", *flags, *paths[first:first + step]]).stdout.splitlines():
            # A path can itself contain colons. GNU nm can omit the space after the separator.
            end = line.find(":")
            while end >= 0:
                path = line[:end]
                if path in by_path:
                    yield by_path[path], line[end + 1:]
                    break
                end = line.find(":", end + 1)


def gnu_ld():
    """Find ld.bfd, falling back to ld unless it resolves to lld. Return None if neither qualifies.
    Microsoft names contain '@', which ld.lld reads as a symbol version."""
    ld = shutil.which("ld")
    return shutil.which("ld.bfd") or (ld if ld and not os.path.realpath(ld).endswith("lld") else None)


LLVM_NEWEST, LLVM_OLDEST = 30, 11


def find_tool(name):
    """A tool by name, or its newest versioned LLVM name (name-18 and so on)."""
    path = shutil.which(name)
    if path:
        return path
    for version in range(LLVM_NEWEST, LLVM_OLDEST - 1, -1):
        path = shutil.which("%s-%d" % (name, version))
        if path:
            return path
    return None


# These are the link's exit statuses and the options that allow it to continue after certain failures.
# --allow-missing permits missing names. A mismatch in doubled.tsv still fails the link.
# When several failures apply, report.finish and report.end_status give them the following priority,
# highest first. Ctrl+C (130) comes first, followed by 3, 4, 6, 7 and 8.
LEFT_OUT_STATUS, LEFT_OUT_FLAG = 3, "--allow-left-out"      # a port file does not compile, so the program would lack it
MISSING_STATUS, MISSING_FLAG = 4, "--allow-missing"         # missing names or a mismatch in doubled.tsv
APART_STATUS, APART_FLAG = 6, "--allow-apart"               # a global that lies in another's record could not be put there
WINDOWS_STATUS = 7                                          # a Windows program was asked for and is not made
DIFFER_STATUS = 8                                           # the game objects differ in ways that can cause network drift
