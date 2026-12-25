"""--reuse: what an earlier link left, and when it may be kept."""

import argparse
import concurrent.futures
import json
import os
import shutil
import signal
import subprocess
import threading
import time

from .case import ROOT, build_these, failed, fresh, passed, rel
from .endings import press_ctrl_c


def check_reuse(link, out):
    """--reuse: command_key, source_state and its like, and reusable on files made here, and windows_wait at Ctrl+C with a
    plain host program in place of Wine."""
    rdir = fresh(out / "reuse")
    fails = []
    # the object's path left out; a flag kept
    a = ["clang++", "-O0", "-c", "-o", "build/port/one/obj/x.o", "src/x.cpp"]
    b = a[:4] + ["build/port/two/obj/x.o", "src/x.cpp"]
    if link.command_key(a) != link.command_key(b):
        fails.append("the object's path counts: %s" % link.command_key(a))
    if link.command_key(a) == link.command_key(["clang++", "-O2"] + a[2:]):
        fails.append("a changed flag does not count")
    if link.command_key(a) == link.command_key(a[:5] + ["src/y.cpp"]):
        fails.append("another source does not count")
    # a generated unit under the tag's folder (the Windows keep units)
    one, two = rdir / "one", rdir / "two"

    def unit_cmd(tag):
        return ["clang++", "-c", "-o", str(tag / "keep" / "x.obj"), str(tag / "keep" / "x.cpp")]
    if link.command_key(unit_cmd(one), one) != link.command_key(unit_cmd(two), two):
        fails.append("a unit under another tag's folder does not count: %s" % link.command_key(unit_cmd(one), one))
    if link.command_key(unit_cmd(one), one) == link.command_key(unit_cmd(two), one):
        fails.append("a unit outside the tag's folder counts as one inside it")
    # source_state: a .cpp and a .inl included by name are followed, a header is not; the texts count, never the times
    files = {"a.cpp": '#include "x.h"\n#include "b.cpp"\n', "b.cpp": '  #  include "c.inl"\n',
             "c.inl": "int c;\n", "x.h": "int x;\n"}
    for name, text in files.items():
        (rdir / name).write_text(text)
    (rdir / "include").mkdir()
    (rdir / "include" / "y.h").write_text('#include "../b.cpp"\n')

    def states():
        link.STATES.clear()
        return dict(a=link.source_state(rdir / "a.cpp"), b=link.source_state(rdir / "b.cpp"),
                    rest=link.source_state(rdir / "b.cpp", own=False), headers=link.headers_state(rdir),
                    made=link.made_of(rdir / "a.cpp"))
    first = states()

    def moved(name, text=None, when=None):
        """the states that are others once the file holds text, or has another time; then as it was"""
        f = rdir / name
        s = f.stat()
        if text is not None:
            f.write_text(text)
        os.utime(f, ns=(s.st_atime_ns, s.st_mtime_ns if when is None else when))
        now = states()
        f.write_text(files.get(name, '#include "../b.cpp"\n'))
        return "".join(k[0] for k in sorted(first) if now[k] != first[k])
    got = [moved("a.cpp", "int a;\n"), moved("b.cpp", '#include "c.inl" \n'), moved("c.inl", "int d;\n"),
           moved("x.h", "int y;\n"), moved("include/y.h", "int y;\n"), moved("a.cpp", None, 10 ** 9)]
    if got != ["am", "abhm", "abhmr", "", "h", ""] or None in first.values():
        fails.append("the states that follow a changed text (a.cpp, b.cpp, c.inl, a header a source names, a header of the "
                     "tree, a time alone): %s" % got)
    link.STATES.clear()
    if link.source_state(rdir / "gone.cpp") is not None or link.made_of(rdir / "gone.cpp") is not None:
        fails.append("a file that is not there has a state")
    # the compilers: their own files, what they load, the host's libraries, and what they read of the environment
    tools, before = link.tool_files(), dict(link.READ)
    if not any("clang" in os.path.basename(f) for f in tools) or not any("libstdc++" in f for f in tools) or \
            not any(os.path.basename(f).startswith("libLLVM") for f in tools) and link.shared_libraries(
                os.path.realpath(shutil.which("clang")))[:1] and "libLLVM" in " ".join(
                    link.shared_libraries(os.path.realpath(shutil.which("clang")))):
        fails.append("the compilers' files: %s" % tools)
    had = os.environ.pop("CPATH", None)
    try:
        one_state = states()["made"]
        link.READ[tools[0]] = [1, 2, 3]
        other = states()["made"]
        link.READ.update(before)
        os.environ["CPATH"] = str(rdir)
        third = states()["made"]
    finally:
        os.environ.pop("CPATH", None)
        if had is not None:
            os.environ["CPATH"] = had
    if len(set((one_state, other, third))) != 3:
        fails.append("another compiler, or another CPATH, makes the same objects")
    # a file changed while the link runs: the records of the objects made of it go, a header's change takes all
    for changed, want in (("c.inl", ["b.cmd"]), ("x.h", ["b.cmd", "x.cmd"]), (None, [])):
        link.READ.clear(), link.STATES.clear(), link.WRITTEN.clear()
        (rdir / "own.cpp").write_text("int own;\n")
        link.text_state(rdir / "x.h")
        link.write_record(rdir / "b.cmd", "b", rdir / "b.cpp")
        link.write_record(rdir / "x.cmd", "x", rdir / "own.cpp")
        if changed:
            s = (rdir / changed).stat()
            (rdir / changed).write_text((rdir / changed).read_text())
            os.utime(rdir / changed, ns=(s.st_atime_ns, s.st_mtime_ns))
        said = link.changed_meanwhile()
        gone = [n for n in ("b.cmd", "x.cmd") if not (rdir / n).exists()]
        if gone != want or [os.path.basename(f) for f in said] != ([changed] if changed else []):
            fails.append("%s changed while the link ran: said %s, the records gone %s" % (changed, said, gone))
    link.READ.clear(), link.STATES.clear(), link.WRITTEN.clear()
    # a Windows object's record, built under one tag and copied to another
    obj = one / "keep" / "x.obj"
    obj.parent.mkdir(parents=True)
    obj.write_bytes(b"object")
    obj.with_suffix(".cmd").write_text(link.reuse_record(unit_cmd(one), one, "the kind", "digest", "texts"))
    (two / "keep").mkdir(parents=True)
    for f in (obj, obj.with_suffix(".cmd")):
        shutil.copy2(f, two / "keep" / f.name)
    copy = two / "keep" / "x.obj"
    kept = link.reusable(copy, [(unit_cmd(two), "digest")], "texts", two)
    if not kept or kept.get("kind") != "the kind":
        fails.append("reusable: a copied object with its record is not kept (%s)" % kept)
    for made in ("other texts", None):
        if link.reusable(copy, [(unit_cmd(two), "digest")], made, two) is not None:
            fails.append("reusable: an object made of %s is kept" % (made or "a file that cannot be read"))
    if link.reusable(copy, [(unit_cmd(two), "other")], "texts", two) is not None:
        fails.append("reusable: an object whose unit's text changed is kept")
    if link.reusable(copy, [(["clang++", "-O2"] + unit_cmd(two)[1:], "digest")], "texts", two) is not None:
        fails.append("reusable: an object built by another command is kept")
    if link.reusable(copy, [(["clang++", "-O2"] + unit_cmd(two)[1:], "digest"), (unit_cmd(two), "digest")],
                     "texts", two) is None:
        fails.append("reusable: the second of two commands (the stand-in headers' retry) is not taken")
    copy.with_suffix(".cmd").unlink()
    if link.reusable(copy, [(unit_cmd(two), "digest")], "texts", two) is not None:
        fails.append("reusable: an object with no record is kept")
    json.loads(obj.with_suffix(".cmd").read_text())
    # the Windows run's wait: a plain program, its own status; at Ctrl+C (which the program gets too) its status, never
    # stopped from here the port's own objects: two of the tree's files built, kept by a second build, and built again once
    # one's form or the command changed, its object's record is gone or it no longer compiles
    form = rdir / "blocks_form.c"
    names = ["port/library/blocks.c", "port/link/pad.c"]
    form.write_text("int port_test_reuse_form(void) { return 1; }\n")

    def port_build(folder, **more):
        link.STATES.clear()
        rows = build_these(link, names, rdir / folder, **dict(dict(
            scratch_sources={names[0]: os.path.relpath(form, ROOT)}, jobs=2, reuse=True), **more))
        return [r["file"] for r in rows] == names and [
            "kept" if r.get("reused") else r["status"] for r in rows]
    got = [port_build("own"), port_build("own"), port_build("own", reuse=False)]
    shutil.copytree(rdir / "own", rdir / "copied")
    got += [port_build("copied"), port_build("own", define=["PORT_TEST_REUSE=1"]), port_build("own")]
    (rdir / "own" / "port" / "port__link__pad.cmd").unlink()
    got.append(port_build("own"))
    # the same size and an old date, as a file put back from a copy has
    form.write_text("int port_test_reuse_form(void) { return 2; }\n")
    os.utime(form, (10 ** 9, 10 ** 9))
    got.append(port_build("own"))
    form.write_text("int port_test_reuse_form(void) { return no_such_name; }\n")
    os.utime(form, (10 ** 9, 10 ** 9))
    got.append(port_build("own"))
    want = [["built", "built"], ["kept", "kept"], ["built", "built"], ["kept", "kept"], ["built", "built"],
            ["built", "built"], ["kept", "built"], ["built", "kept"], ["failed", "kept"]]
    if got != want or (rdir / "own" / "port" / "port__library__blocks.o").exists():
        fails.append("the port's own objects: %s, expected %s; after a compile that failed its object %s" % (
            got, want, "is still there" if (rdir / "own" / "port" / "port__library__blocks.o").exists() else "went"))
    said = ""
    env = dict(os.environ)
    plain = link.windows_wait(["sh", "-c", "exit 3"], str(rdir), env, subprocess.DEVNULL, subprocess.DEVNULL,
                              None)
    timer = threading.Timer(1.0, press_ctrl_c, [link])
    before = signal.signal(signal.SIGINT, signal.default_int_handler)
    timer.start()
    try:
        stopped = link.windows_wait(["sleep", "30"], str(rdir), env, subprocess.DEVNULL, subprocess.DEVNULL,
                                    None)
    except KeyboardInterrupt:
        stopped = ("the interrupt went past windows_wait", None)
    finally:
        timer.cancel()
        signal.signal(signal.SIGINT, before if before is not None else signal.SIG_DFL)
    if plain != (3, None):
        fails.append("windows_wait: a program's exit 3 reads %s" % (plain,))
    if stopped[0] != -signal.SIGINT or stopped[1] is None or not 0.5 <= stopped[1] <= 6:
        fails.append("windows_wait at Ctrl+C: %s (expected the program's end by the interrupt, -%d, near "
                     "1 s)" % (stopped, signal.SIGINT))
    else:
        said = "; the Windows run's wait at Ctrl+C: the program's own end (status %d), %.1f s in" % stopped
    shutil.rmtree(rdir)
    if fails:
        return failed("reuse: " + "; ".join(fails))
    return passed("reuse: a command compares with the object's path left out and the tag's folder written from the "
          "folder (an object copied from another tag counts; a changed flag or source does not); what an object is made "
          "of goes by the texts, not the times: its source, a .cpp and a .inl included by name, every header, the "
          "compilers and what they read of the environment; a file changed while the link ran takes its objects' "
          "records with it; a Windows object's record is kept for the "
          "same command and text, from either of two commands, and refused when the object is made of other texts, "
          "its unit's text changed or the record is gone; the port's own objects kept by the same rule, "
          "one whose file no longer compiles deleted%s" % said)


