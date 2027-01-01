"""Choose and compile the port's source files and report which ones the link leaves out.

Start with port_link_files for the Linux source list and build_port_sources for the compile commands
and results. scratch_sources checks replacements requested with --source. left_out_line summarizes
the omissions for either link."""

import collections
import glob
import os
from pathlib import Path

from .commands import (
    ONLINE_NATIVE_DEFINE, PORT_C_FLAGS, folder_c_command, linux_name_defines, with_host_fp, with_no_pic, with_port_opt
)
from .common import LEFT_OUT_FLAG, ROOT, delete, file_size, from_root, run, stem_of as port_object_stem, write_table
from .compiler_errors import first_error
from .compiles import kept_or_built
from .objects import STRONG_TYPES
from .reuse import headers_state, made_of, reusable, reuse_record, shown_path, tools_state, write_record


# Look for C and C++ files one folder below port/. Both links exclude tests by name.
PORT_SOURCE_GLOBS = ("port/*/*.c", "port/*/*.cpp")


def is_port_test(rel):
    """Whether a file is a test's: *_test.*, or *_test_*.* for its helpers. No link takes one."""
    base = os.path.basename(rel)
    return "_test." in base or "_test_" in base


def port_source_paths(root):
    """Yield relative paths in pattern order, including tests, sorted within each pattern."""
    for pattern in PORT_SOURCE_GLOBS:
        for path in sorted(glob.glob(str(root / pattern))):
            yield os.path.relpath(path, root)


def port_link_files(root=None):
    """Return the Linux link's port sources relative to root, which defaults to the repository root.
    The C files come first, then the C++ files, each group sorted by path."""
    root = Path(root) if root is not None else ROOT
    return [rel for rel in port_source_paths(root) if not is_port_test(rel)]


def one_object_twice(files):
    """A sentence where two port files would be built into one object (in.c and in.cpp in one folder), or None."""
    by_name = {}
    for src in files:
        by_name.setdefault(port_object_stem(src).lower(), []).append(src)
    twice = [" and ".join(those) for those in by_name.values() if len(those) > 1]
    return None if not twice else "%s: files of one name in one folder are built into one object, so one of them would not " \
        "be in the program. Give each a name of its own, whatever its ending" % "; ".join(twice)


def one_name_in_two(tables):
    """A sentence where two port files strongly define one function or global, of which the linker would keep the first
    without a word, or None. tables: [(file, its object's symbols)]."""
    found = {}
    for src, symbols in tables:
        for name in {n for n, kind, _ in symbols if kind in STRONG_TYPES}:
            found.setdefault(name, []).append(src)
    twice = sorted((name, those) for name, those in found.items() if len(those) > 1)
    return None if not twice else "%s%s. The program would have the first one only: make one of them static, or give it " \
        "another name" % ("; ".join("%s is defined in %s" % (name, " and in ".join(those)) for name, those in twice[:5]),
                          "; and %d more names" % (len(twice) - 5) if len(twice) > 5 else "")


SOURCE_FLAG = "--source"


def scratch_sources(pairs, root=None, cwd=None):
    """Check each --source PORTFILE=FILE pair. Resolve PORTFILE from root and FILE from cwd.
    Return ({port file: replacement file}, None) on success or (None, error message) on failure."""
    root = Path(root) if root is not None else ROOT
    taken = port_link_files(root)
    found = {}
    for pair in pairs:
        port_file, sep, other = pair.partition("=")
        port_file = os.path.normpath(port_file) if port_file else port_file
        if not sep or not port_file or not other:
            return None, "%s %s: it wants PORTFILE=FILE" % (SOURCE_FLAG, pair)
        if port_file not in taken:
            why = "is a test, which no link takes" if is_port_test(port_file) and (root / port_file).is_file() \
                else "is no file of the port the Linux link takes (a C or C++ file in a folder of port/, named " \
                     "from the tree's root)"
            return None, "%s %s: %s %s" % (SOURCE_FLAG, pair, port_file, why)
        whole = os.path.abspath(os.path.join(cwd or os.getcwd(), other))
        if not os.path.isfile(whole):
            return None, "%s %s: no file %s" % (SOURCE_FLAG, pair, other)
        if port_file in found:
            return None, "%s %s: %s is given twice" % (SOURCE_FLAG, pair, port_file)
        if port_file.rsplit(".", 1)[-1] != whole.rsplit(".", 1)[-1]:
            return None, "%s %s: %s is built by its ending (%s), which FILE's must be too" % (
                SOURCE_FLAG, pair, port_file, "." + port_file.rsplit(".", 1)[-1])
        found[port_file] = shown_path(whole, root)
    return found, None


