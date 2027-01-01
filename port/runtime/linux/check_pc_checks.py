"""port/runtime/linux/check_pc_checks.py: runs check-pc.sh, the check of a Linux
PC, on the made-up PCs of check_pc_cases.py, and compares what it says with what
it must say.

Begin at check_pc_checks, which test.py calls for each shell. make_pc makes a
PC, run_case runs the check on it, and problems compares. A PC (pc in the code)
is a dictionary: ORDER of check_pc_cases.py with what the case changes of it.
The comments at ORDER say what each key means. text_problems needs no PC: it
reads the texts in the script itself.

Each PC is a folder that stands in front of the system's places. The check runs
with the small programs of this system that say what the PC is (uname,
ldconfig, getconf, df) replaced by stand-ins, in a folder whose names hold
words that must not come back. Of every run it is checked that the exit status
is right, that each line the case must give is there and every other line is
the one of the PC in order, that the command to install what is missing is
right, and that the text file is what the screen said, plain and with no name
of the user or the folders in it. No program of the PC's own shows a window: a
stand-in for the message program writes down what it was given.
"""

import concurrent.futures
import fcntl
import getpass
import os
import re
import shutil
import socket
import subprocess

import report_cases
from check_pc_cases import (BAD_EXECUTABLE, CASES, CODEC_NAMES, DECODER_WORDS, FOLDER_32, FOLDER_64, INSTEAD, LIBRARIES,
    NO_EXECUTABLE, ORDER, PACK_FOLDER, PACKS, PAD_LINE, SHUT_EXECUTABLE, SYSTEMS, WRONG_COPY, XBOX_KEYS)
from stand_ins import ELF_32, ELF_64, OUT, ROOT, SCRIPTS, script

SCRIPT = SCRIPTS / "check-pc.sh"
# where the game keeps its saves, from the player's home
SAVES_BELOW_HOME = ".local/share/halo2-port"
# a 32-bit form for the processor's 64-bit programs (x32), which a developer's PC can have: of no use to the game
ELF_X32 = ELF_32[:18] + b"\x3e\0" + ELF_32[20:]
# words of the made folders that must not come back
SECRET = "Zyx folder \u0418\u0433\u0440\u044b"
# the failing lines about what a package brings
PACKAGE_LINES = r"in its 32-bit form(\.|:| \(any)|no 32-bit programs' C library|is here, but not what it needs in turn|" \
                r"the processor draws, far|the processor would draw"
LINE_RE = re.compile(r"^  (passed|DID NOT PASS|to know|not checked| {12})\s+(\S.*)$")


def make_system(system, pc):
    """the kernel's and the system's own files"""
    for place in ("etc", "usr/share/vulkan/icd.d", "dev/dri", "dev/input", "proc/bus/input", "sys/bus/pci/devices", "lib"):
        (system / place).mkdir(parents=True)
    if pc["ostree"]:
        (system / "run").mkdir()
        (system / "run/ostree-booted").write_bytes(b"")
    (system / "proc/mounts").write_text("proc /proc proc rw,nosuid 0 0\n/dev/made1 / btrfs %s,relatime 0 0\n"
                                        "/dev/made2 /boot vfat ro,relatime 0 0\n" % ("ro" if pc["fixed"] else "rw"))
    (system / "etc/os-release").write_text(SYSTEMS[pc["system"]])


