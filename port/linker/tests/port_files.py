"""The port's own files: their commands, the ones left out, a scratch form in a file's place, the stand-ins file."""

import collections
import os
import re
import shutil
import signal
import subprocess
import sys
import threading
import time

from .case import ROOT, build_these, failed, options_with, passed, rel
from .endings import press_ctrl_c


LEFTOUT_TRIES = 6           # runs that end by themselves at the interrupt link.py gets

# a run that, unlike a run image, takes the interrupt itself and ends at once with status 7: its own end at the very moment
# link.py is interrupted
LEFTOUT_PROGRAM = ("import signal, sys, time\n"
                   "signal.signal(signal.SIGINT, lambda *a: sys.exit(7))\n"
                   "sys.stdout.write('ready\\n'); sys.stdout.flush()\n"
                   "time.sleep(30)\n")


def check_leftout(link, out):
    """The port files a link leaves out (port_files_by_rule on a made-up tree; the failing rows' words and port-left-out.tsv),
    and a Ctrl+C that comes as a run ends by itself (InterruptNotes; run_image with the caller's notes and with none). The
    number of failures (0 or 1)."""
    ldir = out / "leftout"
    if ldir.exists():
        shutil.rmtree(ldir)
    fails = []
    # 1. by rule, on a made-up tree
    made = ["port/a/in.c", "port/a/in.cpp", "port/a/in_test.c", "port/a/in_test_host.cpp", "port/a/b/deep.c",
            "port/a/b/deep_test.c", "port/top.c", "port/a/not.h"]
    for rel in made:
        (ldir / rel).parent.mkdir(parents=True, exist_ok=True)
        (ldir / rel).write_text("\n")
    got = dict(link.port_files_by_rule(root=ldir))
    want = {"port/a/in_test.c": link.LEFT_OUT_TEST, "port/a/in_test_host.cpp": link.LEFT_OUT_TEST,
            "port/a/b/deep_test.c": link.LEFT_OUT_TEST, "port/a/b/deep.c": link.LEFT_OUT_FOLDER,
            "port/top.c": link.LEFT_OUT_FOLDER}
    if got != want:
        fails.append("port_files_by_rule: %s (expected %s)" % (sorted(got.items()), sorted(want.items())))
    if "port/a/b/deep.c" in dict(link.port_files_by_rule(["port/a/b/deep.c"], root=ldir)):
        fails.append("port_files_by_rule: a file the link takes anyway (used) is listed")
    # a file that does not compile: only GCC, and only in a header of the game's, lets the link go on
    for compiler, where, fails_link in (("clang", "include/a.h:1", "yes"), ("gcc", "include/a.h:1", "no"), ("gcc", "port/a/in.cpp:1", "yes")):
        row = link.left_out_unbuilt({"file": "port/a/in.cpp", "where": where, "error": "expected '('"}, compiler)
        if row[3] != fails_link:
            fails.append("left_out_unbuilt: %s at %s: %r" % (compiler, where, row))
    # 2. the rows' words and the list
    rows = [("windows", "port/a/in_test.c", link.LEFT_OUT_TEST, "no", "", "", ""),
            ("windows", "port/a/in.c", link.LEFT_OUT_COMPILE + " for Windows", "yes", "port/a/in.c:12",
             "use of undeclared identifier 'x'", "build/port/t/windows/port/port__a__in.log"),
            ("linux", "port/a/in_test.c", link.LEFT_OUT_TEST, "no", "", "", "")]
    if [r[1] for r in link.left_out_failing(rows)] != ["port/a/in.c"] or link.left_out_failing(rows, "linux"):
        fails.append("left_out_failing: %s, linux %s" % (link.left_out_failing(rows),
                                                         link.left_out_failing(rows, "linux")))
    named = link.left_out_named(link.left_out_failing(rows))
    if named != "port/a/in.c (port/a/in.c:12: use of undeclared identifier 'x')":
        fails.append("left_out_named: %r" % named)
    refused = link.left_out_line(rows, "windows", False)
    allowed = link.left_out_line(rows, "windows", True)
    quiet = link.left_out_line(rows, "linux", False)
    if named not in refused or "FAILS" not in refused or "1 " + link.LEFT_OUT_TEST not in refused:
        fails.append("left_out_line, refused: %r" % refused)
    if named not in allowed or "FAILS" in allowed or link.LEFT_OUT_FLAG not in allowed:
        fails.append("left_out_line, allowed: %r" % allowed)
    if "none that fails it" not in quiet or "1 " + link.LEFT_OUT_TEST not in quiet:
        fails.append("left_out_line, nothing failing: %r" % quiet)
    link.write_left_out(ldir / "port-left-out.tsv", rows)
    lines = (ldir / "port-left-out.tsv").read_text().splitlines()
    if lines[0].split("\t") != list(link.LEFT_OUT_COLUMNS) or len(lines) != 4 or \
            lines[1].split("\t")[:4] != ["windows", "port/a/in.c", link.LEFT_OUT_COMPILE + " for Windows", "yes"]:
        fails.append("port-left-out.tsv: %r" % lines[:2])
    # 3. InterruptNotes: Python's handler replaced and put back; an ignored interrupt left alone
    before = signal.signal(signal.SIGINT, signal.default_int_handler)
    try:
        notes = link.InterruptNotes()
        signal.pthread_kill(threading.main_thread().ident, signal.SIGINT)
        time.sleep(0.05)
        first, again = notes.take(), notes.take()
        notes.close()
        back = signal.getsignal(signal.SIGINT) is signal.default_int_handler
        if not notes.times or len(first) != 1 or again or not back:
            fails.append("InterruptNotes: noted %s, taken %s then %s, Python's handler back: %s" % (
                notes.times, first, again, back))
        signal.signal(signal.SIGINT, signal.SIG_IGN)
        ignored = link.InterruptNotes()
        kept = signal.getsignal(signal.SIGINT) is signal.SIG_IGN
        ignored.close()
        if ignored.noting or not kept or signal.getsignal(signal.SIGINT) is not signal.SIG_IGN:
            fails.append("InterruptNotes: an ignored interrupt is not left as it is")
        # 4. Ctrl+C as the run ends by itself: the run's own status, in every try
        program = ldir / "ends_at_interrupt.py"
        program.write_text(LEFTOUT_PROGRAM)
        seen = collections.Counter()
        for i in range(LEFTOUT_TRIES):
            own_notes = i % 2 == 0
            signal.signal(signal.SIGINT, signal.default_int_handler)
            notes = link.InterruptNotes() if own_notes else None
            timer = threading.Timer(0.8 + 0.05 * i, press_ctrl_c, [link])
            run = link.Run(sys.executable, ldir, 30, [str(program)], notes=notes)
            timer.start()
            try:
                status = run.go().status
                late = notes.take() if notes is not None else []
            except KeyboardInterrupt:
                status, late = "passed on", []
            finally:
                timer.cancel()
                if notes is not None:
                    notes.close()
            ended = run.ended
            if status == 7 and not ended and own_notes and len(late) == 1:
                seen["the run's own end, status 7, the interrupt left in the caller's notes"] += 1
            elif status == "passed on" and not own_notes and not ended:
                seen["with no notes of the caller's: the interrupt passed on once the run's end was collected"] += 1
            elif status is None and ended.get("interrupted") is not None and ended.get("status") in (
                    7, -link.TIME_SIGNAL) and not ended.get("killed"):
                seen["the interrupt first, then the run's end (status %s)" % ended["status"]] += 1
            else:
                fails.append("try %d (%s): a run that ends with 7 at the interrupt reads status %s, ended %s, "
                             "notes %s" % (i + 1, "the caller's notes" if own_notes else "no notes", status,
                                           ended, late))
    finally:
        signal.signal(signal.SIGINT, before if before is not None else signal.SIG_DFL)
    shutil.rmtree(ldir)
    if fails:
        return failed("leftout: " + "; ".join(fails))
    return passed("leftout: a test and a file a folder deeper are left out by rule, a file in a folder of port/ is "
                  "not; a file that does not compile is named with the place and text of the compiler's first error, "
                  "fails its link unless %s and comes first in port-left-out.tsv; Ctrl+C is noted, not raised, and "
                  "Python's handler put back; a run that ends by itself (status 7) at the interrupt, %d tries: %s" % (
                      link.LEFT_OUT_FLAG, LEFTOUT_TRIES, "; ".join("%d %s" % (n, k) for k, n in sorted(seen.items()))))


