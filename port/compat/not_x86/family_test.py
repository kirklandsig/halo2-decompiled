#!/usr/bin/env python3
"""Tests an AArch64 build without game data, a graphics driver, a window system or sound output.

    python3 port/compat/not_x86/family_test.py [--tag arm64] [FAMILY ...]
    python3 port/compat/not_x86/family_test.py --loader
    python3 port/compat/not_x86/family_test.py --app

Start at main for test selection and FamilyTests.check for one test.
The tests compile their own part from the tree. So main ends at once if the link was made of other files than the tree has
now (made_of.py).
Each C++ test is built as game code and uses the port objects from the link.
The link tests start the game on an empty drive and check its error screen.
--loader checks a normal start and a start with the preferred address
occupied. Only the second run must report a nonzero relocation.
--app checks parts of the runtime, plays a film in the library and compares
the library's picture on both page sizes with the picture from the fixed link.
"""

import argparse
import functools
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.dont_write_bytecode = True
import film_in_app
import made_of
from link_arm import GAME_COPY, IMAGE_PAGES, HERE, ROOT, load, tool
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402

LARGE_PAGE_ARGS = ["-p", "16384"]
FAMILIES = {
    "window": ["room"],
    "qos": ["qos"],
    "online": ["online_offline", "online_native", "network_cards"],
    "library": ["compression", "pages", "movie"],
    "graphics": ["program", "device", "game_graphics", "frame", "draw", "pixel", "depth", "stipple", "water"],
    "sound": ["startup", "frame", "buffer", "stream", "decoder", "effects", "samples", "mixer", "game", "processing"],
    "link": ["start"],
}
MISSING_MAPS = ("mainmenu", "shared", "single_player_shared")      # the maps the game asks for on an empty drive
# The number of the frame whose picture of the error screen --app takes from the fixed link. The game's first frame is still
# another picture, and from the second on all are the same. The library's picture has to be of this frame or a later one.
PICTURE_FRAME = 30
# how long a program may take, in seconds, before it is held to stand still; and the status of one that was stopped
GIVE_UP, STOPPED = 1200, 124
# the line that ends a family's test when it went well, where there is one beside its checks
ENDS = {"window": "done 0", "library": "DONE", "sound": "DONE", "graphics": "done 0 failures"}
# --app's small programs, each by app_NAME_test.c with these files of the runtime, built as the app has them
APP_PARTS = {
    "files": ("files", "disc_files", "disc_image", "map_copies", "game_waits", "handles", "saves", "save_full_disk", "errors",
              "lost_files", "save_lost_disk"),
    "protect": ("memory", "errors"),
    "evdev": (),
    "faults": ("arm_faults",),
}


class Program:
    """Describes how to link and run one test program.

    objects lists the object files. wraps names the functions whose calls
    the linker redirects to test wrappers. settings applies to every run.
    Each entry in cases gives the command arguments for one run.
    """

    def __init__(self, objects, wraps=(), settings=(), cases=((),)):
        self.objects, self.wraps, self.settings, self.cases = list(objects), list(wraps), list(settings), cases


