"""port/runtime/linux/report_checks.py: make-report.sh with a made-up person's
names, folders and addresses in everything it reads (port/runtime/report_cases.py):
none may be in the file it makes."""

import concurrent.futures
import getpass
import pathlib
import shutil
import socket
import subprocess

import report_cases
from stand_ins import OUT, ROOT, SCRIPTS, script

# Sample settings in the game's format (settings.c), plus the check mode for the filter to remove.
PROGRAM = """# GLIBC_2.4 GLIBC_2.17
[ "$HALO2_PORT_DRIVE_D" ] || exec sh "$(dirname "$0")/play.sh"
[ "$HALO2_PORT_DATA_CHECK" = settings ] || exit 9
cat >&2 <<'END'
port runtime: settings: HALO2_PORT_DRIVE_D = (a folder), from the environment
port runtime: settings: HALO2_PORT_LOG_MB = 20, from the settings file
port runtime: settings: HALO2_PORT_DATA_CHECK = settings, from the environment
port runtime: settings: HALO2_PORT_COPY_IMAGE = 0, from the environment
port runtime: settings: HALO2_PORT_WINDOW = 1, from the start file
END
exit %d
"""
# one that the system cannot start
NO_PROGRAM = """# GLIBC_2.4 GLIBC_2.17
echo "$0: error while loading shared libraries: libm.so.6: cannot open shared object file: No such file" >&2
exit 127
"""
SETTINGS_FILE = "HALO2_PORT_DRIVE_D = %s\r\n# HALO2_PORT_WINDOW = 0\r\nHALO2_PORT_LOG_MB = 20\r\nHALO2_PORT_GRAPHICS=vulkan\r\n" \
                "HALO2_PORT_SOUND_ALSA_DEVICE = desk of zyxolina\r\nPORT_ONLINE_ADDRESS = 192.0.2.7\r\n" \
                "HALO2_PORT_COPY_IMAGE = 1\r\n"
CURRENT_BUILD = "test build 5"
OLDER_BUILD = "test build 4"
VERSION = "Halo 2 (native port)\nSource: 0123456789 of 2026-01-02\n"
# The cases, by what differs in each:
# - as it is: nothing, and the log names a share as the player's copy
# - another build: the program is of an older build than play.sh
# - a build with no name: neither the program nor play.sh names one
# - another awk: an awk other than the system's usual one
# - read only: the port's folder takes no file, so the report goes to the saves
# - no start: a loader error and status 127 in place of the game's settings
# - ends soon: the program says its settings and ends with status 6, as it cannot play from the player's copy
# - a double click: no terminal, so a message window shows the report
# - a long log: a log and a version.txt that the report has to cut
# - no copy yet: the player has not chosen a copy of the game
# - saves beside it: the saves are in the folder drives beside the program
# In "no copy yet", starting the program without a data folder runs play.sh,
# whose stand-in records the question. Making a report must never prompt.
RUNS = ("as it is", "another build", "a build with no name", "another awk",
        "read only", "no start", "ends soon", "a double click", "a long log",
        "no copy yet", "saves beside it")


def other_awk():
    """an awk this system has beside the one that "awk" is, or None"""
    default = pathlib.Path(shutil.which("awk")).resolve().name
    others = [name for name in ("gawk", "mawk", "original-awk") if shutil.which(name) and name != default]
    return others[0] if others else "busybox awk" if shutil.which("busybox") else None


