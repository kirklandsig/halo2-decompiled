"""The Windows link's own parts, with no Windows program run."""

import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import time
import types

import version_resource

from .case import ROOT, failed, fresh, passed, small_link


def check_version_resource(link):
    """the details a Windows build with a name shows (port/link/version_resource.py), read back block by block: every length
    must fit in the one around it."""
    data = version_resource.version_info("test build 12", "game.exe")
    fails, seen = [], {}

    def walk(at, end, path):
        while at + 6 < end:
            size, value, text = struct.unpack_from("<HHH", data, at)
            key_end = at + 6
            while data[key_end:key_end + 2] != b"\0\0":
                key_end += 2
            key, body = data[at + 6:key_end].decode("utf-16-le"), (key_end + 2 + 3) & ~3
            if size < 6 or at + size > end:
                return fails.append("%s: %d bytes at %d, past the end %d" % (path + key, size, at, end))
            value *= 2 if text else 1
            seen[path + key] = data[body:body + value]
            walk((body + value + 3) & ~3, at + size, path + key + "/")
            at = (at + size + 3) & ~3

    walk(0, len(data), "")
    names = "VS_VERSION_INFO/StringFileInfo/040904b0/"
    texts = {k[len(names):]: v.decode("utf-16-le").rstrip("\0") for k, v in seen.items() if k.startswith(names)}
    fixed = struct.unpack("<4I", seen.get("VS_VERSION_INFO", b"").ljust(16, b"\0")[:16])
    if (texts.get("ProductVersion"), texts.get("OriginalFilename")) != ("test build 12", "game.exe"):
        fails.append("the texts are %s" % texts)
    if fixed[0] != 0xFEEF04BD or fixed[2] != 12:
        fails.append("the numbers are %s" % (fixed,))
    if seen.get("VS_VERSION_INFO/VarFileInfo/Translation") != struct.pack("<HH", 0x409, 1200):
        fails.append("the language is not named")
    print("%s version details: a Windows build's name, read back from the resource%s" %
          ("FAIL" if fails else "ok  ", ": " + "; ".join(fails) if fails else ""))
    return 1 if fails else 0


def game_defines(text, name, demangled):
    """Whether the game's source (text) defines a name an image lacks: a function by its body, a variable by a line that names
    it; a variable only under a C++ name (a C name with no body in the source may be a C library's)."""
    word = re.escape(re.findall(r"[A-Za-z_]\w*", demangled.split("(")[0])[-1])
    if re.search(r"(?m)^[^\s/#*][^;{}()]*\b%s\s*\([^;{}]*\)\s*\{" % word, text):
        return True
    return name.startswith("?") and "(" not in demangled and \
        re.search(r"(?m)^[^\s/#*][^;(){}]*\b%s\b" % word, text) is not None


