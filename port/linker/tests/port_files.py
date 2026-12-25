"""The port's own files: their commands, the ones left out, a scratch form in a file's place, the stand-ins file."""

import argparse
import collections
import contextlib
import os
import re
import shutil
import signal
import subprocess
import sys
import threading
import time

from .case import ROOT, build_these, failed, fresh, options_with, passed, refusals_missed, rel, verdict
from .endings import press_ctrl_c


LEFTOUT_TRIES = 6           # runs that end by themselves at the interrupt link.py gets

# a run that, unlike a run image, takes the interrupt itself and ends at once with status 7: its own end at the very moment
# link.py is interrupted
LEFTOUT_PROGRAM = ("import signal, sys, time\n"
                   "signal.signal(signal.SIGINT, lambda *a: sys.exit(7))\n"
                   "sys.stdout.write('ready\\n'); sys.stdout.flush()\n"
                   "time.sleep(30)\n")


def made_files(folder, *names):
    """Files of one line each, in a made-up tree."""
    for name in names:
        (folder / name).parent.mkdir(parents=True, exist_ok=True)
        (folder / name).write_text("\n")


def check_left_out(link, out):
    """The port files a link leaves out by rule: a test, and a file outside the folders of port/; and those that do not compile,
    which fail the link, but for GCC in a header of the game's."""
    folder, faults = fresh(out / "left-out"), []
    made_files(folder, "port/a/in.c", "port/a/in.cpp", "port/a/in_test.c", "port/a/in_test_host.cpp", "port/a/b/deep.c",
               "port/a/b/deep_test.c", "port/top.c", "port/a/not.h")
    got = dict(link.port_files_by_rule(root=folder))
    want = dict([(name, link.LEFT_OUT_TEST) for name in ("port/a/in_test.c", "port/a/in_test_host.cpp", "port/a/b/deep_test.c")] +
                [(name, link.LEFT_OUT_FOLDER) for name in ("port/a/b/deep.c", "port/top.c")])
    if got != want:
        faults.append("by rule: %s (expected %s)" % (sorted(got.items()), sorted(want.items())))
    if "port/a/b/deep.c" in dict(link.port_files_by_rule(["port/a/b/deep.c"], root=folder)):
        faults.append("a file the link takes anyway is listed")
    for compiler, where, fails_link in (("clang", "include/a.h:1", "yes"), ("gcc", "include/a.h:1", "no"), ("gcc", "port/a/in.cpp:1", "yes")):
        row = link.left_out_unbuilt({"file": "port/a/in.cpp", "where": where, "error": "expected '('"}, compiler)
        if row[3] != fails_link:
            faults.append("one that does not compile: %s at %s: %r" % (compiler, where, row))
    shutil.rmtree(folder)
    return verdict("left out", faults, "a test and a file a folder deeper are left out by rule, a file in a folder of port/ is "
                   "not; one that does not compile fails its link")


def check_left_out_words(link, out):
    """The words for them, with the compiler's first error, and port-left-out.tsv, which has the ones that fail the link first."""
    compiled = link.LEFT_OUT_COMPILE + " for Windows"
    rows = [("windows", "port/a/in_test.c", link.LEFT_OUT_TEST, "no", "", "", ""),
            ("windows", "port/a/in.c", compiled, "yes", "port/a/in.c:12", "use of undeclared identifier 'x'",
             "build/port/t/windows/port/port__a__in.log"),
            ("linux", "port/a/in_test.c", link.LEFT_OUT_TEST, "no", "", "", "")]
    failing, named = link.left_out_failing(rows), "port/a/in.c (port/a/in.c:12: use of undeclared identifier 'x')"
    faults, test = [], "1 " + link.LEFT_OUT_TEST
    if [r[1] for r in failing] != ["port/a/in.c"] or link.left_out_failing(rows, "linux") or link.left_out_named(failing) != named:
        faults.append("the failing ones: %s, %r" % (failing, link.left_out_named(failing)))
    for what, line, has, has_not in (
            ("refused", link.left_out_line(rows, "windows", False), (named, "FAILS", test), ()),
            ("allowed", link.left_out_line(rows, "windows", True), (named, link.LEFT_OUT_FLAG), ("FAILS",)),
            ("nothing failing", link.left_out_line(rows, "linux", False), ("none that fails it", test), ())):
        if not all(words in line for words in has) or any(words in line for words in has_not):
            faults.append("the line, %s: %r" % (what, line))
    table = out / "left-out-words.tsv"
    link.write_left_out(table, rows)
    lines = [line.split("\t") for line in table.read_text().splitlines()]
    table.unlink()
    if lines[0] != list(link.LEFT_OUT_COLUMNS) or len(lines) != 4 or lines[1][:4] != ["windows", "port/a/in.c", compiled, "yes"]:
        faults.append("port-left-out.tsv: %r" % lines[:2])
    return verdict("left out words", faults, "a file that does not compile is named with the place and text of the compiler's "
                   "first error, fails its link unless %s and comes first in port-left-out.tsv" % link.LEFT_OUT_FLAG)


@contextlib.contextmanager
def interrupt_as_before():
    """Ctrl+C handled as the block's code sets it, and as before once it ends."""
    before = signal.signal(signal.SIGINT, signal.default_int_handler)
    try:
        yield
    finally:
        signal.signal(signal.SIGINT, before if before is not None else signal.SIG_DFL)