class ReportRun:
    """Run make-report.sh for one case from RUNS in its own folder and collect failures in self.wrong."""

    def __init__(self, shell, how):
        self.shell, self.how, self.wrong = shell, how, []
        self.base = base = OUT / shell / ("report-" + how.replace(" ", "-"))
        self.own, self.copy, self.tools, self.shown = base / "Zyx port", base / "the copy of Bob", base / "bin", base / "shown.txt"
        beside = how == "saves beside it"
        self.home = self.own if beside else base / "homes" / report_cases.USER
        self.saves = self.own / "drives" if beside else self.home / ".local/share/halo2-port"
        self.places = {"own": str(self.own), "saves": str(self.saves), "copy": str(self.copy), "home": str(self.home)}

    def run(self):
        for folder in (self.own, self.saves, self.copy, self.tools):
            folder.mkdir(parents=True)
        of_the_game = report_cases.put_game(self.copy)
        self.put_programs()
        self.put_texts()
        if self.how == "read only":
            self.own.chmod(0o555)
        double = self.how == "a double click"
        env = {"HOME": str(self.home), "PATH": "%s:/usr/bin:/bin" % self.tools,
               "USER": report_cases.USER, "LANG": "de_DE.UTF-8", "DISPLAY": ":port-test",
               "PORT_PC_CHECK_ROOT": str(self.base / "system"), "PORT_TEST_SHOWN": str(self.shown)}

        # A double click leaves no terminal. The stand-in for zenity records what the player sees.
        p = subprocess.run([shutil.which(self.shell), "make-report.sh"], env=env, cwd=str(self.own),
                           stdin=subprocess.DEVNULL, text=True, errors="replace",
                           stdout=subprocess.DEVNULL if double else subprocess.PIPE,
                           stderr=subprocess.PIPE, timeout=120)
        self.own.chmod(0o755)
        path = (self.saves if self.how == "read only" else self.own) / "report.txt"
        if not path.exists():
            self.wrong.append("no report.txt (status %d, %r)" % (p.returncode, p.stderr[-400:]))
            return self
        text = path.read_text(errors="replace")
        self.wrong += report_cases.problems(text, False, self.places, [
            "Zyx", getpass.getuser(), socket.gethostname(), str(ROOT)] + of_the_game)
        if p.returncode or p.stderr:
            self.wrong.append("status %d, %r on the standard error" % (p.returncode, p.stderr[-400:]))
        if double and text not in (self.shown.read_text() if self.shown.exists() else ""):
            self.wrong.append("the message window does not show the file")
        if not double and "%s:\nthat is the file to send." % path not in p.stdout.replace("./report.txt", str(path)):
            self.wrong.append("the screen does not name the file: %r" % p.stdout[-300:])
        self.check_file(text)
        return self

    def put_programs(self):
        """the scripts, the game's program and the stand-ins for the system's"""
        how = self.how
        for name in ("check-pc.sh", "make-report.sh"):
            shutil.copy(SCRIPTS / name, self.own)
        (self.own / "version.txt").write_text(report_cases.long_version(VERSION) if how == "a long log" else VERSION)
        program = NO_PROGRAM if how == "no start" else PROGRAM % (6 if how == "ends soon" else 0)
        if how == "a build with no name":
            script(self.own / "halo2-port", program)
            (self.own / "play.sh").write_text("#!/bin/sh\nbuild=\n")
        else:
            build = OLDER_BUILD if how == "another build" else CURRENT_BUILD
            script(self.own / "halo2-port", "# port build: %s\n" % build + program)
            (self.own / "play.sh").write_text("#!/bin/sh\nbuild='%s'\n" % CURRENT_BUILD)
        script(self.tools / "uname", "case $1 in -n) echo %s ;; *) echo x86_64 ;; esac\n" % report_cases.PC)
        script(self.tools / "getent", "echo '%s:x:1000:1000:%s,room 5,,:%s:/bin/sh'\n" %
               (report_cases.USER, report_cases.PERSON, self.home))
        script(self.tools / "id", "case $1 in -un) echo %s ;; *) echo 1000 ;; esac\n" % report_cases.ACCENT_USER)
        script(self.tools / "zenity", "cat > \"$PORT_TEST_SHOWN\"\n")
        if how == "another awk":
            script(self.tools / "awk", "exec %s \"$@\"\n" % other_awk())
        script(self.base / "system/lib/ld-linux.so.2", "exit 0\n")
        (self.base / "system/etc").mkdir(parents=True)
        (self.base / "system/etc/hostname").write_text(report_cases.ACCENT_PC + "\n")

    def put_texts(self):
        """the logs of the last two games and the settings"""
        log = report_cases.COPY_LINE + (report_cases.SHARE if self.how == "as it is" else str(self.copy)) + "\n"
        if self.how == "a long log":
            log += "".join("a line of the beginning, %d of %s\n" % (i, report_cases.USER) for i in range(30000))
        lines = [line for line, _ in report_cases.lines(False, self.places)]
        (self.saves / "log.txt").write_bytes((log + "\n".join(lines)).encode("utf-8", "surrogateescape"))
        (self.saves / "log-before.txt").write_text(
            "written by %s\nport link: stack 0x00401000 0x7a797821\n" % report_cases.PERSON)

        settings = SETTINGS_FILE % self.copy
        if self.how == "no copy yet":
            settings = settings.split("\r\n", 1)[1]
            script(self.own / "play.sh", "echo asked > \"$PORT_TEST_SHOWN\"\nexit 1\n")
        else:
            (self.saves / "data-folder.txt").write_text("%s\n" % self.copy)
        (self.saves / "settings.txt").write_bytes(settings.encode())

    def check_file(self, text):
        """Record problems with the report's sections and length.
        Also check that the script leaves no pc-check.txt and never asks
        for a folder when the player has yet to choose a copy.
        """
        if (self.own / "pc-check.txt").exists():
            self.wrong.append("pc-check.txt was written too")
        if self.how == "no copy yet" and self.shown.exists():
            self.wrong.append("the player was asked for a folder")
        for title, words in self.wanted_parts():
            part = report_cases.section(text, title) or ""
            if words not in part:
                self.wrong.append("the part \"%s\" lacks %r: %r" % (title, words, part[:400]))
        if self.how == "a long log" and "Quar" in text:
            self.wrong.append("part of a name from version.txt")
        if len(text) > 700000:
            self.wrong.append("the file is long: %d" % len(text))

    def wanted_parts(self):
        """[(a part's title, words it must have)]"""
        program = self.own / "halo2-port"
        total = subprocess.run(["cksum", str(program)], capture_output=True, text=True).stdout.split()[0]
        builds = {"another build": "NOT OF ONE BUILD: the program is %s, play.sh is %s\n" % (OLDER_BUILD, CURRENT_BUILD),
                  "a build with no name": "The build's name: none\n"}
        # The report must show the player's HALO2_PORT_COPY_IMAGE value of 1
        # from settings.txt. The stand-in prints the value of 0 that check-pc.sh
        # supplies. If the program did not start, the report must read
        # settings.txt and omit private values.
        settings = "HALO2_PORT_LOG_MB = 20 (settings.txt)\nHALO2_PORT_WINDOW = 1 (a start file)\n" \
            "HALO2_PORT_COPY_IMAGE = 1 (settings.txt)\n" \
            if self.how != "no start" else \
            "HALO2_PORT_LOG_MB = 20\nHALO2_PORT_GRAPHICS = vulkan\nHALO2_PORT_SOUND_ALSA_DEVICE = (a text, left out here)\n" \
            "PORT_ONLINE_ADDRESS = (an address)\nHALO2_PORT_COPY_IMAGE = 1\n"
        wants = [("The build",
                  "Source: 0123456789 of 2026-01-02\nThe game's program: halo2-port, %d bytes, checksum %s (cksum)\n" % (
                      program.stat().st_size, total)),
                 ("The build", builds.get(self.how, "The build's name: %s\n" % CURRENT_BUILD)),
                 ("Settings", settings),
                 ("The game before it", "written by (user)\n"),
                 ("The check of this PC", "What check-pc.sh found on this PC")]
        if self.how == "as it is":
            wants += [("The last game", report_cases.COPY_LINE + report_cases.FOLDER + "\n"),
                      ("The check of this PC", "The folder of your copy of the game's files is in order.")]
        if self.how == "a long log":
            wants.append(("The last game", " KB of this file are left out here)\n"))
        return wants


def report_checks(shell):
    """Run make-report.sh under this shell for each available case.
    Return one pair per case. The first entry names the case and lists any
    problems. The second is True if all checks for that case pass.
    """
    runs = [how for how in RUNS if how != "another awk" or other_awk()]
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        return [("make-report.sh, %s: %s" % (run.how, "; ".join(run.wrong)), not run.wrong)
                for run in pool.map(lambda how: ReportRun(shell, how).run(), runs)]
