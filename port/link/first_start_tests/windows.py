"""Test how the Windows program finds the player's copy and an older version's saves under Wine.

Start at check_windows. It runs the cases with simulated dialogs, then calls check_real_windows
to try the system dialogs. build_windows builds both programs and the helpers that answer the dialogs."""

import argparse
import functools
import os
import shutil
import subprocess
import sys
from pathlib import Path

import test_settings
from test_discs import FAR, SECTOR, WHOLE_DISC, game_files, make_folder, make_image, taken
from linker.commands import load_probe

from . import places
from .common import CHOOSER, COPIED, HERE, OUT, QUESTION, ROOT, SAID, SOURCES, ended, image_files, listed, listing
from .damaged import GIVEN_UP, FAILING_DRIVES, check_failing_drives, check_given_up, spoiled

IDOK, IDCANCEL, IDYES, IDNO = 1, 2, 6, 7

PRESS_OK, PRESS_CANCEL, PRESS_YES, PRESS_NO = ("press %d" % button for button in (IDOK, IDCANCEL, IDYES, IDNO))


def windows_path(path):
    return "Z:" + str(path).replace("/", "\\")


def build_windows(port, defines=()):
    """Build first.exe with test dialogs and real.exe with system dialogs.
    Also build ask-test.dll for the test dialogs and player.exe to answer the system dialogs.
    Pass defines to launch_windows.c to select how the player's program is built.
    Return (path to first.exe, Wine command) or (None, reason for skipping the build)."""
    probe = load_probe()
    rt, tools = probe.load_runtime_test(), probe.windows_tools()
    dll_dir = probe.windows_dll_dir(argparse.Namespace(windows_dlls=None))
    wine, why_not = probe.wine_ready() if tools and dll_dir else (None, "no Windows recipe, tools or DLLs")
    if not wine:
        return None, why_not
    out = OUT / "windows"
    out.mkdir()

    def run(cmd):
        return subprocess.run([str(c) for c in cmd], capture_output=True, text=True, cwd=str(ROOT))

    def compile_one(cc, src, name=None):
        """Compile a file and return its object, which has the file's name if it is given no other."""
        obj = out / ((name or Path(src).stem) + ".obj")
        q = run(list(cc) + ["-I.", "-c", src, "-o", obj])
        if q.returncode or ("warning:" in q.stderr and "link" in str(src)):
            print("%s does not compile for Windows:\n%s" % (src, q.stderr[-3000:]))
            sys.exit(2)
        return obj
    port_cc, runtime = probe.WINDOWS_PORT_CC, ROOT / "port" / "runtime"
    # the question and the window for a file: from the test's library, and from the system
    test_dialogs = compile_one(port_cc + ['-DPORT_LINK_WINDOWS_MESSAGES="ask-test.dll"', '-DPORT_LINK_WINDOWS_FILES="ask-test.dll"'],
                               port / "link" / "ask_player.c", "ask_test")
    system_dialogs = compile_one(port_cc, port / "link" / "ask_player.c", "ask_system")
    dialog_library = compile_one(port_cc, HERE / "stand_in_windows.c")
    player = compile_one(port_cc + ['-DCHOOSER="%s"' % CHOOSER, '-DQUESTION="%s"' % QUESTION], HERE / "player_at_windows.c")
    host = [compile_one(rt.WINDOWS_CC, runtime / name) for name in rt.WINDOWS_HOST_LAYER]
    objects = [compile_one(port_cc, port / name) for name in SOURCES if name != "link/ask_player.c"] + \
        [compile_one(port_cc, HERE / "stand_in_game.c")] + host + \
        [compile_one(rt.WINDOWS_CC, runtime / "settings.c"),
         compile_one(rt.WINDOWS_CC + list(defines), runtime / "launch_windows.c")]
    starts, bad = probe.windows_start_objects(out, run)
    if bad:
        sys.exit("the start-up's %s does not compile" % bad)
    c_library = probe.windows_import_libraries(tools, dll_dir, out, run)["msvcrt"][0]
    system = probe.windows_decorated_libraries(tools, dll_dir, out, run, [test_dialogs] + objects + list(starts.values()))[0]
    exe = out / "first.exe"
    begin = ["/ENTRY:" + rt.WINDOWS_ENTRY, starts["start"], starts["msvcrt"]]
    wrap = ["/WRAP:port_host_rename", "/WRAP:port_host_statvfs", "/WRAP:port_disc_read"]
    for words in (begin + wrap + ["/OUT:" + str(exe), test_dialogs] + objects,
                  begin + wrap + ["/OUT:" + str(out / "real.exe"), system_dialogs] + objects,
                  begin + ["/OUT:" + str(out / "player.exe"), player] + host,
                  ["/DLL", "/NOENTRY", "/FORCE:UNRESOLVED", "/OUT:" + str(out / "ask-test.dll"), "/EXPORT:MessageBoxA=_MessageBoxA@16",
                   "/EXPORT:GetOpenFileNameA=_GetOpenFileNameA@4", "/EXPORT:CommDlgExtendedError=_CommDlgExtendedError@0",
                   dialog_library] + host + [starts["msvcrt"]]):
        q = run([tools["lld"]] + probe.WINDOWS_LINK_FLAGS + words + [c_library] + list(system))
        if q.returncode:
            print("the Windows program does not link:\n" + (q.stdout + q.stderr)[-3000:])
            sys.exit(2)
    return exe, wine