def check_interrupt_notes(link):
    """InterruptNotes: a Ctrl+C is noted and not raised, and Python's own handler is back at the end; an interrupt that this
    process ignores is left alone."""
    faults = []
    with interrupt_as_before():
        notes = link.InterruptNotes()
        signal.pthread_kill(threading.main_thread().ident, signal.SIGINT)
        time.sleep(0.05)
        first, again = notes.take(), notes.take()
        notes.close()
        if not notes.times or len(first) != 1 or again or signal.getsignal(signal.SIGINT) is not signal.default_int_handler:
            faults.append("noted %s, taken %s then %s, the handler now "
                          "%s" % (notes.times, first, again, signal.getsignal(signal.SIGINT)))
        signal.signal(signal.SIGINT, signal.SIG_IGN)
        ignored = link.InterruptNotes()
        kept = signal.getsignal(signal.SIGINT) is signal.SIG_IGN
        ignored.close()
        if ignored.noting or not kept or signal.getsignal(signal.SIGINT) is not signal.SIG_IGN:
            faults.append("an ignored interrupt is not left as it is")
    return verdict("interrupt notes", faults, "Ctrl+C is noted, not raised, and Python's handler put back; an ignored one stays "
                                              "so")


def check_interrupt_at_end(link, out):
    """A Ctrl+C that comes as a run ends by itself (LEFTOUT_PROGRAM), with notes of the caller's and without: the run's own end
    first, and the interrupt left for the caller; or the interrupt first, and then the run's end."""
    folder, faults, seen = fresh(out / "interrupt-at-end"), [], collections.Counter()
    program = folder / "ends_at_interrupt.py"
    program.write_text(LEFTOUT_PROGRAM)
    with interrupt_as_before():
        for i in range(LEFTOUT_TRIES):
            signal.signal(signal.SIGINT, signal.default_int_handler)
            notes = link.InterruptNotes() if i % 2 == 0 else None
            run, timer = link.Run(sys.executable, folder, 30, [str(program)], notes=notes), threading.Timer(0.8 + 0.05 * i, press_ctrl_c, [link])
            timer.start()
            try:
                status = run.go().status
                late = notes.take() if notes else []
            except KeyboardInterrupt:
                status, late = "passed on", []
            finally:
                timer.cancel()
                if notes:
                    notes.close()
            ended = run.ended
            if status == 7 and not ended and notes and len(late) == 1:
                seen["the run's own end, the interrupt left in the caller's notes"] += 1
            elif status == "passed on" and not notes and not ended:
                seen["the interrupt passed on once the run's end was collected"] += 1
            elif status is None and ended.get("interrupted") is not None and ended.get("status") in (7, -link.TIME_SIGNAL) and \
                    not ended.get("killed"):
                seen["the interrupt first, then the run's end (status %s)" % ended["status"]] += 1
            else:
                faults.append("try %d (%s): status %s, ended %s, notes %s" % (i + 1, "notes" if notes else "no notes", status, ended, late))
    shutil.rmtree(folder)
    return verdict("interrupt at the end", faults, "a run that ends by itself (status 7) at the interrupt, %d tries: %s" % (
        LEFTOUT_TRIES, "; ".join("%d %s" % (n, words) for words, n in sorted(seen.items()))))


SOURCE_FORM = r"""
/* generated by port/link/link_test.py: a scratch form of a port file. It
   reads a header of the port file's own folder and defines a name of its
   own, so the object shows which file was built. */
#include "host_paths.h"
int port_test_source_form(void) { return 324; }
"""


def check_twice_named(link, out):
    """Two port files whose objects would have one name, and two that define one name, each stop the link with a sentence."""
    folder, faults = fresh(out / "twice-named"), []
    made_files(folder, "port/a/in.c", "port/a/in.cpp")
    said = link.one_object_twice(link.port_link_files(folder))
    if "port/a/in.c and port/a/in.cpp" not in (said or "") or link.one_object_twice(["port/a/in.c", "port/b/in.c"]) or \
            link.one_object_twice(link.port_link_files()):
        faults.append("two files with one name: %r" % said)
    apart = [("a.c", [("one", "T", 4), ("two", "D", 4), ("weak", "W", 4)]), ("b.c", [("weak", "W", 4), ("one", "U", 0)])]
    said = link.one_name_in_two(apart + [("c.c", [("two", "T", 8)])])
    if "two is defined in a.c and in c.c" not in (said or "") or "one is" in said or link.one_name_in_two(apart):
        faults.append("one name in two files: %r" % said)
    shutil.rmtree(folder)
    return verdict("twice named", faults, "two port files of one name in a folder, and one name defined in two, each have a "
                                          "sentence")


def check_source_pairs(link, out):
    """--source PORTFILE=FILE: a port file that the Linux link takes, and an existing file with the same ending, named from the
    tree's root when inside it; every other pair is refused with its reason."""
    folder, faults, outside = fresh(out / "source-pairs"), [], out.parent / "link-test-source-form.c"
    made_files(folder, "port/a/in.c", "port/a/in.cpp", "port/a/in_test.c", "port/a/b/deep.c", "port/top.c", "forms/form.c", "forms/form.cpp")
    outside.write_text("\n")
    pairs = lambda *words: link.scratch_sources(list(words), root=folder, cwd=folder)
    if link.port_link_files(folder) != ["port/a/in.c", "port/a/in.cpp"]:
        faults.append("the files the link takes: %s" % link.port_link_files(folder))
    for words, want in ((("port/a/in.c=forms/form.c", "./port/a/in.cpp=%s" % (folder / "forms/form.cpp")),
                         {"port/a/in.c": "forms/form.c", "port/a/in.cpp": "forms/form.cpp"}),
                        (("port/a/in.c=%s" % outside,), {"port/a/in.c": str(outside)})):
        if pairs(*words) != (want, "") and pairs(*words) != (want, None):
            faults.append("%s: %s" % (words, pairs(*words)))
    refused = ((("port/a/in_test.c=forms/form.c",), "is a test"), (("port/a/b/deep.c=forms/form.c",), "is no file of the port"),
               (("port/top.c=forms/form.c",), "is no file of the port"), (("port/a/none.c=forms/form.c",), "is no file of the port"),
               (("port/a/in.c=forms/none.c",), "no file forms/none.c"), (("port/a/in.c",), "wants PORTFILE=FILE"),
               (("port/a/in.c=",), "wants PORTFILE=FILE"), (("port/a/in.c=forms/form.cpp",), "is built by its ending"),
               (("port/a/in.c=forms/form.c",) * 2, "given twice"))
    for words, why in refused:
        got, wrong = pairs(*words)
        if got is not None or why not in (wrong or "") or link.SOURCE_FLAG not in wrong:
            faults.append("%s: %s, %r (expected a refusal with %r)" % (words, got, wrong, why))
    outside.unlink()
    shutil.rmtree(folder)
    return verdict("source pairs", faults, "%s takes a port file and an existing file with the same ending, and refuses %d other "
                   "pairs, each with its reason" % (link.SOURCE_FLAG, len(refused)))