def source_built(port_file, scratch):
    """Return (extra include flags, source file) for the compile command.
    A --source replacement needs the original folder for quoted includes. Using -iquote keeps the compiler
    layer's headers from hiding the C library's headers."""
    other = scratch.get(port_file)
    if other is None:
        return [], port_file
    return ["-iquote", os.path.dirname(port_file) or "."], other


def port_command(args, compile_cmd, src):
    """Return the compiler command for one port source, without the source or output paths.
    For C, use the folder's command if available. Otherwise use the selected compiler and PORT_C_FLAGS.
    For C++, start with the game's compile_cmd. Apply the options and name definitions for this source."""
    if src.endswith(".c"):
        cmd = folder_c_command(os.path.dirname(src)) or \
            (["gcc", "-m32"] if args.compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]) + PORT_C_FLAGS
        cmd = with_no_pic(with_host_fp(with_port_opt(cmd, getattr(args, "port_opt", None)), getattr(args, "host_fp", "sse")))
        cmd += linux_name_defines(args, src) + list(getattr(args, "port_flag", None) or ()) + \
            ["-D" + d for d in getattr(args, "define", ())]
    else:
        cmd = list(compile_cmd) + linux_name_defines(args, src)
    if getattr(args, "online_native", False) and src.startswith("port/online/"):
        cmd.append(ONLINE_NATIVE_DEFINE)
    return cmd


def build_port_sources(args, compile_cmd, objdir, compiles=None):
    """Compile the port sources, starting the largest first. Return one result per file in port_link_files order.
    Each result has file and status. A success also has object and command. A failure also has error, where and log.
    A --source replacement keeps the original object name and adds the original folder to the command for quoted includes.
    built_from names the replacement.
    reused marks an object kept under --reuse. compiles shares the job limit with the game's compiles."""
    scratch, reuse = getattr(args, "scratch_sources", None) or {}, bool(getattr(args, "reuse", False))
    folder, plan = objdir / "port", []
    folder.mkdir(parents=True, exist_ok=True)
    for src in port_link_files():
        obj = folder / (port_object_stem(src) + ".o")
        include_flags, source = source_built(src, scratch)
        plan.append((src, obj, port_command(args, compile_cmd, src) + include_flags +
                     ["-c", "-o", from_root(obj), source], source))
    tools_state(), headers_state()                # read before the first compile, on one thread

    def result(job):
        src, obj, cmd, source = job
        # The command is kept as a list too: an argument may hold spaces, which the log's line cannot keep apart.
        # Its last four words are left out: -c, -o, the object and the source.
        res = {"file": src, "status": "built", "object": from_root(obj), "command": cmd[:-4]}
        return res if source == src else dict(res, built_from=source)

    def keep(job):
        src, obj, cmd, source = job
        if reuse and reusable(obj, [(cmd, "")], made_of(source), objdir) is not None:
            return dict(result(job), reused=True)
        return None

    def build(job):
        src, obj, cmd, source = job
        record, log, made = obj.with_suffix(".cmd"), obj.with_suffix(".log"), made_of(source)
        delete(record, obj)                       # an object of an earlier build never outlives a compile that fails
        p = run(cmd)
        log.write_text(" ".join(cmd) + "\n" + p.stderr)
        res = result(job)
        if p.returncode == 0:
            write_record(record, reuse_record(cmd, objdir, made=made), source)
            return res
        file, line, words = first_error(p.stderr)
        del res["object"], res["command"]
        return dict(res, status="failed", error=words, where="%s:%d" % (file, line) if file else "", log=from_root(log))

    return list(kept_or_built(plan, keep, build, getattr(args, "jobs", 0) or 1, compiles, lambda job: file_size(job[3])))


