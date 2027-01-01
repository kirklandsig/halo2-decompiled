"""Check how the linker makes a Windows program and how it starts and reads a run, without running a Windows program.

Start with check_windows_names, which links the port's own files. check_windows_missing covers the report on missing
names and check_windows_stand_ins the code that takes their place. check_windows_work covers the counter in front of
the game's sound work call. check_windows_map and check_return_addresses read the linker's map and a program's code.
For a run, start with check_windows_process, where a host process stands in for Wine's.

port/link/link_test.py runs these checks. Case in case.py passes the arguments by the names of the parameters. link finds a
name in any module of port/linker, and out is the test's folder. probe is port/probe.py as a module, and jobs is how many
files are compiled at once. A check returns its number of failures."""

import argparse
import os
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import time
import types

import app_icon
import source_tree
import version_resource

from .case import ROOT, failed, fresh, passed, small_link, verdict


def check_version_resource(link):
    """Check the version details that a Windows build with a name shows (port/link/version_resource.py).
    The resource is read back block by block, and every length must fit in the one around it. A block begins with three
    numbers of two bytes: its length, the length of its value and whether the value is a text. Its key and its value follow.
    The length of a text counts letters of two bytes, any other value's counts bytes. The fixed numbers begin with the
    signature 0xFEEF04BD, and the third is 12 for the version 0.12.0.0. The language 0x409 is English, and the code page
    1200 is UTF-16."""
    data = version_resource.version_info("test build 12", "game.exe")
    fails, seen = [], {}

    def walk(at, end, path):
        while at + 6 < end:
            size, value_size, is_text = struct.unpack_from("<HHH", data, at)
            key_end = at + 6
            while data[key_end:key_end + 2] != b"\0\0":
                key_end += 2
            key, body = data[at + 6:key_end].decode("utf-16-le"), (key_end + 2 + 3) & ~3
            if size < 6 or at + size > end:
                return fails.append("%s: %d bytes at %d, past the end %d" % (path + key, size, at, end))
            value_size *= 2 if is_text else 1
            seen[path + key] = data[body:body + value_size]
            walk((body + value_size + 3) & ~3, at + size, path + key + "/")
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
    return verdict("version details", fails, "a Windows build's name, read back from the resource")


def resources(program):
    """The resources of a Windows program, {(type, name): data}. A resource in several languages gives its last one.
    They lie in the section .rsrc as a tree of tables: by type, then by name, then by language. A table has 16 bytes in
    front, the last four of them the numbers of its entries with a name and with a number. An entry is a key and an offset
    in the section. With the top bit set the offset leads to a further table, without it to the address and the size of the
    data."""
    # The number at 0x3C is the place of the program's header. The header has the number of sections at 6 and the size of its
    # optional part at 20. That part begins at 24. The section table follows it, with 40 bytes per section.
    header, = struct.unpack_from("<I", program, 0x3C)
    sections, = struct.unpack_from("<H", program, header + 6)
    optional, = struct.unpack_from("<H", program, header + 20)
    rows = [struct.unpack_from("<8s4I", program, header + 24 + optional + 40 * k) for k in range(sections)]
    start, base = [(offset, address) for name, _, address, _, offset in rows if name == b".rsrc\0\0\0"][0]
    found = {}

    def walk(at, path):
        named, numbered = struct.unpack_from("<HH", program, start + at + 12)
        for k in range(named + numbered):
            key, to = struct.unpack_from("<II", program, start + at + 16 + 8 * k)
            if to >> 31:
                walk(to & 0x7FFFFFFF, path + (key,))
            else:
                address, size = struct.unpack_from("<II", program, start + to)
                found[path[:2]] = program[start + address - base:][:size]

    walk(0, ())
    return found


def icon_faults(image):
    """What is wrong with the icon in a linked image. Windows finds the list (type 14) and, by its numbers, the images (type 3)."""
    found, (listed, images) = resources(image.read_bytes()), app_icon.windows_icon()
    wanted = {(14, 1): listed, **{(3, number): data for number, data in enumerate(images, 1)}}
    return ["%s: resource %d of type %d is not the icon's (port/link/app_icon.py)" % (image.name, name, kind)
            for (kind, name), data in wanted.items() if found.get((kind, name)) != data]


