"""Test when the linker can reuse build results and start the previous executable while it links.
Start with check_command_key and check_made_of for the inputs that determine object reuse.
See check_symbols for symbol readers, check_source_index for saved source information
and check_kept_or_built for parallel compilation. Early start checks begin at check_start_key.
check_held_tag covers the lock on a tag's folder.
Some checks have no part in reuse: check_windows_wait for Windows process waits, check_short_lines for
output line limits, check_coff_names for the names in Windows objects, and check_declarations and
check_aggregate_declarations for what the source index finds in source files and headers."""

import argparse
import concurrent.futures
import contextlib
import io
import json
import os
import shutil
import signal
import subprocess
import threading
import time
import types

import source_tree

from .case import build_these, default_interrupt, failed, fresh, passed, read_test_symbols, rel, verdict
from .endings import press_ctrl_c


def unit_command(tag, *flags):
    """Return a compiler command for a source file generated in the tag's build folder.
    Both the source and the object are in that folder, as they are for the Windows program."""
    return ["clang++"] + list(flags) + ["-c", "-o", str(tag / "keep" / "x.obj"), str(tag / "keep" / "x.cpp")]


def check_command_key(link, out):
    """Check that command_key ignores the object's path and the tag's folder, but not another flag or source.
    A unit is a source file the link generates in the tag's folder (unit_command). Its path counts from that folder."""
    words = ["clang++", "-O0", "-c", "-o", "build/port/one/obj/x.o", "src/x.cpp"]
    one, two, key = out / "one", out / "two", link.command_key
    faults = []
    if key(words) != key(words[:4] + ["build/port/two/obj/x.o", "src/x.cpp"]):
        faults.append("the object's path counts: %s" % key(words))
    if key(words) in (key(["clang++", "-O2"] + words[2:]), key(words[:5] + ["src/y.cpp"])):
        faults.append("another flag, or another source, does not count")
    if key(unit_command(one), one) != key(unit_command(two), two):
        faults.append("a unit under another tag's folder does not count: %s" % key(unit_command(one), one))
    if key(unit_command(one), one) == key(unit_command(two), one):
        faults.append("a unit outside the tag's folder counts as one inside it")
    return verdict("command key", faults, "a command compares with the object's path left out and the tag's folder written from "
                   "the folder; another flag or source counts")


# a source file that includes a header, a source file and through it another (check_made_of)
MADE_OF = {"a.cpp": '#include "x.h"\n#include "b.cpp"\n', "b.cpp": '  #  include "c.inl"\n', "c.inl": "int c;\n", "x.h": "int x;\n",
           "include/y.h": '#include "../b.cpp"\n'}


def made_of_tree(folder):
    """Replace the folder and its contents with the made-up tree."""
    fresh(folder)
    (folder / "include").mkdir()
    for name, text in MADE_OF.items():
        (folder / name).write_text(text)
    return folder


def states_of(link, folder):
    """Returns digests of the test objects' build inputs so check_made_of can tell which inputs a change affects.
    a and b cover each source and its included sources. r covers only what b.cpp includes.
    h covers the headers under the test tree's include/. m covers a's sources, the tools and the repository's headers."""
    link.STATES.clear()
    return dict(a=link.source_state(folder / "a.cpp"), b=link.source_state(folder / "b.cpp"),
                r=link.source_state(folder / "b.cpp", own=False), h=link.headers_state(folder), m=link.made_of(folder / "a.cpp"))


def rewrite_preserving_times(file, data):
    """Replace a file's bytes and restore its access and modification times, leaving the change time new."""
    stat = file.stat()
    file.write_bytes(data)
    os.utime(file, ns=(stat.st_atime_ns, stat.st_mtime_ns))


def check_made_of(link, out):
    """Check how source files and headers contribute to an object's input digest.
    The check follows quoted .cpp and .inl includes and counts headers separately.
    Their texts count, never their times. Tool file times and compiler settings also count."""
    folder, faults = made_of_tree(out / "made-of"), []
    first = states_of(link, folder)
    for name, text, when, want in (("a.cpp", "int a;\n", None, "am"), ("b.cpp", '#include "c.inl" \n', None, "abhm"),
                                   ("c.inl", "int d;\n", None, "abhmr"), ("x.h", "int y;\n", None, ""),
                                   ("include/y.h", "int y;\n", None, "h"), ("a.cpp", None, 10 ** 9, "")):
        file = folder / name
        if text is not None:
            rewrite_preserving_times(file, text.encode())
        else:
            os.utime(file, ns=(file.stat().st_atime_ns, when))
        now = states_of(link, folder)
        file.write_text(MADE_OF[name])
        changed = "".join(letter for letter in sorted(first) if now[letter] != first[letter])
        if changed != want:
            faults.append("with another %s of %s the states %r change, expected %r" % (
                "time" if text is None else "text", name, changed, want))
    link.STATES.clear()
    if None in first.values() or link.source_state(folder / "gone.cpp") is not None or link.made_of(folder / "gone.cpp") is not None:
        faults.append("a file that is there has no state, or one that is not has one: %s" % first)
    shutil.rmtree(folder)
    return verdict("made of", faults, "an object is made of the texts, not the times, of its source, what that includes by name "
                   "and every header")


@contextlib.contextmanager
def without_cpath():
    """Remove CPATH for the check and restore its original value or absence even if the check fails."""
    before = os.environ.pop("CPATH", None)
    try:
        yield before
    finally:
        if before is None:
            os.environ.pop("CPATH", None)
        else:
            os.environ["CPATH"] = before


def check_compilers(link, out):
    """The compilers count in what an object is made of: their files, the libraries they load, and what they read of the
    environment."""
    folder, faults = made_of_tree(out / "compilers"), []
    tools, read = link.tool_files(), dict(link.READ)
    loads_llvm = "libLLVM" in " ".join(link.shared_libraries(os.path.realpath(shutil.which("clang"))))
    for part in ("clang", "libstdc++") + (("libLLVM",) if loads_llvm else ()):
        if not any(part in os.path.basename(file) for file in tools):
            faults.append("no %s among the compilers' files: %s" % (part, tools))
    try:
        with without_cpath():
            states = [states_of(link, folder)["m"]]
            link.READ[tools[0]] = [1, 2, 3]                          # another compiler's mark
            states.append(states_of(link, folder)["m"])
            link.READ.update(read)
            os.environ["CPATH"] = str(folder)
            states.append(states_of(link, folder)["m"])
    finally:
        link.READ.update(read)
        link.STATES.clear()
    if len(set(states)) != 3:
        faults.append("another compiler, or another CPATH, makes the same objects")
    shutil.rmtree(folder)
    return verdict("compilers", faults, "another compiler, and another CPATH, make other objects")