def check_refused(link, compile_cmd, out):
    """game_compile: a file its compiler refuses is not tried again with --reuse until its source, a header or the command
    changes, unless the failure was not the source's."""
    rdir = out / "refused"
    if rdir.exists():
        shutil.rmtree(rdir)
    (rdir / "obj").mkdir(parents=True)
    bad = []
    files = {"wrong.cpp": "int port_test_wrong(void) { return port_test_no_such_name; }\n",
             "header.cpp": '#include "port_test_no_such_header.h"\nint port_test_header(void) { return 1; }\n',
             "right.cpp": "int port_test_right_one(void) { return 1; }\nint port_test_number = 5;\n"}
    for name, text in files.items():
        (rdir / name).write_text(text)
    names = [os.path.relpath(rdir / n, ROOT) for n in files]
    syntax = [c for c in compile_cmd] + ["-fsyntax-only"]
    ran = []
    real = link.run

    def counted(cmd, **kw):
        ran.append(cmd[-1])
        return real(cmd, **kw)

    def build(reuse=True, extra=(), header="headers"):
        link.STATES.clear()
        del ran[:]
        with link.replaced(run=counted, headers_state=lambda root=None: header):
            keep, one = link.game_compile(rdir / "obj", syntax, list(compile_cmd) + list(extra), reuse)
            rows = list(link.kept_or_built(names, keep, one, 2))
        return rows, [n for n in files if any(r.endswith(n) for r in ran)]
    try:
        first, tried = build()
        if [r["status"] for r in first] != ["probe", "probe", "built"] or tried != list(files):
            bad.append("the first link: %s, tried %s" % ([r["status"] for r in first], tried))
        again, tried = build()
        if tried != ["header.cpp"] or [r["status"] for r in again] != ["probe", "probe", "built"] or \
                again[0].get("log") != first[0].get("log") or "port_test_no_such_name" not in again[0].get("log", "") or \
                not again[0].get("reused") or again[1].get("reused"):
            bad.append("a relink tried %s (expected header.cpp alone): %s" % (tried, again))
        for what, kw, want in (("without --reuse", {"reuse": False}, list(files)),
                               ("with another flag", {"extra": ["-DPORT_TEST_REFUSED=1"]}, list(files)),
                               ("with the first command", {}, list(files)),
                               ("with another header", {"header": "other headers"}, list(files)),
                               ("with the first headers", {}, list(files))):
            rows, tried = build(**kw)
            if tried != want:
                bad.append("%s: tried %s, expected %s" % (what, tried, want))
        (rdir / "wrong.cpp").write_text("int port_test_wrong(void) { return 0; }\n")
        os.utime(rdir / "wrong.cpp", (10 ** 9, 10 ** 9))      # an old date: its text counts
        rows, tried = build()
        if tried != ["wrong.cpp", "header.cpp"] or rows[0]["status"] != "built":
            bad.append("once its source is mended: tried %s, %s" % (tried, rows[0]))
    finally:
        link.STATES.clear()
    # what is not the source's: never taken as the answer
    place = "%s:1:5: error: port_test\n" % names[0]
    for code, log, want in ((1, place, True), (4, place, False), (-9, place, False), (1, "no place\n", False),
                            (1, "gone.cpp:1:5: error: port_test\n", False),
                            (1, place + "g++: fatal error: Killed signal terminated program cc1plus\n", False),
                            (1, place + "cc1plus: out of memory allocating 64 bytes\n", False),
                            (1, place + "/usr/bin/clang++-18: error: unable to execute command: Killed\n", False),
                            (1, place + "x.cpp:9:1: internal compiler error: Segmentation fault\n", False),
                            (1, place + "x.cpp:2:10: fatal error: a.h: No such file or directory\n", False)):
        for codes, logs in (((code, 1), (log, place)), ((1, code), (place, log))):
            if link.refused_for_source(codes, logs) != want:
                bad.append("refused_for_source(%s, %r) is not %s" % (codes, logs, want))
    if link.refused_before("cmd\n" + place + link.PROBE_LINE + "cmd\n" + place) is not None:
        bad.append("a log with no word that the source was refused is taken as the answer")
    shutil.rmtree(rdir)
    if bad:
        return failed("refused: " + "; ".join(bad))
    return passed("refused: a file the compiler refuses is not tried again until its source, a header or the command "
                  "changes, its errors the first try's; one that lacks a header, or whose compiler was killed, found no room "
                  "or failed itself, always is")