def make_libraries(system, tools, pc):
    """the libraries in both sizes, the list of them and the loader"""
    listed = ["2 libs found in cache `/etc/ld.so.cache'"]
    for name in LIBRARIES + (("libSDL3.so.0",) if pc["layer"] == "SDL 3" else ()):
        for place, kind, flags in ((FOLDER_64, ELF_64, "libc6,x86-64"), (FOLDER_32, ELF_32, "libc6")):
            if kind == ELF_32 and name in pc["lacks"]:
                continue
            file_name = pc["music"] if kind == ELF_32 and pc["music"] and name == "libavcodec.so.60" else name
            (system / place[1:]).mkdir(parents=True, exist_ok=True)
            words = b"\0libSDL3.so.0\0" if pc["layer"] and "SDL2" in name else b""
            words += PAD_LINE if pc["line"] and pc["line"] in name else b""
            forms = [(file_name, ())]     # the files to write, and what each can play
            if "avcodec" in name:
                forms = [(file_name, pc["decoders"])]
                if pc["another"] and kind == ELF_32:
                    forms.append(pc["another"])
            for form_name, plays in forms:
                words += CODEC_NAMES * ("avcodec" in form_name) + b"".join(DECODER_WORDS[what] for what in plays)
                (system / place[1:] / form_name).write_bytes(kind + words)
                listed.append("\t%s (%s) => %s/%s" % (form_name, flags, place, form_name))
                words = b""
    for name in pc["lacks"] if pc["x32"] else ():
        (system / "libx32").mkdir(exist_ok=True)
        (system / "libx32" / name).write_bytes(ELF_X32)
        listed.insert(1, "\t%s (libc6,x32) => /libx32/%s" % (name, name))
    script(tools / "ldconfig", "cat <<'END'\n%s\nEND\n" % "\n".join(listed) if pc["listed"] else "exit 1\n")
    if pc["loader"] is not None:
        turns = "".join("*/%s) echo '\t%s => not found' ;;\n" % turn for turn in pc["without"].items())
        script(system / "lib/ld-linux.so.2", "[ \"$1\" = --list ] || exit %d\ncase $2 in\n%s*) echo '\tlibc.so.6 => /lib/libc.so.6 "
               "(0xf7d00000)' ;;\nesac\n" % (pc["loader"], turns))


def make_tools(tools, pc):
    """stand-ins for the programs that the check asks"""
    script(tools / "apt-cache", "".join("echo 'libavcodec%s - a library'\n" % number for number in pc["packages"]) or "exit 1\n")
    script(tools / "uname", "echo %s\n" % pc["machine"])
    script(tools / "getconf", "echo %s\n" % pc["library"] if pc["library"] else "exit 1\n")
    script(tools / "df", "echo 'Filesystem 1024-blocks Used Available Capacity Mounted on'\necho '/dev/made 200000000 1 %d 1%% /a'\n"
           % (pc["room"] * 1024))
    # (in KB: 250 MB for each file it is asked about. Asked about the whole folder of the saves, or about d in it, it says 9 GB,
    # as the disc's own files can lie there: the check has to ask about the copies of the maps alone)
    script(tools / "du", "n=0\nfor f\ndo\n\tcase $f in */d | */halo2-port) n=9000000 ;; esac\n\t[ -f \"$f\" ] && "
           "n=$((n + 256000))\ndone\necho \"$n total\"\n")
    script(tools / "zenity", "{ printf '%s\\n' \"$@\"; cat; } > \"$PORT_TEST_SHOWN\"\n")
    script(tools / "kdialog", "{ printf '%s\\n' \"$@\"; cat \"$4\"; } > \"$PORT_TEST_SHOWN\"\n")


def make_cards(system, pc):
    """the graphics cards, their drivers and the right to use them"""
    for number, maker in enumerate(("0x15ad",) + pc["cards"]):
        card = system / "sys/bus/pci/devices" / ("0000:0%d:00.0" % number)
        card.mkdir()
        # the first is no graphics card
        (card / "class").write_text("0x030000\n" if number else "0x020000\n")
        (card / "vendor").write_text(maker + "\n")
    if pc["nvidia"]:
        (system / "proc/driver/nvidia").mkdir(parents=True)
        (system / "proc/driver/nvidia/version").write_text(
            "NVRM version: NVIDIA UNIX x86_64 Kernel Module  %d.95.05  Tue Sep 23 10:11:16 UTC 2025\nGCC version: 14\n" % pc["nvidia"])
    for name in pc["drivers"]:
        # one with its name alone and one with its whole place, as they come
        library = name if name != "libvulkan_lvp.so" else "%s/%s" % (FOLDER_32, name)
        (system / "usr/share/vulkan/icd.d" / (name + ".json")).write_text(
            '{\n    "ICD": {\n        "api_version": "1.4.0",\n        "library_path": "%s"\n    },\n'
            '    "file_format_version": "1.0.0"\n}\n' % library)
    (system / "dev/dri/renderD128").write_bytes(b"")
    (system / "dev/dri/renderD128").chmod(pc["node"])