def check_changed_meanwhile(link, out):
    """Check which reuse records the linker deletes when a file changes during the link.
    A changed source invalidates the records of objects built from it.
    A changed header invalidates every record written during the link."""
    folder, faults = made_of_tree(out / "changed"), []
    (folder / "own.cpp").write_text("int own;\n")
    for changed, want in (("c.inl", ["b.cmd"]), ("x.h", ["b.cmd", "x.cmd"]), (None, [])):
        for seen in (link.READ, link.STATES, link.WRITTEN):
            seen.clear()
        link.text_state(folder / "x.h")
        link.write_record(folder / "b.cmd", "b", folder / "b.cpp")
        link.write_record(folder / "x.cmd", "x", folder / "own.cpp")
        if changed:
            # Only the file's change time gives this rewrite away.
            rewrite_preserving_times(folder / changed, MADE_OF[changed].encode())
        said = [os.path.basename(file) for file in link.changed_meanwhile()]
        gone = [name for name in ("b.cmd", "x.cmd") if not (folder / name).exists()]
        if gone != want or said != ([changed] if changed else []):
            faults.append("%s changed while the link ran: said %s, the records gone %s" % (changed, said, gone))
    for seen in (link.READ, link.STATES, link.WRITTEN):
        seen.clear()
    shutil.rmtree(folder)
    return verdict("changed", faults, "a file changed while the link ran takes its objects' records with it")


def check_leftovers(link, out):
    """Check that the linker deletes build files for sources that have left the tree.
    It keeps the other build files and leaves subfolders alone.
    Also check how it reports sources that appear only in the current tree or only in the previous link."""
    folder, faults = fresh(out / "leftovers"), []
    kept = ["a.o", "a.log", "a.cmd", "a.try0.o", "a_b.o", "port__link__a.o"]
    gone = ["b.o", "b.cmd", "b.cpp", "a-5b16cace.o.tmp", "port__link__b.o"]
    for name in kept + gone + ["port/b.o"]:
        (folder / name).parent.mkdir(exist_ok=True)
        (folder / name).write_text("")
    link.delete_leftovers(folder, {"a", "a_b", "port__link__a"})
    left = sorted(str(path.relative_to(folder)) for path in folder.rglob("*") if path.is_file())
    if left != sorted(kept + ["port/b.o"]):
        faults.append("left there: %s" % left)
    link.delete_leftovers(folder / "none", set())                 # a folder no link has made yet
    (folder / "objects.rsp").write_text("\n".join("x/" + name for name in ("obj/a.o", "copies/00002_b.o", "copies/00003_work-call.o",
                                                                            "copies/00004_port__link__a.o")) + "\n")
    for game, port, want in ((["src/a.cpp", "src/b.cpp"], ["port/link/a.c"], ""),
                             (["src/a.cpp", "src/c.cpp"], ["port/link/a.c", "port/link/d.c"],
                              "not in the tree any more: b; not in that link: c, port/link/d"),
                             (["src/a.cpp"] + ["src/b%s.cpp" % n for n in ("", 1, 2, 3, 4, 5, 6)], ["port/link/a.c"],
                              "not in that link: b1, b2, b3, b4 and 2 more")):
        with link.replaced(source_tree=types.SimpleNamespace(sources=lambda: game, is_source=source_tree.is_source),
                           port_link_files=lambda root=None: port):
            said = link.other_files(folder)
        if said != want:
            faults.append("a list held to %s: %r, expected %r" % (game + port, said, want))
    shutil.rmtree(folder)
    return verdict("leftovers", faults, "what an earlier link left for a file that is gone is deleted, and a list of other files than "
                   "the tree's is known")


def check_records(link, out):
    """The record beside an object built under one tag and copied to another: the object is kept for the same command, unit
    and texts, and for nothing else."""
    folder = fresh(out / "records")
    one, two, faults = folder / "one", folder / "two", []
    for tag in (one, two):
        (tag / "keep").mkdir(parents=True)
    obj, copy = one / "keep" / "x.obj", two / "keep" / "x.obj"
    obj.write_bytes(b"object")
    obj.with_suffix(".cmd").write_text(link.reuse_record(unit_command(one), one, "the kind", "digest", "texts"))
    for file in (obj, obj.with_suffix(".cmd")):
        shutil.copy2(file, copy.with_name(file.name))
    same, optimized = (unit_command(two), "digest"), (unit_command(two, "-O2"), "digest")
    for what, commands, made, kept in (("the same", [same], "texts", True), ("made of other texts", [same], "other texts", False),
                                       ("made of a file that cannot be read", [same], None, False),
                                       ("of another unit", [(unit_command(two), "other")], "texts", False),
                                       ("built by another command", [optimized], "texts", False),
                                       ("built by the second of two commands", [optimized, same], "texts", True)):
        got = link.reusable(copy, commands, made, two)
        if (got is not None) != kept or kept and got.get("kind") != "the kind":
            faults.append("an object %s: %s" % (what, "kept (%s)" % got if got else "not kept"))
    copy.with_suffix(".cmd").unlink()
    if link.reusable(copy, [same], "texts", two) is not None:
        faults.append("an object with no record is kept")
    shutil.rmtree(folder)
    return verdict("records", faults, "an object copied from another tag's folder is kept for the same command, unit and texts, "
                   "from either of two commands, and refused with one of them another or its record gone")


def check_port_objects(link, out):
    """Check when --reuse keeps the objects of the port's own files.
    Two files are built, kept by a second build, and built again once the source, the command or the object's record
    changes. A file that no longer compiles leaves no object."""
    folder, names = fresh(out / "port-objects"), ["port/library/blocks.c", "port/library/checksum.c"]
    form, own = folder / "blocks_form.c", folder / "own"

    def write_form(answer):
        """Write the file built in the place of blocks.c. Its function returns answer.
        It gets the same old date each time, as a file put back from a copy has, so its date never tells of a change."""
        form.write_text("int port_test_reuse_form(void) { return %s; }\n" % answer)
        os.utime(form, (10 ** 9, 10 ** 9))

    faults = []

    def expect_build(what, want, where=own, reuse=True, **more):
        """Build both files and compare their statuses in source order, blocks first and checksum second."""
        link.STATES.clear()
        rows = build_these(link, names, where, scratch_sources={names[0]: rel(form)}, jobs=2, reuse=reuse, **more)
        got = tuple("kept" if r.get("reused") else r["status"] for r in rows)
        if got != want:
            faults.append("built and kept: %s, expected %s (%s)" % (got, want, what))

    write_form(1)
    expect_build("first build", ("built", "built"))
    expect_build("unchanged files", ("kept", "kept"))
    expect_build("without --reuse", ("built", "built"), reuse=False)
    copied = shutil.copytree(own, folder / "copied")
    expect_build("copied build folder", ("kept", "kept"), where=copied)
    expect_build("added definition", ("built", "built"), define=["PORT_TEST_REUSE=1"])
    expect_build("original command restored", ("built", "built"))
    (own / "port" / "port__library__checksum.cmd").unlink()
    expect_build("checksum record removed", ("kept", "built"))
    write_form(2)
    expect_build("blocks source changed", ("built", "kept"))
    write_form("no_such_name")
    expect_build("blocks source no longer compiles", ("failed", "kept"))
    if (own / "port" / "port__library__blocks.o").exists():
        faults.append("a file that no longer compiles left its last object")
    shutil.rmtree(folder)
    return verdict("port objects", faults, "the port's own objects are kept by the same rule, and one whose file no longer "
                   "compiles is deleted")