def check_windows_names(link, probe, out, jobs):
    """The Windows image linked with each C library DLL, the older one (msvcrt) among them, from the port's own files alone
    and by the link's own steps (WindowsLink): every name it lacks must be one the game's source defines. A name the C library
    lacks is so found in the round that brings it, without a build of the whole game. Then once more with a port file in which
    the compiler makes a call of cbrt, which the older library lacks too and no port file gives: it must be named, for msvcrt
    alone. That second link keeps every other object, and its log must still hold the command that built each one:
    port/online's tests compile their own file with it."""
    options = link.read_options(["--compiler", "clang", "--windows", "--reuse", "--jobs", str(jobs)])
    if not probe.windows_tools() or not probe.windows_dll_dir(options):
        return passed("winnames: skipped (no lld-link and its tools, or no folder of DLLs)")
    wout = out / "winnames"
    wout.mkdir(parents=True, exist_ok=True)
    text = "\n".join(p.read_text(errors="replace") for p in sorted((ROOT / "src").glob("*.cpp")))
    wrong = []

    def lacked(sources):
        """{name: (demangled, who refers to it, the C libraries)}, or None and a line"""
        table = wout / "windows" / "undefined.tsv"
        if table.exists():
            table.unlink()
        options.windows_source = sources
        windows = link.WindowsLink(small_link(wout, args=options, symbols=link.Symbols({}), doubled_known={}, missing_known={},
                                              grouping=argparse.Namespace(group_of=lambda name: ("runtime", "?"))))
        windows.make()
        lines = list(windows.words())
        windows.files.write_log()
        images = [wout / "windows" / ("image-%s.exe" % l) for l in probe.WINDOWS_C_LIBRARIES]
        if not table.exists() or not all(i.exists() for i in images):
            wrong.append("no image: %s" % " ".join(lines)[-600:])
            return {}
        rows = [r.split("\t") for r in table.read_text().splitlines()[1:]]
        return dict((r[2], (r[1], r[4], r[6])) for r in rows if not game_defines(text, r[2], r[1]))

    def not_logged(scratch):
        """The built port files the link's log has no compile command of (scratch: {port file: the file built in its place})"""
        ran = [l.split() for l in (wout / "windows" / "link.log").read_text(errors="replace").splitlines()
               if l.startswith("$ ")]
        logged = set(w[w.index("-c") + 1] for w in ran if "-c" in w[:-1])
        rows = [r.split("\t") for r in (wout / "windows" / "port-files.tsv").read_text().splitlines()[1:]]
        return sorted(r[0] for r in rows if r[1] == "built" and scratch.get(r[0], r[0]) not in logged)
    for name, (demangled, refs, libraries) in sorted(lacked([]).items()):
        wrong.append("%s, which %s refers to, is in no object, not the game's, and not in %s" % (
            demangled, refs, libraries))
    if not wrong:
        planted = wout / "pad-cbrt.c"
        planted.write_text((ROOT / "port" / "link" / "pad.c").read_text() +
                           "\ndouble port_link_test_cbrt(double x) { return __builtin_cbrt(x); }\n")
        got = lacked(["port/link/pad.c=%s" % planted])
        if [(d, r, l) for d, r, l in got.values()] != [("cbrt", "port/link/pad.c", "msvcrt")]:
            wrong.append("a compiler's call of cbrt in a port file is not told: %s" % got)
        silent = not_logged({"port/link/pad.c": str(planted)})
        kept = "# kept from an earlier build" in (wout / "windows" / "link.log").read_text(errors="replace")
        if silent or not kept:
            wrong.append("a relink's log has no command of %s" % ", ".join(silent[:5]) if silent else
                         "the second link kept no object")
        planted.unlink()
    if wrong:
        return failed("winnames: %s" % "; ".join(wrong)[:1500])
    return passed("winnames: the Windows images of the port's own files alone, for msvcrt.dll and for ucrtbase.dll, lack "
                  "no name but the game's own; a compiler's call of cbrt put into one file is named, for msvcrt.dll alone; the "
                  "log of a link that keeps the objects still has the command that built each")


def not_made_fails(link):
    """What is wrong with the status of a link whose --windows made no program, though no name is missing (link.py's
    NOT_MADE_STATUS); a missing name's own status comes first."""
    fails = []
    for not_made, missing, wanted in (([], [], 0), (["image-msvcrt.exe"], [], link.NOT_MADE_STATUS),
                                      (["image-msvcrt.exe"], ["_tls_index"], link.MISSING_STATUS)):
        ended = types.SimpleNamespace(args=argparse.Namespace(allow_missing=False, allow_apart=False), joined=[], not_joined=[],
                                      lack_refused=False, doubled_wrong=[], windows_missing=missing, windows_lacking=[],
                                      must_be_whole=True, windows_not_made=not_made)
        got = link.end_status(ended, False)[1]
        if got != wanted:
            fails.append("programs not made %s, names missing %s: status %s, not %d" % (not_made, missing, got, wanted))
    return fails