SOURCE_FORM = r"""
/* generated by port/link/link_test.py: a scratch form of a port file. It
   reads a header of the port file's own folder and defines a name of its
   own, so the object shows which file was built. */
#include "host_paths.h"
int port_test_source_form(void) { return 324; }
"""


def check_source(link, out):
    """--source PORTFILE=FILE. scratch_sources on a made-up tree (what it takes and what it refuses), and build_port_sources
    on this tree with one port file built from a scratch form."""
    sdir = out / "source"
    if sdir.exists():
        shutil.rmtree(sdir)
    fails = []
    for rel in ("port/a/in.c", "port/a/in.cpp", "port/a/in_test.c", "port/a/b/deep.c", "port/top.c",
                "forms/form.c", "forms/form.cpp"):
        (sdir / rel).parent.mkdir(parents=True, exist_ok=True)
        (sdir / rel).write_text("\n")
    if link.port_link_files(sdir) != ["port/a/in.c", "port/a/in.cpp"]:
        fails.append("port_link_files: %s" % link.port_link_files(sdir))
    # two files whose objects would be one, and one name in two files
    said = link.one_object_twice(link.port_link_files(sdir))
    if "port/a/in.c and port/a/in.cpp" not in (said or "") or link.one_object_twice(["port/a/in.c", "port/b/in.c"]) or \
            link.one_object_twice(link.port_link_files()):
        fails.append("two files with one name: %r" % said)
    good, twice = [("a.c", [("one", "T", 4), ("two", "D", 4), ("weak", "W", 4)]), ("b.c", [("weak", "W", 4), ("one", "U", 0)])], \
        [("c.c", [("two", "T", 8)])]
    said = link.one_name_in_two(good + twice)
    if "two is defined in a.c and in c.c" not in (said or "") or "one is" in said or link.one_name_in_two(good):
        fails.append("one name in two files: %r" % said)
    got, wrong = link.scratch_sources(["port/a/in.c=forms/form.c", "./port/a/in.cpp=%s" % (sdir / "forms/form.cpp")],
                                      root=sdir, cwd=sdir)
    if wrong or got != {"port/a/in.c": "forms/form.c", "port/a/in.cpp": "forms/form.cpp"}:
        fails.append("two good pairs: %s, %s" % (got, wrong))
    refused = (("port/a/in_test.c=forms/form.c", "is a test"), ("port/a/b/deep.c=forms/form.c", "is no file of the port"),
               ("port/top.c=forms/form.c", "is no file of the port"), ("port/a/none.c=forms/form.c", "is no file of the port"),
               ("port/a/in.c=forms/none.c", "no file forms/none.c"), ("port/a/in.c", "wants PORTFILE=FILE"),
               ("port/a/in.c=", "wants PORTFILE=FILE"), ("port/a/in.c=forms/form.cpp", "is built by its ending"))
    for pair, why in refused:
        got, wrong = link.scratch_sources([pair], root=sdir, cwd=sdir)
        if got is not None or not wrong or why not in wrong or link.SOURCE_FLAG not in wrong:
            fails.append("%s: %s, %r (expected a refusal with %r)" % (pair, got, wrong, why))
    got, wrong = link.scratch_sources(["port/a/in.c=forms/form.c", "port/a/in.c=forms/form.c"], root=sdir, cwd=sdir)
    if got is not None or "given twice" not in (wrong or ""):
        fails.append("a pair given twice: %s, %r" % (got, wrong))
    outside = out.parent / "link-test-source-form.c"
    outside.write_text("\n")
    got, wrong = link.scratch_sources(["port/a/in.c=%s" % outside], root=sdir, cwd=sdir)
    if wrong or got != {"port/a/in.c": str(outside)}:
        fails.append("a form outside the tree keeps its whole path: %s, %r" % (got, wrong))
    outside.unlink()
    if link.source_built("port/a/in.c", {}) != ([], "port/a/in.c") or \
            link.source_built("port/a/in.c", {"port/a/in.c": "forms/form.c"}) != (
                ["-iquote", "port/a"], "forms/form.c"):
        fails.append("source_built: %s" % (link.source_built("port/a/in.c", {"port/a/in.c": "forms/form.c"}),))
    # this tree: one port file of the runtime's folder built from a form that lies elsewhere
    target = "port/runtime/paths.c"
    form, bad = sdir / "forms" / "paths_form.c", sdir / "forms" / "paths_bad.c"
    form.write_text(SOURCE_FORM)
    bad.write_text(SOURCE_FORM + "int port_test_source_bad(void) { return no_such_name; }\n")
    seen = {}
    for name, other in (("good", form), ("bad", bad)):
        pairs, wrong = link.scratch_sources(["%s=%s" % (target, other)])
        if wrong:
            fails.append("this tree, %s: %s" % (name, wrong))
            continue
        seen[name] = build_these(link, [target], sdir / name, scratch_sources=pairs)
    good = (seen.get("good") or [{}])[0]
    if good.get("status") != "built" or good.get("file") != target or \
            good.get("built_from") != os.path.relpath(form, ROOT) or \
            not good.get("object", "").endswith("port__runtime__paths.o"):
        fails.append("the form built in the port file's place: %s" % good)
    else:
        names = set(n for n, t, size in link.read_symbols(ROOT / good["object"]) if t in link.STRONG_TYPES)
        if names != {"port_test_source_form"}:
            fails.append("the object's names are %s (expected the form's one)" % sorted(names))
        if link.reach_commands([], [], [good])[0][0] != os.path.relpath(form, ROOT):
            fails.append("reach_commands names %s, not the form" % link.reach_commands([], [], [good])[0][0])
        if link.scratch_lines([good]) != ["  %s built from %s in its place (%s)" % (
                target, os.path.relpath(form, ROOT), link.SOURCE_FLAG)]:
            fails.append("scratch_lines: %s" % link.scratch_lines([good]))
    # a file whose folder's headers are named as the C library's (the compiler layer's C file, which reads the host's): a copy
    # of it elsewhere builds, its folder in reach of quoted includes only
    layer = "port/compat/msvc_runtime.c"
    if (ROOT / layer).is_file():
        copy = sdir / "forms" / "layer_form.c"
        copy.write_text((ROOT / layer).read_text())
        pairs, wrong = link.scratch_sources(["%s=%s" % (layer, copy)])
        got = build_these(link, [layer], sdir / "layer", scratch_sources=pairs or {})[0]
        if wrong or got.get("status") != "built" or got.get("built_from") != os.path.relpath(copy, ROOT) or \
                "-iquote" not in got.get("command", []):
            fails.append("a copy of %s built in its place: %s, %s" % (layer, wrong, dict(
                (k, got.get(k)) for k in ("status", "error", "where"))))
    worse = (seen.get("bad") or [{}])[0]
    if worse.get("status") != "failed" or worse.get("built_from") != os.path.relpath(bad, ROOT) or \
            not worse.get("where", "").startswith(os.path.relpath(bad, ROOT) + ":") or \
            "no_such_name" not in worse.get("error", ""):
        fails.append("a form that does not compile: %s" % worse)
    shutil.rmtree(sdir)
    if fails:
        return failed("source: " + "; ".join(fails))
    return passed("source: %s takes a port file of the Linux link and an existing file with the same ending (named "
                  "from the tree's root when inside it), and refuses %d other pairs each with its reason; %s built from "
                  "a form elsewhere has the form's one name under its own object name, with its folder's header found, "
                  "and the result, the summary's line and the reach list name the form; a copy of the compiler layer's "
                  "C file elsewhere builds too (its folder in reach of quoted includes only, so the host's headers are "
                  "the ones it reads); a form that does not compile is a failed file with the form's place; two port files of "
                  "one name in a folder, and one name defined in two port files, each stop the link with a sentence" % (
                      link.SOURCE_FLAG, len(refused) + 1, target))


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


