"""Where the files of a disc image go once the player wants them copied: beside the program or to the saves.

CASES has what decides it, for both systems: check_places goes through it on Linux, and windows_places and
check_windows_places do under Wine. Here the program lies in a folder of its own and no setting names one for the saves, as
after a player has unpacked it. check_begun breaks a copy off beside the program and goes on with it."""

import collections
import os
import shutil

from test_discs import game_files, make_folder, make_image, taken

from .asking import in_terminal
from .common import COPIED, COPY_BEGUN, NO, OUT, YES, chosen, ended, image_files, Place, ran

# The folders' names tell a made-up disk from the other (PORT_TEST_ROOM in stand_in_game.c).
PROGRAM, DATA = "the program", "own data"
TWO_PLACES, FREE = "There are two places for the files.", "GB are free"
BEGUN = "In %s are files of a copy that was begun earlier."
NO_ROOM = "The disk of %s has too little room for the game's files: 0.0 GB are free."

# What a copy that was broken off has left, and the free bytes that are enough for the rest of it and not for all files.
LEFT = {name: data for name, data in taken(game_files()).items() if name.startswith("maps/")}
REST = sum(map(len, taken(game_files()).values())) - sum(map(len, LEFT.values()))

# goes_to: where the files are afterwards, "beside" the program or with the "saves"; None: the copy fails. answer: what the player
# says to "Beside the game?"; None: that question does not come. usual: the answer that Enter gives. before: what is there (Folders).
# full: the place whose disk the log says is full.
Case = collections.namedtuple("Case", "name goes_to answer usual settings before full", defaults=(None, True, {}, "", None))
CASES = (
    Case("beside the program", "beside", True),
    Case("in the user's folder", "saves", False),
    Case("a copy begun beside the program, with room for the rest alone", "beside", True, before="begun beside",
         settings={"PORT_TEST_ROOM": "%d %s" % (REST + 1, PROGRAM)}),
    Case("a copy begun in the user's folder", "saves", False, False, before="begun with the saves"),
    Case("no room beside the program", "saves", settings={"PORT_TEST_ROOM": "1000 " + PROGRAM}, full="beside"),
    Case("no room in the user's folder", "beside", settings={"PORT_TEST_ROOM": "1000 " + DATA}, full="saves"),
    Case("no room in either", None, True, settings={"PORT_TEST_ROOM": "1000"}),
    Case("a setting that copies", "saves", settings=COPIED),
    Case("another launcher", "saves", settings={"RECOMPLAUNCHER": "1"}),
    Case("a program's folder that takes nothing", "saves", before="shut"),
    Case("a program among the saves", "saves", before="among the saves"))


class Folders:
    """One case's folders: the program's, the user's own data with the saves in it, and the two places for the files.
    files is what the disc has."""

    def __init__(self, base, before=""):
        self.data, self.saves = base / DATA, base / DATA / "halo2-port"
        self.program = (self.saves if before == "among the saves" else base) / PROGRAM
        self.beside, self.with_saves, self.files = self.program / "game files", self.saves / "d", game_files()
        self.program.mkdir(parents=True)
        self.data.mkdir(exist_ok=True)
        if before.startswith("begun"):
            make_folder(self.beside if before == "begun beside" else self.with_saves, {**LEFT, COPY_BEGUN: b"an image\n"})

    def right(self, case, written=str):
        """Whether the files are where the case has them, whole, with nothing left in the other place. written: how this system
        writes a path into data-folder.txt."""
        there, other = (self.beside, self.with_saves)[::1 if case.goes_to == "beside" else -1]
        memory = self.saves / "data-folder.txt"
        return not other.exists() and image_files(there) == taken(self.files) and \
            memory.read_text("utf-8").strip().lower() == written(there).lower()

    def asked_rightly(self, case, text, usual, written=str):
        """whether the question where to has both places, their free room and a copy that was begun"""
        begun = {"begun beside": self.beside, "begun with the saves": self.with_saves}.get(case.before)
        return text.count(FREE) == 2 and written(self.beside) + "\n" in text and written(self.with_saves) + "\n" in text and \
            usual == case.usual and (BEGUN % written(begun) in text if begun else BEGUN[6:] not in text)


class Player(Place):
    """A Linux player's folder with the program in it. Place has the starts."""

    def __init__(self, name, image, before=""):
        super().__init__(name, image)
        self.folders = Folders(self.base, before)
        self.root, self.image = self.folders.saves, self.folders.program / "halo2-port"
        shutil.copyfile(image, self.image)
        self.image.chmod(0o755)
        self.iso = self.base / "x.iso"
        make_image(self.iso, self.folders.files)

    def environment(self, setting, more):
        return super().environment(setting, {"HALO2_PORT_ROOT": "", "LOCALAPPDATA": str(self.folders.data), **more})

    def choose_image(self, *answers, program="zenity", **settings):
        """A start at a desktop: the player chooses the image, wants its files copied, and gives these answers then."""
        return self.start(**self.desktop([YES, chosen(self.iso), YES, *answers], program, "zenity"), **settings)

    def questions(self):
        """the windows with a question, without the one that says how far the copy is"""
        return [x for x in self.asked() if "--progress" not in x]