def game_defines(text, name, demangled):
    """Whether the game's source (text) defines a name an image lacks: a function by its body, a variable by a line that names
    it; a variable only under a C++ name (a C name with no body in the source may be a C library's)."""
    word = re.escape(re.findall(r"[A-Za-z_]\w*", demangled.split("(")[0])[-1])
    if re.search(r"(?m)^[^\s/#*][^;{}()]*\b%s\s*\([^;{}]*\)\s*\{" % word, text):
        return True
    return name.startswith("?") and "(" not in demangled and \
        re.search(r"(?m)^[^\s/#*][^;(){}]*\b%s\b" % word, text) is not None


class PortFilesForWindows:
    """The Windows image linked with each C library DLL, from the port's own files alone and by the link's own steps."""

    def __init__(self, link, probe, options, folder):
        self.link, self.probe, self.options, self.folder = link, probe, options, folder / "windows"
        self.out, self.game_source = folder, "\n".join((ROOT / path).read_text(errors="replace") for path in source_tree.sources())
        self.scratch = {}                   # {port file: the file built in its place}

    def lacked(self, sources=()):
        """Link the images and return the names that they lack and that the game's source does not define.
        The result is {linker's name: (readable name, the files that refer to it, the C libraries whose image lacks it)}.
        sources maps a port file to the file built in its place.
        The names come from windows/undefined.tsv. Its columns used here are 1 symbol, 2 mangled, 4 referenced by
        and 6 missing with."""
        table = self.folder / "undefined.tsv"
        table.unlink(missing_ok=True)
        self.scratch = dict(sources)
        self.options.windows_source = ["%s=%s" % pair for pair in self.scratch.items()]
        windows = self.link.WindowsLink(small_link(self.out, args=self.options, symbols=self.link.Symbols({}), doubled_known={},
                                                   missing_known={}, grouping=argparse.Namespace(group_of=lambda name: ("runtime", "?"))))
        windows.make()
        lines = list(windows.words())
        windows.files.write_log()
        if not table.exists() or not all((self.folder / ("image-%s.exe" % name)).exists() for name in self.probe.WINDOWS_C_LIBRARIES):
            raise SystemExit("winnames: no image: %s" % " ".join(lines)[-600:])
        rows = [r.split("\t") for r in table.read_text().splitlines()[1:]]
        return dict((r[2], (r[1], r[4], r[6])) for r in rows if not game_defines(self.game_source, r[2], r[1]))

    def log(self):
        return (self.folder / "link.log").read_text(errors="replace")

    def not_logged(self):
        """The port files whose compile command the link's log lacks."""
        ran = [line.split() for line in self.log().splitlines() if line.startswith("$ ")]
        logged = set(words[words.index("-c") + 1] for words in ran if "-c" in words[:-1])
        rows = [r.split("\t") for r in (self.folder / "port-files.tsv").read_text().splitlines()[1:]]
        return sorted(r[0] for r in rows if r[1] == "built" and self.scratch.get(r[0], r[0]) not in logged)


def check_windows_names(link, probe, out, jobs):
    """Check that the Windows images of the port's own files lack only names that the game's source defines.
    There is one image for each C library, the older msvcrt and ucrtbase. This finds a name that a C library lacks
    without a build of the whole game. Each image must also hold the program's icon.

    A second link takes a port file in which the compiler makes a call of cbrt. msvcrt lacks cbrt and no port file gives
    it, so the link must name it, for msvcrt alone. That link keeps every other object. Its log must still hold the
    command that built each one, because port/online's tests compile their own file with it."""
    options = link.read_options(["--compiler", "clang", "--windows", "--reuse", "--jobs", str(jobs)])
    if not probe.windows_tools() or not probe.windows_dll_dir(options):
        return passed("winnames: skipped (no lld-link and its tools, or no folder of DLLs)")
    folder = out / "winnames"
    folder.mkdir(parents=True, exist_ok=True)
    made = PortFilesForWindows(link, probe, options, folder)
    faults = ["%s, which %s refers to, is in no object, not the game's, and not in %s" % row for _, row in sorted(made.lacked().items())]
    for name in probe.WINDOWS_C_LIBRARIES:
        faults += icon_faults(made.folder / ("image-%s.exe" % name))
    if faults:
        return verdict("winnames", faults, "")
    file, planted = "port/link/disc_copy.c", folder / "disc-copy-cbrt.c"
    planted.write_text((ROOT / file).read_text() + "\ndouble port_link_test_cbrt(double x) { return __builtin_cbrt(x); }\n")
    got = made.lacked(sources={file: str(planted)})
    if list(got.values()) != [("cbrt", file, "msvcrt")]:
        faults.append("a compiler's call of cbrt in a port file is not told: %s" % got)
    if made.not_logged():
        faults.append("a relink's log has no command of %s" % ", ".join(made.not_logged()[:5]))
    if "# kept from an earlier build" not in made.log():
        faults.append("the second link kept no object")
    planted.unlink()
    return verdict("winnames", faults, "the Windows images of the port's own files alone, for msvcrt.dll and for ucrtbase.dll, lack "
                   "no name but the game's own and hold the icon; a compiler's call of cbrt put into one file is named, for msvcrt.dll alone; the "
                   "log of a link that keeps the objects still has the command that built each")