def built_from(link, folder, port_file, form):
    """build_port_sources' row for a port file built from a form in its place."""
    pairs, wrong = link.scratch_sources(["%s=%s" % (port_file, form)])
    if wrong:
        raise SystemExit("--source %s=%s: %s" % (port_file, form, wrong))
    return build_these(link, [port_file], folder / ("built-" + form.stem), scratch_sources=pairs)[0]


def check_source_built(link, out):
    """A port file built from a form that lies elsewhere: the object has the port file's name and the form's names, the folder's
    headers are found, and the row, the summary's line and the reach list name the form. One that does not compile is a failed
    file with the form's place."""
    folder, target, faults = fresh(out / "source-built"), "port/runtime/paths.c", []
    form, bad = folder / "paths_form.c", folder / "paths_bad.c"
    form.write_text(SOURCE_FORM)
    bad.write_text(SOURCE_FORM + "int port_test_source_bad(void) { return no_such_name; }\n")
    for pairs, want in (({}, ([], "port/a/in.c")), ({"port/a/in.c": "forms/form.c"}, (["-iquote", "port/a"], "forms/form.c"))):
        if link.source_built("port/a/in.c", pairs) != want:
            faults.append("source_built: %s" % (link.source_built("port/a/in.c", pairs),))
    good = built_from(link, folder, target, form)
    if (good["status"], good["file"], good.get("built_from")) != ("built", target, rel(form)) or \
            not good["object"].endswith("port__runtime__paths.o"):
        faults.append("the form built in the port file's place: %s" % good)
    else:
        names = set(n for n, t, _ in link.read_symbols(ROOT / good["object"]) if t in link.STRONG_TYPES)
        lines = link.scratch_lines([good])
        if names != {"port_test_source_form"} or link.reach_commands([], [], [good])[0][0] != rel(form) or \
                lines != ["  %s built from %s in its place (%s)" % (target, rel(form), link.SOURCE_FLAG)]:
            faults.append("the object's names %s, the reach list's file %s, the lines %s" % (
                sorted(names), link.reach_commands([], [], [good])[0][0], lines))
    worse = built_from(link, folder, target, bad)
    if worse["status"] != "failed" or worse.get("built_from") != rel(bad) or not worse["where"].startswith(rel(bad) + ":") or \
            "no_such_name" not in worse["error"]:
        faults.append("a form that does not compile: %s" % worse)
    # a file whose folder's headers are named as the C library's builds elsewhere too: only quoted includes reach the folder
    layer, copy = "port/compat/msvc_runtime.c", folder / "layer_form.c"
    copy.write_text((ROOT / layer).read_text())
    row = built_from(link, folder, layer, copy)
    if row["status"] != "built" or row.get("built_from") != rel(copy) or "-iquote" not in row.get("command", []):
        faults.append("a copy of %s built in its place: %s" % (layer, dict((k, row.get(k)) for k in ("status", "error", "where"))))
    shutil.rmtree(folder)
    return verdict("source built", faults, "%s built from a form elsewhere has the form's one name under its own object's name, "
                   "with its folder's header found; a copy of the compiler layer's C file builds too; a form that does not "
                   "compile is a failed file with the form's place" % target)


NOPIC_SOURCE = """/* link_test nopic: a function that reads a variable of another file */
extern int port_test_far[4];
int port_test_nopic(int i) { return port_test_far[i & 3]; }
"""


