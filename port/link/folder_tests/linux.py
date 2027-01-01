"""A Linux player: play.sh with made-up desktop windows and in a terminal, from the first start to the game."""

import os
import pty
import shutil
import subprocess

from test_discs import game_files, make_folder, make_image, taken

from .common import ROOT, first, maker, read_terminal, script


class Player(first.Place):
    """a folder with the start file, the small program in the game's place and a desktop"""

    def __init__(self, name, image):
        super().__init__(name, image)
        self.folder = self.base / "the game"
        self.folder.mkdir()
        shutil.copyfile(image, self.folder / "halo2-port")  # its mark lost, as some ways of unpacking do
        first.test_programs.ready_to_start(self.folder / "halo2-port")
        (self.folder / "play.sh").write_text(maker.linux_start({}))
        (self.folder / "check-pc.sh").write_text('printf "the check [%s] [%s]\\n" "$HALO2_PORT_DRIVE_D" "$*"\n')

    def play(self, *words, setting=None, cwd=None, **more):
        q = subprocess.run(["sh", str(self.folder / "play.sh")] + list(map(str, words)), env=self.environment(setting, more),
                           stdin=subprocess.DEVNULL, capture_output=True, timeout=120, cwd=str(cwd or self.base))
        return q.returncode, q.stdout.decode(), q.stderr.decode()

    def in_terminal(self, answer):
        """(the status, what was seen) of a start in a terminal without a desktop; the answer is typed at the question"""
        words, env = ["/bin/sh", str(self.folder / "play.sh")], self.environment(None, {})
        for name in ("DISPLAY", "WAYLAND_DISPLAY"):
            env.pop(name, None)
        child, terminal = pty.fork()
        if child == 0:
            os.chdir(str(self.base))
            os.execve(words[0], words, env)
        return read_terminal(child, terminal, b"nothing to end: ", answer)


def check_linux(check):
    image = first.build(ROOT / "port")
    files = game_files()
    copies = first.OUT / "cases" / "copies"
    whole = make_folder(copies / "it's my game (1)", files)
    iso = copies / "my disc.iso"
    make_image(iso, files)
    p = Player("linux", image)
    got = p.play(**p.desktop(["0", "0 %s" % iso, "0"]))
    check("play.sh: the first start, with an image", first.ran(got, p.root / "d") and p.copy() == taken(files), got)
    got = p.play(**p.desktop([]))
    check("play.sh: the next start", first.ran(got, p.root / "d") and not p.asked(), got)
    got = p.play(whole)
    check("play.sh: a folder passed on the command line", first.ran(got, whole) and p.memory() == "%s\n" % whole, got)
    got = p.play()
    check("play.sh: and it is remembered", first.ran(got, whole), got)
    got = p.play("my disc.iso", cwd=copies)
    check("play.sh: an image near it", first.ran(got, iso) and first.IN_PLACE % iso in got[2], got)
    got = p.play()
    check("play.sh: and the next start from it", first.ran(got, iso), got)
    got = p.play(setting=whole)
    check("play.sh: the setting", first.ran(got, whole) and p.memory().startswith("%s\nimage " % iso), got, p.memory())
    p = Player("linux none", image)
    got = p.play(**p.desktop(["1"]))
    check("play.sh: no copy", first.ended(got, "no copy of the game was given"), got)
    got = p.play(copies, **p.desktop(["1"]))
    check("play.sh: a folder that is no copy", first.ended(got) and "There is no maps folder in %s" % copies in p.asked()[0], got, p.asked())
    p = Player("linux beside", image)
    make_folder(p.folder, files)
    got = p.play()
    check("play.sh: the maps folder beside it", first.ran(got, p.folder), got)
    p = Player("linux drives", image)
    (p.folder / "drives").mkdir()
    got = p.play(iso, HALO2_PORT_ROOT="", **first.COPIED)
    check("play.sh: a folder drives beside it", first.ran(got, p.folder / "drives" / "d") and not p.root.exists(), got)
    check_carried(check, image, iso, files)
    # a question in a terminal, with the start file between the program and the player, for the log
    p = Player("linux terminal", image)
    status, seen = p.in_terminal(b"%s\r" % str(whole).encode())
    log = p.root / "log.txt"
    check("play.sh: the question in a terminal", status == 0 and b"The file's name" in seen and b"main ran [%s]" % str(whole).encode() in seen and
          p.memory() == "%s\n" % whole and (p.folder / "log.txt").is_symlink() and log.exists(), status, seen)
    status, seen = p.in_terminal(b"")
    check("play.sh: and the next start asks nothing", status == 0 and b"The file's name" not in seen and b"main ran" in seen, status, seen)
    # the folder's check starts the program too: with no copy known that is no first start, which would ask the player
    p = Player("linux check", image)
    (p.folder / "check-pc.sh").write_bytes((ROOT / "port" / "runtime" / "linux" / "check-pc.sh").read_bytes())
    # (the game's program runs play.sh in its place if HALO2_PORT_DRIVE_D is unset or empty:
    # port/runtime/start_beside.c)
    os.replace(p.folder / "halo2-port", p.folder / "the program")
    (p.folder / "the program").chmod(0o755)
    script(p.folder / "halo2-port", 'here=$(dirname "$0")\n[ "$HALO2_PORT_DRIVE_D" ] || exec sh "$here/play.sh"\nexec "$here/the program"\n')
    q = subprocess.run(["sh", str(p.folder / "check-pc.sh")], env=p.environment(None, p.desktop(["0", "0 %s" % iso])), stdin=subprocess.DEVNULL,
                       capture_output=True, text=True, timeout=120)
    check("check-pc.sh: no copy is known, and none is asked for", "The game's program starts here." in " ".join(q.stdout.split()) and
          not p.asked() and p.memory() is None, q, p.asked())
    p = Player("linux broken", image)
    (p.folder / "halo2-port").write_text("#!/no/such/program\n")
    got = p.play()
    check("play.sh: a program that does not start", got[0] in (126, 127) and got[1] == "the check [] [%s]\n" % (p.folder / "halo2-port"), got)
    got = p.play(setting=whole)
    check("play.sh: the same with the setting", got[1] == "the check [%s] [%s]\n" % (whole, p.folder / "halo2-port"), got)


def check_carried(check, image, iso, files):
    """An image's files are copied beside the program. The whole folder is then carried to another place, for a user who has no
    saves, and plays there at once."""
    p = Player("linux carried", image)

    def play(data, answers):
        """A start without a setting for the saves' place, by a user whose data lies in this folder"""
        return p.play(**p.desktop(answers), HALO2_PORT_ROOT="", LOCALAPPDATA=str(p.base / data), XDG_DATA_HOME=str(p.base / data))
    got = play("first user", ["0", "0 %s" % iso, "0", "0"])
    check("play.sh: an image's files beside it", first.ran(got, p.folder / "game files") and
          first.image_files(p.folder / "game files") == taken(files), got, p.asked())
    p.folder = p.folder.rename(p.base / "another disk")
    got = play("second user", [])
    check("play.sh: and the folder carried to another disk or PC", first.ran(got, p.folder / "game files") and not p.asked(), got, p.asked())
    (p.folder / "game files" / first.COPY_BEGUN).write_text("an image\n")
    got = play("third user", [])
    check("play.sh: a copy that was broken off there", first.ended(got) and "game files are files of a copy that was begun earlier" in p.asked()[0],
          got, p.asked())