def check_windows_missing(link, out):
    """A name the port's own files refer to that a Windows image lacks gets a line of its own under the image's line
    (windows_port_missing, on made-up rows of windows/undefined.tsv) and fails the Windows step unless --allow-missing
    (windows_missing_line; link.py's MISSING_STATUS, apart from its other statuses)."""
    fails = []
    rows = [link.Missing(*row, "", "") for row in (
        ("platform", "port_thread_slot", "_port_thread_slot", ["port/runtime/threads.c", "port/runtime/windows/start.c"],
         "no object or import library defines it"),
        ("game-not-emitted", "game_function", "_game_function", ["src/unknown_000100.cpp"],
         "src/unknown_000100.cpp defines it in the Linux link; its COFF object does not"),
        ("runtime", "_tls_index", "__tls_index", ["src/a.cpp", "port/runtime/threads.c"],
         "no object or import library of this link defines it"))]
    got = link.windows_port_missing("image-msvcrt.exe", rows)
    if [n for n, line in got] != ["port_thread_slot", "_tls_index"]:
        fails.append("windows_port_missing named %s (expected the two a port file refers to)" % [n for n, l in got])
    elif not got[0][1].startswith("    missing from image-msvcrt.exe: port_thread_slot (platform), referred to by "
                                  "port/runtime/threads.c, port/runtime/windows/start.c; ") or \
            "src/a.cpp" in got[1][1] or "referred to by port/runtime/threads.c;" not in got[1][1]:
        fails.append("windows_port_missing's lines: %r" % [line for n, line in got])
    refused = link.windows_missing_line(["_tls_index", "port_thread_slot"], False)
    allowed = link.windows_missing_line(["_tls_index"], True)
    if not refused.startswith("windows link: failed, names missing: 2 names") or \
            "exits with %d" % link.MISSING_STATUS not in refused or link.MISSING_FLAG not in refused:
        fails.append("windows_missing_line, refused: %r" % refused)
    if "failed" in allowed or link.MISSING_FLAG not in allowed or "1 name the port's" not in allowed:
        fails.append("windows_missing_line, allowed: %r" % allowed)
    if link.MISSING_STATUS in (0, link.LEFT_OUT_STATUS, link.INTERRUPT_STATUS, link.TIME_STATUS):
        fails.append("MISSING_STATUS %d is another status's" % link.MISSING_STATUS)
    fails += not_made_fails(link)
    if fails:
        return failed("winmissing: " + "; ".join(fails))
    return passed("winmissing: of 3 names an image lacks, the 2 a port file refers to each on a line of its own (the "
                  "game file's own referrer left out of the line); the step's line says failed and link.py's status %d "
                  "without %s, and only names them with it; a program not made for another reason ends it with %d" % (
                      link.MISSING_STATUS, link.MISSING_FLAG, link.NOT_MADE_STATUS))