def make_gamepads(system, pc):
    """the kernel's list of input devices, a keyboard and the case's gamepads, and the event device of each gamepad. A gamepad is
    its event device, that device's rights, and "made" for one that a program shows, or its keys, axes, model and maker. Those
    left out are the usual ones"""
    pads = ["N: Name=\"A keyboard\"\nH: Handlers=sysrq kbd event3 leds\n"]
    for number, (event, mode, *keys) in enumerate(pc["pads"]):
        made = keys == ["made"]
        place = "virtual/input" if made else "pci0000:00/usb1/1-1/input"
        own = [] if made else keys
        buttons, axes, model, maker = own + [XBOX_KEYS, "3003f", 0x5678, 0x1234][len(own):]
        pads.append("I: Bus=0003 Vendor=%04x Product=%04x Version=0111\nN: Name=\"A gamepad\"\nS: Sysfs=/devices/%s/input%d\n"
                    "H: Handlers=%s js%d\nB: KEY=%s\nB: ABS=%s\n" % (maker, model, place, number, event, number, buttons, axes))
        (system / "dev/input" / event).write_bytes(b"")
        (system / "dev/input" / event).chmod(mode)
    (system / "proc/bus/input/devices").write_text("\n".join(pads))


def make_saves(folder, home, tools, pc):
    """what earlier games left, in the player's home or beside the program for a user with none"""
    if pc["home"] != "set":
        script(tools / "getent", "echo 'player:x:1000:1000::%s:/bin/sh'\n" % home if pc["home"] == "listed" else "exit 2\n")
    saves = (folder if pc["home"] == "none" else home) / SAVES_BELOW_HOME
    if pc["log"] or not pc["writes"]:
        saves.mkdir(parents=True)
    if pc["log"]:
        (saves / "log.txt").write_text(pc["log"])
    # (the game keeps cache000 and cache001 in z, the other four in n)
    for i in range(pc["copies"]):
        (saves / "zn"[i > 1]).mkdir(parents=True, exist_ok=True)
        (saves / "zn"[i > 1] / ("cache%03d.map" % i)).write_bytes(b"")
    if not pc["writes"]:
        saves.chmod(0o555)


def answer(line):
    """Return the shell text of a stand-in for the game's program. It says on the standard error that line is wrong with the
    player's copy, and ends with status 1."""
    return "echo \"port link: game data: %s\" >&2; exit 1" % line


SETTING_LINE = "echo 'port runtime: settings: /made/up/settings.txt, line 4: HALO2_PORT_LOG = yes cannot be used' >&2; "
# what the stand-in for the game's program does, by the word a case has for it ("program" in check_pc_cases.py)
PROGRAMS = {
    "starts": "exit 0", "no mark": "exit 0", "no programs": "exit 0",
    "data": "echo 'port build: 5' >&2; " + answer(WRONG_COPY + NO_EXECUTABLE),
    "packs": answer(PACKS).replace("exit 1", "exit 0"),
    "no executable": answer(NO_EXECUTABLE), "other executable": answer(BAD_EXECUTABLE), "shut executable": answer(SHUT_EXECUTABLE),
    "settings": SETTING_LINE + "echo 'port runtime: settings: 20 more lines of that file cannot be used' >&2; exit 0",
    "one setting": SETTING_LINE + "exit 0",
    "a file beside it": "echo 'port runtime: settings: /made/up/settings.txt: the game reads this file, and not the settings.txt beside its "
                        "program. Put your lines into this one' >&2; exit 0",
    "from the image": "echo 'port link: the game plays straight from the image of your disc, which has to stay in its place: /made/up/x.iso' >&2; "
                      "exit 0",
    "no films in the image": "echo 'port link: the image of your disc has no films, and the game leaves them out.' >&2; exit 0",
    "no image": "echo 'port link: x.iso is empty. Copy it again, or make it again from your disc.' >&2; exit 6",
    "memory": "exit 2",
    "refused": "exit 2",   # a kernel that refuses the program makes a shell try it as a script
    "library": "echo \"$0: error while loading shared libraries: libm.so.6: cannot open shared object file: No such file\" >&2; "
               "exit 127",
}


