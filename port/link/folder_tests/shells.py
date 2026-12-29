"""Test play.sh in each installed shell listed in SHELLS. A script takes the game's place."""

import concurrent.futures
import os
import pty
import shutil
import subprocess
import time
from pathlib import Path

from .common import AWKWARD_NAME, linux_program, make_linux_folder, maker, read_terminal, script

SHELLS = ("dash", "bash", "ksh", "mksh", "busybox")
FILE_FIRST = "HALO2_PORT_FILE_FIRST"
# ulimit -f counts blocks of 512 or 1024 bytes. The check allows the smaller limit up to its own 32 MiB ceiling.
MIN_LOG_BYTES = maker.SAVED_LOG_BLOCKS * 512
MAX_LOG_BYTES = 32 * 1024 * 1024


class Start:
    """the folder with a script in the game's place, in one shell"""

    def __init__(self, shell):
        self.folder = make_linux_folder(Path(shell) / AWKWARD_NAME, linux_program())
        self.base = self.folder.parent
        self.copy = self.base / "my copy & more"
        self.home = self.base / "home"
        self.saves = self.home / ".local" / "share" / "halo2-port"
        (self.copy / "maps").mkdir(parents=True)
        self.home.mkdir()
        self.words = [shutil.which(shell)] + (["sh"] if shell == "busybox" else []) + [str(self.folder / "play.sh")]

    def game(self, last):
        script(self.folder / "halo2-port", "env | grep '^HALO2_PORT_' | sort > '%s'\necho to the player\necho \"line of $PORT_TEST_GAME\" >&2\n%s\n"
               % (self.base / "settings.txt", last))

    def env(self, **more):
        return dict({"HOME": str(self.home), "PATH": "/usr/bin:/bin", "PORT_TEST_GAME": "one"}, **more)

    def play(self, *words, errors=subprocess.PIPE, env=None, **more):
        (self.base / "settings.txt").unlink(missing_ok=True)
        p = subprocess.run(self.words + list(words), env=self.env(**more) if env is None else env, stdin=subprocess.DEVNULL,
                           stdout=subprocess.PIPE, stderr=errors, text=True, cwd="/", timeout=60)
        file = self.base / "settings.txt"
        self.settings = dict(row.split("=", 1) for row in file.read_text().splitlines()) if file.exists() else {}
        return p

    def settings_the_file_can_override(self):
        """Return the names play.sh marks for the player's settings file to take precedence."""
        return set(self.settings.get(FILE_FIRST, "").split())

    def log(self, name="log.txt", at=None):
        file = (at or self.folder) / name
        return file.read_text(errors="replace") if file.exists() else None


def check_shell(check, shell):
    """play.sh in one shell. The steps share one folder: each begins with what the one before it left."""
    s = Start(shell)
    prefix = "%s: " % shell
    for step in (check_first_starts, check_settings, check_log, check_second_game, check_beside):
        step(check, s, prefix)


def check_first_starts(check, s, prefix):
    s.game("exit 7")
    p = s.play(str(s.copy))
    check(prefix + "the lines go to who reads them and into the log beside play.sh, the status comes back",
          p.returncode == 7 and p.stdout == "to the player\n" and p.stderr == "line of one\n" and s.log() == "line of one\n" and
          (s.folder / "log.txt").is_symlink() and s.settings["HALO2_PORT_DRIVE_D"] == "ask:%s" % s.copy, p, s.log(), s.settings)
    check(prefix + "a copy the player names goes before a settings file",
          "HALO2_PORT_DRIVE_D" not in s.settings_the_file_can_override(), s.settings)
    s.game("exit 0")
    p = s.play(PORT_TEST_GAME="two")
    check(prefix + "the next start, and the log before is kept", p.returncode == 0 and s.settings["HALO2_PORT_DRIVE_D"] == "ask" and
          s.log() == "line of two\n" and s.log("log-before.txt") == "line of one\n", p, s.log(), s.log("log-before.txt"))


def check_settings(check, s, prefix):
    """The player's settings file goes before what play.sh chose, for each setting it made; the program knows them by their
    names in one more setting."""
    chosen = set(s.settings) - {FILE_FIRST}
    defaults = {"HALO2_PORT_DRIVE_D", "HALO2_PORT_WINDOW", "HALO2_PORT_GRAPHICS", "HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_WINDOW_SCALE"}
    check(prefix + "every setting it chooses is named for the settings file",
          s.settings_the_file_can_override() == chosen >= defaults and s.settings["HALO2_PORT_WINDOW_SCALE"] == "auto", s.settings)
    mine = {"HALO2_PORT_WINDOW_SCALE": "3", "HALO2_PORT_GRAPHICS": "software", "HALO2_PORT_LANGUAGE": "1", "HALO2_PORT_DRIVE_D": str(s.copy)}
    s.play(**mine)
    check(prefix + "the player's own settings are left alone and not named, the others are made", mine.items() <= s.settings.items() and
          s.settings_the_file_can_override() == set(s.settings) - set(mine) - {FILE_FIRST} and s.settings["HALO2_PORT_WINDOW"] == "1", s.settings)
    p = s.play(env={"HOME": str(s.home)})
    check(prefix + "it starts with an environment that has a home alone", p.returncode == 0 and s.settings["HALO2_PORT_WINDOW_SCALE"] == "auto", p)