def check_nopic(link, out):
    """with_no_pic: -fno-pic at the end of a port C command, not added to one that names a kind of code itself;
    build_port_sources gives it to a file of the runtime's folder, once, and a flag of --port-flag comes after it; an object
    built with it has no place that reads the table of addresses, one built with -fPIC has."""
    fails = []
    base = link.folder_c_command("port/link") or ["clang", "--target=i686-linux-gnu"] + link.PORT_C_FLAGS
    for cmd, want in ((base, base + ["-fno-pic"]), (base + ["-fPIC"], base + ["-fPIC"]),
                      (base + ["-fno-pic"], base + ["-fno-pic"]), (base + ["-fno-pie", "-w"], base + ["-fno-pie", "-w"]),
                      (base + ["-fpicture"], base + ["-fpicture", "-fno-pic"])):
        if link.with_no_pic(cmd) != want:
            fails.append("%s made %s" % (cmd, link.with_no_pic(cmd)))
    target = "port/runtime/paths.c"
    built = build_these(link, [target], out / "nopic", port_flag=["-fPIC"])[0]
    kinds = [f for f in built.get("command") or [] if link.PIC_WORD.fullmatch(f)]
    if built.get("status") != "built" or kinds != ["-fno-pic", "-fPIC"]:
        fails.append("%s: %s, the command's kinds of code %s" % (target, built.get("status"), kinds))
    src, tables = out / "nopic.c", []
    src.write_text(NOPIC_SOURCE)
    objdump = link.find_tool("objdump") or "objdump"
    for flag in ("-fno-pic", "-fPIC"):
        obj = out / "nopic.o"
        q = link.run(base + [flag, "-c", "-o", os.path.relpath(obj, ROOT), os.path.relpath(src, ROOT)])
        if q.returncode != 0:
            fails.append("the variable's reader does not compile with %s: %s" % (flag, q.stderr[-300:]))
            continue
        d = subprocess.run([objdump, "-r", str(obj)], capture_output=True, text=True, errors="replace").stdout
        tables.append((flag, "port_test_far" in d, "R_386_GOT" in d))
    if tables != [("-fno-pic", True, False), ("-fPIC", True, True)]:
        fails.append("reads through the table of addresses: %s" % tables)
    for f in fails:
        print("FAIL nopic: " + f)
    if not fails:
        print("ok   nopic: -fno-pic at the end of a port C command that names no kind of code itself (5 command cases), "
              "in the command of %s once, before --port-flag's own; an object built with it reads a variable of "
              "another file at its address, one built with -fPIC through the table" % target)
    return 1 if fails else 0


def check_compiler(link):
    if link.read_options([]).compiler != "clang" or link.read_options(["--compiler", "gcc"]).compiler != "gcc":
        return failed("compiler: expected clang by default and gcc on request")
    return passed("compiler: clang by default and gcc on request")


def check_portopt(link, out):
    """--port-opt: with_port_opt leaves a port C command as it is without a level, and with one gives the command with one -O
    flag (the level asked), every other flag in its order; the software pixel stage's file (port/graphics/graphics_pixel.c)
    compiles with its folder's command at -O3."""
    base = link.folder_c_command("port/graphics") or ["clang", "--target=i686-linux-gnu"] + link.PORT_C_FLAGS
    made = link.with_port_opt(base, "3")
    rest = [f for f in base if not re.fullmatch(r"-O[0-3sz]?", f)]
    levels = [f for f in made if re.fullmatch(r"-O[0-3sz]?", f)]
    if link.with_port_opt(base, None) != base or levels != ["-O3"] or made[:-1] != rest:
        return failed("portopt: the command at -O3 is %s (from %s)" % (made, base))
    obj = out / "portopt-pixel.o"
    q = link.run(made + ["-c", "-o", os.path.relpath(obj, ROOT), "port/graphics/graphics_pixel.c"])
    if q.returncode != 0 or not obj.exists():
        return failed("portopt: port/graphics/graphics_pixel.c does not compile at -O3: %s" % q.stderr[-500:])
    # --port-flag: a flag at the end of a port C file's own command
    target, form = "port/runtime/paths.c", out / "portflag_form.c"
    form.write_text("#ifdef PORT_TEST_FLAG\nint port_test_flag_given = 1;\n#else\nint port_test_flag_not = 1;\n#endif\n")
    flag, said, seen = "-DPORT_TEST_FLAG", {}, {}
    for flags in ([], [flag]):
        given = dict(scratch_sources={target: os.path.relpath(form, ROOT)}, port_flag=flags)
        seen[len(flags)] = build_these(link, [target], out / ("portflag%d" % len(flags)), **given)[0]
        said[len(flags)] = link.port_c_note(options_with(link, **given))
    plain, given = seen[0].get("command", []), seen[1].get("command", [])
    names = [[n for n, t, size in link.read_symbols(ROOT / seen[k]["object"]) if t in link.STRONG_TYPES]
             if seen[k].get("object") else seen[k].get("error") for k in (0, 1)]
    if names != [["port_test_flag_not"], ["port_test_flag_given"]] or given.count(flag) != 1 or \
            [f for f in given if f != flag] != plain or flag not in said[1] or flag in said[0]:
        return failed("portopt: --port-flag=%s: the object has %s with it and %s without; the commands %s and %s; the "
                      "summary says %r and %r" % (flag, names[1], names[0], given, plain, said[1], said[0]))
    return passed("portopt: the port's C command at -O3 has one -O flag and keeps the rest in order (%d flags); "
                  "the software pixel stage compiles at -O3; --port-flag adds its flag to a port C file's command once, "
                  "changes nothing else in it, and is in the summary's words" % len(rest))


HOSTFP_SOURCE = """/* link_test hostfp: a double's arithmetic, to read which instructions do it */
double port_test_hostfp(const double *a, int n)
{
    double s = 0;
    int i;
    for (i = 0; i < n; ++i)
        s = s * 0.5 + a[i] * a[i];
    return s;
}
"""

# host_windows.h's powf is this cast of pow
HOSTFP_POWER = """/* generated by link_test.py: a power of 2 */
double pow(double x, double y);
float power_of_two(float x) { return 0.99f * (float)pow(2.0f, -2.0f * x); }
"""