def make_program(folder, tools, pc):
    """Make the stand-in for the game's program and the player's copy. Return their two paths, the arguments the check is started
    with. For the word "nothing" the program's file is not made."""
    program, data = folder / "the game", folder / "copy"
    if pc["copy"] == "an image":
        data.write_bytes(b"")
    else:
        data.mkdir()
    for name in () if pc["copy"] == "an image" else pc["copy"]:
        (data / name).mkdir() if name.lower() == "maps" else (data / name).write_bytes(b"")
    if pc["films"] and data.is_dir():
        (data / "Bink").mkdir()
        (data / "Bink" / "Intro.BIK").write_bytes(b"")
    if pc["beside"] is not None:
        (folder / "libavcodec.so.62").write_bytes(ELF_32 + CODEC_NAMES + b"".join(DECODER_WORDS[what] for what in pc["beside"]))
    if pc["program"] != "nothing":
        script(program, "# GLIBC_2.4 GLIBC_2.%d GLIBC_2.17\n[ \"$HALO2_PORT_DATA_CHECK\" ] && [ -e \"$HALO2_PORT_DRIVE_D\" ] && "
               "[ \"$HALO2_PORT_COPY_IMAGE\" = 0 ] || exit 9\n%s\n"
               % (pc["needs"], PROGRAMS[pc["program"]]))
        if pc["program"] in ("no mark", "no programs"):
            program.chmod(0o644)
        if pc["program"] == "no programs":
            # the mark is there and the system still says that it cannot be started
            script(tools / "ls", "echo '-rwxr-xr-x 1 player player 100 Jan  1 00:00 a program'\n")
    return [str(program), str(data)]


def make_pc(folder, pc):
    """Make the made-up PC: its system's places under folder/system, the stand-ins under folder/bin. Return the arguments the check
    is started with: an empty list when the case gives no program."""
    system, tools, home = folder / "system", folder / "bin", folder / "home"
    make_system(system, pc)
    home.mkdir()
    make_libraries(system, tools, pc)
    make_tools(tools, pc)
    make_cards(system, pc)
    make_gamepads(system, pc)
    make_saves(folder, home, tools, pc)
    return make_program(folder, tools, pc) if pc["program"] else []


def said(text):
    """[(label, words)] of a report's lines, each folded one whole again"""
    lines = []
    for row in text.splitlines():
        m = LINE_RE.match(row)
        if m and m.group(1).strip():
            lines.append([m.group(1), m.group(2)])
        elif m and lines:
            lines[-1][1] += " " + m.group(2)
    return [tuple(line) for line in lines]