def check_places(check, test_program):
    for number, case in enumerate(CASES):
        p = Player("place %d" % number, test_program, case.before)
        if case.before == "shut":
            if not os.getuid():
                continue
            p.folders.program.chmod(0o555)
        got = p.choose_image(*[] if case.answer is None else [YES if case.answer else NO], **case.settings)
        p.folders.program.chmod(0o755)
        asked = p.questions()
        where = [x for x in asked if TWO_PLACES in x]
        full = {"beside": p.folders.beside, "saves": p.folders.with_saves}.get(case.full)
        check("the files of an image: " + case.name, (ran(got, p.folders.beside if case.goes_to == "beside" else p.folders.with_saves) and
              p.folders.right(case) if case.goes_to else ended(got) and "has too little room: " in asked[-1]), got, asked)
        check("the files of an image: %s: what is asked and said" % case.name, len(where) == (case.answer is not None) and
              all(p.folders.asked_rightly(case, x, not x.endswith("|--default-cancel")) for x in where) and
              (NO_ROOM % full in got[2] and NO_ROOM % full in asked[2] if full else "too little room for" not in got[2]), got, asked)
    p = Player("place kde", test_program)
    got = p.choose_image(NO, program="kdialog", XDG_CURRENT_DESKTOP="KDE")
    check("the files of an image: kdialog's two buttons", ran(got, p.folders.with_saves) and "|--yes-label|Beside the game|--no-label|"
          "In my user's folder|--yesno|" in p.questions()[-1], got, p.asked())
    p = Player("place by a link", test_program, "among the saves")
    (p.base / "link").symlink_to(p.folders.data)
    got = p.choose_image(LOCALAPPDATA=str(p.base / "link"))
    check("the files of an image: a program among the saves, whose folder has another name by a link",
          ran(got, p.base / "link" / "halo2-port" / "d") and not any(TWO_PLACES in x for x in p.asked()), got, p.asked())
    for name, typed, goes_to in (("Enter", "", "beside"), ("the word", "user", "with_saves")):
        p = Player("place in a terminal, " + name, test_program)
        got = in_terminal(p, [str(p.iso).replace(" ", "\\ "), "copy", typed])
        check("the files of an image: a terminal, " + name, ran(got, getattr(p.folders, goes_to)), got)
    check_begun(check, test_program)


def check_begun(check, test_program):
    """A copy beside the program that is broken off goes on there, and the player is told so before the image is chosen."""
    p = Player("place begun", test_program)
    dead = p.choose_image(YES, PORT_TEST_KILLED=str(p.killed_at(p.folders.files)))
    held = image_files(p.folders.beside)
    check("a copy beside the program, broken off", dead[0] < 0 and held.pop(COPY_BEGUN, None) and len(held) > 1 and p.memory() is None,
          dead, sorted(held))
    got = p.start()
    check("the next start says where it was begun", ended(got, BEGUN % p.folders.beside), got)
    got = p.choose_image(YES)
    check("and goes on with it there", ran(got, p.folders.beside) and p.folders.right(CASES[0]) and
          BEGUN % p.folders.beside in p.questions()[-1], got, p.asked())
    got = p.start(**p.desktop([]))
    check("the start after that asks nothing", ran(got, p.folders.beside) and not p.asked(), got)
    newer = p.base / "a newer version"
    newer.mkdir()
    p.image = shutil.copy(p.image, newer)
    got = p.start(**p.desktop([]))
    check("a newer version in another folder finds the files there", ran(got, p.folders.beside) and not p.asked(), got)


# ---- Windows ----

def windows_places(starts, programs, written):
    """Add a start for each of CASES. programs: the files that each program's folder gets; written: how Windows writes a path.
    Returns [(the case, its start's name, its folders)] for check_windows_places."""
    made = []
    for number, case in enumerate(CASES):
        name = "place %d" % number
        folders = Folders(starts.base / (name + " folders"), case.before)
        for program in programs:
            shutil.copyfile(program, folders.program / program.name)
        # (Windows takes large and small letters for the same, and a setting may have either)
        data = written(folders.data).replace(DATA, DATA.upper()) if case.before == "among the saves" else written(folders.data)
        answers = [written(starts.base / "disc.iso"), "copy"] + ["beside"] * bool(case.answer)
        if case.before == "shut":
            folders.program.chmod(0o555)
        starts.add(name, folders.program / programs[0].name, {
            "HALO2_PORT_ROOT": "", "LOCALAPPDATA": data, "HALO2_PORT_DRIVE_D": "ask", "PORT_TEST_ANSWERS": "|".join(answers),
            "PORT_TEST_ASKED": written(starts.base / name) + ".asked", **case.settings})
        made.append((case, name, folders))
    return made


def check_windows_places(check, starts, made, written):
    for case, name, folders in made:
        folders.program.chmod(0o755)
        status, out, said, asked = starts.got(name)
        asked, out = (text.replace(DATA.upper(), DATA) for text in (asked, out))
        there = folders.beside if case.goes_to == "beside" else folders.with_saves
        # each question is followed by the button that Enter takes
        where = [x.split("USUAL|") for x in asked.split("COPY|")[1:] if TWO_PLACES in x]
        full = {"beside": folders.beside, "saves": folders.with_saves}.get(case.full)
        check("Windows: the files of an image: " + case.name, status == 0 and out == "main ran [%s]\n" % written(there) and
              folders.right(case, written) if case.goes_to else status != 0 and "has too little room: " in asked, starts.got(name))
        check("Windows: the files of an image: %s: what is asked and said" % case.name, len(where) == (case.answer is not None) and
              all(folders.asked_rightly(case, text, usual.startswith("yes"), written) for text, usual in where) and
              (NO_ROOM % written(full) in said and NO_ROOM % written(full) in asked if full else "too little room for" not in said),
              starts.got(name))