def check_log(check, s, prefix):
    p = s.play(errors=subprocess.DEVNULL)
    check(prefix + "with nobody to read the lines the program keeps its own log, and nothing is put before it",
          p.returncode == 0 and "line of" in s.log() and s.log("log-before.txt") is not None, p, s.log())
    p = s.play(HALO2_PORT_LOG="0", PORT_TEST_GAME="none")
    check(prefix + "HALO2_PORT_LOG=0 leaves the lines where they go", p.stderr == "line of none\n" and "none" not in s.log(), p, s.log())
    (s.saves / "settings.txt").write_text("HALO2_PORT_LOG = 0\n")
    p = s.play(PORT_TEST_GAME="none")
    check(prefix + "the same in the settings file", p.stderr == "line of none\n" and "none" not in s.log(), p, s.log())
    log_test_bytes = 40_000_000
    s.game("head -c %d /dev/zero | tr '\\0' x >&2; echo its last line >&2; exit 5" % log_test_bytes)
    with open(s.base / "read.txt", "wb") as reader:
        p = s.play(HALO2_PORT_LOG="1", errors=reader)
    read, kept = (s.base / "read.txt").stat().st_size, (s.folder / "log.txt").stat().st_size
    check(prefix + "a game that writes 40 MB: who reads its lines gets them all, the log ends at 32 MB or less, the status comes back",
          p.returncode == 5 and read > log_test_bytes and MIN_LOG_BYTES <= kept <= MAX_LOG_BYTES, p.returncode, read, kept)
    (s.base / "read.txt").unlink()


def check_second_game(check, s, prefix):
    """A second game while the first one runs, and Ctrl+C."""
    shutil.rmtree(s.saves)
    s.play()
    script(s.folder / "halo2-port", "trap 'echo it ends in its own time >&2; sleep 0.3; echo its last line >&2; exit 130' INT\n"
           "echo line of $PORT_TEST_GAME >&2\n[ $PORT_TEST_GAME = second ] && exit 2\n: > '%s'\nwhile :; do sleep 0.1; done\n" % (s.base / "runs"))
    child, terminal = pty.fork()
    if child == 0:
        os.chdir("/")
        os.execve(s.words[0], s.words, s.env(PORT_TEST_GAME="first"))
    until = time.time() + 30
    while (not (s.base / "runs").exists() or "line of first" not in (s.log() or "")) and time.time() < until:
        time.sleep(0.05)
    second = s.play(PORT_TEST_GAME="second")
    check(prefix + "a second game has a log of its own and leaves the first one's", second.returncode == 2 and s.log() == "line of first\n" and
          s.log("log-second.txt", s.saves) == "line of second\n", second, s.log(), s.log("log-second.txt", s.saves))
    os.write(terminal, b"\x03")
    status, seen = read_terminal(child, terminal)
    check(prefix + "Ctrl+C in a terminal ends the game in its own time: its last lines are seen and in the log, its status comes back",
          status == 130 and b"its last line" in seen and s.log().endswith("its last line\n"), status, seen, s.log())


def check_beside(check, s, prefix):
    """The maps folder and a folder drives beside play.sh; a folder that cannot be written to."""
    s.game("exit 0")
    shutil.rmtree(s.saves)
    for name in ("log.txt", "log-before.txt"):
        (s.folder / name).unlink(missing_ok=True)
    for name in ("maps", "drives"):
        (s.folder / name).mkdir()
    p = s.play()
    check(prefix + "the maps folder beside play.sh, and the folder drives with its log", p.returncode == 0 and not s.saves.exists() and
          s.settings["HALO2_PORT_DRIVE_D"] == "ask:%s" % s.folder and s.settings["HALO2_PORT_ROOT"] == str(s.folder / "drives") and
          {"HALO2_PORT_DRIVE_D", "HALO2_PORT_ROOT"} <= s.settings_the_file_can_override() and
          s.log("log.txt", s.folder / "drives") == "line of one\n", p, s.settings)
    (s.folder / "log.txt").unlink()
    elsewhere = s.base / "drives elsewhere"
    s.folder.chmod(0o555)
    try:
        p = s.play(HALO2_PORT_ROOT=str(elsewhere))
        check(prefix + "from a folder that cannot be written to, with the drives elsewhere, it starts, and the log is with the drives",
              p.returncode == 0 and s.log("log.txt", elsewhere) == "line of one\n" and p.stderr == "line of one\n" and
              not (s.folder / "log.txt").exists(), p, s.log("log.txt", elsewhere))
    finally:
        s.folder.chmod(0o755)


def check_shells(check):
    shells = [shell for shell in SHELLS if shutil.which(shell)]
    with concurrent.futures.ThreadPoolExecutor(len(shells)) as pool:
        for done in [pool.submit(check_shell, check, shell) for shell in shells]:
            done.result()
    return ", ".join(shells)