def check_hostfp(link, out):
    """--host-fp: with_host_fp adds HOST_FP_FLAGS at the end of a port C command that names neither (the sound folder's), only
    the missing one to a command with -msse2 alone, nothing to a command with an -mfpmath of its own (port/graphics') or an
    -mno-sse flag, and with 'folder' nothing at all; build_port_sources builds a port C file of the runtime's folder with the
    flags by default and without them under 'folder'; and a double's arithmetic built with the sound folder's command compiles
    to SSE2 instructions (mulsd) with the flags and to x87's (fmul) without."""
    fails = []
    flags = list(link.HOST_FP_FLAGS)
    if flags != ["-msse2", "-mfpmath=sse"]:
        fails.append("HOST_FP_FLAGS is %s" % flags)
    sound = link.folder_c_command("port/sound") or ["clang", "--target=i686-linux-gnu"] + link.PORT_C_FLAGS
    sound = [f for f in sound if f not in flags and not f.startswith("-mfpmath=")]
    cases = [
        ("the sound folder's command", sound, "sse", sound + flags),
        ("the same, 'folder'", sound, "folder", sound),
        ("a command with -msse2 alone", sound + ["-msse2"], "sse", sound + ["-msse2", "-mfpmath=sse"]),
        ("a command with an -mfpmath of its own", sound + ["-mfpmath=387"], "sse", sound + ["-mfpmath=387"]),
        ("a command that turns SSE off", sound + ["-mno-sse"], "sse", sound + ["-mno-sse"]),
    ]
    graphics = link.folder_c_command("port/graphics")
    if graphics and any(f.startswith("-mfpmath=") for f in graphics):
        cases.append(("port/graphics' command", graphics, "sse", graphics))
    for what, cmd, mode, want in cases:
        got = link.with_host_fp(cmd, mode)
        if got != want:
            fails.append("%s with %s: %s (expected %s)" % (what, mode, got[len(cmd) - 2:], want[len(cmd) - 2:]))
    # build_port_sources: one file of the runtime's folder, by default and with 'folder'
    target = "port/runtime/paths.c"
    seen = {}
    for mode in (None, "folder"):
        seen[mode] = build_these(link, [target], out / ("hostfp-" + (mode or "default")), **({"host_fp": mode} if mode else {}))[0]
    runtime = link.folder_c_command("port/runtime") or []
    own = any(f.startswith(("-mfpmath=", "-mno-sse")) for f in runtime)
    # under 'folder' the runtime file keeps its folder's own command, which may name the flags itself (port/runtime's
    # RUNTIME_CC does)
    for mode, want in ((None, not own), ("folder", all(f in runtime for f in flags))):
        r = seen[mode]
        has = all(f in (r.get("command") or []) for f in flags)
        if r.get("status") != "built":
            fails.append("%s, %s: not built (%s)" % (target, mode or "default", r.get("error")))
        elif has != want and not (mode is None and own):
            fails.append("%s, %s: the command %s the flags" % (target, mode or "default",
                                                              "has" if has else "lacks"))
    # the instructions: SSE2's with the flags, x87's without
    src = out / "hostfp.c"
    src.write_text(HOSTFP_SOURCE)
    objdump = link.find_tool("objdump") or "objdump"
    words = {}
    for mode in ("sse", "folder"):
        obj = out / ("hostfp-%s.o" % mode)
        cmd = link.with_host_fp(sound, mode)
        q = link.run(cmd + ["-c", "-o", os.path.relpath(obj, ROOT), os.path.relpath(src, ROOT)])
        if q.returncode != 0:
            fails.append("the sound folder's command, %s, does not compile: %s" % (mode, q.stderr[-300:]))
            continue
        d = subprocess.run([objdump, "-d", str(obj)], capture_output=True, text=True, errors="replace").stdout
        ops = set(l.split("\t")[2].split()[0] for l in d.splitlines() if l.count("\t") >= 2 and l.split("\t")[2].split())
        words[mode] = ("mulsd" in ops, any(o.startswith("fmul") for o in ops))
    if words and words != {"sse": (True, False), "folder": (False, True)}:
        fails.append("the double's multiply (mulsd, fmul): %s (expected SSE2's with the flags, x87's without)" % words)
    windows_said = windows_hostfp(link, out, src, fails)
    if fails:
        for f in fails:
            print("FAIL hostfp: " + f)
        return 1
    return passed("hostfp: -msse2 -mfpmath=sse added to a port C command that names neither (%d command cases); "
                  "%s built with them by default and without under 'folder'; a double's multiply is mulsd with them "
                  "and fmul without; %s" % (len(cases), target, windows_said))


