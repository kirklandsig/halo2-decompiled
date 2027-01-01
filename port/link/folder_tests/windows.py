"""A Windows player: the program started directly and through play.cmd, under Wine. Start at check_windows."""

import collections
import concurrent.futures
import os
import shutil
import subprocess

from first_start_tests.windows import build_windows, windows_path
from test_discs import SECTOR, game_files, make_folder, make_image, taken

from .common import GIVEN_NONE, ROOT, first, maker

# CHOSEN has the settings that a start makes for the player. NAMED are those of them that HALO2_PORT_FILE_FIRST has to list,
# so that the player's settings file goes before them. check_chosen_settings fills in the two that are empty here.
CHOSEN = {"HALO2_PORT_FILE_FIRST": "", "HALO2_PORT_GRAPHICS": "vulkan", "HALO2_PORT_SOUND_OUTPUT": "auto", "HALO2_PORT_WINDOW_COUNTS": "100",
          "HALO2_PORT_WINDOW_SCALE": "3", "HALO2_PORT_WINDOW_TITLE_RATE": "1", "HALO2_PORT_VULKAN_DEVICE": "50% Card (2)",
          "HALO2_PORT_WINDOW": "1", "HALO2_PORT_WINDOW_STATE_FILE": "", "HALO2_PORT_WINDOW_NEEDED": "1", "HALO2_PORT_DATA_SAID": "1"}
NAMED = ("HALO2_PORT_GRAPHICS", "HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_WINDOW_COUNTS", "HALO2_PORT_WINDOW_SCALE",
         "HALO2_PORT_WINDOW_TITLE_RATE", "HALO2_PORT_VULKAN_DEVICE")


# given is the path on the command line, answers supplies the dialog replies and settings sets the environment.
# how selects a call to play.cmd ("call"), a path dropped on it ("drop") or a direct launch of the program ("itself").
# again names an earlier start whose folder and saves this one reuses.
# PORT_TEST_SETTINGS among the settings lists names with a | between two. The stand-in for the game
# prints each as NAME=VALUE (first_start_tests/stand_in_game.c).
WindowsStart = collections.namedtuple("WindowsStart", "name given answers settings how again",
                                      defaults=(None, (), {}, "call", None))

# Each result holds the exit status, console text, dialog prompts, contents of output.txt
# and the case's top folder. We read output.txt after all starts finish. Starts that share
# a folder therefore see the last start's output.
WindowsLeft = collections.namedtuple("WindowsLeft", "status screen asked output top")

WINDOWS_BUILD = "test build 7"
# PORT_TEST_ENDS gives the stand-in an exit status and a message that simulates a copy check.
# The stand-in prints the message before first_start runs. A dash in place of the status
# makes it print the message and continue.
# The statuses, as port/runtime/launch_windows.c reads them: 1 is the check's own end when something is wrong, 2 a place that
# is taken, 3 a fault. -1073741510 is 0xc000013a, an end by Ctrl+C or by the window's close. -1073741790 is 0xc0000022:
# Windows or a virus scanner did not let the program run.
LOOKS_ENDED = {"broken off": "1 port link: disc image: half is copied",
               "broken off by hand": "-1073741510 port link: disc image: half is copied",
               "taken": "2 port runtime: a place is taken: the game cannot run without it", "blocked": "-1073741790 nothing",
               "whole, then a fault": "3 port link: disc image: all files are copied, and whole",
               "one failed, another chosen": "- port link: disc image: half is copied"}


