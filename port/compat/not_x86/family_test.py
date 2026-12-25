#!/usr/bin/env python3
"""Headless checks of an AArch64 link's own objects, without any game data.

    python3 port/compat/not_x86/family_test.py [--tag arm64] [FAMILY ...]
    python3 port/compat/not_x86/family_test.py --loader
    python3 port/compat/not_x86/family_test.py --app

Each C++ fixture is a game object. Use the objects of link_arm.py --arm64
for the port. No graphics driver, window system or sound output is needed.
"""

import argparse
import hashlib
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
from link_arm import GAME_COPY, IMAGE_PAGES, HERE, ROOT, load, tool

FAMILIES = {
    "window": ["room"],
    "qos": ["qos"],
    "online": ["online_offline", "online_native"],
    "library": ["compression", "pages", "movie"],
    "graphics": ["program", "device", "game_graphics", "frame", "draw", "pixel", "depth", "stipple", "water"],
    "sound": ["startup", "frame", "buffer", "stream", "decoder", "effects", "sources", "mixer", "game", "processing"],
    "link": ["start"],
}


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
    args.tag = args.tag or ("arm64-app" if args.app else "arm64-loader" if args.loader else "arm64")
    os.chdir(ROOT)
    base = ROOT / "build/port" / args.tag
    out = base / "tests"
    if not (base / "objects.rsp").is_file():
        ap.error("no link in %s (run link_arm.py --arm64 first)" % base)
    # A previous link may have had the same file at another number.
    linked = [Path(line) for line in (base / "objects.rsp").read_text().splitlines()]
    out.mkdir(exist_ok=True)
    probe = load("probe", "port/probe.py")
    answers = load("answers", HERE + "/same_answers.py")
    target, cc, flags, start = answers.KINDS["arm64-32"]
    start = answers.one_processor() + start
    settings = argparse.Namespace(compiler="clang", target=target, std="gnu++11", cc="cdecl", compat="port/compat",
                                  platform="port/platform", host_dirs=[], game_build=True, no_game_build=False)
    library = load("library", "port/library/test.py")
    env = dict(PATH=os.environ["PATH"], HOME=str(out), HALO2_PORT_ROOT=str(out), HALO2_PORT_GAMEPADS="0",
               HALO2_PORT_GRAPHICS="software", HALO2_PORT_WINDOW="0", SDL_VIDEODRIVER="dummy", LC_ALL="C")
    page_delete = library.MICROSOFT_SCALAR_DELETE.replace("@", "~")

    def run(cmd, cwd=ROOT):
        done = subprocess.run(cmd, capture_output=True, cwd=cwd, env=env, timeout=240, text=True, errors="replace")
        if done.returncode:
            raise RuntimeError(done.stdout + done.stderr + "\nstatus %d" % done.returncode)
        return done.stdout

    def build(source, defines=()):
        obj = out / (Path(source).stem + ".o")
        if source.endswith(".cpp"):
            words = [w for w in probe.command(settings, source, out) if w != "-fsyntax-only"]
            cmd = words[:-1] + ["-Isrc", "-I" + str(out), "-ffunction-sections", "-O1"] + list(defines) + [words[-1]]
            done = probe.arm_object(cmd, obj, env)
            if done.returncode:
                raise RuntimeError(done.stderr)
        else:
            run(["clang"] + cc + ["-Iport/platform", "-fms-extensions", "-O2", "-w", "-c", source,
                                  "-o", obj] + list(defines))
        names = run([tool("llvm-nm"), "-P", obj])
        pairs = obj.with_suffix(".names")
        pairs.write_text("".join("%s %s\n" % (n, n.replace("@", "~")) for n in
                                 sorted({row.split()[0] for row in names.splitlines()}) if "@" in n))
        more = GAME_COPY[:] if source.endswith(".cpp") else []
        if obj.stem == "pages_test":
            more += ["--redefine-sym=observe_page_delete=__wrap_" + page_delete,
                     "--redefine-sym=real_page_delete=__real_" + page_delete]
        run([tool("llvm-objcopy"), "--redefine-syms=" + str(pairs)] + more + [obj])
        return obj

    def own(pattern):
        found = [obj for obj in linked if obj.match("?????_" + pattern + ".o")]
        if not found:
            raise RuntimeError("no objects for " + pattern)
        return found

    def sound_callers(test):
        # Use the same inline definitions and float constants as sound/test.py.
        sound = load("sound", "port/sound/test.py")
        sound.OUT = out
        sound.compile_one = lambda command, source, prefix, log: build(str(source.relative_to(ROOT)), command)
        names = ["sound_driver_initialization", "sound_driver_voices_and_fades", "sound_effects_image",
                 "sound_stream_flush", *sound.GAME_SUPPORT, "sound_stream_codecs"]
        if test == "game":
            names.append("sound_driver_channels")
        else:
            names += ["sound_random_parameters", "sound_gain_curves", "sound_level_constants"]
        objects = [sound.game_support([], name, None) for name in names]
        if test == "processing":
            objects += [build("port/sound/parameters_test.cpp"), build("port/sound/velocity_test.cpp"),
                        sound.startup_constants([], None)]
        return objects

    fixtures = {
        "files": ("files", "handles", "saves", "errors"),
        "protect": ("memory", "errors"),
        "evdev": (),
        "faults": ("arm_faults",),
    }

    def app_driver(test):
        # One ordinary PIE with no port objects and a small link exercising
        # the image's own callback, stream and pointer checks.
        if test in fixtures:
            program = out / ("app-" + test)
            sources = ["port/runtime/" + name + ".c" for name in fixtures[test]]
            mode = "-DPORT_LOW_IMAGE" if test == "protect" else "-DPORT_APP"
            run(["clang", *cc, *flags, IMAGE_PAGES, "-O2", mode, "-DPORT_LOW_LINK", "-Iport/platform",
                 "-fms-extensions", "-Wno-ignored-attributes", "-ffunction-sections", "-Wl,--gc-sections",
                 HERE + "/app_" + test + "_test.c", *sources, "-o", program])
            with tempfile.TemporaryDirectory(dir=out) as folder:
                return run(start + ["-p", "16384", program], folder)
        if test == "memory":
            program = out / "app-memory"
            run(["clang"] + cc + flags + [IMAGE_PAGES, "-O2", "-Wall", "-Wextra", "-no-pie", HERE + "/app_memory_test.c",
                *own("app_image"), *own("app_threads"), *own("low_memory"), "-pthread", "-lgcc_s", "-lm", "-o", program])
            log = ""
            for pages in ([], ["-p", "16384"]):
                log += run(start + pages + [program])
                log += run(start + pages + [program, "primary"])
            return log
        driver = out / "app-test"
        run(["clang"] + cc + flags + [IMAGE_PAGES, "-O2", "-Wall", "-Wextra", "-fPIE", "-pie", HERE + "/app_test.c",
                                     "-pthread", "-ldl", "-o", driver])
        exports = run([tool("llvm-nm"), "-D", "--defined-only", base / "libgame.so"])
        if {row.split()[-1] for row in exports.splitlines()} != {"port_" + n for n in
                ("start", "status", "pause", "resume", "stop", "last")}:
            raise RuntimeError("unexpected exports\n" + exports)
        return driver

    def start_game(test):
        # A fresh drive makes this check independent of the player's files.
        # The game keeps drawing the error screen until stopped.
        with tempfile.TemporaryDirectory(dir=out) as folder:
            root = Path(folder)
            (root / "d").mkdir()
            (root / "input").mkdir()
            frame = root / "frame.bmp"
            settings = dict(env, HOME=folder, HALO2_PORT_ROOT=folder, HALO2_PORT_DRIVE_D=str(root / "d"),
                            HALO2_PORT_INPUT_DIR=str(root / "input"), HALO2_PORT_FRAME_FILE=str(frame))
            command = start.copy()
            if args.loader or args.app:
                # Keep both runs on the same small set of drawing threads.
                settings.update(HALO2_PORT_RASTER_THREADS="4", PORT_ONLINE_ADDRESS="off", PORT_ONLINE_PORT_BASE="30000")
            if test == "moved":
                settings["HALO2_PORT_TEST_OCCUPY"] = "1"
                command += ["-p", "16384"]
            app = args.app and test != "plain"
            if app:
                settings.update(HALO2_PORT_FRAME_FILE_SECONDS="0.15", HALO2_PORT_SOUND_WAV=str(root / "silence.wav"))
                cmd = command + [app_driver(test), base / "libgame.so"] + [k + "=" + v for k, v in settings.items()]
                settings = dict(PATH=os.environ["PATH"], LC_ALL="C")
            else:
                program = base / ("game-pie.elf" if args.loader else "game-arm.elf")
                if args.app:
                    program = base.parent / "arm64/game-arm.elf"
                cmd = ["timeout", "-k", "3", "60"] + command + [program]
            done = subprocess.run(cmd, cwd=root, env=settings, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  text=True, errors="replace", timeout=120)
            text = done.stdout + "status %d\n" % done.returncode
            # The error picture can precede the last background map
            # request. Compare the pixels themselves on the short runs.
            names = ("mainmenu",) if app else ("mainmenu", "shared", "single_player_shared")
            for name in names:
                if "there is no %s.map " % name not in text:
                    raise RuntimeError(text + "missing request for %s.map" % name)
            if done.returncode != (0 if app else 124) or "the game crashed" in text or not frame.is_file():
                raise RuntimeError(text + "missing frame, crash or unexpected status")
            notes = root / "frame.bmp.txt"
            if not notes.is_file() or "backend\theadless" not in notes.read_text():
                raise RuntimeError(text + "missing headless frame notes")
            if args.loader or app:
                slide = re.search(r"port loader: .* slide (0x[0-9a-f]+|0),", text)
                if not slide or (test == "moved" and int(slide[1], 0) == 0):
                    raise RuntimeError(text + "missing loader handoff or relocation")
            if app:
                if frame.read_bytes() != (out / "link-plain.bmp").read_bytes():
                    raise RuntimeError(text + "different from the fixed link's picture")
                text += "PASS same BMP sha256 " + hashlib.sha256(frame.read_bytes()).hexdigest() + "\n"
            frame.replace(out / ("link-" + test + ".bmp"))
            notes.replace(out / ("link-" + test + ".bmp.txt"))
            return text + "PASS empty drive, headless frame and missing map diagnostic\n"

    def check(folder, test):
        if folder == "qos":
            folder = "online"
        if folder == "link":
            if args.app and (test in fixtures or test == "memory"):
                return app_driver(test)
            return start_game(test)
        binary = out / (folder + "-" + test)
        runner = start.copy()
        wraps = []
        cases = [()]
        if folder == "window":
            # Only the cases that do not try to exhaust a PC's address space.
            objects = [build("port/window/window_test_room.c")] + own("port__window__window_room")
            cases = [(case, "") for case in ("ticks", "close-others", "close-lobby", "close-alone", "close-deaf")]
        else:
            defines = ["-DPORT_ONLINE_NATIVE"] if folder == "online" else []
            if test == "program":
                # The draw queue and the waiters use different locks.
                ir = run(["clang", *cc, "-O2", "-S", "-emit-llvm", "-fms-extensions", "-Iport/platform",
                          "-I" + HERE, "-include", HERE + "/x86_names.h", "port/graphics/graphics_threads.c", "-o", "-"])
                for op in ("load", "store"):
                    if not re.search(op + r" atomic i64.*@port_pipe_device_first", ir):
                        raise RuntimeError("missing atomic " + op + " of the first device draw")
                objects = [build("port/graphics/host/program_test.c", ["-Dmain=port_low_main"])]
            elif test == "qos":
                objects = [build(HERE + "/qos_test.cpp", defines), build(HERE + "/qos_test_host.c", defines)]
                wraps += ["sendmsg", "recvmsg"] + ["port_net_" + name for name in
                          ("socket", "close", "set_nonblocking", "set_option", "bind", "place", "random", "milliseconds")]
                runner.extend(["-E", "PORT_ONLINE_ADDRESS=127.0.0.1", "-E", "PORT_ONLINE_PORT_BASE=30000"])
            else:
                objects = [build("port/%s/%s_test.cpp" % (folder, test), defines)]
            objects += own("low_memory") + own("port__link__thread_start")
            objects += own("port__compat__msvc_runtime") + own("port__runtime__*")
            wraps.append("pthread_create")
            if folder == "library":
                objects += [own("port__library__" + name)[0] for name in library.SOURCES[test]]
                sources = list(library.CALLERS[test])
                if test == "compression":
                    sources += ["loop_allocator", "loop_allocator_zlib"]
                if test == "pages":
                    sources.remove("network_memory_initialize")
                    objects.append(build("port/library/pages_test_factory.cpp"))
                    wraps.append(page_delete)
                objects += [build("src/" + name + ".cpp") for name in sources]
            else:
                # waits_game.cpp calls the whole game; waits.c does without it
                objects += [path for path in own("port__" + folder + "__*") if "waits_game" not in str(path)]
                if folder == "graphics":
                    # Match the shared software draws of graphics/test.py on
                    # machines of any size. Leave the whole game's choice alone.
                    runner.extend(["-E", "HALO2_PORT_RASTER_THREADS=4"])
                    if test == "game_graphics":
                        objects += [build(source) for source in graphics.GAME_TESTS["game_graphics_test.cpp"]]
                    objects += own("port__window__*")
                    # Only game objects have four-byte longs. The program test is host C.
                    if test != "program":
                        counters = build(HERE + "/counts_test.c")
                        names = run([tool("llvm-nm"), "-P", "--defined-only", counters])
                        pairs = out / "counts.names"
                        pairs.write_text("".join("%s %s\n" % (n[5:], n) for n in
                                                 (line.split()[0] for line in names.splitlines()) if n.startswith("test_port_")))
                        run([tool("llvm-objcopy"), "--redefine-syms=" + str(pairs), objects[0]])
                        objects.append(counters)
                if folder == "online":
                    objects.append(build("port/online/voice_speakers_test_stand_in.c", defines))
                    if test == "online_native":
                        objects.append(build("port/online/online_native_test_host.c", defines))
                        run(["clang"] + cc + flags + defines + ["-shared", "-fPIC", "-O2", "-w",
                             "port/online/online_native_test_server.c", "-o", out / "libpulse-simple.so.0"])
                        runner.extend(["-E", "LD_LIBRARY_PATH=" + str(out)])
                if folder == "sound":
                    objects.append(build("port/sound/observe_test.c"))
                    wraps += ["free", "dlopen", "sound_now"]
                    if test in ("game", "processing"):
                        objects += sound_callers(test)
                    if test == "game":
                        wraps.append("?sound_effects_reload_image~~YAXXZ")
        run(["clang", cc[0]] + flags + ["-no-pie", "-Wl,--gc-sections", "-o", binary] +
            ["-Wl,--wrap=" + name for name in wraps] + objects + ["-lpthread", "-lgcc_s", "-lm", "-ldl"])
        return "".join(run(runner + [binary] + list(case), out) for case in cases)

    status = 0
    for folder in args.families or FAMILIES:
        if folder not in FAMILIES:
            ap.error("no such family: " + folder)
        if folder == "graphics":
            graphics = load("graphics", "port/graphics/test.py")
            graphics.OUT = out
            if not graphics.write_game_program():
                sys.exit("the game's vertex program was not found")
        tests = ["start", "moved"] if args.loader else FAMILIES[folder]
        if args.app:
            tests = [*fixtures, "memory", "plain", "start", "moved"]
        for test in tests:
            if args.no_sockets and test == "online_native":
                continue
            name = folder + "-" + test
            try:
                text = check(folder, test)
                end = {"window": "done 0", "library": "DONE", "sound": "DONE", "graphics": "done 0 failures"}
                passed = re.search(r"(\d+) of (\d+) checks pass", text)
                count = len(re.findall(r"^PASS ", text, re.M))
                if folder in ("online", "qos") and passed and passed[1] == passed[2]:
                    count = int(passed[1])
                if not count or "FAIL" in text or (folder in end and end[folder] not in text.splitlines()):
                    raise RuntimeError(text or "no test output")
                print(name, "passes,", count, "checks" if count != 1 else "check")
            except (RuntimeError, subprocess.TimeoutExpired) as error:
                text = str(error)
                if isinstance(error, subprocess.TimeoutExpired):
                    text += "\n" + ((error.stdout or b"") + (error.stderr or b"")).decode(errors="replace")
                total = re.search(r"\d+ of \d+ checks pass", text)
                print(name, "FAILS", total[0] if total else text.splitlines()[0][:150], "(see %s.log)" % name)
                status = 1
            (out / (name + ".log")).write_text(text)
    return status


if __name__ == "__main__":
    sys.exit(main())