def windows_hostfp(link, out, src, fails):
    """--host-fp in the Windows build: windows_port_c_commands with this tree's probe and runtime test gives the compiler
    layer's, the runtime's (and the start-up's) and the other port C files' commands with HOST_FP_FLAGS added unless the
    owner's command names an -mfpmath of its own, and under 'folder' each as its owner wrote it (the runtime's with warnings
    off); and the double's arithmetic of src built with the runtime's command for clang's Windows target is mulsd with the
    flags, and under 'folder' what the owner's command gives (x87's fmul when it names no SSE flag). The commands of the files
    that call the C library end with WINDOWS_C_LIBRARY_FLAGS, and a power of 2 written in C (HOSTFP_POWER) leaves no call of
    exp2, which msvcrt.dll has not, at any level of --port-opt, through each of them. Appends to fails; the words for the ok
    line."""
    probe = link.load_probe()
    rt = probe.load_runtime_test()
    flags = list(link.HOST_FP_FLAGS)
    layer_obj = str(out / "hostfp-layer.obj")
    got = {}
    for mode in ("sse", "folder"):
        options = options_with(link, host_fp=mode)
        got[mode] = link.windows_port_c_commands(options, probe, rt, layer_obj)
    owners = {"layer": list(probe.windows_runtime_command(link.probe_settings(options, probe), layer_obj)),
              "runtime": [f for f in rt.WINDOWS_CC if not f.startswith("-W")] + ["-w"],
              "port": list(probe.WINDOWS_PORT_CC)}
    for kind, own in owners.items():
        named = any(f.startswith(("-mfpmath=", "-mno-sse")) for f in own)
        library = [] if kind == "layer" else link.WINDOWS_C_LIBRARY_FLAGS
        want = (own if named else own + [f for f in flags if f not in own]) + library
        if got["sse"].get(kind) != want:
            fails.append("the Windows %s command, default: %s (expected the owner's%s)" % (
                kind, got["sse"].get(kind), "" if named else " with %s at its end" % " ".join(flags)))
        if got["folder"].get(kind) != own + library:
            fails.append("the Windows %s command, 'folder': %s (expected the owner's %s)" % (
                kind, got["folder"].get(kind), own + library))
    said = "the Windows build's 3 port C commands (the compiler layer, the runtime and start-up, the others) " \
        "with the flags by default and as their owners wrote them under 'folder'"
    # the instructions of the runtime's Windows command, both ways
    objdump = link.find_tool("llvm-objdump")
    if not objdump:
        return said + "; their instructions not read (no llvm-objdump)"
    words = {}
    for mode in ("sse", "folder"):
        obj = out / ("hostfp-windows-%s.obj" % mode)
        q = link.run(got[mode]["runtime"] + ["-c", os.path.relpath(src, ROOT), "-o", os.path.relpath(obj, ROOT)])
        if q.returncode != 0:
            if re.search(r"unknown target|No available targets", q.stderr):
                return said + "; their instructions not read (no Windows target in clang)"
            fails.append("the Windows runtime command, %s, does not compile: %s" % (mode, q.stderr[-300:]))
            return said
        d = subprocess.run([objdump, "-d", "--no-show-raw-insn", str(obj)], capture_output=True, text=True,
                           errors="replace").stdout
        ops = set(m.group(1) for m in re.finditer(r"^\s*[0-9a-f]+:\s+([a-z][a-z0-9]*)", d, re.M))
        words[mode] = ("mulsd" in ops, any(o.startswith("fmul") for o in ops))
    # a power of 2: no name that msvcrt.dll lacks
    nm = link.find_tool("llvm-nm")
    power = out / "hostfp-power.c"
    power.write_text(HOSTFP_POWER)
    asked = 0
    for kind in ("runtime", "port") if nm else ():
        for level in ("0", "1", "2", "3"):
            obj = out / ("hostfp-power-%s-%s.obj" % (kind, level))
            q = link.run(link.with_port_opt(got["sse"][kind], level) +
                         ["-c", os.path.relpath(power, ROOT), "-o", os.path.relpath(obj, ROOT)])
            if q.returncode != 0:
                fails.append("a power of 2 with the Windows %s command does not compile: %s" % (kind, q.stderr[-300:]))
                continue
            asked += 1
            listed = subprocess.run([nm, "-u", str(obj)], capture_output=True, text=True, errors="replace").stdout
            names = sorted(set(w for w in listed.split() if w in ("_pow", "_exp2", "_exp2f", "_powf")))
            if names != ["_pow"]:
                fails.append("a power of 2 with the Windows %s command at -O%s asks the C library for %s (expected "
                             "_pow alone: msvcrt.dll has no exp2)" % (kind, level, ", ".join(names) or "nothing"))
    said += "; a power of 2 " + ("stays a call of pow at %d of 8 commands and levels" % asked if nm
                                 else "not read (no llvm-nm)")
    own_sse = any(f in ("-msse2", "-mfpmath=sse") for f in owners["runtime"])
    want = {"sse": (True, False), "folder": (True, False) if own_sse else (False, True)}
    if words != want:
        fails.append("the double's multiply with the Windows runtime command (mulsd, fmul): %s (expected %s)" % (
            words, want))
    return said + "; the double's multiply with the runtime's Windows command is mulsd with them and %s under " \
        "'folder' (its owner's command names %s)" % (
            "mulsd" if own_sse else "fmul", "SSE2" if own_sse else "no SSE flag")


# the stand-ins (--stand-in): a game file that defines a made-up record's pointer, as a game file defines a global a stand-in
# fills, and reports it when the game's main runs; linked with a made-up stand-ins file of port/link/stand_ins.cpp's form
# (STANDIN_FILE: the tree's offers none) and port/link/start.cpp
STANDIN_SOURCE = r"""
// generated by port/link/link_test.py
#include <stdio.h>
struct port_test_record
{
	unsigned char unknown00[8];
	char *data;
	long size;
	unsigned char active;
};
port_test_record *port_test_scratch;
void program_run()
{
	if (!port_test_scratch)
		printf("port test: record null\n");
	else
		printf("port test: record set, data %s, size %ld, active %d\n", port_test_scratch->data ? "set" : "null",
			port_test_scratch->size, (int)port_test_scratch->active);
	fflush(0);
}
"""

# its stand-in, one block of the stand-ins file's form, which link.py turns on with its macro (STAND_IN_PREFIX and the name)
STANDIN_NAME = "port_test_scratch"

STANDIN_FILE = r"""
// generated by port/link/link_test.py: a stand-ins file of port/link/stand_ins.cpp's form
#include <stdio.h>

#ifdef PORT_LINK_STAND_IN_port_test_scratch

struct port_test_record;
extern port_test_record *port_test_scratch;

static union
{
	unsigned char bytes[0x40];
	long align;
} port_test_scratch_block;

struct port_test_stand_in
{
	port_test_stand_in()
	{
		if (!port_test_scratch)
		{
			port_test_scratch = (port_test_record *)&port_test_scratch_block;
			printf("port link: stand-in: port_test_scratch points at a zero-filled record of %u bytes\n",
				(unsigned)sizeof(port_test_scratch_block));
		}
		else
		{
			printf("port link: stand-in: port_test_scratch already set, left as it is\n");
		}
		fflush(0);
	}
};

static port_test_stand_in port_test_stand_in_now;

#endif
"""