class WindowsPlayer:
    """A Windows player's copies of the game and starts of the folder. The constructor makes them all and runs every start
    under Wine. whole, signs and faulty are folders: signs has the command interpreter's signs in its name, faulty has no
    fonts. iso is a disc image, and cut is one that is cut short. left is {a start's name: a WindowsLeft}."""

    def __init__(self, exe, wine):
        self.wine, self.base, self.files = wine, first.OUT / "cases" / "windows", game_files()
        self.program = maker.with_settings(exe.read_bytes(), {"HALO2_PORT_VULKAN_DEVICE": "50% Card (2)", "HALO2_PORT_WINDOW_SCALE": "3"})
        self.whole = make_folder(self.base / "my game (1)", self.files)
        self.signs = make_folder(self.base / "a&b,c;d=e^f%g", self.files)
        self.faulty = make_folder(self.base / "no fonts", {
            name: data for name, data in self.files.items() if "font" not in name.lower()})
        self.iso, self.cut = self.base / "my disc.iso", self.base / "cut.iso"
        for image in (self.iso, self.cut):
            make_image(image, self.files)
        os.truncate(self.cut, 60 * SECTOR)
        starts = self.starts()
        for start in starts:
            if not start.again:
                self.make_start_folder(start.name)
        make_folder(self.folder("beside"), self.files)
        make_folder(self.folder("image carried") / "game files", taken(self.files))
        make_folder(self.folder("image broken off") / "game files", {**taken(self.files), first.COPY_BEGUN: b"an image"})
        (self.folder("drives") / "drives").mkdir()
        make_folder(self.base / "update" / "halo2 (old)", {
            "play.cmd": b"", "drives/u/a profile/name": b"mine", "drives/z/x": b"cache"})
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            for group in ([s for s in starts if not s.again], [s for s in starts if s.again]):
                list(pool.map(self.run, group))
        self.left = {start.name: self.what_it_left(start) for start in starts}

    def starts(self):
        w, whole = windows_path, windows_path(self.whole)
        chosen, own_place, temp = {"PORT_TEST_SETTINGS": "|".join(CHOSEN)}, {"HALO2_PORT_ROOT": ""}, {"TEMP": w(self.base)}
        copied = dict(own_place, **first.COPIED)
        return [
            WindowsStart("first", answers=[w(self.iso), "copy"]),
            WindowsStart("next", again="first"),
            WindowsStart("in place", answers=[w(self.iso), "no copy"]),
            WindowsStart("next in place", again="in place"),
            WindowsStart("typed", whole),
            WindowsStart("none"),
            WindowsStart("wrong", w(self.cut), [w(self.whole / "default.xbe")]),
            WindowsStart("setting", settings={"HALO2_PORT_DRIVE_D": whole}),
            WindowsStart("beside"),
            WindowsStart("drives", w(self.iso), settings=copied),
            WindowsStart("own place", w(self.iso), settings=copied),
            WindowsStart("update", whole, settings=own_place),
            WindowsStart("dropped", w(self.iso), how="drop"),
            WindowsStart("dropped signs", w(self.signs), how="drop"),
            WindowsStart("chosen", whole, settings=chosen),
            WindowsStart("the player's", whole, settings=dict(chosen, HALO2_PORT_GRAPHICS="software", HALO2_PORT_VULKAN_DEVICE="mine")),
            # (their settings.txt, or what else lies among their saves: make_start_folder)
            WindowsStart("another in the settings", whole),
            WindowsStart("not written down", answers=[w(self.iso), "copy"]),
            WindowsStart("no card's loader", whole, settings={"WINEDLLOVERRIDES": "vulkan-1="}),
            WindowsStart("the processor by the settings", whole, settings={"WINEDLLOVERRIDES": "vulkan-1="}),
            WindowsStart("moved by the settings", whole, settings=dict(own_place, PORT_TEST_SETTINGS="HALO2_PORT_ROOT|HALO2_PORT_SETTINGS_FILE")),
            WindowsStart("another build", whole),
            WindowsStart("faulty", w(self.faulty)),
            WindowsStart("launcher", settings={"HALO2_PORT_DRIVE_D": w(self.faulty), "RECOMPLAUNCHER": "1"}),
            WindowsStart("itself zipped", settings=dict(own_place, HALO2_PORT_START_FILE="port build: " + WINDOWS_BUILD, **temp), how="itself"),
            WindowsStart("itself first", answers=[w(self.iso), "copy"], settings=own_place, how="itself"),
            WindowsStart("itself next", settings=own_place, how="itself", again="itself first"),
            WindowsStart("image beside", answers=[w(self.iso), "copy", "beside"], settings=own_place, how="itself"),
            WindowsStart("image carried", settings=own_place, how="itself"),
            WindowsStart("image broken off", settings=own_place, how="itself"),
            WindowsStart("itself signs", w(self.signs), settings=dict(own_place, **temp), how="itself"),
            WindowsStart("itself nearby", "my game (1)", settings=own_place, how="itself"),
            WindowsStart("itself none", settings=own_place, how="itself"),
            WindowsStart("itself chosen", whole, settings=dict(own_place, **chosen), how="itself"),
            *(WindowsStart(name, whole, settings={"PORT_TEST_ENDS": how}) for name, how in LOOKS_ENDED.items())]

    def folder(self, name):
        return self.base / name / "halo2 (new)"

    def make_start_folder(self, name):
        folder = self.folder(name)
        folder.mkdir(parents=True)
        (folder / "halo2-port.exe").write_bytes(self.program)
        shutil.copyfile(first.OUT / "windows" / "ask-test.dll", folder / "ask-test.dll")
        if name != "itself zipped":
            build = "test build 8" if name == "another build" else WINDOWS_BUILD
            (folder / "play.cmd").write_bytes(maker.windows_start(build).replace("\n", "\r\n").encode("ascii"))
        saves, own = self.base / name / "saves", {"another in the settings": "HALO2_PORT_DRIVE_D = " + windows_path(self.faulty),
                                                  "the processor by the settings": "HALO2_PORT_GRAPHICS = software"}
        if name == "moved by the settings":
            place = self.base / name / "local" / "halo2-port"
            place.mkdir(parents=True)
            (place / "settings.txt").write_text("HALO2_PORT_ROOT = %s\n" % windows_path(self.base / name / "moved"))
        if name in own:
            saves.mkdir()
            (saves / "settings.txt").write_text(own[name] + "\n")
        if name == "not written down":
            (saves / "data-folder.txt.part").mkdir(parents=True)

    def batch_of(self, start):
        """The batch file of one start, as (its lines, its environment)."""
        w, top, at = windows_path, self.base / (start.again or start.name), self.base / start.name
        command = w(top / "halo2 (new)" / ("halo2-port.exe" if start.how == "itself" else "play.cmd"))
        screen, status = w(at.with_name(start.name + ".screen")), w(at.with_name(start.name + ".status"))
        env = {k: v for k, v in first.test_settings.fresh(windows=True).items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
        env.update({k: v for k, v in start.settings.items() if k.startswith("WINE")})        # (Wine's own are not a program's)
        env.update(WINEDEBUG="-all", PORT_TEST_ASKED=w(at.with_name(start.name + ".asked")), PORT_TEST_ANSWERS="|".join(start.answers))
        settings = dict({"HALO2_PORT_ROOT": w(top / "saves"), "LOCALAPPDATA": w(top / "local")}, **start.settings)
        lines = ["@echo off"] + ['set "%s=%s"' % pair for pair in settings.items()]
        if start.how == "drop":
            # the line the Explorer makes; Wine does not keep it in CMDCMDLINE, so it is given
            line = '""%s" %s"' % (command, '"%s"' % start.given if " " in start.given else start.given)
            env.update(PLAY_LINE=line, CMDCMDLINE="C:\\windows\\system32\\cmd.exe /c " + line)
            lines += ["setlocal enabledelayedexpansion", 'cmd /c !PLAY_LINE! < nul > "%s" 2>&1' % screen, '>"%s" echo !errorlevel!' % status]
        else:
            given = ' "%s"' % start.given.replace("%", "%%") if start.given else ""
            lines += ['%s"%s"%s < nul > "%s" 2>&1' % ("" if start.how == "itself" else "call ", command, given, screen),
                      '>"%s" echo %%errorlevel%%' % status]
        return lines, env

    def run(self, start):
        """One start, by a batch file of its own. Wait for Wine for up to 15 minutes, then stop it."""
        lines, env = self.batch_of(start)
        batch = self.base / (start.name + ".bat")
        batch.write_bytes(("\r\n".join(lines) + "\r\n").encode("ascii"))
        subprocess.run([self.wine, "cmd", "/c", windows_path(batch)], cwd=str(self.base), env=env, stdin=subprocess.DEVNULL,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=900)

    @staticmethod
    def text(path):
        return path.read_bytes().replace(b"\r", b"").decode("utf-8", "replace") if path.exists() else ""

    def what_it_left(self, start):
        top = self.base / (start.again or start.name)
        status, screen, asked = (self.text(self.base / (start.name + end)) for end in (".status", ".screen", ".asked"))
        return WindowsLeft(status.strip(), screen, asked, self.text(top / "halo2 (new)" / "output.txt"), top)

    def went(self, name, folder, screen=()):
        """the game ran with this folder, and the player saw these words"""
        left = self.left[name]
        return left.status == "0" and GIVEN_NONE not in left.screen and all(words in left.screen for words in screen) and \
            left.output.strip().replace("\\", "/") == "main ran [%s]" % windows_path(folder).replace("\\", "/")

    def remembers(self, folder, copy):
        """the saves' folder says which copy the next start takes"""
        return windows_path(copy) in self.text(folder / "data-folder.txt")

    def printed_settings(self, name):
        """{setting: value} of the settings that the stand-in for the game printed in this start (PORT_TEST_SETTINGS)"""
        return dict(line.split("=", 1) for line in self.left[name].output.splitlines() if "=" in line)

def check_start_file(player, check):
    """play.cmd: where each start finds the player's copy, and where the saves lie."""
    left, went, whole = player.left, player.went, player.whole

    def said(what, name, right, *more):
        check("play.cmd: " + what, right, left[name], *more)
    top = left["first"].top
    said("the first start, with an image", "first", went("first", top / "saves" / "d", ["small window asks for it"]) and
         first.image_files(top / "saves" / "d") == taken(player.files) and left["first"].asked.count("MESSAGE|") == 1)
    said("the next start", "next", went("next", top / "saves" / "d") and not left["next"].asked)
    said("an image that is not copied", "in place", went("in place", player.iso, ["small window asks for it"]) and
         player.remembers(left["in place"].top / "saves", player.iso) and left["in place"].asked.count("COPY|") == 1 and
         not (left["in place"].top / "saves" / "d").exists())
    said("the next start from it", "next in place", went("next in place", player.iso) and not left["next in place"].asked)
    said("a folder passed on the command line", "typed", went("typed", whole) and
         player.remembers(left["typed"].top / "saves", whole) and not left["typed"].asked)
    none = left["none"]
    said("no copy", "none", none.status == "1" and GIVEN_NONE in none.screen and not none.output and none.asked.count("MESSAGE|") == 1)
    said("a cut image, then a folder", "wrong", went("wrong", whole) and "it is cut short" in left["wrong"].asked)
    said("the setting", "setting", went("setting", whole) and not (left["setting"].top / "saves" / "data-folder.txt").exists())
    said("the maps folder beside it", "beside", went("beside", player.folder("beside")))
    said("a folder drives beside it", "drives", went("drives", player.folder("drives") / "drives" / "d") and
         not (left["drives"].top / "local").exists())
    there = os.listdir(player.folder("own place"))
    said("the user's own place", "own place", went("own place", left["own place"].top / "local" / "halo2-port" / "d") and
         set(there) == {"halo2-port.exe", "ask-test.dll", "play.cmd", "log.txt", "output.txt"}, there)
    saves = first.listing(left["update"].top / "local" / "halo2-port")
    said("a newer version finds the saves of the first one", "update", went("update", whole) and
         saves.get("u/a profile/name") == b"mine" and "z/x" not in saves, sorted(saves))
    said("an image dropped on it", "dropped", went("dropped", player.iso) and not left["dropped"].asked)
    said("a name with the interpreter's signs", "dropped signs", went("dropped signs", player.signs))
    said("a folder passed on the command line takes precedence over one in the settings file",
         "another in the settings", went("another in the settings", whole))
    said("a copy whose place cannot be written down", "not written down",
         went("not written down", left["not written down"].top / "saves" / "d") and left["not written down"].asked.count("MESSAGE|") == 1)
    off, loader = "was broken off before its end", "has no Vulkan loader for 32-bit programs"
    said("an image that failed, then a folder", "one failed, another chosen", went("one failed, another chosen", whole) and
         off not in left["one failed, another chosen"].screen)
    said("a PC without the graphics cards' loader", "no card's loader", went("no card's loader", whole, [loader]))
    said("the same, where the settings file has the processor draw", "the processor by the settings",
         went("the processor by the settings", whole) and loader not in left["the processor by the settings"].screen)
    other = left["another build"]
    said("another build's program", "another build", other.status == "2" and "is not the one of this file's" in other.screen and
         not other.output and not (player.folder("another build") / "log.txt").exists())
    wrong, goes_on = "What is wrong with the folder of the game's files:", "The game starts all the same when you press Enter"
    said("a copy without fonts", "faulty", went("faulty", player.faulty, [wrong, "the fonts folder is missing", goes_on, "any key"]))
    said("a launcher, with nobody at the keyboard", "launcher", went("launcher", player.faulty, [wrong]) and
         goes_on not in left["launcher"].screen and "any key" not in left["launcher"].screen)


def check_chosen_settings(player, check):
    """What a start chooses for the player, and names for their settings file; the folder's own settings come before the
    program's."""
    for name, mine in (("chosen", {}), ("the player's", {"HALO2_PORT_GRAPHICS": "software", "HALO2_PORT_VULKAN_DEVICE": "mine"}),
                       ("itself chosen", {})):
        want = dict(CHOSEN, HALO2_PORT_WINDOW_STATE_FILE=windows_path(player.folder(name) / "window.txt"), **mine)
        want["HALO2_PORT_FILE_FIRST"] = {one for one in NAMED if one not in mine}
        got = player.printed_settings(name)
        got["HALO2_PORT_FILE_FIRST"] = set(got.get("HALO2_PORT_FILE_FIRST", "").split())
        check("the settings of a start: " + name, got == want, sorted(got.items()), sorted(want.items()))


def check_moved_saves(player, check):
    """A settings file that moves the saves: the game that the start begins has the new folder, and reads the same file."""
    left = player.left["moved by the settings"]
    place, moved = left.top / "local" / "halo2-port", left.top / "moved"
    got = {name: value.replace("\\", "/") for name, value in player.printed_settings("moved by the settings").items()}
    check("the settings of a start: a file that moves the saves", left.status == "0" and got == {
        "HALO2_PORT_ROOT": windows_path(moved).replace("\\", "/"),
        "HALO2_PORT_SETTINGS_FILE": windows_path(place / "settings.txt").replace("\\", "/")} and
        player.remembers(moved, player.whole) and os.listdir(place) == ["settings.txt"], left, got)


def check_program_itself(player, check):
    """The program started by itself, as a double click does."""
    left, went = player.left, player.went
    top, asked = left["itself first"].top, left["itself first"].asked
    check("the program: the first start, with an image", went("itself first", top / "local" / "halo2-port" / "d", ["small window asks for it"]) and
          asked.count("MESSAGE|") == 1, left["itself first"])
    check("the program: the next start", went("itself next", top / "local" / "halo2-port" / "d") and not left["itself next"].asked,
          left["itself next"])
    check("the program: a name with the interpreter's signs", went("itself signs", player.signs), left["itself signs"])
    beside, carried, begun = (player.folder(name) / "game files" for name in ("image beside", "image carried", "image broken off"))
    check("the program: an image's files beside it", went("image beside", beside) and first.image_files(beside) == taken(player.files),
          left["image beside"])
    check("the program: a folder that was carried here with an image's files", went("image carried", carried) and
          not left["image carried"].asked, left["image carried"])
    check("the program: a copy that was broken off there", GIVEN_NONE in left["image broken off"].screen and
          "In %s are files of a copy that was begun earlier" % windows_path(begun) in left["image broken off"].asked,
          left["image broken off"])
    nearby = left["itself nearby"]
    check("the program: a name that starts from the prompt's folder", went("itself nearby", player.whole) and
          player.remembers(nearby.top / "local" / "halo2-port", player.whole), nearby)
    none, zipped = left["itself none"], left["itself zipped"]
    check("the program: no copy", none.status == "1" and GIVEN_NONE in none.screen and not none.output, none)
    check("the program: opened inside a ZIP file", zipped.status == "1" and "as one opened inside a ZIP" in zipped.screen and
          not zipped.output and not (player.folder("itself zipped") / "log.txt").exists(), zipped)


def check_looks_ended(player, check):
    """Check the message when the copy check stops early. The first line of log.txt tells the next start
    whether to keep the log (port/runtime/launch_windows.c, log_take)."""
    off = "was broken off before its end"
    for name, by_itself, said, unsaid in (
            ("broken off", False, [off, "choose the same image"], ["ended with status"]),
            ("broken off by hand", False, [off], ["ended with status"]),
            ("taken", True, ["The game cannot run on this PC as it is now", "a place is taken"], [off, "still runs"]),
            ("blocked", True, ["Windows or a virus scanner did not let it run", "To ask for help"], [off]),
            ("whole, then a fault", True, ["The game stopped at a fault", "To ask for help"], [off])):
        got, log = player.left[name], player.text(player.folder(name) / "log.txt")
        check("play.cmd: a look that ended early: " + name, got.status == "1" and not got.output and all(x in got.screen for x in said) and
              not any(x in got.screen for x in unsaid) and log.startswith(
                  "port start: this start " + ("ended by itself while" if by_itself else "got as far as")), got, log)


def check_windows(check):
    exe, wine = build_windows(ROOT / "port", ['-DPORT_BUILD_NAME="%s"' % WINDOWS_BUILD])
    if exe is None:
        return "skipped (%s)" % wine
    player = WindowsPlayer(exe, wine)
    for part in (check_start_file, check_chosen_settings, check_moved_saves, check_program_itself, check_looks_ended):
        part(player, check)
    return "%d starts" % len(player.left)