class FamilyTests:
    """The tests on one link's objects."""

    def __init__(self, args):
        self.args = args
        self.base = ROOT / "build/port" / args.tag
        self.out = self.base / "tests"
        self.out.mkdir(exist_ok=True)
        # The list is read and not the folder: a link before may have left the same file there under another number.
        self.linked = [Path(line) for line in (self.base / "objects.rsp").read_text().splitlines()]
        self.probe, self.library = load("probe", "port/probe.py"), load("library", "port/library/test.py")
        answers = load("answers", HERE + "/same_answers.py")
        self.target, self.cc, self.flags, start = answers.KINDS["arm64-32"]
        self.start = answers.one_processor() + start
        self.env = dict(PATH=os.environ["PATH"], HOME=str(self.out), HALO2_PORT_ROOT=str(self.out), HALO2_PORT_GAMEPADS="0",
                        HALO2_PORT_GRAPHICS="software", HALO2_PORT_WINDOW="0", SDL_VIDEODRIVER="dummy", LC_ALL="C")
        self.page_delete = self.library.MICROSOFT_SCALAR_DELETE.replace("@", "~")

    # ---- building ----

    def run(self, cmd, cwd=ROOT):
        done = subprocess.run(cmd, capture_output=True, cwd=cwd, env=self.env, timeout=GIVE_UP, text=True, errors="replace")
        if done.returncode:
            raise RuntimeError(done.stdout + done.stderr + "\nstatus %d" % done.returncode)
        return done.stdout

    def names(self, obj, *options):
        return sorted({line.split()[0] for line in self.run([tool("llvm-nm"), "-P", *options, obj]).splitlines()})

    def rename(self, obj, pairs, more=()):
        """gives an object's names new ones: [(the old, the new)]"""
        listed = obj.with_suffix(".names")
        listed.write_text("".join("%s %s\n" % pair for pair in pairs))
        self.run([tool("llvm-objcopy"), "--redefine-syms=" + str(listed), *more, obj])

    def build(self, source, defines=()):
        """a test, or a game file it needs, as an object with the names of the link's"""
        obj = self.out / (Path(source).stem + ".o")
        if source.endswith(".cpp"):
            settings = self.probe.settings(target=self.target, cc="cdecl", game_build=True)
            words = [w for w in self.probe.command(settings, source, self.out) if w != "-fsyntax-only"]
            cmd = words[:-1] + ["-I" + str(self.out), "-ffunction-sections", "-O1"] + list(defines) + [words[-1]]
            done = self.probe.arm_object(cmd, obj, self.env)
            if done.returncode:
                raise RuntimeError(done.stderr)
        else:
            self.run(["clang"] + self.cc + ["-Iport/platform", "-fms-extensions", "-O2", "-w", "-c", source, "-o", obj] +
                     list(defines))
        more = GAME_COPY[:] if source.endswith(".cpp") else []
        if obj.stem == "pages_test":
            more += ["--redefine-sym=observe_page_delete=__wrap_" + self.page_delete,
                     "--redefine-sym=real_page_delete=__real_" + self.page_delete]
        self.rename(obj, [(name, name.replace("@", "~")) for name in self.names(obj) if "@" in name], more)
        return obj

    def own(self, *patterns):
        """the link's objects of those names"""
        found = []
        for pattern in patterns:
            objects = [obj for obj in self.linked if obj.match("?????_" + pattern + ".o")]
            if not objects:
                raise RuntimeError("no objects for " + pattern)
            found += objects
        return found

    def runtime(self):
        """Return the runtime objects shared by the online, QoS, library, graphics and sound tests."""
        return self.own("low_memory", "port__link__thread_start", "port__compat__msvc_runtime", "port__runtime__*")

    # ---- each family's programs ----

    def window_program(self, test):
        # Only the cases that do not try to exhaust a PC's address space.
        return Program([self.build("port/window/window_test_room.c")] + self.own("port__window__window_room"),
                       cases=[(case, "") for case in ("ticks", "close-others", "close-lobby", "close-alone", "close-deaf")])

    def online_program(self, test):
        defines = ["-DPORT_ONLINE_NATIVE"]
        online = self.own("port__online__*") + [self.build("port/online/voice_speakers_test_stand_in.c", defines)]
        if test == "qos":
            calls = ("socket", "close", "set_nonblocking", "set_option", "bind", "place", "random", "milliseconds")
            return Program([self.build(HERE + "/qos_test.cpp", defines), self.build(HERE + "/qos_test_host.c", defines)] +
                           self.runtime() + online,
                           ["sendmsg", "recvmsg", "pthread_create"] + ["port_net_" + name for name in calls],
                           ["PORT_ONLINE_ADDRESS=127.0.0.1", "PORT_ONLINE_PORT_BASE=30000"])
        if test == "network_cards":
            # host C alone, with a main of its own
            host = self.own("port__online__online_host*", "port__online__voice_[!e]*", "port__runtime__arm_faults")
            return Program([self.build("port/online/network_cards_test.c", defines)] + host + online[-1:],
                           ["pthread_attr_init", "port_net_host_cards", "port_net_milliseconds"],
                           ["PORT_ONLINE_PORT_BASE=30000"], [(), ("alone",)])
        made = Program([self.build("port/online/%s_test.cpp" % test, defines)] + self.runtime() + online,
                       ["pthread_create"])
        if test == "online_native":
            made.objects.append(self.build("port/online/online_native_test_host.c", defines))
            made.wraps.append("port_net_milliseconds")      # (the test has a clock of its own in front of the port's)
            self.run(["clang"] + self.cc + self.flags + defines + ["-shared", "-fPIC", "-O2", "-w",
                      "port/online/online_native_test_server.c", "-o", self.out / "libpulse.so.0"])
            made.settings.append("LD_LIBRARY_PATH=" + str(self.out))
        return made

    def library_program(self, test):
        fixture = self.build("port/library/%s_test.cpp" % test, ["-DMOVIE_TEST_WITH_RUNTIME"])
        made = Program([fixture] + self.runtime(), ["pthread_create"])
        made.objects += [self.own("port__library__" + name)[0] for name in self.library.SOURCES[test]]
        sources = list(self.library.CALLERS[test])
        if test == "compression":
            sources += ["loop_allocator", "loop_allocator_zlib"]
        if test == "pages":
            sources.remove("network_memory_initialize")
            made.objects.append(self.build("port/library/pages_test_factory.cpp"))
            made.wraps.append(self.page_delete)
        made.objects += [self.build(source_tree.path_of(name + ".cpp")) for name in sources]
        return made

    @functools.cached_property
    def graphics(self):
        """port/graphics/test.py, with the game's vertex program written out for its tests"""
        graphics = load("graphics", "port/graphics/test.py")
        graphics.OUT = self.out
        if not graphics.write_game_program():
            sys.exit("the game's vertex program was not found")
        return graphics

    def check_draw_marks(self):
        """Check that clang emits atomic loads and stores for the device's first draw mark.
        The device sets the mark without the draw queue's lock."""
        text = self.run(["clang", *self.cc, "-O2", "-S", "-emit-llvm", "-fms-extensions", "-Iport/platform", "-I" + HERE,
                         "-include", HERE + "/x86_names.h", "port/graphics/graphics_threads.c", "-o", "-"])
        for step in ("load", "store"):
            if not re.search(step + r" atomic i64.*@port_pipe_device_first", text):
                raise RuntimeError("missing atomic " + step + " of the first device draw")

    def graphics_program(self, test):
        graphics = self.graphics
        if test == "program":
            self.check_draw_marks()
        own = self.build("port/graphics/host/program_test.c", ["-Dmain=port_low_main"]) if test == "program" else \
            self.build("port/graphics/%s_test.cpp" % test)
        # Match the shared software draws of graphics/test.py on
        # machines of any size. Leave the whole game's choice alone.
        made = Program([own] + self.runtime() + self.own("port__graphics__*"), ["pthread_create"], ["HALO2_PORT_RASTER_THREADS=4"])
        if test == "game_graphics":
            made.objects += [self.build(source) for source in graphics.GAME_TESTS["game_graphics_test.cpp"]]
        made.objects += self.own("port__window__*")
        if test != "program":
            # Only game objects have four-byte longs. The program test is host C.
            counters = self.build(HERE + "/counts_test.c")
            self.rename(own, [(name[len("test_"):], name) for name in self.names(counters, "--defined-only")
                              if name.startswith("test_port_")])
            made.objects.append(counters)
        return made

    def sound_program(self, test):
        # waits_game.cpp calls the whole game; waits.c does without it
        sound = [obj for obj in self.own("port__sound__*") if "waits_game" not in obj.name]
        made = Program([self.build("port/sound/%s_test.cpp" % test)] + self.runtime() + sound +
                       [self.build("port/sound/observe_test.c")], ["pthread_create", "free", "dlopen", "sound_now"])
        if test in ("game", "processing"):
            made.objects += self.sound_callers(test)
        if test == "game":
            made.wraps.append("?sound_effects_reload_image~~YAXXZ")
        return made

    def sound_callers(self, test):
        # Use the same inline definitions and float constants as sound/test_build.py.
        sound = load("sound", "port/sound/test_build.py")
        sound.OUT = self.out
        sound.compile_one = lambda command, source, prefix, log: self.build(str(source.relative_to(ROOT)), command)
        names = ["sound_driver_initialization", "sound_driver_voices_and_fades", "sound_effects_image",
                 "sound_stream_flush", *sound.GAME_SUPPORT, "sound_stream_codecs"]
        names += ["sound_driver_channels"] if test == "game" else \
            ["sound_random_parameters", "sound_gain_curves", "sound_level_constants"]
        objects = [sound.game_support([], name, None) for name in names]
        if test == "processing":
            objects += [self.build("port/sound/parameters_test.cpp"), self.build("port/sound/velocity_test.cpp"),
                        sound.startup_constants([], None)]
        return objects

    def test_program(self, folder, test):
        """builds a family's test and makes its runs: what they print"""
        make = {"window": self.window_program, "qos": self.online_program, "online": self.online_program,
                "library": self.library_program, "graphics": self.graphics_program, "sound": self.sound_program}[folder]
        made, binary = make(test), self.out / (folder + "-" + test)
        self.run(["clang", self.cc[0]] + self.flags + ["-no-pie", "-Wl,--gc-sections", "-o", binary] +
                 ["-Wl,--wrap=" + name for name in made.wraps] + made.objects + ["-lpthread", "-lgcc_s", "-lm", "-ldl"])
        command = self.start + [word for setting in made.settings for word in ("-E", setting)] + [binary]
        return "".join(self.run(command + list(case), self.out) for case in made.cases)

    # ---- the whole game, started ----

    def app_memory(self):
        """the image's own callback, stream and pointer checks, in a small program with app_threads and low_memory"""
        program = self.out / "app-memory"
        self.run(["clang"] + self.cc + self.flags + [IMAGE_PAGES, "-O2", "-Wall", "-Wextra", "-no-pie", HERE + "/app_memory_test.c",
                 *self.own("app_image", "app_threads", "low_memory"), "-pthread", "-lgcc_s", "-lm", "-o", program])
        return "".join(self.run(self.start + pages + [program, *words]) for pages in ([], LARGE_PAGE_ARGS)
                       for words in ([], ["primary"]))

    def app_part(self, test):
        """one part of the runtime as the app has it, in a small program of its own, on the larger pages"""
        program = self.out / ("app-" + test)
        mode = "-DPORT_LOW_IMAGE" if test == "protect" else "-DPORT_APP"
        self.run(["clang", *self.cc, *self.flags, IMAGE_PAGES, "-O2", mode, "-DPORT_LOW_LINK", "-Iport/platform",
                  "-fms-extensions", "-Wno-ignored-attributes", "-ffunction-sections", "-Wl,--gc-sections",
                  HERE + "/app_" + test + "_test.c", *("port/runtime/" + name + ".c" for name in APP_PARTS[test]), "-o", program])
        with tempfile.TemporaryDirectory(dir=self.out) as folder:
            return self.run(self.start + LARGE_PAGE_ARGS + [program], folder)

    def app_film(self):
        """a film with sound in the library: the stand-in decoder's tones have to reach the wave file"""
        program, decoder = self.out / "film" / "app-film", self.out / "film" / "libavcodec.so.63"
        shutil.rmtree(program.parent, ignore_errors=True)
        film_in_app.make_drive(program.parent / "d")
        self.run(["clang", *self.cc, *self.flags, IMAGE_PAGES, "-O2", "-Wall", "-Wextra", "-fPIE", "-pie", HERE + "/app_film_test.c",
                  "-ldl", "-o", program])
        self.run(["clang", *self.cc, *self.flags, "-O2", "-Wall", "-Wextra", "-shared", "-fPIC",
                  "port/library/film_test_decoder.c", "-lm", "-o", decoder])
        shutil.copy(decoder, decoder.with_name("libavutil.so.61"))      # the player looks for a pair beside the program
        wave = program.parent / "sound.wav"
        settings = dict(self.env, HOME=str(program.parent), HALO2_PORT_ROOT=str(program.parent / "root"),
                        HALO2_PORT_DRIVE_D=str(program.parent / "d"), HALO2_PORT_SOUND_WAV=str(wave), HALO2_PORT_RASTER_THREADS="4",
                        PORT_ONLINE_ADDRESS="off")
        library, *settings = self.app_arguments(settings)
        text = self.run(self.start + [program, library, wave, *settings])
        wrong = film_in_app.heard(wave)
        if wrong:
            raise RuntimeError(text + "the film's sound does not arrive: " + wrong)
        return text + "PASS the film's own tones arrive on both sides\n"

    def app_arguments(self, settings):
        """what a program that loads the library is given: its path and each setting as NAME=VALUE"""
        return [self.base / "libgame.so", *(name + "=" + value for name, value in settings.items())]

    def app_driver(self):
        """an ordinary program with no object of the port's that loads the library as an app does"""
        driver = self.out / "app-test"
        self.run(["clang"] + self.cc + self.flags + [IMAGE_PAGES, "-O2", "-Wall", "-Wextra", "-fPIE", "-pie", HERE + "/app_test.c",
                                                     "-pthread", "-ldl", "-o", driver])
        exports = self.run([tool("llvm-nm"), "-D", "--defined-only", self.base / "libgame.so"])
        if {row.split()[-1] for row in exports.splitlines()} != {"port_" + n for n in
                ("start", "status", "pause", "resume", "close", "stop", "last")}:
            raise RuntimeError("unexpected exports\n" + exports)
        return driver

    def play(self, test, use_app_driver, root, frame):
        """starts the game on an empty drive below root: (what it printed, its exit status)"""
        settings = dict(self.env, HOME=str(root), HALO2_PORT_ROOT=str(root), HALO2_PORT_DRIVE_D=str(root / "d"),
                        HALO2_PORT_INPUT_DIR=str(root / "input"), HALO2_PORT_FRAME_FILE=str(frame))
        command = self.start.copy()
        if self.args.loader or self.args.app:
            # Keep all runs on the same small set of drawing threads.
            settings.update(HALO2_PORT_RASTER_THREADS="4", PORT_ONLINE_ADDRESS="off", PORT_ONLINE_PORT_BASE="30000")
        if test == "moved":
            settings["HALO2_PORT_TEST_OCCUPY"] = "1"
            command += LARGE_PAGE_ARGS
        if use_app_driver:
            # The game writes a new picture every 0.15 s, so that the driver can check that a pause stops the writing.
            # TEST_PICTURE makes the driver wait for the picture that is compared.
            settings.update(HALO2_PORT_FRAME_FILE_SECONDS="0.15", TEST_PICTURE=str(PICTURE_FRAME),
                            HALO2_PORT_SOUND_WAV=str(root / "silence.wav"))
            command += [self.app_driver(), *self.app_arguments(settings)]
            settings = dict(PATH=os.environ["PATH"], LC_ALL="C")
        else:
            # The game keeps drawing the error screen until stopped, which is when it has shown and said all that is asked.
            settings["HALO2_PORT_FRAME_NUMBER"] = str(PICTURE_FRAME)
            program = self.base.parent / "arm64/game-arm.elf" if self.args.app else \
                self.base / ("game-pie.elf" if self.args.loader else "game-arm.elf")
            return self.play_until(command + [program], root, settings,
                                   lambda text: frame.with_name(frame.name + ".txt").is_file() and
                                   all("there is no %s.map " % name in text for name in MISSING_MAPS))
        done = subprocess.run(command, cwd=root, env=settings, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              text=True, errors="replace", timeout=GIVE_UP)
        return done.stdout + "status %d\n" % done.returncode, done.returncode

    @staticmethod
    def play_until(command, root, settings, shown):
        """Runs a program until shown returns true for its output or GIVE_UP seconds pass.
        The program normally keeps running, so stop it at either limit.
        Return the output and STOPPED if this function kills the program.
        If the program exits on its own, return its output and exit status.
        """
        printed = root / "printed.txt"
        with open(printed, "wb") as out:
            game = subprocess.Popen(command, cwd=root, env=settings, stdout=out, stderr=subprocess.STDOUT)
            until = time.monotonic() + GIVE_UP
            while game.poll() is None and time.monotonic() < until and not shown(printed.read_text(errors="replace")):
                time.sleep(0.1)
            status = game.poll()
            if status is None:
                game.kill()
                game.wait()
                status = STOPPED
        return printed.read_text(errors="replace") + "status %d\n" % status, status

    def start_game(self, test):
        """the whole game on an empty drive, so that the player's files make no difference: it says which maps are
        missing and draws its error screen"""
        use_app_driver = self.args.app and test != "plain"
        with tempfile.TemporaryDirectory(dir=self.out) as folder:
            root = Path(folder)
            (root / "d").mkdir()
            (root / "input").mkdir()
            frame, notes = root / "frame.bmp", root / "frame.bmp.txt"
            text, status = self.play(test, use_app_driver, root, frame)
            # The error picture can precede the last background map
            # request. Compare the pixels themselves on the short runs.
            for name in MISSING_MAPS[:1] if use_app_driver else MISSING_MAPS:
                if "there is no %s.map " % name not in text:
                    raise RuntimeError(text + "missing request for %s.map" % name)
            if status != (0 if use_app_driver else STOPPED) or "the game crashed" in text or not frame.is_file():
                raise RuntimeError(text + "missing frame, crash or unexpected status")
            if not notes.is_file() or "backend\theadless" not in notes.read_text():
                raise RuntimeError(text + "missing headless frame notes")
            if self.args.loader or use_app_driver:
                slide = re.search(r"port loader: .* slide (0x[0-9a-f]+|0),", text)
                if not slide or (test == "moved" and int(slide[1], 0) == 0):
                    raise RuntimeError(text + "missing loader handoff or relocation")
            if use_app_driver:
                number = re.search(r"^frame\t(\d+)$", notes.read_text(), re.M)
                if not number or int(number[1]) < PICTURE_FRAME:
                    raise RuntimeError(text + "the picture is of frame %s, before frame %d" % (
                        number and number[1], PICTURE_FRAME))
                if frame.read_bytes() != (self.out / "link-plain.bmp").read_bytes():
                    raise RuntimeError(text + "different from the fixed link's picture")
                text += "PASS same BMP sha256 " + hashlib.sha256(frame.read_bytes()).hexdigest() + "\n"
            frame.replace(self.out / ("link-" + test + ".bmp"))
            notes.replace(self.out / ("link-" + test + ".bmp.txt"))
        return text + "PASS empty drive, headless frame and missing map diagnostic\n"

    # ---- the tests, one after another ----

    def check(self, folder, test):
        """Builds and runs one test, prints the result and saves the output in its log.
        Return true if the test passes and false if it fails or times out.
        """
        name = folder + "-" + test
        if name == "sound-samples":
            name = "sound-sources"  # keep the report label and log name
        try:
            if folder != "link":
                text = self.test_program(folder, test)
            elif test in APP_PARTS:
                text = self.app_part(test)
            elif test == "memory":
                text = self.app_memory()
            elif test == "film":
                text = self.app_film()
            else:
                text = self.start_game(test)
            passed = re.search(r"(\d+) of (\d+) checks pass", text)
            count = len(re.findall(r"^PASS ", text, re.M))
            if folder in ("online", "qos") and passed and passed[1] == passed[2]:
                count = int(passed[1])
            good = count and "FAIL" not in text and (folder not in ENDS or ENDS[folder] in text.splitlines())
            if not good:
                raise RuntimeError(text or "no test output")
            print(name, "passes,", count, "checks" if count != 1 else "check")
        except (RuntimeError, subprocess.TimeoutExpired) as error:
            text, good = str(error), False
            if isinstance(error, subprocess.TimeoutExpired):
                text += "\n" + ((error.stdout or b"") + (error.stderr or b"")).decode(errors="replace")
            total = re.search(r"\d+ of \d+ checks pass", text)
            print(name, "FAILS", total[0] if total else text.splitlines()[0][:150], "(see %s.log)" % name)
        (self.out / (name + ".log")).write_text(text)
        return good

    def tests(self, folder):
        if folder == "link" and self.args.app:
            return [*APP_PARTS, "memory", "film", "plain", "start", "moved"]
        if folder == "link" and self.args.loader:
            return ["start", "moved"]
        return [test for test in FAMILIES[folder] if not (self.args.no_sockets and test == "online_native")]