def check_standin(case, link, out):
    """--stand-in: a made-up stand-ins file of port/link/stand_ins.cpp's form (STANDIN_FILE; the tree's offers none), compiled as
    link.py compiles that file with its stand-in asked and not, and linked with a game file that defines the global."""
    folder = fresh(out / "standin")
    stand = folder / link.STAND_INS_FILE
    stand.parent.mkdir(parents=True)
    stand.write_text(STANDIN_FILE)
    if link.stand_ins_offered(folder) != [STANDIN_NAME]:
        return failed("stand-in: the made-up file offers %s, not %s" % (link.stand_ins_offered(folder), STANDIN_NAME))
    game, got = case.compiled(folder, "game.cpp", STANDIN_SOURCE), {}
    for name, asked in (("asked", [STANDIN_NAME]), ("not", [])):
        options = argparse.Namespace(stand_in=asked)
        if link.stand_in_defines(options, "port/link/start.cpp"):
            return failed("stand-in: the macros reach another file than %s" % link.STAND_INS_FILE)
        obj = case.built(case.compile_cmd + link.stand_in_defines(options, link.STAND_INS_FILE), folder / (name + ".o"), stand)
        defined = [n for n, t, _ in link.read_symbols(obj) if t not in link.UNDEF_TYPES and t not in "tbdr"]
        image = case.linked(folder / (name + ".elf"), case.with_start(folder, game, obj))
        run = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
        text = run.stdout.decode("latin-1")
        got[name] = run.returncode, link.STAND_IN_LINE_RE.findall(text), \
            [line for line in text.splitlines() if line.startswith("port test:")], defined
    shutil.rmtree(folder)
    faults, (status, lines, saw, _) = [], got["asked"]
    if status or len(lines) != 1 or STANDIN_NAME not in lines[0] or saw != ["port test: record set, data null, size 0, active 0"]:
        faults.append("asked: exit %s, stand-in lines %s, the game saw %s" % (status, lines, saw))
    if got["not"] != (0, [], ["port test: record null"], []):
        faults.append("not asked: exit %s, stand-in lines %s, the game saw %s, the object defines %s" % got["not"])
    return verdict("stand-in", faults, faults or "asked, the global points at a zero-filled record when the game's main runs and "
                   "the run says so (%s); not asked, the object defines nothing and the pointer stays null" % lines[0][:40])


def check_standin_offered(link):
    """The tree's own stand-ins file offers none whose global the game's source fills itself; a name nobody offers and the game
    fills in no build is refused before anything is built; a retired one that the game fills is not."""
    offered, faults = link.stand_ins_offered(), refusals_missed("link-test-standin", (
        (["--stand-in", "port_test_none"], "not offered"),))
    answered = link.stand_in_elsewhere(offered, True)
    if answered:
        faults.append("%s still offers what the game source fills itself: %s" % (link.STAND_INS_FILE, answered))
    filled = link.stand_in_elsewhere(["g_484b38"], True) if "g_484b38" not in offered else {}
    if filled:
        p = subprocess.run([sys.executable, "-B", str(ROOT / "port" / "link.py"), "--stand-in", "g_484b38", "--check-tools", "--tag",
                            "link-test-standin"], capture_output=True, text=True, timeout=120)
        if "not offered" in p.stderr or (ROOT / "build" / "port" / "link-test-standin").exists():
            faults.append("--stand-in g_484b38, which the game's source fills, was refused or made a folder (exit %d: %s)" % (
                p.returncode, p.stderr[-300:]))
    return verdict("stand-ins offered", faults, "the tree's file offers %s, none the game fills itself; an unoffered name is "
                   "refused; a retired one is %s" % (", ".join(offered) or "no stand-in", "not (the game's source fills it: %s)" % filled["g_484b38"]
                                            if filled else "not checked: this game source does not fill it"))


# where the game source fills a stand-in's global itself: a made-up root's game files, each {file: text}; the record's form is
# the one src/havok_service_registration.cpp's GAME_BUILD block gives the physics library's list of services
STANDOWN_RECORD = "s_havok_registration g_made_up = { create, 0, (c_sized_reference_base **)&g_484b38 };\n"

STANDOWN_LOOKALIKES = (
    "// a record { create, 0, &g_484b38 } in a comment\n/* &g_484b38 */\nchar const *text = \"&g_484b38\";\n"
    "char const letter = '&';\nvoid a()\n{\n\tif (b && g_484b38) c();\n\tif (b&&g_484b38) c();\n"
    "\tlong *size = &g_484b38->size;\n\tvoid *first = &g_484b38[0];\n\tvoid *other = &g_484b38_other;\n}\n")