def not_made_fails(link):
    """Return what is wrong with the exit statuses that end_status gives for made-up links.
    Each row holds the reason why no Windows program is made, the missing names, the differences between the Linux and
    the Windows program, and the status expected. A program that is not made gives WINDOWS_STATUS. Two programs that can
    drift apart in a network game give DIFFER_STATUS. A missing name comes before both and gives MISSING_STATUS."""
    fails = []
    for not_made, missing, differ, wanted in (
            ("", [], [], 0), ("", [], ["floor on Linux, ceil on Windows"], link.DIFFER_STATUS),
            ("the linker's reason", [], [], link.WINDOWS_STATUS),
            ("the linker's reason", [], ["floor on Linux, ceil on Windows"], link.WINDOWS_STATUS),
            ("the linker's reason", ["_tls_index"], ["floor on Linux, ceil on Windows"], link.MISSING_STATUS)):
        ended = types.SimpleNamespace(args=argparse.Namespace(allow_missing=False, allow_apart=False), joined=[], not_joined=[],
                                      lack_refused=False, doubled_wrong=[], windows_missing=missing, windows_lacking=[],
                                      must_be_whole=True, windows_not_made=not_made, differ=differ)
        got = link.end_status(ended, False)[1]
        if differ:
            lines = {}
            ended.tell = lines.__setitem__
            ended.interrupted, ended.compiled_after, ended.seconds = [], 0, lambda: 0
            link.say_ending(ended, got)
            if differ[0] not in lines["differ"] or "good by itself" in lines["differ"]:
                fails.append(lines["differ"])
        if got != wanted:
            fails.append("not made: %r, names missing %s, apart: %s: status %s, not %d" % (not_made, missing, differ, got, wanted))
    return fails


def check_windows_missing(link, out):
    """Check the report on names that a Windows image lacks and the port's own files refer to.
    windows_port_missing gets made-up rows of windows/undefined.tsv. It must give each such name a line of its own, which
    goes under the image's line. windows_missing_line must say that the Windows step failed and that link.py exits with
    MISSING_STATUS, unless --allow-missing is given. That status must differ from link.py's other statuses.
    not_made_fails checks which status a link ends with."""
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
                  "without %s, and only names them with it; a program not made for another reason ends it with %d, and two "
                  "that can drift apart with %d" % (
                      link.MISSING_STATUS, link.MISSING_FLAG, link.WINDOWS_STATUS, link.DIFFER_STATUS))


def check_coff_spelling(link):
    """A COFF object's name as the ELF objects spell it (windows_elf_name)."""
    names = [("_memcpy", "memcpy"), ("_Sleep@4", "_Sleep@4"), ("@port_fast@8", "@port_fast@8"),
             ("?port_test@@YAXXZ", "?port_test@@YAXXZ"), ("__imp__Sleep@4", "_Sleep@4"),
             ("__imp__printf", "printf"), ("__imp_?port_test@@YAXXZ", "?port_test@@YAXXZ")]
    return verdict("coff spelling", ["%s gives %s, expected "
                                     "%s" % (name, link.windows_elf_name(name), want) for name, want in names
                                     if link.windows_elf_name(name) != want], "%d names" % len(names))