def check_windows_wait(link, out):
    """Check that windows_wait returns the program's exit status and the time of Ctrl+C if it occurs.
    A host program stands in for Wine. The test sends Ctrl+C to both the program and the waiting process,
    as a terminal does. The program exits on that signal. windows_wait must let it exit on its own."""
    faults = []

    def wait(*command):
        return link.windows_wait(list(command), str(out), dict(os.environ), subprocess.DEVNULL, subprocess.DEVNULL, None)
    plain = wait("sh", "-c", "exit 3")
    if plain != (3, None):
        faults.append("a program's exit 3 reads %s" % (plain,))
    with default_interrupt():
        timer = threading.Timer(1.0, press_ctrl_c, [link])
        timer.start()
        try:
            status, seconds = wait("sleep", "30")
        except KeyboardInterrupt:
            status, seconds = "the interrupt went past windows_wait", None
        finally:
            timer.cancel()
    if status != -signal.SIGINT or seconds is None or not 0.5 <= seconds <= 6:
        faults.append("at Ctrl+C: %s after %s s (expected -%d near 1 s)" % (status, seconds, signal.SIGINT))
    return verdict("windows wait", faults, "a program's own status; at Ctrl+C its own end, status %s, %.1f s "
                                           "in" % (status, seconds or 0))


REFUSED_FILES = {
    "wrong.cpp": "int port_test_wrong(void) { return port_test_no_such_name; }\n",
    "header.cpp": '#include "port_test_no_such_header.h"\nint port_test_header(void) { return 1; }\n',
    "right.cpp": "int port_test_right_one(void) { return 1; }\nint port_test_number = 5;\n"}


class RefusedLink:
    """Links of REFUSED_FILES, of which the compiler refuses two: build gives game_compile's rows and the files it tried."""

    def __init__(self, link, compile_cmd, folder):
        self.link, self.command, self.folder = link, list(compile_cmd), folder
        (folder / "obj").mkdir()
        for name, text in REFUSED_FILES.items():
            (folder / name).write_text(text)

    def build(self, reuse=True, extra=(), header="headers"):
        self.link.STATES.clear()
        ran, real, names = [], self.link.run, [rel(self.folder / name) for name in REFUSED_FILES]

        def counted(cmd, **kw):
            ran.append(cmd[-1])
            return real(cmd, **kw)
        try:
            with self.link.replaced(run=counted, headers_state=lambda root=None: header):
                keep, one = self.link.game_compile(self.folder / "obj", self.command + ["-fsyntax-only"],
                                                   self.command + list(extra), reuse)
                rows = list(self.link.kept_or_built(names, keep, one, 2))
        finally:
            self.link.STATES.clear()
        return rows, [name for name in REFUSED_FILES if any(file.endswith(name) for file in ran)]


def check_refused(link, compile_cmd, out):
    """game_compile: a file refused for its source is not tried again with --reuse until its source, a header, the compiler
    or the command changes. One that lacks a header always is."""
    folder, every, faults = fresh(out / "refused"), list(REFUSED_FILES), []
    made = RefusedLink(link, compile_cmd, folder)
    first, tried = made.build()
    if [r["status"] for r in first] != ["probe", "probe", "built"] or tried != every:
        faults.append("the first link: %s, tried %s" % ([r["status"] for r in first], tried))
    again, tried = made.build()
    if tried != ["header.cpp"] or [r["status"] for r in again] != ["probe", "probe", "built"] or \
            again[0].get("log") != first[0].get("log") or "port_test_no_such_name" not in again[0].get("log", "") or \
            not again[0].get("reused") or again[1].get("reused"):
        faults.append("a relink tried %s (expected header.cpp alone): %s" % (tried, again))
    for what, options in (("without --reuse", {"reuse": False}), ("with another flag", {"extra": ["-DPORT_TEST_REFUSED=1"]}),
                          ("with the first command", {}), ("with another header", {"header": "other headers"}),
                          ("with the first headers", {})):
        tried = made.build(**options)[1]
        if tried != every:
            faults.append("%s: tried %s, expected %s" % (what, tried, every))
    (folder / "wrong.cpp").write_text("int port_test_wrong(void) { return 0; }\n")
    os.utime(folder / "wrong.cpp", (10 ** 9, 10 ** 9))      # an old date: its text counts
    rows, tried = made.build()
    if tried != ["wrong.cpp", "header.cpp"] or rows[0]["status"] != "built":
        faults.append("once its source is mended: tried %s, %s" % (tried, rows[0]))
    shutil.rmtree(folder)
    return verdict("refused", faults, "a file the compiler refuses is not tried again until its source, a header or the command "
                   "changes, its errors the first try's; one that lacks a header always is")


def check_refused_for_source(link):
    """Check when refused_for_source returns true so the linker can reuse a source error.
    Both the object compile and the syntax check must exit with status 1 and identify a location in an existing file.
    A missing header, a killed compiler, an internal compiler error or a lack of memory rules out reuse."""
    faults, place = [], "%s:1:5: error: port_test\n" % rel(__file__)
    for code, log, want in ((1, place, True), (4, place, False), (-signal.SIGKILL, place, False), (1, "no place\n", False),
                            (1, "gone.cpp:1:5: error: port_test\n", False),
                            (1, place + "g++: fatal error: Killed signal terminated program cc1plus\n", False),
                            (1, place + "cc1plus: out of memory allocating 64 bytes\n", False),
                            (1, place + "/usr/bin/clang++-18: error: unable to execute command: Killed\n", False),
                            (1, place + "x.cpp:9:1: internal compiler error: Segmentation fault\n", False),
                            (1, place + "x.cpp:2:10: fatal error: a.h: No such file or directory\n", False)):
        # Try each result in turn for the object compile and the syntax check. Both must blame the source.
        for codes, logs in (((code, 1), (log, place)), ((1, code), (place, log))):
            if link.refused_for_source(codes, logs) != want:
                faults.append("(%s, %r) is not %s" % (codes, logs, want))
    if link.refused_before("cmd\n" + place + link.PROBE_LINE + "cmd\n" + place) is not None:
        faults.append("a log with no word that the source was refused is taken as the answer")
    return verdict("refused for its source", faults, "a compiler that was killed, found no room, failed itself or lacked a header "
                   "has not answered")


