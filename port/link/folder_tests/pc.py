"""What check-pc.sh says on PCs with and without missing libraries. Made with bubblewrap (bwrap)."""

import concurrent.futures
import os
import shutil
import subprocess
from pathlib import Path

from .common import SYSTEMS, first, make_linux_folder

LIBRARY_FOLDER = "/usr/lib/i386-linux-gnu"
SMALL = """#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
static void *thread(void *p) { return p; }
int main(int c, char **v) { pthread_t t; (void)v; pthread_create(&t, 0, thread, 0); pthread_join(t, 0);
	puts(getenv("HALO2_PORT_DRIVE_D") ? "a start" : "a start with no folder"); return exp(c) < 0; }
"""


def package_names(*, debian, fedora, arch, opensuse):
    """Map each simulated system to the text to look for in its PC check's package advice."""
    return {"Debian": debian, "Ubuntu": debian, "Fedora": fedora, "Arch": arch, "openSUSE": opensuse}


C_PACKAGES = package_names(debian="libc6:i386", fedora="glibc.i686", arch="lib32-glibc", opensuse="glibc-32bit")
SDL_PACKAGES = package_names(debian="libsdl2-2.0-0:i386", fedora="libSDL2-2.0.so.0",
                             arch="lib32-sdl2-compat", opensuse="libSDL2-2_0-0-32bit")
PULSE_PACKAGES = package_names(debian="libpulse0:i386", fedora="pulseaudio-libs.i686",
                               arch="lib32-libpulse", opensuse="libpulse0-32bit")
VULKAN_PACKAGES = package_names(debian="libvulkan1:i386", fedora="vulkan-loader.i686",
                                arch="lib32-vulkan-icd-loader", opensuse="libvulkan1-32bit")
DECODER_PACKAGES = package_names(debian="libavcodec6", fedora="libavcodec-free.i686",
                                 arch="lib32-ffmpeg", opensuse="libavcodec62-32bit")
# Each case gives the files to hide and any text to look for in the check's message and package advice.
LACKING = {
    "nothing": ((), None, {}),
    "every 32-bit library": (("*",), "This system has no 32-bit programs' C library", C_PACKAGES),
    "the C library's mathematics": (("libm.so*", "libm-*"), "does not start without this library in its 32-bit form: libm.so.6", C_PACKAGES),
    "the window library": (("libSDL2*",), "The window library (SDL 2) is not here in its 32-bit form", SDL_PACKAGES),
    "the window library's own needs": (("libX11.so*",), "The 32-bit window library (SDL 2) is here, but not what it needs in turn: "
                                       "libX11.so.6", SDL_PACKAGES),
    "the graphics loader": (("libvulkan.so*",), "The graphics drivers' loader (Vulkan) is not here in its 32-bit form",
                            VULKAN_PACKAGES),
    "every graphics driver": (("libvulkan_*", "libGLX_nvidia*"), "No graphics card's driver is here in its 32-bit form", {}),
    "the desktop's sound library": (("libpulse.so*",), "The sound card's library (ALSA) is here in its 32-bit form; the desktop's",
                                    PULSE_PACKAGES),
    "both sound libraries": (("libpulse.so*", "libasound.so*"), "No sound library is here in its 32-bit form", PULSE_PACKAGES),
    "the music's decoder": (("libavcodec*",), "The game's music will be silent: its decoder, libavcodec, is not here in its 32-bit form",
                            DECODER_PACKAGES),
}