STANDOWN_PLACE = "src/b.cpp:3"
STANDOWN_PLAIN = {"src/b.cpp": "// made up\n\n" + STANDOWN_RECORD}
STANDOWN_GAME_BUILD = {"src/b.cpp": "#if GAME_BUILD\n\n" + STANDOWN_RECORD + "#endif\n"}
# what is looked at; the game's files; those the link builds (None: all); the place found with GAME_BUILD, and without
STANDOWN_CASES = (
    ("look-alikes only", {"src/a.cpp": STANDOWN_LOOKALIKES}, None, None, None),
    ("a record", dict(STANDOWN_PLAIN, **{"src/a.cpp": STANDOWN_LOOKALIKES}), None, STANDOWN_PLACE, STANDOWN_PLACE),
    ("a record in a header, with a scope", {"include/made_up.h": "void *made_up = (void *)& ::g_484b38;\n"}, None,
     "include/made_up.h:1", "include/made_up.h:1"),
    ("inside #if GAME_BUILD", STANDOWN_GAME_BUILD, None, STANDOWN_PLACE, None),
    ("inside #if !GAME_BUILD", {"src/b.cpp": "#if !GAME_BUILD\n\n" + STANDOWN_RECORD + "#endif\n"}, None, None, STANDOWN_PLACE),
    ("in #if GAME_BUILD's #else", {"src/b.cpp": "#if GAME_BUILD\nint x;\n#else\n" + STANDOWN_RECORD + "#endif\n"}, None, None,
     "src/b.cpp:4"),
    ("inside #if 0", {"src/b.cpp": "#if 0\n\n" + STANDOWN_RECORD + "#endif\n"}, None, None, None),
    ("a source file the link does not build", STANDOWN_PLAIN, ["src/a.cpp"], None, None),
    ("a source file the link builds", STANDOWN_PLAIN, ["src/a.cpp", "src/b.cpp"], STANDOWN_PLACE, STANDOWN_PLACE))


def game_root(folder, files):
    """A made-up root with these game files alone."""
    fresh(folder)
    for part in ("src", "include"):
        (folder / part).mkdir()
    for name, text in files.items():
        (folder / name).write_text(text)
    return folder


def check_stand_in_own(link, out):
    """Where the game's source fills a stand-in's global itself (stand_in_own_answers): a start-up registration's record that
    takes the global's address, by its file and line; not a comment, a string, a logical and, a field's or an element's address
    or a longer name; and only in the parts and the files that the link builds."""
    folder, faults = out / "stand-in-own", []
    for what, files, linked, with_it, without in STANDOWN_CASES:
        root = game_root(folder, files)
        got = [link.stand_in_own_answers(["g_484b38"], game_build, linked, root=root) for game_build in (True, False)]
        if got != [{"g_484b38": place} if place else {} for place in (with_it, without)]:
            faults.append("%s: %r with GAME_BUILD, %r without" % (what, *got))
    if link.stand_in_own_answers([], True, root=folder) != {}:
        faults.append("no name asked still found something")
    shutil.rmtree(folder)
    here = link.stand_in_elsewhere(["g_484b38"] + link.stand_ins_offered(), True)
    return verdict("stand-in's own", faults, "a record that takes the global's address is found with its place, look-alikes are "
                   "not, in the parts and files the link builds; this tree's game source fills %s" % (
                       ", ".join("%s itself (%s)" % pair for pair in sorted(here.items())) or "none of the stand-ins' globals"))


def check_stand_in_choice(link, out):
    """What the link does with each name asked for: kept, left out where the game fills it in this build or the stand-in is
    retired, refused; and the words for each."""
    folder, name, faults = out / "stand-in-choice", "g_484b38", []
    root = game_root(folder, STANDOWN_GAME_BUILD)
    here, none = ({name: STANDOWN_PLACE}, {})
    own = [link.stand_in_own_answers([name], game_build, None, root=root) for game_build in (True, False)]
    elsewhere = [link.stand_in_elsewhere([name, "g_none"], game_build, root=root) for game_build in (True, False)]
    where = {name: STANDOWN_PLACE + ", GAME_BUILD=1"}
    if own != [here, none] or elsewhere != [where, where]:
        faults.append("the places: %s, in either build %s" % (own, elsewhere))
    for what, asked, offered, fills, other, want in (
            ("asked twice, one offered, one the game fills, one nowhere", [name, "g_offered", name, "g_none"], ["g_offered"], here, none,
             (["g_offered"], [name], ["g_none"])),
            ("offered, and the game fills it in this link", [name], [name], here, none, ([], [name], [])),
            ("offered, the game fills it only in the other build", [name], [name], none, where, ([name], [], [])),
            ("retired, the game fills it only in the other build", [name], [], none, where, ([], [name], [])),
            ("not offered, filled nowhere", [name], [], none, none, ([], [], [name]))):
        got = link.stand_in_choice(asked, offered, fills, other)
        if got != want:
            faults.append("%s: %r (expected %r)" % (what, got, want))
    begins = "--stand-in %s: " % name
    for what, line, has, has_not in (
            ("a retired one the game fills", link.stand_in_own_line(name, True, [], here, none),
             (begins, STANDOWN_PLACE, "GAME_BUILD=1", "no block of its own", "left out", "retired"), ()),
            ("a retired one the game fills only in the other build", link.stand_in_own_line(name, False, [], none, where),
             (begins + "left out: ", "retired", where[name], "without GAME_BUILD", "nothing fills it"), ()),
            ("an offered one the game fills", link.stand_in_own_line(name, True, [name], here, none), (STANDOWN_PLACE,), ("retired",))):
        if not all(words in line for words in has) or any(words in line for words in has_not):
            faults.append("the words for %s: %r" % (what, line))
    shutil.rmtree(folder)
    return verdict("stand-in choice", faults, "each name asked is kept, left out or refused by the rule, and the words name the "
                                              "place")


def check_game_build_defined(link):
    """Whether a compile command defines GAME_BUILD as something else than 0, by its last word on it."""
    cases = ((["-DGAME_BUILD=1"], True), (["-DGAME_BUILD"], True), (["-DGAME_BUILD=0"], False),
             (["-DGAME_BUILD=1", "-UGAME_BUILD"], False), ([], False), (["-DGAME_BUILD_OTHER=1"], False))
    return verdict("game build", ["%s reads %s" % (command, link.game_build_defined(command)) for command, want in cases
                                  if link.game_build_defined(command) != want], "%d commands read" % len(cases))