# an object with symbols of several kinds read_symbols tells apart
SYMBOLS_SOURCE = r"""
extern "C" {
int port_test_common[3];
int port_test_data = 5;
static int port_test_static_data = 6;
static int port_test_static_bss;
extern const int port_test_constant;
const int port_test_constant = 7;
extern int port_test_missing(int);
extern int port_test_missing_weak(int) __attribute__((weak));
int port_test_weak_variable __attribute__((weak)) = 3;
int port_test_weak(int a) __attribute__((weak));
int port_test_weak(int a) { return a; }
static int __attribute__((noinline)) port_test_local(int a)
{ return a + port_test_static_data++ + port_test_static_bss++; }
int port_test_function(int a) { return port_test_local(a) + port_test_missing(a) + (port_test_missing_weak ? 1 : 0); }
__thread int port_test_thread = 1;
int port_test_in_section __attribute__((section(".port_test_rows"), used)) = 9;
}
template <int N> struct s_port_test { static int value; int __attribute__((noinline)) get() { return value + N; } };
template <int N> int s_port_test<N>::value = N;
int port_test_use(void) { s_port_test<4> t; return t.get(); }
"""


# The Linux compilers produce ELF objects. The Windows target produces COFF objects.
SYMBOL_BUILDS = [compiler + options for compiler in (["gcc", "-m32"], ["clang", "--target=i686-linux-gnu"])
                 for options in (["-O0"], ["-O2", "-ffunction-sections", "-g"])]
COFF_BUILD = ["clang", "--target=i686-pc-windows-msvc"]


def symbol_objects(link, folder, builds):
    """Compile SYMBOLS_SOURCE with each command and return the object paths in command order."""
    source = folder / "kinds.cpp"
    source.write_text(SYMBOLS_SOURCE)
    objects = [folder / ("kinds%d.o" % i) for i in range(len(builds))]
    for command, obj in zip(builds, objects):
        p = link.run(command + ["-c", "-o", rel(obj), rel(source)])
        if p.returncode:
            raise SystemExit("symbols: %s does not build the test object: %s" % (command[0], p.stderr[-300:]))
    return objects