class WindowsStarts:
    """A list of starts of a Windows program, each with settings of its own. Wine runs them one after another as one batch file.
    add puts a start in the list and run starts them all. got and went then read what a start left in base under its name.
    roots is {a start's name: the folder that check_windows gives it for the saves}. A case can choose another folder by its
    settings. check_real_windows leaves roots empty."""

    def __init__(self, base):
        self.base, self.count, self.batch, self.roots = base, 0, ["@echo off"], {}

    def add(self, name, program, settings, before=()):
        """Add a start of the program to the batch. before: commands that come first"""
        at = windows_path(self.base / name)
        self.count += 1
        self.batch += ["setlocal"] + ['set "%s=%s"' % pair for pair in settings.items()] + list(before)
        self.batch += ['"%s" > "%s.out" 2> "%s.err" < nul' % (windows_path(program), at, at),
                       'echo %%errorlevel%% > "%s.status"' % at, "endlocal"]

    def run(self, wine, env, *desktop):
        """Run the batch under Wine with a ten-minute timeout for the whole batch."""
        (self.base / "cases.bat").write_bytes(("\r\n".join(self.batch) + "\r\n").encode("ascii"))
        subprocess.run([wine, *desktop, "cmd", "/c", windows_path(self.base / "cases.bat")], cwd=ROOT, env=env, timeout=600,
                       stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    @functools.cache
    def got(self, name):
        """(the status, what it said on each stream, and what the test's own windows wrote down: asked or notes)"""
        def text(end):
            path = self.base / (name + end)
            return path.read_bytes().replace(b"\r", b"").decode("utf-8", "replace") if path.exists() else ""
        return int(text(".status").strip() or -1), text(".out"), text(".err"), text(".asked") or text(".notes")

    def went(self, name, place):
        """whether the start succeeds and standard output has only the main ran line for this folder or image"""
        status, out = self.got(name)[:2]
        return status == 0 and out.replace("\\", "/") == "main ran [%s]\n" % windows_path(place).replace("\\", "/")


def windows_discs(base):
    """Create the disc images, a text file and a game folder for the Windows tests.
    Return the path to the game folder."""
    files = game_files()
    make_image(base / "disc.iso", files)
    make_image(base / "large.iso", files, WHOLE_DISC, far=FAR)
    make_image(base / "cut.iso", files)
    # (60 sectors: the image's head and its lists of files are there, and most of its files are not)
    os.truncate(base / "cut.iso", 60 * SECTOR)
    (base / "notes.txt").write_text("words")
    return make_folder(base / "my game (1)", files)


def older_versions(downloads):
    """An older version of the program with its saves, and one older still, beside the folder of the new one: (new, old)"""
    old = make_folder(downloads / "port 1" / "port 1", {"play.cmd": b"", "drives/u/profile/name": b"mine",
                                                        "drives/n/settings": b"set", "drives/z/cache": b"big"})
    older = make_folder(downloads / "port 0", {"play.cmd": b"", "drives/u/profile/name": b"older"})
    os.utime(older / "drives" / "u", (1e9, 1e9))
    new = downloads / "port 2"
    new.mkdir()
    return new, old


def windows_cases(base, new, whole):
    """Return the starts for check_windows: [(name, the program's folder, the value of HALO2_PORT_DRIVE_D, the player's
    answers, more settings)]. The key "same" in the last one is no setting: it names the start whose saves this one has."""
    w, saves = windows_path, {"HALO2_PORT_ROOT": "", "LOCALAPPDATA": windows_path(base / "local")}
    damaged = w(spoiled(base / "damaged"))
    listed_too = {"PORT_TEST_LIST": "1"}
    return [("image", base, "ask:" + w(base / "disc.iso"), [], COPIED), ("next", base, "ask", [], {"same": "image"}),
            ("image in place", base, "ask:" + w(base / "disc.iso"), [], listed_too),
            ("next in place", base, "ask", [], dict(listed_too, same="image in place")),
            ("plain in place", base, w(base / "large.iso"), [], listed_too),
            ("asked in place", base, "ask", [w(base / "disc.iso"), "no copy"], {}),
            ("folder", base, 'ask:"%s"' % w(whole), [], {}), ("folder with a slash", base, "ask:" + w(whole) + "\\", [], {}),
            ("maps", base, "ask:" + w(whole / "maps") + "\\", [], {}),
            ("asked", base, "ask", [w(base / "notes.txt"), w(base / "cut.iso"), w(whole / "default.xbe")], {}),
            ("asked image", base, "ask", [w(base / "disc.iso"), "copy"], {}), ("none", base, "ask", [], {}),
            ("large image, a file held", base, "ask:" + w(base / "large.iso"), [], dict(COPIED, PORT_TEST_HELD="5 a.map.part")),
            ("plain", base, w(base / "cut.iso"), [], {}),
            ("saves", new, "ask:" + w(whole), [], saves), ("saves again", new, "ask", [], saves),
            # (first_start.c repeats a refused rename 40 times: 9 refusals are fewer than that, 999999 are more)
            ("saves held", new, "ask:" + w(whole), [], dict(saves, LOCALAPPDATA=w(base / "held"), PORT_TEST_HELD="9")),
            ("saves held for good", new, "ask:" + w(whole), [],
             dict(saves, LOCALAPPDATA=w(base / "later"), PORT_TEST_HELD="999999")),
            ("saves at the next start", new, "ask", [], dict(saves, LOCALAPPDATA=w(base / "later"))),
            ("saves too late", new, "ask:" + w(whole), [], dict(saves, LOCALAPPDATA=w(base / "own"))),
            ("said before", base, damaged, [], {"PORT_TEST_GIVEN_UP": "d:\\maps\\shared.map", "PORT_TEST_RUNS": "1",
                                                "HALO2_PORT_DATA_SAID": "1"})] + \
        [("given up " + file, base, damaged, [], {"PORT_TEST_GIVEN_UP": "d:\\maps\\" + file})
         for file in [file for file, _, _ in GIVEN_UP] + ["single_player_shared.map"]] + \
        [("failing, " + what, base, w(whole) if file == "a.map" else damaged, [],
          dict(settings, PORT_TEST_GIVEN_UP="d:\\maps\\" + file))
         for what, file, settings, _, _ in FAILING_DRIVES]


def check_windows(check, port):
    exe, wine = build_windows(port)
    if exe is None:
        return "skipped (%s)" % wine
    base = OUT / "cases" / "windows"
    base.mkdir()
    whole, (new, old) = windows_discs(base), older_versions(base / "Downloads")
    for folder in (base, new):
        for name in ("first.exe", "ask-test.dll"):
            shutil.copyfile(OUT / "windows" / name, folder / name)
    # a copy that failed at an earlier start, and a profile the player has made since
    make_folder(base / "own" / "halo2-port", {"u.part/profile/name": b"mine", "u/00000001/savename.port": b"new"})
    # what a game that began without saves has left (port/runtime/save_full_disk.c keeps room for a campaign there)
    begun = windows_path(base / "later" / "halo2-port" / "u")
    before = {"saves at the next start": ['md "%s"' % begun, 'echo room > "%s\\port~saves.room"' % begun]}
    starts = WindowsStarts(base)
    for name, folder, setting, answers, more in windows_cases(base, new, whole):
        root = starts.roots[name] = base / ("root " + more.get("same", name))
        starts.add(name, folder / "first.exe", dict({
            "HALO2_PORT_ROOT": windows_path(root), "HALO2_PORT_DRIVE_D": setting, "PORT_TEST_ASKED": windows_path(base / name) + ".asked",
            "PORT_TEST_ANSWERS": "|".join(answers)}, **{key: value for key, value in more.items() if key != "same"}),
            before.get(name, ()))
    env = {k: v for k, v in test_settings.fresh(windows=True).items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    env.update(WINEDEBUG="-all")
    made = places.windows_places(starts, [OUT / "windows" / name for name in ("first.exe", "ask-test.dll")], windows_path)
    starts.run(wine, env)
    check_windows_answers(check, starts, whole)
    places.check_windows_places(check, starts, made, windows_path)
    check_windows_saves(check, starts, whole, old)
    check("Windows: a window for it, though the start file showed the look's lines",
          "SAY|port link: game data: shared.map is damaged" in starts.got("said before")[2] and
          "\nport link: game data: b.map is cut short" in "\n" + starts.got("said before")[2], starts.got("said before"))
    check_given_up(check, "Windows", lambda f: [x for x in starts.got("given up " + f)[2].splitlines() if x.startswith("END|")])
    check_failing_drives(check, "Windows", lambda what, file, settings: starts.got("failing, " + what))
    return "%d starts, and %d at the system's own windows" % (starts.count, check_real_windows(check, wine, env))


def check_windows_answers(check, starts, whole):
    """What each way to name the copy leads to."""
    base, got, went, files = starts.base, starts.got, starts.went, game_files()
    for name in ("image", "asked image", "large image, a file held"):
        copy = starts.roots[name] / "d"
        copied = image_files(copy)
        check("Windows: %s" % name, went(name, copy) and copied == taken(files) and
              "all files are copied, and whole" in got(name)[2], got(name), sorted(copied))
    for name, iso in (("image in place", "disc.iso"), ("next in place", "disc.iso"), ("plain in place", "large.iso")):
        rows = got(name)[1].splitlines()
        check("Windows: %s" % name, got(name)[0] == 0 and rows[:1] == ["main ran [%s]" % windows_path(base / iso)] and
              set(rows[1:]) == listed(files) and "the game plays straight from the image" in got(name)[2] and
              not listing(starts.roots[name] / "d"), got(name))
    check("Windows: the player wants no copy", got("asked in place")[1] == "main ran [%s]\n" % windows_path(base / "disc.iso") and
          got("asked in place")[3].count("COPY|") == 1 and "Copy the files?" in got("asked in place")[3], got("asked in place"))
    check("Windows: the next start", went("next", starts.roots["next"] / "d") and SAID not in got("next")[2] and
          not got("next")[3], got("next"))
    check("Windows: a folder with marks", went("folder", whole) and not got("folder")[3], got("folder"))
    check("Windows: a folder with a slash at its end", went("folder with a slash", whole), got("folder with a slash"))
    check("Windows: the maps folder", went("maps", whole), got("maps"))
    asked = got("asked")[3]
    check("Windows: two wrong files, then the executable", went("asked", whole) and asked.count("MESSAGE|") == 3 and
          asked.count("FILE|") == 3 and "notes.txt is no image of an Xbox disc" in asked and
          "cut.iso cannot be used: it is cut short" in asked, got("asked"))
    check("Windows: the player ends it", ended(got("none"), "no copy of the game was given") and
          got("none")[3].count("MESSAGE|") == 1, got("none"))
    check("Windows: a cut image by its plain name", ended(got("plain"), "SAY|", "is cut short"), got("plain"))


def check_windows_saves(check, starts, whole, old):
    """An older version's saves are copied, once, also where another program holds one of the copies."""
    saves, got = listing(starts.base / "local" / "halo2-port"), starts.got
    check("Windows: an older version's saves are found", starts.went("saves", whole) and saves.get("u/profile/name") == b"mine" and
          saves.get("n/settings") == b"set" and not any(n.startswith(("z/", "u.part")) for n in saves) and
          "the saved games of the older version in" in got("saves")[2] and
          listing(old)["drives/u/profile/name"] == b"mine", got("saves"), sorted(saves))
    check("Windows: and only once", starts.went("saves again", whole) and "older version" not in got("saves again")[2],
          got("saves again"))
    held = listing(starts.base / "held" / "halo2-port")
    check("Windows: they are, though a virus scanner holds one of the copies for a moment", starts.went("saves held", whole) and
          held.get("u/profile/name") == b"mine" and not any(n.startswith("u.part") for n in held), got("saves held"), sorted(held))
    later = listing(starts.base / "later" / "halo2-port")
    check("Windows: held for longer, the player is told and the game starts", starts.went("saves held for good", whole) and
          "could not be copied to" in got("saves held for good")[2] and "start it again" in got("saves held for good")[2],
          got("saves held for good"))
    check("Windows: and the next start copies them", starts.went("saves at the next start", whole) and
          "are copied to" in got("saves at the next start")[2] and later.get("u/profile/name") == b"mine" and
          not any(n.startswith("u.part") for n in later), got("saves at the next start"), sorted(later))
    own = listing(starts.base / "own" / "halo2-port")
    check("Windows: a profile the player has made since stays", starts.went("saves too late", whole) and
          own.get("u/00000001/savename.port") == b"new" and "u/profile/name" not in own and
          "older version" not in got("saves too late")[2], got("saves too late"), sorted(own))


def check_real_windows(check, wine, env):
    """The question and the window for a file as the system itself draws them, on a desktop of Wine's own that no display
    shows, answered by player.exe"""
    base = OUT / "cases" / "real windows"
    files, w = game_files(), windows_path
    odd = base / "M\u00fcllers Spiel (1)"
    odd.mkdir(parents=True)
    whole, iso = make_folder(odd / "\u0438\u0433\u0440\u0430", files), odd / "\u0434\u0438\u0441\u043a 1.iso"
    make_image(iso, files)
    (base / "notes.txt").write_text("words")
    asked, chosen = ["window " + QUESTION, PRESS_OK], ["window " + CHOOSER]
    starts = WindowsStarts(base)
    own = base / "the program"     # the folder of the program that puts an image's files beside itself
    own.mkdir()
    shutil.copyfile(OUT / "windows" / "real.exe", own / "real.exe")
    for name, steps in (("image", asked + chosen + ["name " + w(base / "notes.txt"), PRESS_OK] + asked + chosen +
                         ["name " + w(iso), PRESS_OK, "window " + QUESTION, PRESS_YES]),
                        ("in place", asked + chosen + ["name " + w(iso), PRESS_OK, "window " + QUESTION, PRESS_NO]),
                        ("beside", asked + chosen + ["name " + w(iso), PRESS_OK] + ["window " + QUESTION, PRESS_YES] * 2),
                        ("folder", asked + chosen + ["name " + w(whole / "default.xbe"), PRESS_OK]),
                        ("none", ["window " + QUESTION, PRESS_CANCEL]), ("no file", asked + chosen + [PRESS_CANCEL])):
        (base / (name + ".steps")).write_bytes(("\r\n".join(steps) + "\r\n").encode("utf-8"))
        at = w(base / name)
        starts.add(name, (own if name == "beside" else OUT / "windows") / "real.exe", {
            "HALO2_PORT_ROOT": "" if name in ("none", "beside") else w(base / ("root " + name)),    # without it the saves are where Windows says
            "LOCALAPPDATA": w(base / ("data" if name == "beside" else "local")), "HALO2_PORT_DRIVE_D": "ask"},
            ['start "" /b "%s" "%s.steps" "%s.notes"' % (w(OUT / "windows" / "player.exe"), at, at)])
    starts.run(wine, dict(env, LC_ALL="C.UTF-8"), "explorer", "/desktop=port-first-start-%d,1024x768,null" % os.getpid())
    root, got, went = base / "root image", starts.got, starts.went
    notes = got("image")[3]
    questions = [row for row in notes.split("\nWINDOW|" + QUESTION) if row]
    check("the system's windows: a wrong file, then an image", went("image", root / "d") and image_files(root / "d") == taken(files), got("image"))
    check("the system's windows: what they say", notes.startswith("WINDOW|%s|" % QUESTION) and len(questions) == 3 and
          "The game needs the files of your own copy" in questions[0] and w(root) + "\\d" in questions[0] and
          "notes.txt is no image of an Xbox disc" in questions[1] and "Copy the files?" in questions[2] and
          all(q.count("Choose one of these:") == 1 for q in questions[:2]) and
          notes.count("WINDOW|%s|" % CHOOSER) == 2, notes)
    check("the system's windows: an image that is not copied", got("in place")[0] == 0 and got("in place")[1] ==
          "main ran [%s]\n" % w(iso) and w(iso) in (base / "root in place" / "data-folder.txt").read_text("utf-8"), got("in place"))
    check("the system's windows: an image's files beside the program", went("beside", own / "game files") and
          image_files(own / "game files") == taken(files) and "Put them beside the game?" in got("beside")[3], got("beside"))
    check("the system's windows: the executable in a folder with other letters", went("folder", whole), got("folder"))
    check("the system's windows: a folder's name with one kind of mark in it", "or %s\\halo2-port\\d\n" % w(base / "local") in got("none")[3] and
          "to %s\\game files\n" % w(OUT / "windows") in got("none")[3], got("none"))
    for name in ("none", "no file"):
        check("the system's windows: %s" % name, ended(got(name), "no copy of the game was given"), got(name))
    return starts.count