def require_current_links(args):
    """End the program if a link that the tests use is not the one that the tree would give."""
    link = "python3 " + HERE + "/link_arm.py --arm64 "
    mode = "--app" if args.app else "--pc link --loader" if args.loader else "--pc link"
    made_of.require_current(ROOT / "build/port" / args.tag, link + mode + " --tag " + args.tag)
    if args.app:
        made_of.require_current(ROOT / "build/port/arm64", link + "--pc link")     # its picture is what the library's has to be


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--tag")
    ap.add_argument("--no-sockets", action="store_true", help="omit the native online fixture that needs loopback")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--app", action="store_true", help="compare a dlopen start on both page sizes with the fixed link")
    mode.add_argument("--loader", action="store_true", help="start the PIE at both addresses")
    ap.add_argument("families", nargs="*", metavar="FAMILY")
    args = ap.parse_args()
    if args.loader or args.app:
        if args.families and args.families != ["link"]:
            ap.error("--loader or --app checks the full link alone")
        args.families = ["link"]
    for folder in args.families:
        if folder not in FAMILIES:
            ap.error("no such family: " + folder)
    args.tag = args.tag or ("arm64-app" if args.app else "arm64-loader" if args.loader else "arm64")
    os.chdir(ROOT)
    if not (ROOT / "build/port" / args.tag / "objects.rsp").is_file():
        ap.error("no link in build/port/%s (run link_arm.py --arm64 first)" % args.tag)
    require_current_links(args)
    family = FamilyTests(args)
    results = [family.check(folder, test) for folder in args.families or FAMILIES for test in family.tests(folder)]
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
