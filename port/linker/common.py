"""What every step uses: the tree, the lines a link prints, the tools it runs, tables, and the statuses it ends with."""

import glob
import importlib.util
import os
import shutil
import subprocess

from . import ROOT

SHORT_LINE = 118
SAID_MOST = [None]              # --short: the most characters of a line said while the link goes; 0: nothing is said


def environment():
    """The environment of the tools: the caller's, with their messages in English whatever the caller's language is."""
    return dict(os.environ, LC_ALL="C", LANG="C")


def said(text, most):
    """A line as say prints it: whole, or its first MOST characters."""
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
    """A path as it is written from the tree's root, where every tool is run."""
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
            rel = os.path.relpath(h, ROOT)
            if rel not in files:
                files.append(rel)
    return files


def stem_of(src):
    """The name of a source file's object, without its ending."""
    rel = os.path.relpath(src, "src")
    if rel.startswith("..") or os.sep in rel:
        rel = src
    return os.path.splitext(rel)[0].replace(os.sep, "__")


def run(cmd, **kw):
    """A tool run from the tree's root, its output kept as text."""
    return subprocess.run(cmd, cwd=ROOT, env=environment(), capture_output=True, text=True,
                          errors="replace", **kw)


def gnu_ld():
    """GNU ld, the linker Microsoft-named objects need (ld.lld reads their '@' as a symbol version: "Microsoft names and the
    linkers" in port/link/README.md): ld.bfd, or ld when it is not lld; None without."""
    ld = shutil.which("ld")
    return shutil.which("ld.bfd") or (ld if ld and not os.path.realpath(ld).endswith("lld") else None)


def find_tool(name):
    """A tool by name, or its newest versioned LLVM name (name-18 and so on)."""
    return shutil.which(name) or next(
        (shutil.which("%s-%d" % (name, v)) for v in range(30, 10, -1)
         if shutil.which("%s-%d" % (name, v))), None)


# The statuses link.py ends with when a step fails, after its lists, and the options that let it go on. Where two meet, the
# first of 130 (Ctrl+C, run_endings.py), 3, 4, 6, 7 counts.
LEFT_OUT_STATUS, LEFT_OUT_FLAG = 3, "--allow-left-out"      # a port file does not compile, so the program would lack it
MISSING_STATUS, MISSING_FLAG = 4, "--allow-missing"         # a name the program can come to is defined nowhere
APART_STATUS, APART_FLAG = 6, "--allow-apart"               # a global that lies in another's record could not be put there
NOT_MADE_STATUS = 7                                         # --windows made no program, for a reason that is none of these