def check_symbols(link, out):
    """read_symbols' own reader (elf_symbols) gives the names, types and sizes that nm and readelf give (tool_symbols), for an
    object of each compiler with several kinds of symbols. It leaves a COFF object to them, and does not read
    one that is cut off."""
    folder, faults, letters, count = fresh(out / "symbols"), [], set(), 0
    *objects, coff = symbol_objects(link, folder, SYMBOL_BUILDS + [COFF_BUILD])
    for command, obj in zip(SYMBOL_BUILDS, objects):
        own, tools = link.elf_symbols(obj.read_bytes()), link.tool_symbols(obj)
        if own != tools:
            faults.append("%s: %s" % (" ".join(command), "left to the tools" if own is None else
                                      [pair for pair in zip(own, tools) if pair[0] != pair[1]][:3] or "another count"))
        count += len(tools)
        letters.update(kind for _, kind, _ in tools)
    if not set("UwWVTtDdbB") <= letters:
        faults.append("the kinds in the test objects: %s" % "".join(sorted(letters)))
    coff_symbols = link.read_symbols(coff)
    if link.elf_symbols(coff.read_bytes()) is not None or not coff_symbols or coff_symbols != link.tool_symbols(coff):
        faults.append("a COFF object: not left to the tools")
    whole = objects[0].read_bytes()
    if any(link.elf_symbols(whole[:n]) is not None for n in (0, 20, 60, len(whole) // 2, len(whole) - 30)):
        faults.append("a cut-off object was read")
    return verdict("symbols", faults, "%d symbols of %d test objects (types %s) read as nm and readelf read them; a COFF object "
                   "left to the tools" % (count, len(objects), "".join(sorted(letters))))


def check_many_symbols(link, out):
    """symbols_of: many objects read at once, each one's own symbols in their order.
    An object is read again if its path, size and modification time have no matching cache entry."""
    folder, faults = fresh(out / "many-symbols"), []
    gcc, optimized, clang, coff = symbol_objects(link, folder, SYMBOL_BUILDS[:3] + [COFF_BUILD])
    many = [gcc, coff, clang]
    want = [link.tool_symbols(obj) for obj in many]
    link.symbols_of(many, 2)[0].clear()                  # a caller's list is its own
    if link.symbols_of(many, 2) != want or link.symbols_of(many[::-1], 1) != want[::-1]:
        faults.append("not each object's own symbols in their order")
    again = folder / "again.o"
    shutil.copyfile(optimized, again)
    before = link.symbols_of([again], 1)[0]
    shutil.copyfile(gcc, again)
    if link.symbols_of([again], 1)[0] != want[0] or before == want[0]:
        faults.append("an object written again was not read again")
    return verdict("many symbols", faults, "each object's own, in their order; one written again is read again")


def check_kept_copies(link, out):
    """Checks when --reuse keeps a renamed copy of an object.
    A change to the object's modification time or the symbol mapping forces a new copy.
    The copy is deleted when the object leaves the link."""
    folder, faults = fresh(out / "kept-copies"), []
    objects = symbol_objects(link, folder, [SYMBOL_BUILDS[0], SYMBOL_BUILDS[2]])
    keys = [rel(obj) for obj in objects]
    tables = read_test_symbols(link, keys)

    def renamed(objs, new):
        """(the copies, when each was made)"""
        got = link.rename_objects(objs, keys[:len(objs)], tables, {"port_test_function": new}, folder / "renamed", 1, reuse=True)[0]
        return got, [file.stat().st_mtime_ns for file in got]
    first = renamed(objects, "port_test_renamed")
    if renamed(objects, "port_test_renamed") != first or any(obj == copy for obj, copy in zip(objects, first[0])):
        faults.append("made again with nothing changed")
    os.utime(objects[0], (time.time() + 5, time.time() + 5))
    later, other = renamed(objects, "port_test_renamed"), renamed(objects, "port_test_other")
    if later[1][0] == first[1][0] or later[1][1] != first[1][1]:
        faults.append("another object: its copy was kept, or the other one's was not")
    if set(other[1]) & set(later[1]) or "port_test_other" not in [name for name, _, _ in link.read_symbols(other[0][1])]:
        faults.append("another name: a copy was kept")
    renamed(objects[:1], "port_test_renamed")
    if [file.name for file in (folder / "renamed").iterdir() if file.name.startswith("00001")]:
        faults.append("the copy of an object no longer linked was left")
    return verdict("kept copies", faults, "a renamed copy is kept while its object and its names are the same, and goes with its "
                   "object")


INDEX_TREE = {
    "src/one.cpp": '#include "../include/shared.h"\n#include "two.h"\n// @retail 0x00012345\n'
                   'int function_12345(int a)\n{\n    return a + g_1000;\n}\n'
                   '#if GAME_BUILD\nint g_1000 = 3;\n#else\nint g_1000;\n#endif\nstatic char *names[4];\n',
    "src/two.cpp": '#include "shared.h"\nshort g_2000[8];\n// @retail 0x20\nvoid s_shape::clear() { size = 0; }\n'
                   'static int unmarked(void) { return 1; }\n__declspec(noinline)\n/* @retail 0x40 */\n'
                   'int marked(void) { return 2; }\n',
    "src/two.h": "#define PORT_TEST_EMPTY\nextern short g_2000[];\ntypedef struct s_pair { int a, b; } pair_t;\n",
    "include/shared.h": '#include "deeper.h"\nstruct s_shape { int size; void clear(); };\nextern int g_1000;\n',
    "include/deeper.h": "typedef int (*handler_t)(int, char *);\ninline int twice(int a) { return a * 2; }\n",
    "port/platform/layer.h": "typedef unsigned long port_word;\nint port_call(port_word a);\n",
}

INDEX_FIELDS = ("defs", "decls", "var_decls", "declared_port", "retail", "cond_ranges")


def format_index_field(index, field):
    """Keep dictionary entries in insertion order and sort unordered values for comparison."""
    value = getattr(index, field)
    return repr(list(value.items()) if isinstance(value, dict) else sorted(value))


class IndexTree:
    """The made-up tree (INDEX_TREE) with a record of its text (SourceIndex.scan). faults: what the checks of it found."""

    def __init__(self, link, folder):
        self.link, self.folder, self.record, self.faults = link, folder, folder / "record.json", []
        for name, text in INDEX_TREE.items():
            (folder / name).parent.mkdir(parents=True, exist_ok=True)
            (folder / name).write_text(text)

    def expect(self, good, words):
        if not good:
            self.faults.append(words)

    def compare(self, what, kept):
        """Compare a scan with reuse against a fresh scan, including the order of names in the reports.
        kept is the expected number of files read from the record. Return the scan with reuse."""
        plain, again = self.link.SourceIndex().scan(), self.link.SourceIndex().scan(self.record, True)
        wrong = [field for field in INDEX_FIELDS if format_index_field(plain, field) != format_index_field(again, field)]
        sources = [name for name in INDEX_TREE if (self.folder / name).exists()]
        if any(plain.transitive_includes(s) != again.transitive_includes(s) for s in sources):
            wrong.append("the included files")
        self.expect(not wrong, "%s: the index differs in %s" % (what, ", ".join(wrong)))
        self.expect(again.kept_files == kept, "%s: %d files taken from the record, expected %d" % (what, again.kept_files, kept))
        return again


@contextlib.contextmanager
def index_tree(link, out, name):
    """An IndexTree that stands for the repository, deleted at the end."""
    folder = fresh(out / name)
    with link.replaced(ROOT=folder):
        yield IndexTree(link, folder)
    shutil.rmtree(folder)


def check_source_index(link, out):
    """Check that rebuilding the source index from a saved record gives the same results as a fresh scan.
    Only files whose text is unchanged can reuse their entries.
    Outside headers, the scanner takes the nearest unused address mark before each function it recognizes.
    It discards earlier marks and keeps the first address for each qualified name."""
    with index_tree(link, out, "source-index") as tree:
        first = link.SourceIndex().scan(tree.record)
        tree.expect(not first.kept_files and tree.record.exists(), "a first scan: %d files from a record, record written: %s" % (
            first.kept_files, tree.record.exists()))
        index = tree.compare("nothing changed", len(INDEX_TREE))
        want = {"src/one.cpp": ["include/deeper.h", "include/shared.h", "src/two.h"],
                "src/two.cpp": ["include/deeper.h", "include/shared.h"], "include/deeper.h": []}
        got = dict((source, sorted(index.transitive_includes(source))) for source in want)
        tree.expect(got == want, "the included files: %s" % got)
        tree.expect(index.retail == {"function_12345": "00012345", "s_shape::clear": "20", "marked": "40"} and
                    index.branch_at("src/one.cpp", 9) == 1 and index.defs.get("s_shape::clear") and
                    index.declared_port.get("port_call") == "port/platform/layer.h:2",
                    "the made-up tree's own facts are not in the index (addresses %s)" % dict(index.retail))
        tree.expect(not link.SourceIndex().scan(tree.record, False).kept_files, "a link without --reuse took files from the "
                                                                                "record")
        # A stand-in comes after the game's sources, whatever their names. A header beside it is not read.
        nested = tree.folder / "src/stubs"
        nested.mkdir()
        extra = nested / "other.cpp"
        extra.write_text("int g_2000;")
        (nested / "other.h").write_text("int ignored;")
        scan = link.SourceIndex().scan()
        tree.expect([d.file for d in scan.defs["g_2000"]] == ["src/two.cpp", "src/stubs/other.cpp"] and
                    "ignored" not in scan.defs, "source order or header coverage changed")
        extra.unlink()
        # a file changed though its time says otherwise: the text decides
        two = tree.folder / "src/two.cpp"
        rewrite_preserving_times(two, INDEX_TREE["src/two.cpp"].replace("g_2000", "g_3000").encode())
        index = tree.compare("a changed file", len(INDEX_TREE) - 1)
        tree.expect(index.defs.get("g_3000") and not index.defs.get("g_2000"), "a changed file: its old names stayed")
        (tree.folder / "src/new.cpp").write_text("int g_4000;\n")
        (tree.folder / "src/one.cpp").unlink()
        index = tree.compare("a new file and a deleted one", len(INDEX_TREE) - 1)
        tree.expect(index.defs.get("g_4000") and not index.defs.get("function_12345"),
                    "a deleted file's names stayed, or a new one's are missing")
    return verdict("source index", tree.faults, "the index from the record is the text's, name for name in the same order (%d "
                   "files; one changed under its old time, one new, one deleted)" % len(INDEX_TREE))


def check_source_record(link, out):
    """Check that the source index replaces invalid records and recognizes a successful background scan.
    A record with a different source_index.py hash, a truncated record or a record with the wrong structure
    must be rebuilt. A separate process that scans alongside the compilers must write the same record.
    A failed process does not count as a completed scan."""
    with index_tree(link, out, "source-record") as tree:
        record, index = tree.record, link.SourceIndex
        index().scan(record)
        whole = record.read_text()
        # (the record's first value is the digest of source_index.py)
        others = whole.replace('"source_index.py": "', '"source_index.py": "0', 1)
        for what, text in (("another source_index.py's record", others), ("a cut-off record", whole[:len(whole) // 2]),
                           ("a record of another shape", "[]")):
            record.write_text(text)
            tree.compare(what, 0)
            tree.expect(record.read_text() == whole, "%s was not written again" % what)
        record.write_text(others)
        counted = [index.record_matches_scanner(record)]
        record.unlink()
        counted.append(index.record_matches_scanner(record))
        counted.append(index.beside_done(index.scan_beside(record)))
        counted.append(index.record_matches_scanner(record))
        tree.expect([bool(c) for c in counted] == [False, False, True, True] and record.read_text() == whole,
                    "a process of its own: the record counts %s, and is%s the same" % (counted, "" if record.read_text() == whole else " not"))
        tree.compare("read in a process of its own", len(INDEX_TREE))
        pid = os.fork()
        if pid == 0:
            os._exit(1)
        tree.expect(not index.beside_done(pid), "a reader that failed counts as done")
    return verdict("source record", tree.faults, "a record with a different source_index.py hash, of another shape or cut off "
                   "is read past and written again; a process of its own leaves the same one")


class Counted:
    """A stand-in for a compile: what was begun, in its order, and how many ran at once at most."""

    def __init__(self):
        self.begun, self.now, self.most, self.guard = [], 0, 0, threading.Lock()

    def __call__(self, n):
        with self.guard:
            self.begun.append(n)
            self.now += 1
            self.most = max(self.most, self.now)
        time.sleep(0.01)
        with self.guard:
            self.now -= 1
        return n


def check_kept_or_built(link):
    """Check how kept_or_built divides work among threads and orders the results.
    The calling thread checks for reuse one file at a time. Worker threads compile the remaining files.
    With size estimates, the linker submits the largest files first. Results come back in input order.
    Two pools share the link's limit on simultaneous compilations. A stopped link starts no more work."""
    here, asked, made, faults = threading.get_ident(), [], [], []

    def keep(n):
        asked.append((n, threading.get_ident()))
        return "kept %d" % n if n % 3 else None

    def build(n):
        made.append((n, threading.get_ident()))
        time.sleep(0.02 if n == 0 else 0)            # the first one done last
        return "built %d" % n
    nothing, itself = lambda n: None, lambda n: n
    got = list(link.kept_or_built(iter(range(10)), keep, build, 4))
    if got != ["kept %d" % n if n % 3 else "built %d" % n for n in range(10)] or asked != [(n, here) for n in range(10)] or \
            sorted(n for n, _ in made) != [0, 3, 6, 9] or here in [thread for _, thread in made]:
        faults.append("%s; asked %s; built %s" % (got, asked, made))
    sized = Counted()
    got = list(link.kept_or_built([3, 1, 4, 5, 9], nothing, sized, 1, None, itself))
    if got != [3, 1, 4, 5, 9] or sized.begun != [9, 5, 4, 3, 1] or sized.most != 1:
        faults.append("with sizes: %s, begun %s, %d at once" % (got, sized.begun, sized.most))
    sized, compiles = Counted(), link.Compiles(2)
    with concurrent.futures.ThreadPoolExecutor(1) as other:
        beside = other.submit(lambda: list(link.kept_or_built(range(100, 110), nothing, sized, 2, compiles)))
        got = list(link.kept_or_built(range(10), nothing, sized, 2, compiles)) + beside.result()
    # The second pool's jobs start at 100. Check that it gets at least four of the first twelve starts.
    if got != list(range(10)) + list(range(100, 110)) or sized.most != 2 or \
            sum(1 for n in sized.begun[:12] if n >= 100) < 4:
        faults.append("two pools with room for 2: %s, %d at once, begun %s" % (got, sized.most, sized.begun))
    sized = Counted()
    try:
        with link.Compiles(1) as compiles:
            for _ in link.kept_or_built(range(50), nothing, sized, 1, compiles):
                raise KeyboardInterrupt
    except KeyboardInterrupt:
        pass
    # Allow the first result and up to two more starts while the caller cancels queued work.
    max_starts = 3
    if len(sized.begun) > max_starts or not compiles.stopped:
        faults.append("a stopped link went on to %d compiles" % len(sized.begun))
    return verdict("kept or built", faults, "asked on one thread, built on others, in the order given; the largest first; two "
                   "pools never over their shared room; a stopped link begins no more")


def check_short_lines(link):
    """--short: a line is cut where it is too long, and only there."""
    got = [link.said("a" * n, 10) for n in (9, 10, 11)] + [link.said("a" * 500, None)]
    return verdict("short lines", [] if got == ["a" * 9, "a" * 10, "a" * 6 + " ...", "a" * 500] else ["%s" % got],
                   "a line past the limit ends in three points, and no other is touched")


def check_coff_names(link, out):
    """The names of COFF objects are the same read many at a time and one at a time, in a folder with a colon in its name too."""
    nm, folder = link.find_tool("llvm-nm"), fresh(out / "coff: objects")
    if not nm:
        return passed("coff names: skipped (no llvm-nm)")
    objects = {}
    for i in range(3):
        file, obj = folder / ("o%d.c" % i), folder / ("o%d.obj" % i)
        file.write_text("extern int port_test_far%d(int);\nint port_test_near%d = 1;\n"
                        "int port_test_call%d(void) { return port_test_far%d(port_test_near%d); }\n" % ((i,) * 5))
        p = link.run(COFF_BUILD + ["-c", "-o", str(obj), str(file)])
        if p.returncode:
            return passed("coff names: skipped (no Windows target in clang)")
        objects[obj] = {"_port_test_near%d" % i, "_port_test_call%d" % i}, {"_port_test_far%d" % i}
    many = link.coff_symbols_of(nm, list(objects))
    ours = dict((obj, (set(n for n in defined if "port_test" in n), asked)) for obj, (defined, asked) in many.items())
    right = ours == objects and all(link.coff_symbols_of(nm, [obj])[obj] == many[obj] for obj in objects) and \
        sorted(link.coff_undefined(nm, list(objects))) == sorted((obj, name) for obj, (_, asked) in many.items() for name in asked)
    shutil.rmtree(folder)
    return verdict("coff names", [] if right else ["%s" % many], "%d objects' names read by one nm as by one each" % len(objects))


EARLY_SOURCE = """/* link_test early: writes two lines, exits with 7 if ../quick exists, else waits for SIGTERM and exits with 5 */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
static volatile sig_atomic_t told;
static void on_signal(int s) { told = s; }
int main(int argc, char **argv)
{
    signal(SIGTERM, on_signal);
    fprintf(stderr, "port link: game data: a made-up line\\n");
    fprintf(stderr, "root %s\\n", getenv("HALO2_PORT_ROOT"));
    if (access("../quick", F_OK) == 0)
        return 7;
    while (!told)
        usleep(10000);
    fprintf(stderr, "told %d\\n", (int)told);
    return 5;
}
"""


KEY_FILES = ("src/a.cpp", "include/a.h", "port/link.py", "port/link/a.c", "port/link/known.tsv", "port/compat/new",
             "port/link/README.md", "port/play/a.txt")


def check_start_key(link, out):
    """Check which build inputs change the key for starting the previous executable early.
    The same inputs give the same key. Adding or removing a build input changes it.
    Changes to source files, headers, scripts and lists count even when size and modification time stay the same.
    Build options, the compiler command and CPATH also count.
    In these tests, start_key returns None without --reuse or --run, or with sampling or a pad script."""
    tree, faults = fresh(out / "start-key"), []
    for name in KEY_FILES:
        (tree / name).parent.mkdir(parents=True, exist_ok=True)
        (tree / name).write_text(name)
    defaults = dict(tag="link", jobs=8, compiler="gcc", game_opt=None, reuse=False, run=None, port_root=None, sample=None,
                    pad_script=None, relink=False)
    player = dict(defaults, tag="t", compiler="clang", reuse=True, run=30.0)
    key = lambda command=("cc", "-O1"), **more: link.start_key(dict(player, **more), defaults, list(command), tree)

    def expect(good, words):
        if not good:
            faults.append(words)
    first = key()
    expect(first and key(jobs=0, run=5.0, port_root="x", tag="u", relink=True, inner=[]) == first, "another key for the same "
                                                                                                   "program")
    expect([key(sample=2.0), key(pad_script="x"), key(reuse=False), key(run=None)] == [None] * 4, "a key for a start that is no "
                                                                                                  "player's")
    expect(first not in (key(game_opt="2"), key(compiler="gcc"), key(command=("cc", "-O2"))), "the same key for another option "
                                                                                              "or command")
    for name in KEY_FILES:
        file = tree / name
        before = key()
        rewrite_preserving_times(file, name.swapcase().encode())
        expect((key() != before) == (not name.endswith((".md", ".txt"))), "%s changed: the key is %s" % (
            name, "another" if key() != before else "the same"))
    first = key()
    with without_cpath() as before:
        expect(before is not None or key() == first, "the key changes by itself")
        os.environ["CPATH"] = "port_test"
        expect(key() != first, "the same key with another CPATH")
    (tree / "src" / "b.cpp").write_text("b")
    more = key()
    (tree / "src" / "b.cpp").unlink()
    expect(key() == first, "another key once an added file is gone")
    (tree / "include" / "a.h").rename(tree / "a.h")
    expect(first not in (more, key()), "the same key with a file more or less")
    shutil.rmtree(tree)
    return verdict("start key", faults, "the same for the same files, options and command, and another once one of them is "
                                        "another")


class EarlyStarts:
    """A tag's folder with a made-up program in it and the record a link leaves for the next start (START_RECORD)."""

    def __init__(self, link, folder):
        self.link, self.tag, self.image = link, folder, folder / "image-run.elf"
        (folder / "early.c").write_text(EARLY_SOURCE)
        p = link.run(["clang", "--target=i686-linux-gnu", "-O1", "-o", rel(self.image), rel(folder / "early.c")])
        if p.returncode:
            raise SystemExit("the early program does not build: %s" % p.stderr[-400:])
        (folder / "image.elf").write_text("")
        link.STATES.clear()
        link.write_start_record(folder, "k", self.image, link_note="", host_note="", run_note="", debug_note="")
        self.record = json.loads((folder / link.START_RECORD).read_text())

    def start(self, record=None, key="k"):
        """(the EarlyRun of a start that finds this record, or None; what link.py said)"""
        record = self.record if record is None else record
        (self.tag / self.link.START_RECORD).write_text(record if isinstance(record, str) else json.dumps(record))
        with contextlib.redirect_stdout(io.StringIO()) as said:
            early = self.link.run_from_record(argparse.Namespace(port_root=None), self.tag, key)
        return early, said.getvalue()

    def run(self, seconds, wait, press=False):
        """A Run that takes up a program started wait seconds earlier, with a Ctrl+C before it or without; its took: the seconds
        since the program's own start."""
        early, _ = self.start()
        time.sleep(wait)
        if press:
            os.kill(os.getpid(), signal.SIGINT)
        with contextlib.redirect_stdout(io.StringIO()):
            run = self.link.Run(self.image, self.tag / "run", seconds, notes=early.notes, early=early).go()
        run.took = time.monotonic() - early.t0
        early.notes.close()
        return run

    def end(self):
        """End all early runs and delete this tag's folder."""
        for early in self.link.EARLY:
            early.end()
        del self.link.EARLY[:]
        shutil.rmtree(self.tag)


def check_start_record(link, out):
    """The record a link leaves, and the starts that take it: the program starts from its record and from no other."""
    starts, faults = EarlyStarts(link, fresh(out / "start-record")), []
    record, tag, image = starts.record, starts.tag, starts.image
    if record["key"] != "k" or record["image"] != link.file_mark(image) or [p for p, _ in record["outside"]] != link.tool_files() or \
            (tag / (link.START_RECORD + ".part")).exists():
        faults.append("the record written: %s" % str(record)[:300])
    tool, mark = record["outside"][0]
    refused = (("another key", record, "l"), ("no key", record, None), ("another image", dict(record, image=[1, 2]), "k"),
               ("a broken record", "{", "k"), ("a record of another kind", "[]", "k"),
               ("an updated compiler", dict(record, outside=[[tool, [mark[0], 1, 2]]]), "k"),
               ("a compiler that is gone", dict(record, outside=[[str(tag / "no-tool"), None]]), "k"),
               ("no word on the compilers", dict(record, outside=[]), "k"))
    faults += ["started with " + what for what, kept, key in refused if starts.start(kept, key)[0] is not None]
    rewrite_preserving_times(image, image.read_bytes())
    if starts.start()[0] is not None:
        faults.append("started another program than the record's")
    if link.EARLY:
        faults.append("%d programs left from starts refused" % len(link.EARLY))
    record["image"] = link.file_mark(image)
    early, said = starts.start()
    if early is None or "nothing has changed" not in said:
        faults.append("the image did not start (%r)" % said)
    else:
        early.notes.close()
    starts.end()
    return verdict("start record", faults, "a program starts from its record, and not with any of %d others or as another "
                                           "file" % len(refused))


def check_early_run(link, out):
    """Check how Run takes over a program that starts before the wait begins.
    Run collects earlier output and measures the time limit from the program's start.
    Setting the system clock back or forward leaves the time limit unchanged.
    Run handles an earlier Ctrl+C and preserves the program's exit status if it exits first.
    The test also checks that cleanup stops a program left running."""
    starts, faults = EarlyStarts(link, fresh(out / "early-run")), []
    wrote = "port link: game data: a made-up line\nroot %s\ntold 15\n" % (starts.tag / "run" / "root").resolve()
    tell = lambda run: "status %s, %s, %.1f s, %r" % (run.status, run.ended, run.took, run.err)

    def expect(what, run, good):
        if not good:
            faults.append("%s: %s" % (what, tell(run)))
    run = starts.run(2.0, 1.2)
    expect("the time limit", run, run.status is None and run.ended.get("status") == 5 and run.err == wrote and 1.9 < run.took < 3.5)
    # a shell's background program ignores Ctrl+C from its start, and so would this one
    with default_interrupt():
        run = starts.run(30.0, 0.5, press=True)
    expect("Ctrl+C before the wait", run, run.ended.get("status") == 5 and 0.3 < run.ended.get("interrupted", 0) < 2 and
           run.err == wrote and run.took <= 5)
    (starts.tag / "quick").write_text("")
    run = starts.run(30.0, 0.5)
    (starts.tag / "quick").unlink()
    expect("a program that ended first", run, run.status == 7 and not run.ended and "root " in run.err)
    real, begun = time.time, time.monotonic()
    try:
        time.time = lambda: real() + (-7200 if time.monotonic() - begun < 0.8 else 7200)
        run = starts.run(2.0, 0.2)
    finally:
        time.time = real
    expect("the time limit with the clock set back and ahead", run, run.ended.get("status") == 5 and 1.9 < run.took < 3.5)
    early, _ = starts.start()
    time.sleep(0.3)
    early.end()
    early.notes.close()
    if early.proc.poll() != 5:
        faults.append("a program left behind: %s" % early.proc.poll())
    starts.end()
    return verdict("early run", faults, "the lines from before the wait are all read, the time limit counts from the program's "
                   "start and by no clock that is set, a Ctrl+C from before the wait ends it, its own end is kept, and one left "
                   "behind is ended")


def check_held_tag(link, out):
    """A tag's folder is held for one link.py and the game it started: another is refused until both have ended."""
    starts = EarlyStarts(link, fresh(out / "held-tag"))
    held, second = link.hold_tag(starts.tag), link.hold_tag(starts.tag)
    link.HELD[:] = [held]
    early, _ = starts.start()
    os.close(held)
    link.HELD[:] = []
    third = link.hold_tag(starts.tag)
    early.end()
    early.notes.close()
    fourth = link.hold_tag(starts.tag)
    right = held is not None and held >= 0 and second is None and third is None and fourth is not None
    if fourth is not None and fourth >= 0:
        os.close(fourth)
    starts.end()
    return verdict("held tag", [] if right else ["held %s, by a second %s, with the game still going %s, after it %s" % (
        held, second, third, fourth)], "one link.py at a time in a tag's folder, and none beside the game it started")


def check_declarations(link):
    """Check source and header precedence, including declarations with several names and an initializer."""
    index = link.SourceIndex()
    src, header = "src/test.cpp", "include/test.h"
    index.scan_file(header, "extern int local, shared;\nextern const int constant = 1;")
    index.scan_file(src, '#include "test.h"\nextern int local;\nint local, *pointer;\nextern int only;')
    index._there, index._game_files = {"src/test.h": False}, {"test.h": header}
    for name, defines, wanted in (("local", True, (src, 3)), ("local", False, (src, 2)),
                                  ("only", True, (src, 4)), ("shared", False, (header, 1)),
                                  ("unknown", True, (src, 0))):
        got = index.visible_decl(name, src, defines)
        if got != wanted:
            return failed("declarations: %s gave %s, expected %s" % (name, got, wanted))
    index.scan_file(src, "typedef int grid[2][3]; static grid left[4], right[5];")
    if index.decls["grid"] != [(src, 1, "typedef")] or [index.defs[n][0].type_or_qualified_name for n in ("left", "right")] != [
            "static grid left[4]", "static grid right[5]"]:
        return failed("declarations: array typedef or variables")
    if index.defs["constant"] != [link.Def(header, 2, "variable", "header", "const int constant")] or \
            index.var_decls["pointer"] != [(src, 3, "int *pointer")]:
        return failed("declarations: wrong linkage or type for constant or pointer")
    return passed("declarations: definitions, local and included declarations, types and linkage")


def check_aggregate_declarations(link):
    """The index keeps the variables declared after a type body, with their pointer marks and array bounds and without the values
    they begin with."""
    index = link.SourceIndex()
    src = "src/types.cpp"
    index.scan_file(src, """struct Forward;
struct Empty {};
struct Pair { int x, y; } first = {1, 2}, *second, array[3];
union { int word; } value;""")
    expected = {"first": "struct Pair {} first", "second": "struct Pair {} *second",
                "array": "struct Pair {} array[3]", "value": "union {} value"}
    got = {name: rows[0].type_or_qualified_name for name, rows in index.defs.items()}
    if got != expected or index.decls["Forward"] != [(src, 1, "type")] or index.decls["Empty"] != [(src, 2, "type")]:
        return failed("aggregate declarations: %s, %s" % (got, index.decls))
    index.scan_file(src, "typedef struct Node NodeAlias;\ntypedef union { int word; } Value;")
    if index.decls["Node"] != [(src, 1, "type")] or index.decls["NodeAlias"] != [(src, 1, "typedef")] or \
            index.decls["Value"] != [(src, 2, "typedef")]:
        return failed("aggregate declarations: named and anonymous types in typedefs: %s" % index.decls)
    return passed("aggregate declarations: forward declarations, types alone and several names after a body")


def check_source_branches(link):
    """Check branch reversal and declaration order after a saved file joins an index."""
    header = "port/platform/test.h"
    text = """#if !GAME_BUILD
static int shared;
#else
extern int shared;
#endif
#if 0
#if GAME_BUILD
inline void omitted() {}
#endif
#else
static_type *pointer;
#endif
namespace example {
    extern "C" {
        static void local() { if (true) { int hidden; } }
        int visible;
    }
}
#if GAME_BUILD
int game_only;
#elif OTHER
int alternative;
#else
int fallback;
#endif
"""
    one, index = link.SourceIndex(), link.SourceIndex()
    one.scan_file(header, text)
    index.add_facts(header, json.loads(json.dumps(one.facts(header))))
    index.scan_file("port/compat/test.h", "extern int shared;")
    if [index.branch_at(header, line) for line in (2, 4, 8, 11)] != [0, 1, "never", None]:
        return failed("source branches: %s" % index.cond_ranges)
    for name, branch in (("game_only", 1), ("alternative", None), ("fallback", None)):
        if index.branch_at(header, index.defs[name][0].line) != branch:
            return failed("source branches: %s in an #elif chain: %s" % (name, index.cond_ranges))
    if index.declared_port["shared"] != header + ":2" or index.decls["shared"] != [
            (header, 2, "variable"), (header, 4, "variable"), ("port/compat/test.h", 1, "variable")]:
        return failed("source branches: first declaration or declaration order changed")
    if "hidden" in index.decls or "visible" not in index.defs:
        return failed("source branches: nested braces changed which declarations are visible")
    if [index.defs[name][0].linkage for name in ("shared", "omitted", "pointer", "local")] != [
            "internal", "weak", "header", "internal"]:
        return failed("source branches: wrong linkage for a variable or function")
    return passed("source branches: build conditions, qualifiers and repeated port declarations")