def check_windows(link, probe, out):
    """The Windows mode's own parts, without a Windows program run: windows_elf_name (a COFF object's name as the ELF objects
    spell it), windows_map and windows_where on a made-up map, the stand-ins' report read back by WINDOWS_MISSING_RE; then,
    with clang's Windows target and an nm that reads COFF, the stand-ins object (each missing function and global under its
    exact name, only the write, the exit and the image base undefined) and port/link/start.cpp's main under each object
    format's name."""
    names = [("_memcpy", "memcpy"), ("_Sleep@4", "_Sleep@4"), ("@port_fast@8", "@port_fast@8"),
             ("?port_test@@YAXXZ", "?port_test@@YAXXZ"), ("__imp__Sleep@4", "_Sleep@4"),
             ("__imp__printf", "printf"), ("__imp_?port_test@@YAXXZ", "?port_test@@YAXXZ")]
    wrong = [(c, link.windows_elf_name(c), e) for c, e in names if link.windows_elf_name(c) != e]
    if wrong:
        return failed("windows: COFF names as ELF names: %s" % wrong)
    map_file = out / "windows-test.map"
    map_file.write_text(" Address  Publics by Value              Rva+Base       Lib:Object\n\n"
                        " 0001:00000000       _port_first                00401000     first.obj\n"
                        " 0001:00000040       ?port_second@@YAXXZ        00401040     second.obj\n"
                        " 0002:00000000       _port_data                 00402000     first.obj\n")
    rows, owner = link.windows_map(map_file)
    keys = [a for a, n in rows]
    where = link.windows_where(rows, keys, {"?port_second@@YAXXZ": "void port_second(void)"}, 0x401044)
    if len(rows) != 3 or owner.get("_port_data") != "first.obj" or where != "void port_second(void)+0x4" \
            or "outside" not in link.windows_where(rows, keys, {}, 0x400000):
        return failed("windows: the map read back: %s, %s, %s" % (rows, owner, where))
    # the crash report's callers: the call forms a return address follows, and a made-up image's bytes read by relative
    # address
    forms = {"0000e811223344": True,           # call rel32
             "0000000000ffd0": True,           # call eax
             "0000000000ff10": True,           # call [eax]
             "000000ff542408": True,           # call [esp+8]
             "00000000ff55fc": True,           # call [ebp-4]
             "00ff1500104000": True,           # call [disp32]
             "ff148500104000": True,           # call [eax*4+disp32]
             "00ff9600010000": True,           # call [esi+disp32]
             "00000000000000": False,
             "8b45088945fc90": False,          # moves and a nop
             "0000000000ffe0": False,          # jmp eax
             "0000000000ff30": False,          # push [eax]
             "00e81122334455": False,          # a call that ends a byte early
             "0000e8112233": False}            # too few bytes
    wrong = [h for h, want in forms.items() if link.follows_call(bytes.fromhex(h)) != want]
    image = bytearray(0x600)
    image[0:2] = b"MZ"
    struct.pack_into("<I", image, 0x3c, 0x80)
    image[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<H", image, 0x86, 1)                       # one section
    struct.pack_into("<H", image, 0x94, 0xe0)                    # the optional header's size
    image[0x178:0x17d] = b".text"
    struct.pack_into("<IIII", image, 0x180, 0x100, 0x1000, 0x200, 0x400)
    image[0x420:0x425] = bytes.fromhex("e800000000")             # a call; its return address 0x1025
    pe_file = out / "windows-test-image.exe"
    pe_file.write_bytes(bytes(image))
    read = link.pe_reader(pe_file)
    not_pe = link.pe_reader(map_file)
    pe_file.unlink()
    if wrong or read is None or not link.follows_call(read(0x1025 - 7, 7)) or \
            link.follows_call(read(0x1030 - 7, 7)) or read(0x3000, 7) != b"" or not_pe is not None:
        return failed("windows: the crash report's callers: call forms read wrong %s; the made-up image %s" % (
            wrong, "not read" if read is None else "return address 0x1025 %s, 0x1030 %s, outside %r, "
            "a map file read as an image: %s" % (link.follows_call(read(0x1025 - 7, 7)),
                                                 link.follows_call(read(0x1030 - 7, 7)), read(0x3000, 7),
                                                 not_pe is not None)))
    callers_said = " (%d call forms and %d other byte runs told apart, a made-up image's return address " \
        "read through its section table)" % (sum(forms.values()), len(forms) - sum(forms.values()))
    said = "port link: missing platform: port_test(long) [?port_test@@YGXJ@Z]\n" \
           "port link: called from 0x00401234 (image base 0x00400000)\n"
    m = link.WINDOWS_MISSING_RE.search(said)
    if not m or m.group(1, 2, 3, 4, 5) != ("platform", "port_test(long)", "?port_test@@YGXJ@Z", "00401234",
                                           "00400000"):
        return failed("windows: the stand-ins' report is not read back: %s" % (m.groups() if m else None))
    # --windows-desktop: the command and the batch file that start the image on a desktop of Wine's own with no display
    # driver, a percent sign in the folder's name doubled for cmd; the status read back; the size
    rdir = out / "windows desktop %run"
    cmd, batch, text = link.windows_desktop_start("wine", rdir / "image-run.exe", rdir, "800x600", "port-test")
    zdir = "Z:" + str(rdir).replace("/", "\\")
    qdir = zdir.replace("%", "%%")
    want_cmd = ["wine", "explorer", "/desktop=port-test,800x600,null", "cmd", "/c", zdir + "\\start.bat"]
    want_text = "@echo off\r\ncd /d \"%s\"\r\n\"%s\\image-run.exe\" > \"%s\\stdout.txt\" 2> \"%s\\stderr.txt\"\r\n" \
                "echo status %%errorlevel%% > \"%s\\status.txt\"\r\n" % ((qdir,) * 5)
    statuses = [(link.windows_desktop_status(t), want) for t, want in
                (("status 5 \r\n", 5), ("status -1073741510 \r\n", 0xC000013A), ("", None), ("status \r\n", None))]
    sizes = [(z, bool(link.WINDOWS_DESKTOP_SIZE_RE.match(z)), want) for z, want in
             (("1920x1080", True), ("800x600", True), ("0x600", False), ("800X600", False), ("800x600x2", False),
              ("800", False))]
    if cmd != want_cmd or batch != rdir / "start.bat" or text != want_text \
            or any(got != want for got, want in statuses) or any(got != want for z, got, want in sizes) \
            or not link.WINDOWS_DESKTOP_SIZE_RE.match(link.WINDOWS_DESKTOP_SIZE):
        return failed("windows: the desktop start: %s; %r; %s; %s" % (cmd, text, statuses, sizes))
    nm = link.find_tool("llvm-nm")
    functions = [("_port_missing_c", "port_missing_c", "platform"),
                 ("_port_missing_std@8", "port_missing_std", "platform"),
                 ("?port_missing@@YIXJ@Z", "void __fastcall port_missing(long)", "game-no-source")]
    globals_ = [("?port_missing_global@@3JA", 16), ("_port_missing_array", 4096)]
    src, obj = out / "windows-stand-ins.c", out / "windows-stand-ins.obj"
    src.write_text(link.windows_standins_text(functions, globals_))
    q = link.run(["clang", "--target=i686-pc-windows-msvc", "-O1", "-w", "-c", str(src), "-o", str(obj)]) \
        if nm else None
    if q is None or (q.returncode != 0 and re.search(r"unknown target|No available targets", q.stderr)):
        return passed("windows: COFF names as ELF names (%d), the map read back, the desktop start's command, batch file "
                      "and status, the crash report's callers%s; the stand-ins and the start-up for a COFF "
                      "target: skipped (no %s)" % (
                          len(names), callers_said, "llvm-nm" if not nm else "Windows target in clang"))
    if q.returncode != 0:
        return failed("windows: the stand-ins do not compile: %s" % q.stderr[-500:])
    defined, undefined = link.coff_symbols_of(nm, [obj])[obj]
    want = set(n for n, d, g in functions) | set(n for n, size in globals_)
    allowed = set(["__write", "__imp__ExitProcess@4", "___ImageBase"])
    if not want <= defined or not undefined <= allowed:
        return failed("windows: the stand-ins object defines %s of %s and leaves %s undefined (allowed: %s)" % (
            sorted(want & defined), sorted(want), sorted(undefined), sorted(allowed)))
    mains = {}
    for key, target in (("ELF", "i686-linux-gnu"), ("COFF", "i686-pc-windows-msvc")):
        sobj = out / ("windows-start-%s.o" % key)
        # the host's C headers stand in for Windows's, as in the probe's msvc targets; of the game's headers it
        # reads one, by a name in quotes
        dirs = [f for d in probe.host_include_dirs() if "/lib/gcc/" not in d for f in ("-idirafter", d)]
        q = link.run(["clang++", "--target=" + target, "-fms-extensions", "-w", "-iquote", "include"] +
                     (dirs if key == "COFF" else []) + ["-c", "port/link/start.cpp", "-o", str(sobj)])
        if q.returncode != 0:
            return failed("windows: port/link/start.cpp does not compile for %s: %s" % (target, q.stderr[-500:]))
        d, _ = link.coff_symbols_of(nm, [sobj])[sobj]
        mains[key] = sorted(n for n in d if n in ("main", "_main"))
    if mains != {"ELF": ["main"], "COFF": ["_main"]}:
        return failed("windows: port/link/start.cpp's main by object format: %s" % mains)
    return passed("windows: COFF names as ELF names (%d), the map read back, the desktop start's command, batch file and "
                  "status, the crash report's callers%s; the stand-ins for a COFF target define %d "
                  "functions and %d globals under their "
                  "names and leave only %s undefined; port/link/start.cpp defines main in an ELF object, _main in a "
                  "COFF one" % (len(names), callers_said, len(functions), len(globals_),
                                ", ".join(sorted(undefined))))


# check_windows_work: a host process that stands in for the Windows run's Wine process: it maps a made-up image file from its
# first byte (as Wine maps the image) with the run's own setting in its environment, and sets the word at WINWORK_OFFSET (the
# counter's place) to 1, 2 and 3, 0.3 s apart
WINWORK_OFFSET = 0x1000

WINWORK_CHILD = r"""
import mmap, struct, sys, time
f = open(sys.argv[1], "rb")
m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_COPY)
time.sleep(0.6)
for i in range(3):
    struct.pack_into("<I", m, %d, i + 1)
    time.sleep(0.3)
time.sleep(0.4)
""" % WINWORK_OFFSET

WINWORK_GAME = r"""
/* generated by port/link/link_test.py: a game file that calls the work call twice */
void __stdcall port_test_work(void);
void __cdecl port_test_game(void)
{
	port_test_work();
	port_test_work();
}
"""

WINWORK_PORT = r"""
/* generated by port/link/link_test.py: the work call's definition, as a port file gives it */
void __stdcall port_test_work(void)
{
}
"""


def check_windows_work(link, probe, out):
    """The Windows run's own parts, with no Windows program run: windows_run_env, windows_end_kind, windows_work_call on COFF
    objects (with clang's Windows target, llvm-nm, llvm-objcopy and lld-link), windows_progress_fields (with the probe's
    Windows C command), windows_image_process and WindowsProgressReader on a host process, and child_subreaper."""
    # the settings the Windows program gets as Z: paths
    env = link.windows_run_env({"HALO2_PORT_XBE": "/srv/player/game.xbe", "HALO2_PORT_DRIVE_D": "/data",
                                "HALO2_PORT_GAMEPAD_SCRIPT": "/s/pad.txt", "HALO2_PORT_FRAME_FILE": "rel/f.bmp",
                                "HALO2_PORT_ROOT": "Z:/r", "HALO2_PORT_OTHER": "/x", "HOME": "/srv/player"})
    want = {"HALO2_PORT_XBE": "Z:/srv/player/game.xbe", "HALO2_PORT_DRIVE_D": "Z:/data",
            "HALO2_PORT_GAMEPAD_SCRIPT": "Z:/s/pad.txt", "HALO2_PORT_FRAME_FILE": "rel/f.bmp",
            "HALO2_PORT_ROOT": "Z:/r", "HALO2_PORT_OTHER": "/x", "HOME": "/srv/player"}
    # the window's settings: a key script and a library named by a host path; a library named by its file or "system" stays as
    # it is; the window's state file and key map file, a file named without a folder left alone
    window = [link.windows_run_env({"HALO2_PORT_WINDOW_KEY_SCRIPT": "/s/keys.txt",
                                    "HALO2_PORT_WINDOW_LIBRARY": "/l/SDL2.dll"}),
              link.windows_run_env({"HALO2_PORT_WINDOW_LIBRARY": "SDL2.dll"}),
              link.windows_run_env({"HALO2_PORT_WINDOW_LIBRARY": "system"}),
              link.windows_run_env({"HALO2_PORT_WINDOW_STATE_FILE": "/t/window-state.txt",
                                    "HALO2_PORT_WINDOW_MAP_FILE": "/t/keys.map"}),
              link.windows_run_env({"HALO2_PORT_WINDOW_STATE_FILE": "window-state.txt",
                                    "HALO2_PORT_WINDOW_MAP_FILE": "Z:/t/keys.map"})]
    window_want = [{"HALO2_PORT_WINDOW_KEY_SCRIPT": "Z:/s/keys.txt", "HALO2_PORT_WINDOW_LIBRARY": "Z:/l/SDL2.dll"},
                   {"HALO2_PORT_WINDOW_LIBRARY": "SDL2.dll"}, {"HALO2_PORT_WINDOW_LIBRARY": "system"},
                   {"HALO2_PORT_WINDOW_STATE_FILE": "Z:/t/window-state.txt",
                    "HALO2_PORT_WINDOW_MAP_FILE": "Z:/t/keys.map"},
                   {"HALO2_PORT_WINDOW_STATE_FILE": "window-state.txt", "HALO2_PORT_WINDOW_MAP_FILE": "Z:/t/keys.map"}]
    if env != want or window != window_want:
        return failed("winwork: the settings as the Windows program gets them: %s; the window's: %s" % (env, window))
    # the "ended" row's kind, in the order the status row's words are chosen
    kinds = [(a, link.windows_end_kind(*a[:6]), a[6]) for a in (
        (True, True, True, True, 5, True, "missing function"), (False, True, True, True, 5, True, "fault"),
        (False, False, True, True, 5, True, "interrupt"), (False, False, False, True, None, True, "no status"),
        (False, False, False, False, link.WINDOWS_TIME_STATUS, False, "time limit"),
        (False, False, False, False, 0, True, "time limit"), (False, False, False, False, 1, False, "exit"))]
    if any(got != w for a, got, w in kinds):
        return failed("winwork: the ended row's kinds: %s" % [(got, w) for a, got, w in kinds if got != w])
    said = ["3 host-path settings as Z: paths (HALO2_PORT_XBE among them), a relative one and the others left alone; "
            "the window's key script and library as Z: paths, a library named by its file or 'system' left alone, "
            "its state file and key map file as Z: paths",
            "%d ended kinds" % len(kinds)]
    # the counting entry in a COFF link
    nm, objcopy, lld = link.find_tool("llvm-nm"), link.find_tool("llvm-objcopy"), link.find_tool("lld-link")
    wdir = fresh(out / "winwork")
    game_c, port_c = wdir / "game.c", wdir / "port.c"
    game_c.write_text(WINWORK_GAME)
    port_c.write_text(WINWORK_PORT)
    game_o, port_o = wdir / "game.obj", wdir / "port.obj"
    qs = [link.run(["clang", "--target=i686-pc-windows-msvc", "-c", str(c), "-o", str(o)])
          for c, o in ((game_c, game_o), (port_c, port_o))] if nm and objcopy and lld else []
    if not qs or any(q.returncode != 0 and re.search(r"unknown target|No available targets", q.stderr) for q in qs):
        said.append("the COFF counting entry skipped (no %s)" % (
            "llvm-nm, llvm-objcopy or lld-link" if not qs else "Windows target in clang"))
    else:
        if any(q.returncode for q in qs):
            return failed("winwork: the made-up files do not compile: %s" % " ".join(q.stderr[-300:] for q in qs))

        def wrun(cmd, **kw):
            return link.run([str(c) for c in cmd], **kw)
        swap, entry, note = link.windows_work_call(wdir / "plan", wrun, nm, [game_o], [port_o], work="port_test_work")
        copy = wdir / "plan" / "work-call" / "game.obj"
        if swap != {game_o: copy} or entry != [wdir / "plan" / "work-call" / "work-call.obj"] or \
                "_port_test_work@0" not in note:
            return failed("winwork: the plan: %s, %s, %s" % (swap, entry, note))
        copy_def, copy_undef = link.coff_symbols_of(nm, [copy])[copy]
        game_def, game_undef = link.coff_symbols_of(nm, [game_o])[game_o]
        entry_def, entry_undef = link.coff_symbols_of(nm, [entry[0]])[entry[0]]
        names = ("_" + link.WORK_ENTRY, "_" + link.WORK_COUNTER)
        if copy_undef != {names[0]} or game_undef != {"_port_test_work@0"} or copy_def != game_def or \
                entry_def != set(names) or entry_undef != {"_port_test_work@0"}:
            return failed("winwork: the names: copy %s / %s, game object %s / %s, entry %s / %s" % (
                sorted(copy_def), sorted(copy_undef), sorted(game_def), sorted(game_undef), sorted(entry_def),
                sorted(entry_undef)))
        image = wdir / "image.exe"
        q = link.run([lld, "/NOLOGO", "/MACHINE:X86", "/NODEFAULTLIB", "/SUBSYSTEM:CONSOLE", "/ENTRY:port_test_game",
                      "/MAP:" + str(image.with_suffix(".map")), "/OUT:" + str(image), str(port_o), str(entry[0]),
                      str(copy)])
        rows, owner = link.windows_map(image.with_suffix(".map"))
        if q.returncode or owner.get(names[1]) != "work-call.obj" or owner.get(names[0]) != "work-call.obj":
            return failed("winwork: the image with the entry: exit %s, %s; map %s" % (
                q.returncode, (q.stdout + q.stderr)[-300:], sorted(owner.items())[:8]))
        unread = link.windows_work_call(wdir / "plan2", wrun, nm, [game_o], [], work="port_test_work")
        uncalled = link.windows_work_call(wdir / "plan3", wrun, nm, [game_o], [port_o], work="port_test_other")
        if unread[:2] != ({}, []) or "none of its names (_port_test_work@0)" not in unread[2] or \
                uncalled[:2] != ({}, []) or "no game object calls port_test_other" not in uncalled[2] or \
                (wdir / "plan2" / "work-call").exists():
            return failed("winwork: a plan with no definition %s; with no caller %s" % (unread, uncalled))
        said.append("the COFF counting entry: the caller's copy names the entry, the entry jumps to the work "
                    "call, a linked image's map has both names; none with no definition or no caller")
    # the devices' fields as the Windows build lays them out, from a made-up map
    names = sorted(set("_" + f[5] for f in link.PROGRESS_FIELDS))
    bases = dict((n, 0x500000 + 0x100000 * i) for i, n in enumerate(names))
    got, note = link.windows_progress_fields(probe, wdir / "fields", [(a, n) for n, a in bases.items()])
    part, part_note = link.windows_progress_fields(probe, wdir / "fields2", [(bases[names[0]], names[0])])
    want = [f[0] for f in link.PROGRESS_FIELDS]
    bad = [g for g in got if not any(bases[n] <= g[1] < bases[n] + 0x100000 for n in names) or
           g[2] not in ("<I", "<Q") or (g[2] == "<Q" and g[1] % 8)]
    if [g[0] for g in got] != want or note or bad or not part_note.startswith("not read: ") or \
            len(part) + len(part_note[len("not read: "):].split(", ")) != len(want) or \
            link.coff_section(wdir / "fields" / "progress" / "graphics-offsets.c", ".data") is not None:
        return failed("winwork: the devices' fields for Windows: %s (%s); with one object in the map %s (%s); bad %s" % (
            got, note, part, part_note, bad))
    said.append("the devices' %d fields as the Windows build lays them out (%s), the others named as not "
                "read when the map lacks their object" % (len(got), ", ".join(
                    "%s +%#x" % (g[0], g[1] % 0x100000) for g in got)))
    # the run's process found by its setting and its mapped image, and its counter read
    image_file, other_file = wdir / "image-run.exe", wdir / "other.exe"
    image_file.write_bytes(b"MZ" + bytes(2 * WINWORK_OFFSET - 2))
    other_file.write_bytes(b"MZ" + bytes(2 * WINWORK_OFFSET - 2))
    marker = "HALO2_PORT_ROOT=Z:" + str(wdir / "run" / "root")
    t0 = time.monotonic()
    reader = link.WindowsProgressReader(image_file, marker, [(link.WORK_LABEL, link.WINDOWS_BASE + WINWORK_OFFSET,
                                                              "<I")], t0)
    reader.start()
    child = subprocess.Popen([sys.executable, "-I", "-c", WINWORK_CHILD, str(image_file)],
                             env=dict(os.environ, HALO2_PORT_ROOT=marker.split("=", 1)[1]))
    found = None
    for _ in range(40):
        found = link.windows_image_process(image_file, marker)
        if found:
            break
        time.sleep(0.05)
    wrong_marker = link.windows_image_process(image_file, "HALO2_PORT_ROOT=Z:/no/such/run")
    wrong_image = link.windows_image_process(other_file, marker)
    child.wait()
    reader.join(5)
    reader.stop()
    values = [v[0] for t, v in reader.rows]
    summary = link.progress_summary([(link.WORK_LABEL, link.WINDOWS_BASE + WINWORK_OFFSET, "<I")], reader.rows)[0]
    first = next((t for t, v in reader.rows if v[0]), None)
    if not found or found[0] != child.pid or wrong_marker or wrong_image or not values or values[-1] != 3 or \
            values != sorted(values) or first is None or first < 0.5 or "3 calls by the end" not in summary:
        return failed("winwork: the run's process %s (want pid %d), with another setting %s, another image %s; "
                      "read %s (%s); %s" % (found, child.pid, wrong_marker, wrong_image, reader.rows, reader.problem,
                                            summary))
    said.append("a stand-in for the run's process found by its setting and its mapped image (not by another "
                "setting or image), its counter read while it ran: %s" % summary)
    # an orphan comes to link.py while it is the orphans' parent
    if link.child_subreaper(True):
        try:
            q = subprocess.run(["sh", "-c", "sleep 1 & echo $!"], capture_output=True, text=True)
            orphan = int(q.stdout.split()[0])
            with open("/proc/%d/stat" % orphan) as f:
                st = f.read()
            parent = int(st[st.rindex(")") + 2:].split()[1])
        except (OSError, ValueError, IndexError) as e:
            orphan, parent = None, str(e)
        finally:
            link.child_subreaper(False)
        reaped = False
        if orphan:
            try:
                reaped = os.waitpid(orphan, 0)[0] == orphan
            except ChildProcessError:
                pass
        if parent != os.getpid() or not reaped:
            return failed("winwork: an orphan's parent %s (want %d), reaped here %s" % (parent, os.getpid(), reaped))
        said.append("an orphan came to this process while it was the orphans' parent")
    else:
        said.append("the orphans' parent skipped (the host does not take it)")
    shutil.rmtree(wdir, ignore_errors=True)
    return passed("winwork: " + "; ".join(said))