def check_standin(link, compile_cmd, out, drv, ms_names):
    """--stand-in: a made-up stand-ins file of port/link/stand_ins.cpp's
    form (STANDIN_FILE; the tree's offers none), its names read as link.py reads the tree's, compiled
    with and without its stand-in asked as link.py compiles that file, and
    linked with a game file that defines the global and with
    port/link/start.cpp. The tree's own file offers no stand-in whose
    global the game source fills itself; a name no file offers and the game
    fills in no build is refused before anything is built; and the retired
    g_484b38 is not refused (where the tree's game source fills it itself)."""
    fake = out / "standin-root"
    if fake.exists():
        shutil.rmtree(fake)
    stand = fake / link.STAND_INS_FILE
    stand.parent.mkdir(parents=True)
    stand.write_text(STANDIN_FILE)
    offered = link.stand_ins_offered(fake)
    if offered != [STANDIN_NAME]:
        return failed("standin: the made-up stand-ins file offers %s, not %s" % (offered, STANDIN_NAME))
    (out / "standin-game.cpp").write_text(STANDIN_SOURCE)
    game, start = out / "standin-game.o", out / "standin-start.o"
    for src, obj in ((out / "standin-game.cpp", game), (ROOT / "port" / "link" / "start.cpp", start)):
        q = link.run(list(compile_cmd) + ["-c", "-o", rel(obj), rel(src)])
        if q.returncode != 0:
            return failed("standin: %s does not compile: %s" % (rel(src), q.stderr[-500:]))
    got = {}
    for mode, names in (("asked", [STANDIN_NAME]), ("not", [])):
        ns = type("args", (), {"stand_in": names})()
        obj = out / ("standin-%s.o" % mode)
        defines = link.stand_in_defines(ns, link.STAND_INS_FILE)
        if link.stand_in_defines(ns, "port/link/start.cpp"):
            return failed("standin: the stand-in macros reach a file other than %s" % link.STAND_INS_FILE)
        q = link.run(list(compile_cmd) + defines + ["-c", "-o", rel(obj), rel(stand)])
        if q.returncode != 0:
            return failed("standin: the made-up %s (%s) does not compile: %s" % (link.STAND_INS_FILE, mode,
                                                                                    q.stderr[-500:]))
        defined = [n for n, t, size in link.read_symbols(obj) if t not in link.UNDEF_TYPES and t not in "tbdr"]
        objects = [start, game, obj]
        if ms_names:
            keys = [rel(o) for o in objects]
            tables = dict((k, link.read_symbols(ROOT / k)) for k in keys)
            nmap, _ = link.link_name_map(tables)
            if nmap:
                objects, _ = link.rename_objects(objects, keys, tables, nmap, out / ("standin-objects-" + mode), 1)
        image = out / ("standin-%s.elf" % mode)
        q = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(o) for o in objects])
        if q.returncode != 0 or not image.exists():
            return failed("standin: the %s link failed: %s" % (mode, q.stderr[-500:]))
        r = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
        text = r.stdout.decode("latin-1")
        got[mode] = (r.returncode, link.STAND_IN_LINE_RE.findall(text),
                     [l for l in text.splitlines() if l.startswith("port test:")], defined)
    shutil.rmtree(fake)
    asked, notasked = got["asked"], got["not"]
    want = ["port test: record set, data null, size 0, active 0"]
    if asked[0] != 0 or len(asked[1]) != 1 or STANDIN_NAME not in asked[1][0] or asked[2] != want:
        return failed("standin: asked: exit %s, stand-in lines %s, the game saw %s (expected exit 0, one line "
                      "naming %s, %s)" % (asked[0], asked[1], asked[2], STANDIN_NAME, want))
    if notasked[0] != 0 or notasked[1] or notasked[2] != ["port test: record null"] or notasked[3]:
        return failed("standin: not asked: exit %s, stand-in lines %s, the game saw %s, the object defines %s "
                      "(expected exit 0, none, the pointer null, nothing)" % notasked)
    # the tree's own file: no stand-in whose global the game source fills itself (a block goes once the game answers its
    # question)
    tree = link.stand_ins_offered()
    answered = sorted(link.stand_in_elsewhere(tree, True))
    if answered:
        return failed("standin: %s still offers %s, whose global the game source fills itself (%s)" % (
            link.STAND_INS_FILE, ", ".join(answered), link.stand_in_elsewhere(answered, True)))
    p = subprocess.run([sys.executable, str(ROOT / "port" / "link.py"), "--stand-in", "port_test_none",
                        "--tag", "link-test-standin"], capture_output=True, text=True, timeout=60)
    if p.returncode == 0 or "not offered" not in p.stderr:
        return failed("standin: an unoffered name was not refused (exit %d: %s)" % (p.returncode, p.stderr[-300:]))
    # the retired stand-in: refused by no link while the game source fills its global itself (the early check passes it;
    # --check-tools stops there, before anything is built)
    retired = "not checked: this tree's game source does not fill g_484b38 itself"
    if link.stand_in_elsewhere(["g_484b38"], True) and "g_484b38" not in tree:
        p = subprocess.run([sys.executable, str(ROOT / "port" / "link.py"), "--stand-in", "g_484b38", "--check-tools",
                            "--tag", "link-test-standin"], capture_output=True, text=True, timeout=120)
        if "not offered" in p.stderr or (ROOT / "build" / "port" / "link-test-standin").exists():
            return failed("standin: --stand-in g_484b38 (retired; the game source fills it) was refused or made a "
                          "folder (exit %d: %s)" % (p.returncode, p.stderr[-300:]))
        retired = "the retired g_484b38 is not refused (the game source fills it: %s)" % \
            link.stand_in_elsewhere(["g_484b38"], True)["g_484b38"]
    return passed("standin: asked, a made-up stand-ins file's global points at a zero-filled record when the game's "
                  "main runs and the run says so (%s); not asked, the object defines nothing and the pointer stays null; "
                  "the tree's file offers %s, none the game fills itself; an unoffered name is refused; %s" % (
                      asked[1][0][:40], ", ".join(tree) or "no stand-in", retired))