def run_case(shell, number, case):
    """makes the case's PC in a folder named by NUMBER and runs the check on it under SHELL. Gives its exit status, what it wrote on
    the screen and on the standard error, the text file (text) and what a message window was given (window)"""
    name, differs, _, _ = case
    pc = dict(ORDER, **differs)
    folder = OUT / shell / ("%02d" % number) / SECRET
    folder.mkdir(parents=True)
    words = make_pc(folder, pc)
    place = folder / "place"
    place.mkdir()
    shutil.copy(SCRIPT, place / "check-pc.sh")
    shown = folder / "shown.txt"
    env = {"HOME": str(folder / "home") if pc["home"] == "set" else "", "PATH": "%s:/usr/bin:/bin" % (folder / "bin"),
           "PORT_PC_CHECK_ROOT": str(folder / "system"), "PORT_TEST_SHOWN": str(shown), "USER": getpass.getuser(), "LANG": "de_DE.UTF-8"}
    if pc["desktop"]:
        env["DISPLAY"] = ":port-test"
    if pc["window"] == "KDE":
        env["XDG_CURRENT_DESKTOP"] = "KDE"
    if pc["xbe"] is True:
        env["HALO2_PORT_XBE"] = str(folder / "elsewhere.xbe")
    if pc["started"] == "a double click" and words:
        # The check gets no arguments. The program lies beside the script,
        # and data-folder.txt says where the copy is, as the game's program
        # writes it down (port/link/first_start.c). An image has a second
        # line there: its length and a sum.
        saves = (place if pc["home"] == "none" else folder / "home") / SAVES_BELOW_HOME
        saves.mkdir(parents=True, exist_ok=True)
        if pc["data"] and not pc["file"]:
            (saves / "data-folder.txt").write_text(words[1] + "\n" + "image 5 1f\n" * os.path.isfile(words[1]))
        shutil.copy(words[0], place / "halo2-port")
        if pc["image copied"]:
            shutil.copytree(words[1], place / "game files")
        words = []
    if pc["file"]:
        saves = folder / "home" / SAVES_BELOW_HOME
        saves.mkdir(parents=True, exist_ok=True)
        (saves / "settings.txt").write_bytes(("\ufeff" + pc["file"].replace("COPY", str(folder / "copy"))).encode())
    command = [shutil.which(shell), "check-pc.sh"] + words
    # with no reader: the null device, or the file of every program's words
    out = open(str(folder / ".xsession-errors") if pc["window"] == "file" else os.devnull, "w") if pc["window"] else subprocess.PIPE
    game = open(str(folder / "home" / SAVES_BELOW_HOME / "log.txt")) if pc["runs"] else None
    if game:
        fcntl.flock(game, fcntl.LOCK_EX)     # as the game holds its log
    p = subprocess.run(command, env=env, cwd=str(place), stdin=subprocess.DEVNULL, text=True, errors="replace", timeout=60,
                       stdout=out, stderr=subprocess.PIPE)
    if game:
        game.close()
    if pc["window"]:
        out.close()
    text = (place / "pc-check.txt").read_text() if (place / "pc-check.txt").exists() else ""
    window = shown.read_text() if shown.exists() else ""
    for home in (folder / "home", folder):
        if (home / SAVES_BELOW_HOME).exists():
            (home / SAVES_BELOW_HOME).chmod(0o755)
    return {"status": p.returncode, "screen": p.stdout, "errors": p.stderr, "text": text, "window": window}