def scratch_lines(port_results):
    """One summary line per port file built from a different path, whether it compiles or fails."""
    return ["  %s %s %s in its place (%s)" % (r["file"], "built from" if r["status"] == "built" else
                                              "NOT built: its form does not compile:", r["built_from"], SOURCE_FLAG)
            for r in port_results if r.get("built_from")]


LEFT_OUT_COLUMNS = ("link", "file", "left out because", "fails the link", "where",
                    "the compiler's first error", "log")
# a row of port-left-out.tsv: FAILS is yes or no, and the others are as the columns say
LeftOut = collections.namedtuple("LeftOut", "link file why fails where error log", defaults=("", "", ""))
LEFT_OUT_TEST = "a test, by its name (*_test.*, *_test_*.*)"
LEFT_OUT_FOLDER = "outside the link's folders (port/<folder>/ only, not deeper)"
LEFT_OUT_COMPILE = "does not compile"
LEFT_OUT_HEADER = "reads a header of the game's that GCC does not take"
LEFT_OUT_LINKS = {"linux": "Linux", "windows": "Windows"}     # a row's link, as the summary writes it


def files_left_out_by_rule(used=(), root=None):
    """Return (file, reason) pairs for the files a link leaves out by rule: tests, and sources outside port/<folder>/.
    Skip files in used, which this link includes explicitly."""
    root = Path(root) if root is not None else ROOT
    inside = set(port_source_paths(root))
    rows = []
    for h in sorted(glob.glob(str(root / "port" / "**" / "*.c"), recursive=True) +
                    glob.glob(str(root / "port" / "**" / "*.cpp"), recursive=True)):
        rel = os.path.relpath(h, root)
        if rel in used:
            continue
        if is_port_test(rel):
            rows.append((rel, LEFT_OUT_TEST))
        elif rel not in inside:
            rows.append((rel, LEFT_OUT_FOLDER))
    return rows


def left_out_unbuilt(result, compiler):
    """Return the Linux report row for a failed compile.
    The failure counts against the link unless the selected game compiler is GCC and the first error
    with a location has a path that starts with include/."""
    where = result.get("where", "")
    theirs = compiler == "gcc" and where.startswith("include/")
    return LeftOut("linux", result["file"], LEFT_OUT_HEADER if theirs else LEFT_OUT_COMPILE, "no" if theirs else "yes", where,
                   result["error"], result.get("log", ""))


def left_out_failing(rows, link=None):
    """Of port-left-out.tsv's rows, the ones that fail a link (a file that does not compile), of one link or of every link."""
    return [r for r in rows if r.fails == "yes" and (link is None or r.link == link)]


def left_out_named(rows):
    """The failing rows (left_out_failing) in words: each file with the place and text of the compiler's first error."""
    return "; ".join("%s (%s%s)" % (r.file, r.where + ": " if r.where else "", (r.error or "?")[:200]) for r in rows)


def left_out_rules(rows, link):
    """A link's files left out by rule, counted by rule, in words."""
    rules = collections.Counter(r.why for r in rows if r.link == link and r.fails != "yes")
    return "; ".join("%d %s" % (n, why) for why, n in sorted(rules.items())) or "none"


def left_out_line(rows, link, allowed):
    """One summary line for a link's rows: the failures that count against the link, by name with the first error,
    and the files left out by rule, counted by rule (port-left-out.tsv names each)."""
    failing = left_out_failing(rows, link)
    by_rule = left_out_rules(rows, link)
    if not failing:
        return "port files left out of the %s link: none that fails it; by rule: %s (port-left-out.tsv)" % (
            LEFT_OUT_LINKS[link], by_rule)
    return "port files left out of the %s link: %d DO NOT COMPILE: %s; %s; by rule: %s (port-left-out.tsv)" % (
        LEFT_OUT_LINKS[link], len(failing), left_out_named(failing),
        "%s lets the link go on without them" % LEFT_OUT_FLAG if allowed else
        "the link FAILS (%s lets it go on without them)" % LEFT_OUT_FLAG, by_rule)


def write_left_out(path, rows):
    """port-left-out.tsv: every port file a link of this run leaves out, the failing ones first."""
    ordered = sorted(rows, key=lambda row: (row.fails != "yes", row.link, row.file))
    write_table(path, LEFT_OUT_COLUMNS, (
        [str(cell).replace("\t", " ").replace("\n", " ") for cell in row] for row in ordered))