def check_windows_map(link, out):
    """The linker's map read back: each name's address and object, and the name that an address lies in."""
    file = out / "windows-test.map"
    file.write_text(" Address  Publics by Value              Rva+Base       Lib:Object\n\n"
                    " 0001:00000000       _port_first                00401000     first.obj\n"
                    " 0001:00000040       ?port_second@@YAXXZ        00401040     second.obj\n"
                    " 0002:00000000       _port_data                 00402000     first.obj\n")
    rows, owner = link.windows_map(file)
    file.unlink()
    code = link.WindowsCode(rows, 0x10000)
    places = [code.place(0x10000 + address) for address in (0x401044, 0x400000)]
    right = len(rows) == 3 and owner.get("_port_data") == "first.obj" and places == ["void __cdecl port_second(void)+0x4", None]
    return verdict("windows map", [] if right else ["%s, %s, %s" % (rows, owner, places)], "names, addresses and objects read back, "
                   "and an address of the program where Windows had moved it")


# seven bytes, and whether they end in a call, so that a return address follows them
CALL_FORMS = {"0000e811223344": True,           # call rel32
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
              "00e81122334455": False}          # a call that ends a byte early


def check_return_addresses(link, out):
    """Which words of a stack are return addresses, by the call in front of them, read from the program's file."""
    code, faults = link.WindowsCode([]), []
    for form, want in CALL_FORMS.items():
        code.read = lambda address, size, given=bytes.fromhex(form): given if size == 7 else b"\0"
        if (code.call_before(0x1000) is not None) != want:
            faults.append("%s: %s" % (form, code.call_before(0x1000)))
    image = bytearray(0x600)
    image[0:2] = b"MZ"
    struct.pack_into("<I", image, 0x3c, 0x80)
    image[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<H", image, 0x86, 1)                       # one section
    struct.pack_into("<H", image, 0x94, 0xe0)                    # the optional header's size
    # The section's name, then its size in memory (0x100), its address (0x1000), its size in the file (0x200)
    # and its offset there (0x400).
    image[0x178:0x17d] = b".text"
    struct.pack_into("<IIII", image, 0x180, 0x100, 0x1000, 0x200, 0x400)
    struct.pack_into("<I", image, 0x19c, 0x60000020)             # code, executed, read
    image[0x420:0x425] = bytes.fromhex("e800000000")             # a call; its return address is 0x1025
    file, other = out / "windows-test-image.exe", out / "windows-test-image.txt"
    file.write_bytes(bytes(image))
    other.write_text("no program")
    code, none = link.WindowsCode([], 0, file), link.WindowsCode([], 0, other)
    calls = [code.call_before(link.WINDOWS_BASE + at) for at in (0x1025, 0x1030, 0x3000)]
    if calls != [("direct", link.WINDOWS_BASE + 0x1025), None, None] or none.call_before(link.WINDOWS_BASE + 0x1025):
        faults.append("a made-up program's bytes are not read, or a text file's are: %s" % calls)
    file.unlink()
    other.unlink()
    return verdict("return addresses", faults, "%d forms of a call and %d other runs of bytes told apart, a program's read "
                   "through its section table" % (sum(CALL_FORMS.values()), len(CALL_FORMS) - sum(CALL_FORMS.values())))


def check_windows_desktop(link, out):
    """Check how --windows-desktop starts the program on a desktop of Wine's own with no display driver.
    The command and the batch file's text must be right, with each percent sign in the folder's name doubled for the batch
    file. The program's status must be read back from what the batch file writes. Of the sizes only one such as 800x600 is
    taken."""
    folder, faults = out / "windows desktop %run", []
    command, batch, text = link.windows_desktop_start("wine", folder / "image-run.exe", folder, "800x600", "port-test")
    zdir = "Z:" + str(folder).replace("/", "\\")
    if command != ["wine", "explorer", "/desktop=port-test,800x600,null", "cmd", "/c", zdir + "\\start.bat"] or \
            batch != folder / "start.bat":
        faults.append("the command %s, the batch file %s" % (command, batch))
    if text != "@echo off\r\ncd /d \"%s\"\r\n\"%s\\image-run.exe\" > \"%s\\stdout.txt\" 2> \"%s\\stderr.txt\"\r\n" \
            "echo status %%errorlevel%% > \"%s\\status.txt\"\r\n" % ((zdir.replace("%", "%%"),) * 5):
        faults.append("the batch file's text %r" % text)
    for said, want in (("status 5 \r\n", 5), ("status -1073741510 \r\n", 0xC000013A), ("", None), ("status \r\n", None)):
        if link.windows_desktop_status(said) != want:
            faults.append("%r reads %s" % (said, link.windows_desktop_status(said)))
    for size, want in ((link.WINDOWS_DESKTOP_SIZE, True), ("1920x1080", True), ("800x600", True), ("0x600", False), ("800X600", False),
                       ("800x600x2", False), ("800", False)):
        if bool(link.WINDOWS_DESKTOP_SIZE_RE.match(size)) != want:
            faults.append("the size %s is %staken" % (size, "not " if want else ""))
    return verdict("windows desktop", faults, "the command, the batch file, the status read back and the sizes taken")


def check_windows_stand_ins(link, out):
    """Check the stand-ins, which take the place of the functions and globals that a Windows program lacks.
    Their object must define each one under its exact name. It may ask the system only for the write, the exit, the program's
    base and strlen, since clang can turn a loop that finds the length of a text into a call of strlen. The report that a
    stand-in prints must be read back (WINDOWS_MISSING_RE)."""
    said = link.WINDOWS_MISSING_RE.search("port link: missing platform: port_test(long) [?port_test@@YGXJ@Z]\n"
                                          "port link: called from 0x00401234 (image base 0x00400000)\n")
    faults = [] if said and said.group(1, 2, 3, 4, 5) == ("platform", "port_test(long)", "?port_test@@YGXJ@Z", "00401234", "00400000") \
        else ["their report is not read back: %s" % (said and said.groups(),)]
    nm, file = link.find_tool("llvm-nm"), out / "windows-stand-ins.c"
    functions = [("_port_missing_c", "port_missing_c", "platform"), ("_port_missing_std@8", "port_missing_std", "platform"),
                 ("?port_missing@@YIXJ@Z", "void __fastcall port_missing(long)", "game-no-source")]
    variables = [("?port_missing_global@@3JA", 16), ("_port_missing_array", 4096)]
    file.write_text(link.windows_standins_text(functions, variables))
    p = link.run(["clang", "--target=i686-pc-windows-msvc", "-O1", "-w", "-c", str(file), "-o", str(file.with_suffix(".obj"))])
    if not nm or re.search(r"unknown target|No available targets", p.stderr):
        return verdict("windows stand-ins", faults, "their report is read back; the object skipped (no llvm-nm or no Windows "
                                                    "target)")
    if p.returncode:
        return failed("windows stand-ins: they do not compile: %s" % p.stderr[-500:])
    defined, asked = link.coff_symbols_of(nm, [file.with_suffix(".obj")])[file.with_suffix(".obj")]
    want, allowed = set(row[0] for row in functions + variables), \
        {"__write", "__imp__ExitProcess@4", "___ImageBase", "_strlen"}
    if not want <= defined or not asked <= allowed:
        faults.append("the object defines %s of %s and asks for %s (allowed: %s)" % (
            sorted(want & defined), sorted(want), sorted(asked), sorted(allowed)))
    return verdict("windows stand-ins", faults, "%d functions and %d globals under their names, and only %s asked for; their "
                   "report is read back" % (len(functions), len(variables), ", ".join(sorted(asked))))


def check_start_names(link, probe, out):
    """port/link/start.cpp has its main under each object format's name."""
    nm = link.find_tool("llvm-nm")
    if not nm:
        return passed("start names: skipped (no llvm-nm)")
    # the host's C headers stand in for Windows's, as in the probe's msvc targets; of the game's headers it reads one, by a
    # name in quotes
    headers = [word for d in probe.host_include_dirs() if "/lib/gcc/" not in d for word in ("-idirafter", d)]
    folders = [word for folder in source_tree.include_folders() for word in ("-iquote", folder)]
    got = {}
    for target, more in (("i686-linux-gnu", []), ("i686-pc-windows-msvc", headers)):
        obj = out / ("start-%s.o" % target)
        p = link.run(["clang++", "--target=" + target, "-fms-extensions", "-w"] + folders + more + [
            "-c", "port/link/start.cpp", "-o", str(obj)])
        got[target] = p.stderr[-500:] if p.returncode else sorted(link.coff_symbols_of(nm, [obj])[obj][0] & {"main", "_main"})
        obj.unlink(missing_ok=True)
    return verdict("start names", [] if got == {"i686-linux-gnu": ["main"], "i686-pc-windows-msvc": ["_main"]} else ["%s" % got],
                   "port/link/start.cpp defines main in an ELF object, _main in a COFF one")


# WINWORK_CHILD is the program that check_windows_process starts in the place of the run's Wine process. It maps a made-up
# image file from its first byte, as Wine maps the image, and has the run's own setting in its environment. It sets the word
# at WINWORK_OFFSET, the counter's place, to 1, 2 and 3, 0.3 s apart.
# WINWORK_GAME and WINWORK_PORT are the two source files of check_windows_work.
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


def check_windows_settings(link):
    """The run's settings as the Windows program gets them (windows_run_env): a host's path is one on drive Z:, and anything else
    stays as it is: a relative path, a library named by its file or "system", a path that is one of Windows' already.
    None in a row means that the settings must come back as they were given."""
    faults = []
    for given, want in (
            ({"HALO2_PORT_XBE": "/srv/player/game.xbe", "HALO2_PORT_DRIVE_D": "/data", "HALO2_PORT_GAMEPAD_SCRIPT": "/s/pad.txt"},
             {"HALO2_PORT_XBE": "Z:/srv/player/game.xbe", "HALO2_PORT_DRIVE_D": "Z:/data", "HALO2_PORT_GAMEPAD_SCRIPT": "Z:/s/pad.txt"}),
            ({"HALO2_PORT_FRAME_FILE": "rel/f.bmp", "HALO2_PORT_ROOT": "Z:/r", "HALO2_PORT_OTHER": "/x", "HOME": "/srv/player"}, None),
            ({"HALO2_PORT_WINDOW_KEY_SCRIPT": "/s/keys.txt", "HALO2_PORT_WINDOW_LIBRARY": "/l/SDL2.dll"},
             {"HALO2_PORT_WINDOW_KEY_SCRIPT": "Z:/s/keys.txt", "HALO2_PORT_WINDOW_LIBRARY": "Z:/l/SDL2.dll"}),
            ({"HALO2_PORT_WINDOW_LIBRARY": "SDL2.dll"}, None), ({"HALO2_PORT_WINDOW_LIBRARY": "system"}, None),
            ({"HALO2_PORT_WINDOW_STATE_FILE": "/t/window-state.txt", "HALO2_PORT_WINDOW_MAP_FILE": "/t/keys.map"},
             {"HALO2_PORT_WINDOW_STATE_FILE": "Z:/t/window-state.txt", "HALO2_PORT_WINDOW_MAP_FILE": "Z:/t/keys.map"}),
            ({"HALO2_PORT_WINDOW_STATE_FILE": "window-state.txt", "HALO2_PORT_WINDOW_MAP_FILE": "Z:/t/keys.map"}, None)):
        got = link.windows_run_env(dict(given))
        if got != (want or given):
            faults.append("%s gives %s" % (given, got))
    return verdict("windows settings", faults, "a host's path is given as one on drive Z:, and nothing else is changed")


def check_windows_end_kind(link):
    """Check the words that windows_end_kind gives for each way a Windows run ends.
    Each row holds its arguments in order (missing, crashed, interrupted, waited_out, status, said_still), then the words
    expected. Where several hold, the first in that order counts."""
    kinds = [(link.windows_end_kind(*how), want) for *how, want in (
        (True, True, True, True, 5, True, "missing function"), (False, True, True, True, 5, True, "fault"),
        (False, False, True, True, 5, True, "interrupt"), (False, False, False, True, None, True, "no status"),
        (False, False, False, False, link.WINDOWS_TIME_STATUS, False, "time limit"),
        (False, False, False, False, 0, True, "time limit"), (False, False, False, False, 1, False, "exit"))]
    return verdict("windows end", ["%s, expected %s" % pair for pair in kinds if pair[0] != pair[1]], "%d kinds told apart" % len(kinds))


def check_windows_work(link, out):
    """Check how a Windows link counts the game's sound work calls (windows_work_call).
    The sound work call is the game's call for a sound update. The link copies each game object that makes it and points
    the copy's call at the counting entry, which adds one to a counter and jumps to the call's own function.
    The copy must ask for the entry alone and the entry for the function. The map of a linked program must have the names of
    the entry and of the counter. With no definition or no caller there is no entry, and the words say why."""
    nm, lld = link.find_tool("llvm-nm"), link.find_tool("lld-link")
    if not (nm and lld and link.find_tool("llvm-objcopy")):
        return passed("windows work: skipped (no llvm-nm, llvm-objcopy or lld-link)")
    folder, objects = fresh(out / "windows-work"), []
    for name, text in (("game", WINWORK_GAME), ("port", WINWORK_PORT)):
        (folder / (name + ".c")).write_text(text)
        objects.append(folder / (name + ".obj"))
        p = link.run(["clang", "--target=i686-pc-windows-msvc", "-c", str(folder / (name + ".c")), "-o", str(objects[-1])])
        if re.search(r"unknown target|No available targets", p.stderr):
            return passed("windows work: skipped (no Windows target in clang)")
        if p.returncode:
            return failed("windows work: the made-up files do not compile: %s" % p.stderr[-300:])
    game, port = objects
    plan = lambda name, defined, work: link.windows_work_call(
        folder / name, lambda cmd, **more: link.run([str(word) for word in cmd], **more), nm, [game], defined, work=work)
    swap, entry, note = plan("plan", [port], "port_test_work")
    copy, entry_file = (folder / "plan" / "work-call" / name for name in ("game.obj", "work-call.obj"))
    if swap != {game: copy} or entry != [entry_file] or "_port_test_work@0" not in note:
        return failed("windows work: the plan: %s, %s, %s" % (swap, entry, note))
    names, faults = ("_" + link.WORK_ENTRY, "_" + link.WORK_COUNTER), []
    read = link.coff_symbols_of(nm, [copy, game, entry_file])
    if read[copy] != (read[game][0], {names[0]}) or read[game][1] != {"_port_test_work@0"} or \
            read[entry_file] != (set(names), {"_port_test_work@0"}):
        faults.append("the names (defined, asked for): %s" % dict((obj.name, pair) for obj, pair in read.items()))
    image = folder / "image.exe"
    p = link.run([lld, "/NOLOGO", "/MACHINE:X86", "/NODEFAULTLIB", "/SUBSYSTEM:CONSOLE", "/ENTRY:port_test_game",
                  "/MAP:%s" % image.with_suffix(".map"), "/OUT:%s" % image, str(port), str(entry_file), str(copy)])
    owner = link.windows_map(image.with_suffix(".map"))[1]
    if p.returncode or [owner.get(name) for name in names] != ["work-call.obj"] * 2:
        faults.append("the program with the entry: exit %s, %s; map %s" % (
            p.returncode, (p.stdout + p.stderr)[-300:], sorted(owner.items())[:8]))
    for what, defined, work, why in (("no definition", [], "port_test_work", "none of its names (_port_test_work@0)"),
                                     ("no caller", [port], "port_test_other", "no game object calls port_test_other")):
        swap, entry, note = plan(what, defined, work)
        if swap or entry or why not in note or (folder / what / "work-call").exists():
            faults.append("with %s: %s, %s, %s" % (what, swap, entry, note))
    shutil.rmtree(folder)
    return verdict("windows work", faults, "the caller's copy names the entry, the entry jumps to the work call, and a linked "
                   "program's map has both; none with no definition or no caller")


def check_windows_fields(link, probe, out):
    """Check that windows_progress_fields finds where the port's counters lie in a Windows program, by a made-up map.
    The counters whose object the map lacks must be named as not read."""
    folder = fresh(out / "windows-fields")
    names = sorted({"_" + field.variable for field in link.PROGRESS_FIELDS})
    bases = dict((name, 0x500000 + 0x100000 * i) for i, name in enumerate(names))
    got, note = link.windows_progress_fields(probe, folder / "all", [(at, name) for name, at in bases.items()])
    part, part_note = link.windows_progress_fields(probe, folder / "one", [(bases[names[0]], names[0])])
    want, faults = [field.label for field in link.PROGRESS_FIELDS], []
    astray = [g for g in got if not any(base <= g[1] < base + 0x100000 for base in bases.values()) or
              g[2] not in ("<I", "<Q") or g[2] == "<Q" and g[1] % 8]
    if [g[0] for g in got] != want or note or astray:
        faults.append("%s (%s); astray %s" % (got, note, astray))
    if not part_note.startswith("not read: ") or len(part) + len(part_note[len("not read: "):].split(", ")) != len(want):
        faults.append("with one object in the map %s (%s)" % (part, part_note))
    if link.coff_section(folder / "all" / "progress" / "graphics-offsets.c", ".data") is not None:
        faults.append("a source file is read as an object")
    # A short table loses the whole folder. Extra bytes beyond the last complete pair are padding.
    field = link.PROGRESS_FIELDS[0]
    pair = struct.pack("<II", 12, 4)
    for table, expected in ((pair[:-1], []), (pair + b"\0", [(12, 4)])):
        with link.replaced(run=lambda command: types.SimpleNamespace(returncode=0), coff_section=lambda *args: table):
            if link.windows_field_offsets(probe, field.folder, [field], folder) != expected:
                faults.append("wrong offsets for %d bytes" % len(table))
    shutil.rmtree(folder)
    return verdict("windows fields", faults, "%d counters as the Windows build lays them out (%s), the others named as not read "
                   "when the map lacks their object" % (len(got), ", ".join("%s +%#x" % (g[0], g[1] % 0x100000) for g in got)))


def check_windows_process(link, out):
    """The Windows run's process, found by its setting and its mapped program and by nothing else, and its counter read while it
    runs; a host process stands in for Wine's."""
    folder = fresh(out / "windows-process")
    image, other = folder / "image-run.exe", folder / "other.exe"
    for file in (image, other):
        file.write_bytes(b"MZ" + bytes(2 * WINWORK_OFFSET - 2))
    root, field = "Z:" + str(folder / "run" / "root"), (link.WORK_LABEL, link.WINDOWS_BASE + WINWORK_OFFSET, "<I")
    marker = "HALO2_PORT_ROOT=" + root
    reader = link.WindowsProgressReader(image, marker, [field], time.monotonic())
    reader.start()
    child = subprocess.Popen([sys.executable, "-I", "-c", WINWORK_CHILD, str(image)], env=dict(os.environ, HALO2_PORT_ROOT=root))
    found, until = None, time.monotonic() + 2
    while not found and time.monotonic() < until:
        found = link.windows_image_process(image, marker)
        time.sleep(0.05)
    others = [link.windows_image_process(image, "HALO2_PORT_ROOT=Z:/no/such/run"), link.windows_image_process(other, marker)]
    child.wait()
    reader.join(5)
    reader.stop()
    values = [v[0] for _, v in reader.rows]
    first = next((seconds for seconds, v in reader.rows if v[0]), None)
    summary = link.progress_summary([field], reader.rows)[0]
    right = found and found[0] == child.pid and not any(others) and values and values[-1] == 3 and values == sorted(values) and \
        first is not None and first >= 0.5 and "3 calls by the end" in summary
    shutil.rmtree(folder)
    return verdict("windows process", [] if right else ["found %s (want pid %d), with another setting and another program %s; "
                   "read %s (%s); %s" % (found, child.pid, others, reader.rows, reader.problem, summary)],
                   "found by its setting and its mapped program, its counter read while it ran: %s" % summary)


def check_orphans(link):
    """Check that child_subreaper makes this process the parent of its orphaned descendants.
    A program on a desktop of Wine's own is such an orphan, and a system may let link.py read only its descendants'
    memory."""
    if not link.child_subreaper(True):
        return passed("orphans: skipped (the host has no such parent)")
    try:
        p = subprocess.run(["sh", "-c", "sleep 1 & echo $!"], capture_output=True, text=True)
        orphan = int(p.stdout.split()[0])
        stat = pathlib.Path("/proc/%d/stat" % orphan).read_text()
    finally:
        link.child_subreaper(False)
    parent = int(stat[stat.rindex(")") + 2:].split()[1])
    try:
        reaped = os.waitpid(orphan, 0)[0] == orphan
    except ChildProcessError:
        reaped = False
    return verdict("orphans", [] if parent == os.getpid() and reaped else ["the parent is %s (want %d), reaped here %s" % (
        parent, os.getpid(), reaped)], "an orphan came to this process while it was the orphans' parent")


def check_work_names(link, out):
    """Check the diagnostic when none or both of the called spellings have definitions."""
    calls = [("a", "work"), ("b", "_work@0")]
    for definitions, reason in ((set(), "none of its names (_work@0, work) is"),
                                ({"work", "_work@0"}, "2 of its names are")):
        with link.replaced(coff_undefined=lambda *args: calls, coff_symbols_of=lambda *args: {"port": (definitions, set())}):
            got = link.windows_work_call(out, None, None, [], [], work="work")
        if got != ({}, [], "not counted (%s defined by a port object)" % reason):
            return failed("work names: %s" % (got,))
    return passed("work names: no matching definition and ambiguous definitions")