def problems(case, run, order):
    """what is wrong with a case's run; order: the lines of the PC in order"""
    name, differs, lines, packages = case
    pc, wrong = dict(ORDER, **differs), []
    got = said(run["text"])
    if pc["program"] == "data":    # this stand-in has a build name in it
        lines = lines + [("passed", "This is 5.")]
    gone = [begin for label, words in lines for start, begins in INSTEAD if words.startswith(start) for begin in begins]
    if pc["xbe"] or not pc["program"]:
        gone.append("Your copy of the game's exec")  # nothing is said of it
    if not pc["program"]:
        gone.append("Your copy has the game's films")
    want = [line for line in order if not any(line[1].startswith(begin) for begin in gone)]
    if pc["system"] != ORDER["system"]:
        want = [(label, re.sub(r"(processors: ).*\.", r"\1NAME.", words)) for label, words in want]
        got = [(label, re.sub(r"(processors: ).*\.", r"\1NAME.", words)) for label, words in got]
    for label, words in lines:
        found = [line for line in got if line[0] == label and line[1].startswith(words)]
        if len(found) != 1:
            wrong.append("no line, or more than one: %s: %s" % (label, words))
        got = [line for line in got if line not in found]
    wrong += ["a line that must not be: %s: %s" % line for line in got if line not in want]
    wrong += ["a line that lacks: %s: %s" % line for line in want if line not in got]
    failed = sum(1 for label, _ in lines if label == "DID NOT PASS")
    if run["status"] != (1 if failed else 0):
        wrong.append("it ends with %s" % run["status"])
    if ("What did not pass: %d." % failed if failed else "All passed.") not in run["text"]:
        wrong.append("the count at the end")
    if packages and packages + "\n" not in run["text"] or not packages and "What is missing" in run["text"]:
        wrong.append("the packages: %r" % run["text"].split("What is missing", 1)[-1][:300] if "What is missing" in run["text"] else
                     "no packages")
    if ("read-only" in run["text"]) != bool(pc["fixed"]):
        wrong.append("the words on a read-only system")
    if run["errors"]:
        wrong.append("on the standard error: %r" % run["errors"][:300])
    # what the program says of a wrong copy names folders: it is for the eye, and not for the file
    seen, words = run["window"] if pc["window"] else run["screen"], WRONG_COPY.split("\n")[0]
    packs = PACK_FOLDER in " ".join(seen.split())
    if (words in seen) != (pc["program"] == "data") or packs != (pc["program"] == "packs") or \
            "/made/up" in run["text"] or "Map packs: pack 1:" in seen or \
            any(line in seen for line in (NO_EXECUTABLE, BAD_EXECUTABLE, SHUT_EXECUTABLE)):
        wrong.append("the program's own words on the copy")
    if pc["window"]:
        if run["text"].rstrip() not in run["window"] or ("--textbox" if pc["window"] == "KDE" else "--text-info") not in run["window"]:
            wrong.append("the message window's words are not the text's")
    elif not run["screen"].startswith(run["text"]) or not run["text"] or run["window"]:
        wrong.append("the screen's words are not the text's, or a window came")
    try:
        run["text"].encode("ascii")
    except UnicodeEncodeError:
        wrong.append("the text is not plain")
    for word in ("Zyx", str(ROOT), "/home", getpass.getuser(), socket.gethostname()):
        if word and word in run["text"]:
            wrong.append("the text holds a name")
    # (a command to copy is one line, however long)
    if max([len(row) for row in run["text"].splitlines() if not row.startswith("    ")] or [0]) > 100:
        wrong.append("a line of the text is too long")
    return wrong


def text_problems():
    """what is wrong with the texts of check-pc.sh: each failing line has to say what to do next, and the report's head and its
    list of words that are no names have to be the same as in windows/report.h"""
    script = SCRIPT.read_text()
    # (a next step that two lines share stands in a variable, and its text is read here in the variable's place)
    advice = re.search(r'^full_decoder_advice="([^"$]+)"$', script, re.M).group(1)
    # (a line about what a package brings has its next step in the packages' list at the end)
    failing = re.findall(r'\bfailed "((?:[^"\\]|\\.)*)"', script.replace("$full_decoder_advice", advice))
    failing = [text for text in failing if not re.search(PACKAGE_LINES, text)]
    return report_cases.same_texts((SCRIPTS.parent / "windows/report.h").read_text(), script) + \
        report_cases.without_a_step(failing) + (["only %d failing lines were found" % len(failing)] if len(failing) < 14 else [])


def check_pc_checks(shell, names):
    """(what is wrong, how many PCs there were); names: only these cases, or none for all. The PC in order is always there:
    the others are held against its lines"""
    chosen = [(i, case) for i, case in enumerate(CASES) if not names or i == 0 or case[0] in names]
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        runs = list(pool.map(lambda one: run_case(shell, *one), chosen))
    order = said(runs[0]["text"])
    found = []
    if [label for label, _ in order] != ["passed"] * 18:
        found.append("%s: the lines of a PC in order: %s" % (CASES[0][0], order))
    for (_, case), run in zip(chosen, runs):
        wrong = problems(case, run, order)
        if wrong:
            found.append("%s: %s" % (case[0], "; ".join(wrong)))
    return found, len(chosen)