# an object with a symbol of each kind read_symbols tells apart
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


def check_symbols(link, out):
    """read_symbols' own reader: elf_symbols gives the names,
    types and sizes nm and readelf give (tool_symbols) for an object of
    each compiler with a symbol of every kind a link tells apart, at -O0
    and -O2, with a section a function; what it does not read (a COFF
    object, a cut-off file) it leaves to the tools. And a renamed copy --reuse keeps is made again when its object
    or its names change, and deleted with its object."""
    d = fresh(out / "symbols")
    rel = lambda f: os.path.relpath(f, ROOT)
    (d / "kinds.cpp").write_text(SYMBOLS_SOURCE)
    fails, count, letters = [], 0, set()
    builds = [(cc, opts) for cc in (["gcc", "-m32"], ["clang", "--target=i686-linux-gnu"])
              for opts in (["-O0"], ["-O2", "-ffunction-sections", "-g"])]
    for i, (cc, opts) in enumerate(builds):
        obj = d / ("kinds%d.o" % i)
        p = link.run(cc + opts + ["-c", "-o", rel(obj), rel(d / "kinds.cpp")])
        if p.returncode != 0:
            fails.append("%s: the test object does not build: %s" % (cc[0], p.stderr[-200:]))
            continue
        own, tools = link.elf_symbols(obj.read_bytes()), link.tool_symbols(obj)
        if own != tools:
            fails.append("%s %s: %s" % (cc[0], opts[0], "left to the tools" if own is None else
                                        [(a, b) for a, b in zip(own, tools) if a != b][:3] or "another count"))
        count += len(tools)
        letters.update(t for n, t, size in tools)
    if not set("UwWVTtDdbB") <= letters:
        fails.append("the kinds in the test objects: %s" % "".join(sorted(letters)))
    left = [("a COFF object", ["clang", "--target=i686-pc-windows-msvc"], "kinds.cpp")]
    for what, cc, src in left:
        obj = d / "left.o"
        p = link.run(cc + ["-c", "-o", rel(obj), rel(d / src)])
        if p.returncode != 0 or link.elf_symbols(obj.read_bytes()) is not None or \
                link.read_symbols(obj) != link.tool_symbols(obj) or not link.read_symbols(obj):
            fails.append("%s: not left to the tools" % what)
    # many objects at once: each one's own symbols in their order, one written again since read again
    many = [d / "kinds0.o", d / "left.o", d / "kinds2.o"]
    want = [link.tool_symbols(o) for o in many]
    got = link.symbols_of(many, 2)
    got[0].clear()                                       # a caller's list is its own
    if link.symbols_of(many, 2) != want or link.symbols_of(many[::-1], 1) != want[::-1]:
        fails.append("symbols_of: not each object's own symbols in their order")
    shutil.copyfile(d / "kinds1.o", d / "again.o")
    before = link.symbols_of([d / "again.o"], 1)[0]
    shutil.copyfile(d / "kinds0.o", d / "again.o")
    if link.symbols_of([d / "again.o"], 1)[0] != want[0] or before == want[0]:
        fails.append("symbols_of: an object written again was not read again")
    whole = (d / "kinds0.o").read_bytes()
    if any(link.elf_symbols(whole[:n]) not in (None,) for n in (0, 20, 60, len(whole) // 2, len(whole) - 30)):
        fails.append("a cut-off object was read")
    # the renamed copies kept by --reuse
    objs = [d / "kinds0.o", d / "kinds2.o"]
    keys = [rel(o) for o in objs]
    tables = dict((k, link.read_symbols(o)) for k, o in zip(keys, objs))

    def renamed(objs, names):
        got = link.rename_objects(objs, keys[:len(objs)], tables, names, d / "renamed", 1, reuse=True)[0]
        return got, [f.stat().st_mtime_ns for f in got]
    names = {"port_test_function": "port_test_renamed"}
    first, second = renamed(objs, names), renamed(objs, names)
    if first != second or any(o == g for o, g in zip(objs, first[0])):
        fails.append("the renamed copies were made again with nothing changed")
    os.utime(objs[0], (time.time() + 5, time.time() + 5))
    third = renamed(objs, names)
    fourth = renamed(objs, {"port_test_function": "port_test_other"})
    if third[1][0] == first[1][0] or third[1][1] != first[1][1] or set(fourth[1]) & set(third[1]) or \
            "port_test_other" not in [n for n, t, size in link.read_symbols(fourth[0][1])]:
        fails.append("a renamed copy was kept though its object or its names changed, or made again though not")
    renamed(objs[:1], names)
    if [f.name for f in (d / "renamed").iterdir() if f.name.startswith("00001")]:
        fails.append("the copy of an object no longer linked was left")
    if fails:
        return failed("symbols: " + "; ".join(fails)[:900])
    return passed("symbols: %d symbols of %d test objects (types %s) read as nm and readelf read them; a COFF object left "
                  "to the tools; many read at once, one written again read again; a renamed copy kept while its object and "
                  "names are the same"
                  % (count, len(builds), "".join(sorted(letters))))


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


def check_sources(link, out):
    """What a relink reads of the source text: SourceIndex.scan from its record, kept_or_built and coff_symbols_of, on files
    made here."""
    d = out / "sources"
    shutil.rmtree(d, ignore_errors=True)
    for name, text in INDEX_TREE.items():
        (d / name).parent.mkdir(parents=True, exist_ok=True)
        (d / name).write_text(text)
    fails, record = [], d / "record.json"

    def fields(index):
        # the names' order too: the lists are written in it
        return [repr(list(v.items()) if isinstance(v, dict) else sorted(v))
                for v in (getattr(index, f) for f in INDEX_FIELDS)]

    def compare(what, kept):
        """An index from the record against one from the text alone."""
        plain, again = link.SourceIndex().scan(), link.SourceIndex().scan(record, True)
        wrong = [f for f, a, b in zip(INDEX_FIELDS, fields(plain), fields(again)) if a != b]
        srcs = [n for n in INDEX_TREE if (d / n).exists()]
        if wrong or [sorted(plain.includes_of(s)) for s in srcs] != [sorted(again.includes_of(s)) for s in srcs]:
            fails.append("%s: the index differs in %s" % (what, ", ".join(wrong) or "the included files"))
        if again.kept_files != kept:
            fails.append("%s: %d files taken from the record, expected %d" % (what, again.kept_files, kept))
        return again
    with link.replaced(ROOT=d):
        first = link.SourceIndex().scan(record)
        if first.kept_files or not record.exists():
            fails.append("a first scan: %d files from a record, record written: %s" % (first.kept_files,
                                                                                   record.exists()))
        index = compare("nothing changed", len(INDEX_TREE))
        want = {"src/one.cpp": ["include/deeper.h", "include/shared.h", "src/two.h"],
                "src/two.cpp": ["include/deeper.h", "include/shared.h"], "include/deeper.h": []}
        got = dict((s, sorted(index.includes_of(s))) for s in want)
        if got != want:
            fails.append("the included files: %s" % got)
        # each mark is the next definition's alone
        marks = {"function_12345": "00012345", "s_shape::clear": "20", "marked": "40"}
        if index.retail != marks or index.branch_at("src/one.cpp", 9) != 1 or \
                not index.defs.get("s_shape::clear") or \
                index.declared_port.get("port_call") != "port/platform/layer.h:2":
            fails.append("the made-up tree's own facts are not in the index (addresses %s)" % dict(index.retail))
        if link.SourceIndex().scan(record, False).kept_files:
            fails.append("a link without --reuse took files from the record")
        # a file changed though its time says otherwise: the text decides
        st = (d / "src/two.cpp").stat()
        (d / "src/two.cpp").write_text(INDEX_TREE["src/two.cpp"].replace("g_2000", "g_3000"))
        os.utime(d / "src/two.cpp", ns=(st.st_atime_ns, st.st_mtime_ns))
        index = compare("a changed file", len(INDEX_TREE) - 1)
        if not index.defs.get("g_3000") or index.defs.get("g_2000"):
            fails.append("a changed file: its old names stayed")
        (d / "src/new.cpp").write_text("int g_4000;\n")
        (d / "src/one.cpp").unlink()
        index = compare("a new file and a deleted one", len(INDEX_TREE) - 1)
        if index.defs.get("function_12345") or not index.defs.get("g_4000"):
            fails.append("a deleted file's names stayed, or a new one's are missing")
        whole = record.read_text()
        for what, text in (("another link.py's record", whole.replace('"link.py": "', '"link.py": "0', 1)),
                           ("a cut-off record", whole[:len(whole) // 2]), ("a record of another shape", "[]")):
            record.write_text(text)
            compare(what, 0)
            if record.read_text() != whole:
                fails.append("%s was not written again" % what)
        # read in a process of its own, beside a first link's compilers
        record.write_text(whole.replace('"link.py": "', '"link.py": "0', 1))
        others = link.SourceIndex.record_counts(record)
        record.unlink()
        if others or link.SourceIndex.record_counts(record) or \
                not link.SourceIndex.beside_done(link.SourceIndex.scan_beside(record)) or \
                not link.SourceIndex.record_counts(record) or record.read_text() != whole:
            fails.append("the record of a process of its own is not the same, or counts when it must not")
        compare("read in a process of its own", len(INDEX_TREE))
    # the order, and who does what: the questions here, one after another
    here, asked, made = threading.get_ident(), [], []

    def keep(n):
        asked.append((n, threading.get_ident()))
        return "kept %d" % n if n % 3 else None

    def build(n):
        made.append((n, threading.get_ident()))
        time.sleep(0.02 if n == 0 else 0)            # the first one done last
        return "built %d" % n
    got = list(link.kept_or_built(iter(range(10)), keep, build, 4))
    if got != ["kept %d" % n if n % 3 else "built %d" % n for n in range(10)] or \
            asked != [(n, here) for n in range(10)] or sorted(n for n, t in made) != [0, 3, 6, 9] or \
            any(t == here for n, t in made):
        fails.append("kept_or_built: %s; asked %s; built %s" % (got, asked, made))
    # the longest first; two pools that share one link's room; none begun once the link is stopped
    begun, now, most, guard = [], [0], [0], threading.Lock()

    def sized(n):
        with guard:
            begun.append(n)
            now[0] += 1
            most[0] = max(most[0], now[0])
        time.sleep(0.01)
        with guard:
            now[0] -= 1
        return n
    got = list(link.kept_or_built([3, 1, 4, 5, 9], lambda n: None, sized, 1, None, lambda n: n))
    if got != [3, 1, 4, 5, 9] or begun != [9, 5, 4, 3, 1] or most != [1]:
        fails.append("kept_or_built with sizes: %s, begun %s, %d at once" % (got, begun, most[0]))
    del begun[:]
    most[0], compiles = 0, link.Compiles(2)
    with concurrent.futures.ThreadPoolExecutor(1) as other:
        beside = other.submit(lambda: list(link.kept_or_built(range(100, 110), lambda n: None, sized, 2, compiles)))
        got = list(link.kept_or_built(range(10), lambda n: None, sized, 2, compiles)) + beside.result()
    if got != list(range(10)) + list(range(100, 110)) or most != [2]:
        fails.append("two pools with room for 2: %s, %d at once" % (got, most[0]))
    if sum(1 for n in begun[:12] if n >= 100) < 4:
        fails.append("the second pool waits for the end of the first: %s" % begun)
    del begun[:]
    try:
        with link.Compiles(1) as compiles:
            for n in link.kept_or_built(range(50), lambda n: None, sized, 1, compiles):
                raise KeyboardInterrupt
    except KeyboardInterrupt:
        pass
    if len(begun) > 3 or not compiles.stopped:
        fails.append("a stopped link went on to %d compiles" % len(begun))
    # a reader of the source in a process of its own that fails is not taken for done
    if link.SourceIndex.beside_done(os.fork() or os._exit(1)):
        fails.append("a reader that failed counts as done")
    # --short: a line cut where it is too long, and only there
    if [link.said("a" * n, 10) for n in (9, 10, 11)] != ["a" * 9, "a" * 10, "a" * 6 + " ..."] or \
            link.said("a" * 500, None) != "a" * 500:
        fails.append("said: %s" % [link.said("a" * n, 10) for n in (9, 10, 11)])
    # COFF objects' names, many at a time and one at a time
    nm, said = link.find_tool("llvm-nm"), "no llvm-nm: the COFF objects' names not checked"
    folder = d / "coff: objects"
    folder.mkdir()
    objs = [folder / ("o%d.obj" % i) for i in range(3)]
    for i, obj in enumerate(objs):
        (d / "coff.c").write_text("extern int port_test_far%d(int);\nint port_test_near%d = 1;\n"
                                  "int port_test_call%d(void) { return port_test_far%d(port_test_near%d); }\n"
                                  % ((i,) * 5))
        p = link.run(["clang", "--target=i686-pc-windows-msvc", "-c", "-o", str(obj), str(d / "coff.c")]) \
            if nm else None
        if p is None or p.returncode != 0:
            objs = []
            break
    if objs:
        many = link.coff_symbols_of(nm, objs)
        want = dict((o, (set(["_port_test_near%d" % i, "_port_test_call%d" % i]), set(["_port_test_far%d" % i])))
                    for i, o in enumerate(objs))
        near = dict((o, (set(n for n in a if "port_test" in n), b)) for o, (a, b) in many.items())
        if near != want or any(link.coff_symbols_of(nm, [o])[o] != many[o] for o in objs) or \
                sorted(link.coff_undefined(nm, objs)) != sorted((o, n) for o, (a, b) in many.items() for n in b):
            fails.append("COFF objects' names: %s" % many)
        said = "%d COFF objects' names read by one nm as by one each" % len(objs)
    shutil.rmtree(d)
    if fails:
        return failed("sources: " + "; ".join(fails)[:900])
    return passed("sources: the index from the record is the text's, name for name in the same order (%d files; one "
                  "changed under its old time, one new, one deleted), each address mark is the next definition's, a record of "
                  "another link.py's or cut off is read past and written again, and none is used without --reuse; "
                  "kept_or_built asks on one thread, builds on others and keeps the order; %s" % (len(INDEX_TREE), said))


EARLY_SOURCE = """/* link_test early: writes a line, waits for the limit's signal, ends with status 5 */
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


def check_early(link, out):
    """A start with nothing changed: start_key is the same for the same files, options and command and another one after any
    of them changed (a source, a header, a script, a list; a new file, one gone), and None for options that look into the run;
    early_start starts the image the record names, and nothing when the key, the image or the record is another; a Run with it
    reads all the program wrote before, counts the time limit from its start, takes a Ctrl+C that came before it, and gives
    the program's own end when that came first; and a program link.py leaves behind is ended.
    """
    import contextlib
    import io
    fails = []
    base = out / "early"
    shutil.rmtree(base, ignore_errors=True)
    tree, tag = base / "tree", base / "tag"
    names = ("src/a.cpp", "include/a.h", "port/link.py", "port/link/a.c", "port/link/known.tsv", "port/compat/new",
             "port/link/README.md", "port/play/a.txt")
    for name in names:
        (tree / name).parent.mkdir(parents=True, exist_ok=True)
        (tree / name).write_text(name)
    defaults = dict(tag="link", jobs=8, compiler="gcc", game_opt=None, reuse=False, run=None, port_root=None, sample=None,
                    pad_script=None, relink=False)
    asked = dict(defaults, tag="t", compiler="clang", reuse=True, run=30.0)
    key = lambda **more: link.start_key(dict(asked, **more), defaults, ["cc", "-O1"], tree)
    first = key()
    if not first or key(jobs=0, run=5.0, port_root="x", tag="u", relink=True, inner=[]) != first:
        fails.append("the key is not the same for the same program")
    if None not in (key(sample=2.0), key(pad_script="x"), key(reuse=False), key(run=None)) or \
            any(k is not None for k in (key(sample=2.0), key(pad_script="x"), key(reuse=False), key(run=None))):
        fails.append("a key for a start that is no player's")
    if first in (key(game_opt="2"), key(compiler="gcc"), link.start_key(asked, defaults, ["cc", "-O2"], tree)):
        fails.append("the same key for another option or command")
    # a file changed with its size and its time as before (a copy put back): the system's own note of the change tells
    for name in names:
        f = tree / name
        s, now = f.stat(), key()
        f.write_text(name.swapcase())
        os.utime(f, ns=(s.st_atime_ns, s.st_mtime_ns))
        if f.stat().st_size != s.st_size or f.stat().st_mtime_ns != s.st_mtime_ns or \
                (key() != now) != (not name.endswith((".md", ".txt"))):
            fails.append("%s changed: the key is %s" % (name, "another" if key() != now else "the same"))
    first = key()
    had = os.environ.pop("CPATH", None)
    try:
        if key() != first and had is None:
            fails.append("the key changes by itself")
        os.environ["CPATH"] = "port_test"
        if key() == first:
            fails.append("the same key with another CPATH")
    finally:
        os.environ.pop("CPATH", None)
        if had is not None:
            os.environ["CPATH"] = had
    (tree / "src" / "b.cpp").write_text("b")
    more = key()
    (tree / "src" / "b.cpp").unlink()
    if key() != first:
        fails.append("another key once an added file is gone")
    (tree / "include" / "a.h").rename(tree / "a.h")
    less = key()
    if first in (more, less):
        fails.append("the same key with a file more or less")
    # the image, its record and its starts
    tag.mkdir()
    image, src = tag / "image-run.elf", base / "early.c"
    src.write_text(EARLY_SOURCE)
    q = link.run(["clang", "--target=i686-linux-gnu", "-O1", "-o", os.path.relpath(image, ROOT), os.path.relpath(src, ROOT)])
    if q.returncode != 0:
        return failed("early: the program does not build: %s" % q.stderr[-400:])
    (tag / "image.elf").write_text("")
    args = argparse.Namespace(port_root=None)
    # the record link.py writes itself, and what it holds
    link.STATES.clear()
    link.write_start_record(tag, "k", image, link_note="", host_note="", run_note="", debug_note="")
    record = json.loads((tag / link.START_RECORD).read_text())
    if record["key"] != "k" or record["image"] != link.file_mark(image) or [p for p, _ in record["outside"]] != link.tool_files() or \
            (tag / (link.START_RECORD + ".part")).exists():
        fails.append("the record written: %s" % str(record)[:300])
    tool = record["outside"][0]

    def start(kept=record, asked_key="k"):
        (tag / link.START_RECORD).write_text(kept if isinstance(kept, str) else json.dumps(kept))
        with contextlib.redirect_stdout(io.StringIO()) as said:
            got = link.early_start(args, tag, asked_key)
        return got, said.getvalue()
    for what, kept, asked_key in (("another key", record, "l"), ("no key", record, None),
                                  ("another image", dict(record, image=[1, 2]), "k"), ("a broken record", "{", "k"),
                                  ("a record of another kind", "[]", "k"),
                                  ("an updated compiler", dict(record, outside=[[tool[0], [tool[1][0]] + [1, 2]]]), "k"),
                                  ("a compiler that is gone", dict(record, outside=[[str(tag / "no-tool"), None]]), "k"),
                                  ("no word on the compilers", dict(record, outside=[]), "k")):
        if start(kept, asked_key)[0] is not None:
            fails.append("started with " + what)
    b = image.read_bytes()
    s = image.stat()
    image.write_bytes(b)                           # another program in its place, its size and time as before
    os.utime(image, ns=(s.st_atime_ns, s.st_mtime_ns))
    if start()[0] is not None:
        fails.append("started another program than the record's")
    record["image"] = link.file_mark(image)
    if link.EARLY:
        fails.append("%d programs left from starts refused" % len(link.EARLY))

    def ended(early, seconds, wait, press=False):
        """(status, its standard error, ended, the seconds it ran)"""
        time.sleep(wait)
        if press:
            os.kill(os.getpid(), signal.SIGINT)
        with contextlib.redirect_stdout(io.StringIO()):
            run = link.Run(image, tag / "run", seconds, notes=early.notes, early=early).go()
        took = time.monotonic() - early.t0
        early.notes.close()
        return run.status, run.err, run.ended, took
    said_all = "port link: game data: a made-up line\nroot %s\ntold 15\n" % (tag / "run" / "root").resolve()
    early, said = start()
    if early is None or "nothing has changed" not in said:
        fails.append("the image did not start (%r)" % said)
    else:
        status, errs, how, took = ended(early, 2.0, 1.2)
        if status is not None or how.get("status") != 5 or errs != said_all or not 1.9 < took < 3.5:
            fails.append("the time limit: status %s, %s, %.1f s, %r" % (status, how, took, errs))
        # a shell's background program ignores Ctrl+C from its start, and so would this one
        before = signal.signal(signal.SIGINT, signal.default_int_handler)
        early, _ = start()
        status, errs, how, took = ended(early, 30.0, 0.5, press=True)
        signal.signal(signal.SIGINT, before if before is not None else signal.SIG_DFL)
        if how.get("status") != 5 or not 0.3 < how.get("interrupted", 0) < 2 or errs != said_all or took > 5:
            fails.append("Ctrl+C before the wait: %s, %.1f s, %r" % (how, took, errs))
        (tag / "quick").write_text("")
        early, _ = start()
        status, errs, how, took = ended(early, 30.0, 0.5)
        (tag / "quick").unlink()
        if status != 7 or how or "root " not in errs:
            fails.append("a program that ended first: status %s, %s, %r" % (status, how, errs))
        early, _ = start()
        time.sleep(0.3)
        early.end()
        early.notes.close()
        if early.proc.poll() != 5:
            fails.append("a program left behind: %s" % early.proc.poll())
    # the clock set back, and ahead, while a program runs: its time limit is the same
    real = time.time
    early, _ = start()
    try:
        time.time = lambda: real() + (-7200 if time.monotonic() - early.t0 < 0.8 else 7200)
        status, errs, how, took = ended(early, 2.0, 0.2)
    finally:
        time.time = real
    if how.get("status") != 5 or not 1.9 < took < 3.5:
        fails.append("the time limit with the clock set back and ahead: %s, %.1f s" % (how, took))
    # one link.py in a tag's folder: another is told, until the first and the game it started have ended
    held = link.hold_tag(tag)
    second = link.hold_tag(tag)
    link.HELD[:] = [held]
    early, _ = start()
    os.close(held)
    link.HELD[:] = []
    third = link.hold_tag(tag)
    early.end()
    early.notes.close()
    fourth = link.hold_tag(tag)
    if held is None or held < 0 or second is not None or third is not None or fourth is None:
        fails.append("the tag's folder held: %s, by a second %s, with the game still going %s, after it %s" % (
            held, second, third, fourth))
    os.close(fourth) if fourth is not None and fourth >= 0 else None
    for one in link.EARLY:
        one.end()
    del link.EARLY[:]
    for f in fails:
        print("FAIL early: " + f)
    if not fails:
        print("ok   early: a start with nothing changed: the same key for the same files, options and command, another "
              "after a source, header, script or list changed (its size and time kept too), came or went, none for a run that "
              "is looked into; the image starts from its record and from no other (9 cases, an updated compiler among "
              "them); its lines from before the wait are all read, "
              "the time limit counts from its start and by no clock that is set, a Ctrl+C from before the wait ends it, its "
              "own end is kept, and one left behind is ended; the tag's folder is held for one link.py and its game")
    return 1 if fails else 0