# where the game source fills a stand-in's global itself: a made-up root's game files, each {file: text}; the record's form is
# the one src/havok_service_registration.cpp's GAME_BUILD block gives the physics library's list of services
STANDOWN_RECORD = "s_havok_registration g_made_up = { create, 0, (c_sized_reference_base **)&g_484b38 };\n"

STANDOWN_LOOKALIKES = (
    "// a record { create, 0, &g_484b38 } in a comment\n/* &g_484b38 */\nchar const *text = \"&g_484b38\";\n"
    "char const letter = '&';\nvoid a()\n{\n\tif (b && g_484b38) c();\n\tif (b&&g_484b38) c();\n"
    "\tlong *size = &g_484b38->size;\n\tvoid *first = &g_484b38[0];\n\tvoid *other = &g_484b38_other;\n}\n")


def check_stand_in_own(link, out):
    """--stand-in where the game source fills the global itself (port/link.py's stand_in_own_answers, the rule of
    port/window/demo.py's own_answers): in a made-up root, a start-up registration's record that takes the global's address is
    found with its file and line in src/*.cpp and include/*.h; comments, strings, a logical and, a field's or an element's
    address through it and a longer name are not; a record inside '#if GAME_BUILD' counts only in a link that defines it, one
    inside '#if !GAME_BUILD' only in one that does not, one inside '#if 0' never, and one in a source file the link does not
    build never; the words name the place; game_build_defined reads the command's defines; stand_in_choice keeps, leaves out
    or refuses each name by the rule and stand_in_elsewhere finds the place in either build. And this tree's own answer, said
    (g_484b38)."""
    root = out / "standown"
    if root.exists():
        shutil.rmtree(root)
    (root / "src").mkdir(parents=True)
    (root / "include").mkdir()
    fails = []

    def own(game_build, files=None):
        return link.stand_in_own_answers(["g_484b38"], game_build, files, root=root)

    def lay(files):
        for d in ("src", "include"):
            for p in (root / d).iterdir():
                p.unlink()
        for name, text in files.items():
            (root / name).write_text(text)

    record_here = "src/b.cpp:3"
    cases = (
        ("look-alikes only", {"src/a.cpp": STANDOWN_LOOKALIKES}, None, {}, {}),
        ("a record", {"src/a.cpp": STANDOWN_LOOKALIKES, "src/b.cpp": "// made up\n\n" + STANDOWN_RECORD}, None,
         {"g_484b38": record_here}, {"g_484b38": record_here}),
        ("a record in a header, with a scope", {"include/made_up.h": "void *made_up = (void *)& ::g_484b38;\n"},
         None, {"g_484b38": "include/made_up.h:1"}, {"g_484b38": "include/made_up.h:1"}),
        ("inside #if GAME_BUILD", {"src/b.cpp": "#if GAME_BUILD\n\n" + STANDOWN_RECORD + "#endif\n"}, None,
         {"g_484b38": record_here}, {}),
        ("inside #if !GAME_BUILD", {"src/b.cpp": "#if !GAME_BUILD\n\n" + STANDOWN_RECORD + "#endif\n"}, None,
         {}, {"g_484b38": record_here}),
        ("in #if GAME_BUILD's #else", {"src/b.cpp": "#if GAME_BUILD\nint x;\n#else\n" + STANDOWN_RECORD +
                                       "#endif\n"}, None, {}, {"g_484b38": "src/b.cpp:4"}),
        ("inside #if 0", {"src/b.cpp": "#if 0\n\n" + STANDOWN_RECORD + "#endif\n"}, None, {}, {}),
        ("a source file the link does not build", {"src/b.cpp": "// made up\n\n" + STANDOWN_RECORD},
         ["src/a.cpp"], {}, {}),
        ("a source file the link builds", {"src/b.cpp": "// made up\n\n" + STANDOWN_RECORD},
         ["src/a.cpp", "src/b.cpp"], {"g_484b38": record_here}, {"g_484b38": record_here}),
    )
    for what, files, linked, with_gb, without_gb in cases:
        lay(files)
        got = (own(True, linked), own(False, linked))
        if got != (with_gb, without_gb):
            fails.append("%s: %r with GAME_BUILD, %r without (expected %r, %r)" % (what, got[0], got[1], with_gb,
                                                                                    without_gb))
    lay({"src/b.cpp": "// made up\n\n" + STANDOWN_RECORD})
    words = link.stand_in_own_line("g_484b38", True, [], own(True), {})
    if not words.startswith("--stand-in g_484b38: ") or record_here not in words or \
            any(part not in words for part in ("GAME_BUILD=1", "no block of its own", "left out", "retired")):
        fails.append("the words: %r" % words)
    # what the link does with each name (stand_in_choice), the place in either build (stand_in_elsewhere) and the words for a
    # retired stand-in the game does not fill in this link
    lay({"src/b.cpp": "#if GAME_BUILD\n\n" + STANDOWN_RECORD + "#endif\n"})
    own_gb, own_no = own(True), own(False)
    el_gb = link.stand_in_elsewhere(["g_484b38", "g_none"], True, root=root)
    el_no = link.stand_in_elsewhere(["g_484b38", "g_none"], False, root=root)
    where = "src/b.cpp:3, GAME_BUILD=1"
    if el_gb != {"g_484b38": where} or el_no != {"g_484b38": where}:
        fails.append("stand_in_elsewhere: %r with GAME_BUILD first, %r without" % (el_gb, el_no))
    choice = link.stand_in_choice
    picks = (
        ("asked twice, one offered, one the game fills, one nowhere",
         choice(["g_484b38", "g_offered", "g_484b38", "g_none"], ["g_offered"], own_gb, {}),
         (["g_offered"], ["g_484b38"], ["g_none"])),
        ("offered, and the game fills it in this link", choice(["g_484b38"], ["g_484b38"], own_gb, {}),
         ([], ["g_484b38"], [])),
        ("offered, the game fills it only in the other build", choice(["g_484b38"], ["g_484b38"], own_no, el_no),
         (["g_484b38"], [], [])),
        ("retired (not offered), the game fills it only in the other build", choice(["g_484b38"], [], own_no,
                                                                                    el_no),
         ([], ["g_484b38"], [])),
        ("not offered, filled nowhere", choice(["g_484b38"], [], {}, {}), ([], [], ["g_484b38"])),
    )
    for what, got, want in picks:
        if got != want:
            fails.append("stand_in_choice, %s: %r (expected %r)" % (what, got, want))
    away = link.stand_in_own_line("g_484b38", False, [], own_no, el_no)
    here_words = link.stand_in_own_line("g_484b38", True, ["g_484b38"], own_gb, {})
    if not away.startswith("--stand-in g_484b38: left out: ") or \
            any(part not in away for part in ("retired", where, "without GAME_BUILD", "nothing fills it")):
        fails.append("the words for a retired stand-in the game does not fill in this link: %r" % away)
    if "retired" in here_words or "src/b.cpp:3" not in here_words:
        fails.append("the words for an offered stand-in the game fills: %r" % here_words)
    if link.stand_in_own_answers([], True, root=root) != {}:
        fails.append("no name asked still found something")
    defined = [(c, link.game_build_defined(c)) for c in
               (["-DGAME_BUILD=1"], ["-DGAME_BUILD"], ["-DGAME_BUILD=0"], ["-DGAME_BUILD=1", "-UGAME_BUILD"], [],
                ["-DGAME_BUILD_OTHER=1"])]
    if [d for _, d in defined] != [True, True, False, False, False, False]:
        fails.append("game_build_defined: %r" % defined)
    shutil.rmtree(root)
    here = link.stand_in_elsewhere(["g_484b38"] + [n for n in link.stand_ins_offered() if n != "g_484b38"], True)
    if fails:
        return failed("standown: " + "; ".join(fails))
    return passed("standown: a start-up registration's record that takes a stand-in global's address is found with "
                  "its place (src/*.cpp, include/*.h), look-alikes are not, the #if GAME_BUILD, #if !GAME_BUILD, #else "
                  "and #if 0 parts and the link's files are followed, and the words name the place; each name asked is "
                  "kept, left out or refused by the rule; this tree's game source fills %s" % (
                      ", ".join("%s itself (%s)" % kv for kv in sorted(here.items())) or
                      "none of the stand-ins' globals (and not the retired g_484b38) itself"))