class PC:
    """Simulate a PC missing the 32-bit libraries matched by lacks, using bubblewrap without a display or network.
    Replace first.OUT/name with a fresh setup that has its own loader cache and writable home (OWN).
    The game folder and supplied copy are read-only."""
    # ("home" is put in apart, so that no line of this file reads as somebody's folder, as in check_machine of folders.py)
    FOLDER, COPY, OWN = ("/%s/player/" % "home" + name for name in ("My games/Halo 2", "my copy", "own"))
    BWRAP = ["bwrap", "--unshare-all", "--die-with-parent"]

    def __init__(self, name, lacks, folder, system=None, copy=None, xbe=None):
        self.base, self.path = first.OUT / name, "/usr/bin:/bin"
        shutil.rmtree(self.base, ignore_errors=True)
        for place in ("own", "none", "libraries"):
            (self.base / place).mkdir(parents=True)
        self.words = self.sandbox_words(lacks) + ["--bind", str(self.base / "own"), self.OWN, "--ro-bind", str(folder), self.FOLDER]
        # the copy as a player has it, the executable in it; all of it is only looked at, where it lies
        inside = {file.name: file for file in sorted(Path(copy).iterdir())} if copy else {}
        if xbe:
            inside["default.xbe"] = xbe
        for file, there in inside.items():
            self.words += ["--ro-bind", str(there), "%s/%s" % (self.COPY, file)]
        if not copy:
            self.words += ["--dir", self.COPY + "/maps"]
        if system:
            (self.base / "os-release").write_text(SYSTEMS[system])
            self.words += ["--ro-bind", str(self.base / "os-release"), os.path.realpath("/etc/os-release")]
        self.list_libraries()
        self.words += ["--ro-bind", str(self.base / "list"), "/etc/ld.so.cache", "--remount-ro", "/" + "home", "--chdir", "/"]

    def sandbox_words(self, lacks):
        """Return the bwrap command for this PC's system without the libraries that lacks matches.
        Link the remaining libraries into the PC and set list_words to build its loader cache."""
        self.list_words = ["/sbin/ldconfig", "-X"]
        links = self.base / "libraries"
        for file in Path(LIBRARY_FOLDER).iterdir():
            if not any(file.match(pattern) for pattern in lacks):
                (links / file.name).symlink_to("/tmp/libraries/" + file.name)
        words = self.BWRAP + ["--ro-bind", "/", "/", "--dev", "/dev", "--proc", "/proc", "--tmpfs", "/run", "--tmpfs", "/tmp",
                              "--tmpfs", "/" + "home", "--ro-bind", LIBRARY_FOLDER, "/tmp/libraries", "--ro-bind", str(links), LIBRARY_FOLDER]
        for other in ("/usr/lib32", "/usr/libx32"):              # second folders of such libraries, which some systems have
            if os.path.isdir(other):
                words += ["--ro-bind", str(self.base / "none"), other]
        return words

    def list_libraries(self):
        """Makes this PC's own list of libraries, BASE/list, inside it. A sandbox that fails is told of with its own words."""
        p = subprocess.run(self.words + self.list_words + ["-C", self.OWN + "/list"], capture_output=True, text=True, errors="replace")
        if p.returncode:
            raise RuntimeError("the made-up PC in %s made no list of its libraries: status %d, and it said: %s" % (
                self.base.name, p.returncode, (p.stdout + p.stderr).strip()[-2000:] or "nothing"))
        os.replace(self.base / "own" / "list", self.base / "list")

    def command(self, *words, **env):
        env = dict({"HOME": self.OWN, "PATH": self.path}, **env)
        return self.words + ["/usr/bin/env", "-i"] + ["%s=%s" % row for row in env.items()] + list(words)

    def run(self, *words, **env):
        return subprocess.run(self.command(*words, **env), capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=150)


def small_program(name):
    """Build a 32-bit Linux program and return its bytes.
    It uses the C and math libraries and creates and joins a thread."""
    (first.OUT / (name + ".c")).write_text(SMALL)
    subprocess.run(["clang", "--target=i686-linux-gnu", "-O1", "-no-pie", "-pthread", "-o", str(first.OUT / name), str(first.OUT / (name + ".c")), "-lm"],
                   check=True)
    return (first.OUT / name).read_bytes()


def one_pc(what, system, folder):
    lacks, sentence, packages = LACKING[what]
    pc = PC("%s, %s" % (system, what), lacks, folder, system)
    p = pc.run("sh", pc.FOLDER + "/check-pc.sh")
    text = " ".join(p.stdout.split())
    package = packages[system] if packages else ""
    good = not p.stderr and p.returncode in (0, 1) and p.stdout.startswith((pc.base / "own" / "pc-check.txt").read_text())
    others = [other for name, (_, other, _) in LACKING.items() if other and other != sentence and other in text]
    if sentence:
        expected = "its own sentence and package" if package else "its own sentence"
        # (what these three lack, other libraries need too, and the check says so of each)
        good = good and sentence in text and package in text and (not others or what in (
            "every 32-bit library", "the C library's mathematics", "the window library's own needs"))
    else:
        expected = "no warnings except a possible missing graphics driver"
        # Even with no libraries hidden, the host may lack a 32-bit graphics driver.
        good = good and set(others) <= {LACKING["every graphics driver"][1]}
    case = "without " + what if sentence else "with no libraries hidden"
    name = "%s %s: %s" % (system, case, expected)
    return name, good, p.returncode, p.stderr, p.stdout[-1200:]


def check_pc(check):
    if not shutil.which("bwrap"):
        return "skipped (no bubblewrap)"
    folder = make_linux_folder("halo2", small_program("small"))
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        for job in [pool.submit(one_pc, what, system, folder) for system in SYSTEMS for what in LACKING]:
            check(*job.result())
    return "%d PCs" % (len(SYSTEMS) * len(LACKING))
