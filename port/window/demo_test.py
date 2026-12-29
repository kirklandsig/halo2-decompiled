"""port/window/demo_test.py: the checks of demo.py, with stand-ins for the link and the game, so that the game is neither
built nor run: its options and refusals, the way into the first level, which card draws, the sound's settings.
test.py calls demo_checks. A check is (PASS or FAIL, "demo", what was checked). test.py counts them and prints those
that fail."""

import contextlib
import io
import os
import re
import shutil
import subprocess
import sys

import demo
import demo_cards
import demo_drives
import demo_library
from demo_library import EM_386, EM_X86_64
import demo_run
import demo_sound
from demo_log_test import demo_logs
from demo_run_test import (demo_end, demo_kept_drives, demo_ways_out, demo_window_opens, demo_windows_folder,
                           demo_windows_run, made_up_elf, said_line, WINDOW_LIBRARY_NAME, WINDOW_LIBRARY_SETTING)
from test_tools import CLEARED, copy_demo, literal, OUT, ROOT, run, WINDOW

sys.path.insert(0, str(ROOT / "port"))
import test_discs  # noqa: E402  (port/test_discs.py)

# a stand-in for the host's Vulkan loader, for demo.py's word on
# what will draw the game (demo_cards)
TEST_VULKAN = "window_test_vulkan.c"
MIXER_WITH_CLOCK = 'static const char *tick = "HALO2_PORT_SOUND_TICK_MS";\n'


def demo_environment():
    """what demo.py is started with here: none of the port's settings but a sound output and a script, which it must
    take out of a silent check, and a made-up 32-bit form of the window library (an ELF header alone), so that the
    checks read the same on a host without the library"""
    env = {name: value for name, value in os.environ.items() if name not in CLEARED and not name.startswith("HALO2_PORT")}
    env.update(HALO2_PORT_SOUND_OUTPUT="pulse", HALO2_PORT_GAMEPAD_SCRIPT="presses.txt", LC_ALL="C")
    made_up_library = OUT / "demo-library" / "made-up-32" / WINDOW_LIBRARY_NAME
    made_up_elf(made_up_library, 32, EM_386)
    env[WINDOW_LIBRARY_SETTING] = str(made_up_library)
    return env


def dry_taken(p):
    """Return the line of a dry run's output that names what demo.py takes out of the run's environment.
    Return an empty string if there is no such line."""
    return next((line for line in p.stdout.splitlines() if "taken out of the run's environment" in line), "")


def dry_command(data):
    """Build the demo command that prints its settings for this data folder."""
    return [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data)]


def dummy_dry_run(data):
    """Build a dry-run command with a video driver that needs no display."""
    return dry_command(data) + ["--driver", "dummy"]


def demo_checks(log):
    """Run the demo.py checks and return their results without building or running the game.
    Check the dry run, options, graphics devices, sound and physics settings.
    Use stand-ins to check how a run starts and ends, what it keeps and what its log reports.
    Also check Windows runs and the folder for a Windows player."""
    checks = []
    env = demo_environment()
    data = OUT / "demo-data"
    (data / "maps").mkdir(parents=True, exist_ok=True)
    dry = dry_command(data)
    p = run(dry, log, env=env)
    checks.append(("PASS" if p.returncode == 2 and "no display" in p.stderr and not p.stdout else "FAIL", "demo",
                   "demo.py refuses to start where there is no display (exit %d)" % p.returncode))
    dummy = dummy_dry_run(data)
    p = run(dummy, log, env=dict(env, DISPLAY=":port-window-test-no-such-display"))
    lines = p.stdout.splitlines()
    fake = OUT / "demo-fake-tree"
    checks += demo_controls(log, lines) + demo_dry_run(log, dummy, env, p) + demo_builds(log, dry, dummy, env, p)
    checks += demo_options(log, dummy, env, lines) + demo_in_tree(log, env, data, lines, fake)
    checks += demo_level(log, env, data)
    checks += demo_end(log, env, data, fake)
    checks += demo_window_opens(log, env, data, fake)
    checks += demo_kept_drives(log, env, data, fake)
    checks += demo_windows_run(log, env, data, fake)
    checks += demo_windows_folder(log, env, fake)
    checks += demo_card_lists(log, env, data)
    shutil.rmtree(fake)
    shutil.rmtree(data)
    p = run(dummy, log, env=env)
    checks.append(("PASS" if p.returncode == 2 and "maps folder" in p.stderr else "FAIL", "demo",
                   "demo.py refuses a data folder with no maps folder in it (exit %d)" % p.returncode))
    refused = demo.data_refused(__file__)
    checks.append(("PASS" if refused and "is not an image of a console's disc" in refused else "FAIL", "demo",
                   "demo.py says of a file that is no disc image what it is"))
    image = OUT / "demo-disc.iso"
    test_discs.make_image(image, test_discs.game_files())
    checks.append(("PASS" if demo.data_refused(str(image)) is None else "FAIL", "demo", "demo.py takes a disc image"))
    image.unlink()
    checks += demo_sound_runs(log, env) + demo_logs(log) + demo_ways_out(log)
    shutil.rmtree(OUT / "demo-library", ignore_errors=True)
    return checks


def demo_controls(log, lines):
    """the controls and the first steps that it prints: its table against the default map in window_map.c"""
    checks = []
    m = re.search(r'port_window_default_map\[\] =((?:\s*"[^"]*")+);', (WINDOW / "window_map.c").read_text())
    default = [pair for pair in "".join(re.findall(r'"([^"]*)"', m.group(1))).split(",")[2:] if pair] if m else []
    table = [pair for _, pairs, _, _ in demo.CONTROLS for pair in pairs]
    checks.append(("PASS" if default and sorted(default) == sorted(table) else "FAIL", "demo",
                   "demo.py's controls table has the default map's pairs, all %d of them and no other" % len(default)))
    checks.append(("PASS" if "  HALO2_PORT_WINDOW_FULLSCREEN=1" not in lines and
                   any("F11, Alt+Enter" in line and "full screen" in line for line in lines) else "FAIL", "demo",
                   "demo.py's controls name the full-screen keys; full screen is not set without --fullscreen"))
    checks.append(("PASS" if any("Ctrl+C skips both steps" in line for line in lines) else "FAIL", "demo",
                   "demo.py warns that Ctrl+C skips the campaign save and session exit"))
    checks.append(("PASS" if "\n".join(demo.FIRST_STEPS + demo.OPENING_SCENE) in "\n".join(lines) else "FAIL", "demo",
                   "demo.py prints the first steps in the game, the way out and how an opening scene is skipped"))
    checks.append(("PASS" if sum(1 for line in lines if line.startswith("  ") and "  " in line.strip()) >=
                   len(demo.CONTROLS) else "FAIL", "demo", "demo.py prints the controls table"))
    printed = run([sys.executable, "port/window/demo.py", "--controls"], log).stdout
    checks.append(("PASS" if "by their place on a US keyboard" in printed and "marked Z, Q, A and W" in printed and
                   "marked Y" in printed else "FAIL", "demo",
                   "the controls say that the keys go by their place, with a French and a German keyboard's letters"))
    return checks


def demo_dry_run(log, dry, env, p):
    """what a run would be given, and what is taken out of its environment"""
    checks = []
    lines = p.stdout.splitlines()
    taken = dry_taken(p)
    checks.append(("PASS" if p.returncode == 0 and "  HALO2_PORT_WINDOW=1" in lines and
                   "  HALO2_PORT_WINDOW_SCALE=auto" in lines and "  HALO2_PORT_GRAPHICS=vulkan" in lines else "FAIL",
                   "demo", "demo.py's dry run: the window on at the largest scale that fits the display, the faster "
                   "drawing path"))
    scaled = run(dry + ["--scale", "3"], log, env=env)
    zero_scale = run(dry + ["--scale", "0"], log, env=env)
    checks.append(("PASS" if scaled.returncode == 0 and "  HALO2_PORT_WINDOW_SCALE=3" in scaled.stdout.splitlines() and
                   zero_scale.returncode == 2 and "--scale is auto or a whole number" in zero_scale.stderr else "FAIL", "demo",
                   "demo.py's --scale: a whole number is passed on as it is, 0 refused"))
    checks.append(("PASS" if all(name in taken for name in ("HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_GAMEPAD_SCRIPT"))
                   else "FAIL", "demo", "demo.py's dry run: the sound's switch and a scripted gamepad are taken out"))
    checks.append(("PASS" if "  SDL_VIDEODRIVER=dummy" in lines and "DISPLAY" in taken else "FAIL", "demo",
                   "demo.py's dry run with --driver dummy: the library's driver set and the display's variable taken out"))
    return checks


def demo_builds(log, dry, dummy, env, p):
    """the one link command: how long the run goes on, and how the program is built"""
    checks = []
    command = said_line(p, "  command: ")
    checks.append(("PASS" if "port/link.py" in command and "--run 3600" in command else "FAIL", "demo",
                   "demo.py's dry run names the one link command it would start (an hour's run with a driver that "
                   "shows nothing)"))
    # a player's own start has no limit of an hour (a game
    # would end there, in the middle of play); a dry run opens nothing
    played = run(dry, log, env=dict(env, DISPLAY=":port-window-test-no-such-display"))
    command = said_line(played, "  command: ")
    checks.append(("PASS" if played.returncode == 0 and "--run 86400" in command else "FAIL", "demo",
                   "with a display and no --seconds the run goes on until the player ends it (a day at most)"))
    # the game's files and the port's own optimized, by the link's two options, and neither of
    # them with --unoptimized
    plain = run(dummy + ["--unoptimized"], log, env=env)
    plain_command = said_line(plain, "  command: ")
    folders = [run([sys.executable, "port/window/demo.py", "--dry-run", "--windows-folder",
                    str(OUT / "demo-no-such-folder")] + words, log, env=env) for words in ([], ["--unoptimized"])]
    folder_commands = [said_line(made, "  command: ") for made in folders]
    checks.append(("PASS" if " --game-opt 2 --port-opt 3 " in command and plain.returncode == 0 and
                   "port/link.py" in plain_command and "-opt" not in plain_command and
                   [made.returncode for made in folders] == [0, 0] and
                   " --game-opt 2 --port-opt 3 " in folder_commands[0] and
                   "port/link.py" in folder_commands[1] and "-opt" not in folder_commands[1] and
                   not (OUT / "demo-no-such-folder").exists() else "FAIL", "demo",
                   "demo.py's dry run asks the link for the optimized build (--game-opt 2 --port-opt 3), and for "
                   "neither with --unoptimized; --windows-folder's dry run the same"))
    checks.append(("PASS" if command and "--flag" not in command else "FAIL", "demo",
                   "demo.py's link command adds no compile flag of its own (port/compat gives the game's min and max)"))
    return checks


def demo_options(log, dry, env, lines):
    """the options for the window: each sets its one setting, and only the title rate is set without its option"""
    checks = []

    def sets_only_on_request(result, name, value):
        """Check that the option sets the named variable and the default run leaves it alone."""
        setting = "HALO2_PORT_WINDOW_" + name
        return (result.returncode == 0 and "  " + setting + "=" + value in result.stdout.splitlines() and
                not any(setting in line for line in lines))

    fullscreen = run(dry + ["--fullscreen"], log, env=env)
    checks.append(("PASS" if fullscreen.returncode == 0 and
                   "  HALO2_PORT_WINDOW_FULLSCREEN=1" in fullscreen.stdout.splitlines() else "FAIL", "demo",
                   "demo.py --fullscreen sets HALO2_PORT_WINDOW_FULLSCREEN=1"))
    valid_renderer = run(dry + ["--renderer", "surface"], log, env=env)
    invalid_renderer = run(dry + ["--renderer", "fastest"], log, env=env)
    checks.append(("PASS" if sets_only_on_request(valid_renderer, "RENDERER", "surface") and
                   invalid_renderer.returncode == 2 else "FAIL", "demo",
                   "demo.py --renderer surface sets HALO2_PORT_WINDOW_RENDERER=surface; without it nothing is "
                   "set (the window's own auto); another word is refused"))
    sharp_filter = run(dry + ["--filter", "sharp"], log, env=env)
    invalid_filter = run(dry + ["--filter", "smooth"], log, env=env)
    checks.append(("PASS" if sets_only_on_request(sharp_filter, "FILTER", "sharp") and
                   invalid_filter.returncode == 2 else "FAIL", "demo",
                   "demo.py --filter sharp sets HALO2_PORT_WINDOW_FILTER=sharp; without it nothing is set "
                   "(the window's own nearest); another word is refused"))
    vsync = run(dry + ["--vsync"], log, env=env)
    vsync_with_value = run(dry + ["--vsync=2"], log, env=env)
    checks.append(("PASS" if sets_only_on_request(vsync, "VSYNC", "1") and
                   vsync_with_value.returncode == 2 else "FAIL", "demo",
                   "demo.py --vsync sets HALO2_PORT_WINDOW_VSYNC=1; without it nothing is set (no wait); it "
                   "takes no value"))
    # the walk key's part of the stick's travel
    walk = run(dry + ["--walk", "0.3"], log, env=env)
    zero_walk = run(dry + ["--walk", "0"], log, env=env)
    inherited_walk = run(dry, log, env=dict(env, HALO2_PORT_WINDOW_WALK="0.7"))
    checks.append(("PASS" if sets_only_on_request(walk, "WALK", "0.3") and zero_walk.returncode == 2 and
                   "--walk is a number above 0 and up to 1" in zero_walk.stderr and inherited_walk.returncode == 0 and
                   not any("HALO2_PORT_WINDOW_WALK" in line for line in inherited_walk.stdout.splitlines()
                           if "taken out" in line) and
                   any("left shift, held" in line and "walk" in line for line in lines) else "FAIL", "demo",
                   "demo.py --walk 0.3 sets HALO2_PORT_WINDOW_WALK=0.3; without it nothing is set (the window's own "
                   "half) and the environment's own value is not taken out; 0 is refused; the controls name the "
                   "walk key"))
    title_rate = run(dry + ["--title-rate"], log, env=env)
    inherited_title_rate = run(dry, log, env=dict(env, HALO2_PORT_WINDOW_TITLE_RATE="1"))
    checks.append(("PASS" if "  HALO2_PORT_WINDOW_TITLE_RATE=0" in lines and title_rate.returncode == 0 and
                   "  HALO2_PORT_WINDOW_TITLE_RATE=1" in title_rate.stdout.splitlines() and
                   inherited_title_rate.returncode == 0 and
                   "  HALO2_PORT_WINDOW_TITLE_RATE=1" in inherited_title_rate.stdout.splitlines() else "FAIL", "demo",
                   "demo.py's dry run leaves the game's frame rate out of the title (HALO2_PORT_WINDOW_TITLE_RATE=0); "
                   "--title-rate sets 1, and the environment's own value passes through"))
    return checks


def demo_in_tree(log, env, data, lines, fake):
    """Check that demo.py reports an in-tree build and refuses to run unless the graphics device calls the window.
    Replace the test tree at FAKE and leave it in place for the following checks."""
    checks = []

    def dry_in_tree():
        """Ask the copy of demo.py whether the current graphics source can show frames."""
        return subprocess.run(dummy_dry_run(data), cwd=fake, capture_output=True, text=True, errors="replace", env=env)

    in_tree = demo.device_hands_frames(ROOT)
    said = next((line for line in lines if line.startswith("port window demo: ")), "")
    checks.append(("PASS" if ("built in this tree" in said) == in_tree and
                   ("not runnable in this tree" in said) == (not in_tree) and
                   in_tree == any("port_window_present(" in f.read_text(errors="replace")
                                  for f in (ROOT / "port" / "graphics").glob("*.c")) else "FAIL", "demo",
                   "demo.py's dry run says whether this tree can run it: %s (the graphics device here %s the window)"
                   % ("built in this tree" if in_tree else "not runnable here", "calls" if in_tree else
                      "does not call")))
    if fake.exists():
        shutil.rmtree(fake)
    (fake / "port" / "graphics").mkdir(parents=True)
    copy_demo(fake)
    (fake / "port" / "graphics" / "graphics_present.c").write_text("void port_target_present(void)\n{\n}\n")
    p = subprocess.run([sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy",
                        "--seconds", "1"], cwd=fake, capture_output=True, text=True, errors="replace", env=env)
    log.append("$ (in %s) demo.py --data ... --driver dummy --seconds 1\n%s%s" % (fake, p.stdout, p.stderr))
    refused = p.returncode == 2 and "does not hand its frames to the window" in p.stderr and not p.stdout and \
        not (fake / "build").exists()
    p = dry_in_tree()
    dry_said = p.returncode == 0 and "not runnable in this tree" in p.stdout
    (fake / "port" / "graphics" / "graphics_present.c").write_text(
        "void port_target_present(void)\n{\n\tport_window_present(0, 0, 0, 0, 0);\n}\n")
    p = dry_in_tree()
    checks.append(("PASS" if refused and dry_said and p.returncode == 0 and
                   "built in this tree" in p.stdout.splitlines()[0] and
                   not demo.device_hands_frames(OUT / "demo-no-such-tree") else "FAIL", "demo",
                   "in a tree whose graphics device does not call the window demo.py refuses to run (exit 2, one "
                   "line, nothing built, no scratch tree) and its dry run says so; with the call it builds in "
                   "that tree; no call is found where there is no device"))
    return checks


def made_up_card(folder, number, kind, maker, driver):
    """a made-up device in a folder of the kernel's list of them: its
    class, its maker's number, and a link to its kernel driver's folder"""
    place = folder / ("0000:00:%02x.0" % number)
    place.mkdir(parents=True)
    (place / "class").write_text(kind + "\n")
    (place / "vendor").write_text(maker + "\n")
    if driver:
        (folder.parent / "drivers" / driver).mkdir(parents=True, exist_ok=True)
        os.symlink(str(folder.parent / "drivers" / driver), str(place / "driver"))


# devices as the graphics device numbers their kinds: a card of its own, one in the processor's package, a virtual
# machine's, and a software driver
MADE_UP_CARDS = (2, "Made-up Card 9000"), (1, "Made-up Graphics"), (3, "Made-up Virtual"), (4, "llvmpipe (made up, 256 bits)")


def asked(here, devices, **more):
    """an environment in which the stand-in for the Vulkan loader has these devices"""
    return dict(here, PORT_WINDOW_TEST_DEVICES=";".join("%d:%s" % device for device in devices), **more)


def demo_card_lists(log, env, data):
    """demo.py on what will draw the game: the program that
    lists the graphics devices, built and run against a stand-in for the
    host's Vulkan loader (window_test_vulkan.c: devices made up by the
    environment, no driver, a driver that faults or never answers), and what demo.py makes of its list"""
    checks = []
    base = OUT / "demo-cards"
    shutil.rmtree(base, ignore_errors=True)
    base.mkdir(parents=True)
    cc = literal(WINDOW / "test.py", "RUNTIME_CC")
    p = run(cc + ["-Werror", "-c", "port/window/host/vulkan_devices.c", "-o", str(base / "devices.o")], log)
    loader = base / "libvulkan.so.1"
    pl = run(cc + ["-Werror", "-shared", "-fPIC", "port/window/" + TEST_VULKAN, "-Wl,-soname,libvulkan.so.1",
                           "-o", str(loader)], log)
    program, why = demo_cards.card_program()
    checks.append(("PASS" if p.returncode == 0 and pl.returncode == 0 and program and why is None and
                   demo_library.elf_kind(str(program)) == demo_library.ELF_32_X86 else "FAIL", "demo",
                   "the program that lists the graphics devices builds with no warning, a 32-bit x86 program as the "
                   "game is (%s)" % (why or os.path.relpath(str(program), str(ROOT)))))
    if not program or pl.returncode:
        return checks
    # HALO2_PORT_ROOT, which demo_environment leaves out, is put back: the launch check of port/test_settings.py refuses
    # a program of the build folder that starts without it. env has no card setting, so that demo.py's own choice shows
    here = dict(env, LD_LIBRARY_PATH=str(base), **{demo_drives.ROOT_SETTING: os.environ[demo_drives.ROOT_SETTING]})
    checks += demo_card_list(here) + demo_card_choice() + demo_card_runs(log, here, data, base)
    checks += demo_card_drivers(base) + demo_card_advice() + demo_card_line(base)
    # this host, for the report
    devices, why = demo_cards.graphics_devices(dict(env, **{demo_drives.ROOT_SETTING: os.environ[demo_drives.ROOT_SETTING]}))
    log.append("this host's graphics devices for a 32-bit program: %s" % (devices or why))
    shutil.rmtree(base, ignore_errors=True)
    return checks


def demo_card_list(here):
    """the devices as the program lists them, or why it has none"""
    checks = []
    own, package, _, soft = MADE_UP_CARDS
    listed = [demo_cards.graphics_devices(asked(here, devices)) for devices in ([own, soft], [soft], [package, own, soft],
                                                                    [(0, "x\ty")], [soft] * 20)]
    checks.append(("PASS" if listed == [([own, soft], None), ([soft], None), ([package, own, soft], None),
                                        ([(0, "x y")], None), ([soft] * 16, None)] else "FAIL", "demo",
                   "demo.py lists the devices a loader gives, in its order, each with its kind and name (a tab in a "
                   "name made a space; the first 16, as the graphics device takes)"))
    none = demo_cards.graphics_devices(asked(here, []))
    refused = demo_cards.graphics_devices(dict(here, PORT_WINDOW_TEST_LOADER="refuse"))
    absent = demo_cards.graphics_devices(here, loader="libport-window-absent-vulkan.so.1")
    fault = demo_cards.graphics_devices(dict(here, PORT_WINDOW_TEST_LOADER="fault"))
    waits = demo_cards.graphics_devices(dict(here, PORT_WINDOW_TEST_LOADER="wait"), seconds=1)
    checks.append(("PASS" if none[0] == refused[0] == absent[0] == [] and "give no device" in none[1] and
                   "found no driver a 32-bit program can load (its error -9)" in refused[1] and
                   "no Vulkan loader a 32-bit program can load" in absent[1] and fault[0] is None and
                   "signal 11" in fault[1] and waits[0] is None and "did not answer in 1 s" in waits[1] else "FAIL",
                   "demo", "and says why when it gets none: no device, no driver, no loader; and when a driver faults "
                   "or never answers (the program is stopped after its time), that they are not known"))
    return checks


def demo_card_choice():
    """the first device a run tries, by the graphics device's own rule"""
    checks = []
    own, package, virtual, soft = MADE_UP_CARDS
    twin = (2, "Made-up Graphics")
    cases = [
        ([own, soft], "", 0), ([soft, own], "", 1), ([soft], "", 0), ([], "", None), ([own, twin], "", 0),
        ([package, own, soft], "", 1), ([package, twin], "", 1), ([virtual, own], "", 1), ([virtual, package], "", 1),
        ([package, soft], "", 0), ([soft, virtual], "", 1), ([package, own, soft], "Graphics", 0),
        ([package, own, soft], "llvmpipe", 2), ([package, own, soft], "no such", None),
    ]
    wrong = ["%s, %r: %s" % (devices, wanted, demo_cards.device_taken(devices, wanted))
             for devices, wanted, want in cases if demo_cards.device_taken(devices, wanted) != want]
    checks.append(("PASS" if not wrong else "FAIL", "demo",
                   "the device a run takes: a card of its own before one in the processor's package, that before any "
                   "other, a software one last, and of two alike the first; or the first whose name holds the name "
                   "asked for: %d cases%s" % (len(cases), " (wrong: %s)" % "; ".join(wrong) if wrong else "")))
    # demo_cards.py has the same rule as the graphics device: its order of the kinds is read here out of the C function
    device = (ROOT / "port" / "graphics" / "graphics_vulkan.c").read_text(errors="replace")
    found = re.search(r"static int port_vk_choose\([^;{]*\)\n\{.*?\n\}\n", device, re.S)
    text = found.group(0) if found else ""
    kinds = {"INTEGRATED_GPU": demo_cards.CARD_PACKAGE, "DISCRETE_GPU": demo_cards.CARD_DISCRETE,
             "CPU": demo_cards.CARD_SOFTWARE}
    line = re.search(r"\trank = (.*?) : (\d);", text, re.S)
    ranks = {kinds.get(kind): int(rank) for kind, rank in
             re.findall(r"one\.type == VK_PHYSICAL_DEVICE_TYPE_(\w+) \? (\d)", line.group(1))} if line else {}
    same = ranks == demo_cards.CARD_RANKS and int(line.group(2)) == demo_cards.CARD_OTHER_RANK and all(
        word in text for word in ('getenv("%s")' % demo_cards.CARD_SETTING, "if (wanted && !strstr(one.name, wanted))",
                                  "int best = -1", "if (rank > best)"))
    checks.append(("PASS" if same else "FAIL", "demo", "the graphics device picks by the same rule (port_vk_choose in "
                   "port/graphics; its order of the kinds: %s)" % (ranks or "not found")))
    return checks


def missing_card_refused(log, env, data, base):
    """Check that a missing card stops the run before it builds anything."""
    card = ["--card", "No Such Card"]
    dry = run(dummy_dry_run(data) + card, log, env=env)
    line = said_line(dry, "  what draws the game: ")
    # If the probe cannot run, demo.py lets the game choose a device. That would start a real build here.
    if (dry.returncode != 0 or "has the name asked for, No Such Card" not in line or
            not line.endswith("a run stops here, before the build")):
        return False
    fresh = "no-card-%d" % os.getpid()
    drives = base / "drives"
    refused = run([sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy", "--seconds", "1",
                   "--tag", fresh, "--root", str(drives)] + card, log, env=env)
    return (refused.returncode == 2 and not refused.stdout and "nothing was built or started" in refused.stderr and
            "Made-up Card 9000" in refused.stderr and not (ROOT / "build" / "port" / fresh).exists() and not drives.exists())


def demo_card_runs(log, here, data, base):
    """the dry run's words, --card, --cards, a refused run"""
    checks = []
    own, package, _, soft = MADE_UP_CARDS
    dry = dummy_dry_run(data)

    def said(p):
        prefix = "  what draws the game: "
        return said_line(p, prefix)[len(prefix):]

    default_card = run(dry, log, env=asked(here, [own, soft]))
    two_cards = run(dry, log, env=asked(here, [package, own, soft]))
    named_card = run(dry + ["--card", "Graphics"], log, env=asked(here, [package, own, soft]))
    env_card = run(dry, log, env=asked(here, [own, soft], HALO2_PORT_VULKAN_DEVICE="llvmpipe"))
    software = run(dry + ["--graphics", "software"], log, env=dict(here, PORT_WINDOW_TEST_LOADER="fault"))
    incompatible_options = run(dry + ["--graphics", "software", "--card", "x"], log, env=here)
    setting = "  %s=" % demo_cards.CARD_SETTING
    default_line = "Made-up Card 9000 (a graphics card); also here: %s (a software driver: the processor draws) " \
                   "(--card NAME takes another)" % soft[1]
    valid_runs = (default_card, two_cards, named_card, env_card, software)
    checks.append(("PASS" if said(default_card) == default_line and setting not in default_card.stdout and
                   said(two_cards).startswith("Made-up Card 9000 (a graphics card); also here: Made-up Graphics ") and
                   setting not in two_cards.stdout and
                   said(named_card).startswith("Made-up Graphics (a graphics card in the processor's package), by the name "
                                               "asked for") and setting + "Graphics" in named_card.stdout.splitlines() and
                   said(env_card).startswith("%s (a software driver: the processor draws), by the name asked for" % soft[1])
                   and said(software).startswith("the port's own software path") and incompatible_options.returncode == 2 and
                   "goes with the default --graphics vulkan" in incompatible_options.stderr and
                   all(p.returncode == 0 for p in valid_runs) else "FAIL", "demo",
                   "demo.py's dry run says what draws the game and what else is here, leaves the choice between two "
                   "cards to the game, takes --card and the environment's name, and asks no loader with --graphics "
                   "software (where --card is refused)"))
    checks.append(("PASS" if missing_card_refused(log, asked(here, [own, soft]), data, base) else "FAIL",
                   "demo", "demo.py --card with a name no device has: a run is refused (exit 2, nothing built), with "
                   "the devices there are; the dry run says so"))
    cards = [sys.executable, "port/window/demo.py", "--cards"]
    listed = run(cards, log, env=asked(here, [package, own]))
    refused = run(cards, log, env=dict(here, PORT_WINDOW_TEST_LOADER="refuse"))
    lines = listed.stdout.splitlines()
    checks.append(("PASS" if listed.returncode == 0 and len(lines) == 3 and "<-" not in lines[1] and
                   lines[2] == "  Made-up Card 9000 (a graphics card)  <- a run draws on this one" and
                   refused.returncode == 1 and refused.stdout.startswith("no graphics device for the game here: ") else "FAIL",
                   "demo", "demo.py --cards lists them, marks the one a run takes and stops (0); with none it says why "
                   "(1); no data folder needed"))
    return checks


def demo_card_drivers(base):
    """the host's cards and drivers, for a player with no card drawing (made up, so the checks read the same on any host)"""
    checks = []
    pci = base / "pci" / "devices"
    made_up_card(pci, 1, "0x060000", "0x8086", "")                  # not a display's
    made_up_card(pci, 2, "0x030000", "0x8086", "i915")
    made_up_card(pci, 3, "0x030200", "0x10de", "nvidia")
    made_up_card(pci, 4, "0x030000", "0x15ad", "vmwgfx")
    found = demo_cards.host_cards(str(pci))
    checks.append(("PASS" if found == [("Intel", "i915"), ("NVIDIA", "nvidia"), (None, "vmwgfx")] and
                   demo_cards.host_cards(str(base / "none")) == [] else "FAIL", "demo",
                   "demo.py reads the host's graphics cards from the kernel's list: maker and kernel driver (%s)"
                   % found))
    manifests, d32, d64 = base / "icd", base / "lib32", base / "lib64"
    manifests.mkdir()
    for name, bits in (("libboth.so", (32, 64)), ("libonly64.so", (64,)), ("libonly32.so", (32,)), ("libgone.so", ())):
        for n in bits:
            made_up_elf((d32 if n == 32 else d64) / name, n, EM_386 if n == 32 else EM_X86_64)
        (manifests / (name + ".json")).write_text('{"ICD": {"library_path": "%s"}}' % name)
    # one driver in two manifests, a form each, named by its path
    for n, folder in ((32, d32), (64, d64)):
        made_up_elf(folder / "libpath.so", n, EM_386 if n == 32 else EM_X86_64)
        (manifests / ("path%d.json" % n)).write_text('{"ICD": {"library_path": "%s"}}' % (folder / "libpath.so"))
    (manifests / "broken.json").write_text("{")
    (manifests / "other.json").write_text('{"ICD": 3}')
    missing = demo_cards.drivers_only_64([str(manifests), str(base / "none")], cache=lambda name: [],
                                   dirs=[str(d32), str(d64)])
    checks.append(("PASS" if missing == ["libonly64.so"] else "FAIL", "demo",
                   "demo.py finds the Vulkan drivers a host has in their 64-bit form alone, by the loader's manifests "
                   "(a driver in both forms, in one manifest or two, is not one; a broken manifest is passed over): %s"
                   % missing))
    return checks


def demo_card_advice():
    """Check which drivers demo.py recommends when a graphics card cannot draw.
    Also check the advice for a second NVIDIA card that lacks its 32-bit driver."""
    checks = []
    nvidia = demo_cards.card_advice([("NVIDIA", "nvidia"), (None, "vmwgfx")], ["libGLX_nvidia.so.0"], "550.163.01")
    unknown = demo_cards.card_advice([("NVIDIA", "nvidia")], [])
    mesa = demo_cards.card_advice([("NVIDIA", "nouveau"), ("AMD", "amdgpu")], [])
    nothing = demo_cards.card_advice([(None, "vmwgfx")], [])
    second = demo_cards.second_card_advice([("Intel", "i915"), ("NVIDIA", "nvidia")], ["libGLX_nvidia.so.0"], "550.1")
    checks.append(("PASS" if any("libnvidia-gl-550:i386" in line for line in nvidia) and
                   any("64-bit form alone: libGLX_nvidia.so.0" in line for line in nvidia) and
                   not any("mesa-vulkan-drivers" in line for line in nvidia) and
                   any("libnvidia-gl-NNN:i386" in line and "NNN: the installed" in line for line in unknown) and
                   not any("NNN" in line for line in nvidia + second) and
                   any("mesa-vulkan-drivers:i386" in line for line in mesa) and
                   not any("libnvidia-gl" in line for line in mesa) and len(nothing) == 1 and
                   "nothing to install" in nothing[0] and "vmwgfx" in nothing[0] and
                   any("libnvidia-gl-550:i386" in line for line in second) and
                   demo_cards.second_card_advice([("Intel", "i915")], ["libGLX_nvidia.so.0"]) == [] and
                   demo_cards.second_card_advice([("NVIDIA", "nvidia")], []) == [] else "FAIL", "demo",
                   "what a player is told to install for a card that cannot draw: NVIDIA's driver by its installed "
                   "number, the Mesa drivers for the others (nouveau's card too), nothing on a host with no such "
                   "card; and for an NVIDIA card beside the one that draws, when only its 32-bit form is missing"))
    return checks


def demo_card_line(base):
    """after a run: the graphics device's own line from the log"""
    checks = []
    out = base / "run"
    out.mkdir()
    (out / "run.log").write_text("image-run.elf\n# standard error\ngraphics: Vulkan backend on (Made-up Card 9000), "
                                 "depth buffer: made up\nport window: made up\n")
    printed = io.StringIO()
    with contextlib.redirect_stdout(printed):
        demo_run.report_run(out, 0.0, {})
    (out / "run.log").write_text("image-run.elf\n# standard error\ngraphics: Vulkan backend off, the headless device "
                                 "goes on: made up\nport window: made up\n")
    printed_off = io.StringIO()
    with contextlib.redirect_stdout(printed_off):
        demo_run.report_run(out, 0.0, {})
    checks.append(("PASS" if "  graphics: Vulkan backend on (Made-up Card 9000), depth buffer: made up" in
                   printed.getvalue().splitlines() and "software path" not in printed.getvalue() and
                   "  graphics: Vulkan backend off, the headless device goes on: made up" in
                   printed_off.getvalue().splitlines() and "its own software path" in printed_off.getvalue() else
                   "FAIL", "demo",
                   "after a run demo.py prints the graphics device's own line on what drew it, from the run's log, "
                   "and says what it means when no device did"))
    return checks


def demo_start_up_values(work):
    """where the physics library's start-up values come from (made-up files only: an empty file stands for the executable)"""
    checks = []
    exe = work / "made-up.xbe"
    none = demo.start_up_values(None, {}, str(work / "data"), True)
    named = demo.start_up_values(str(exe), {}, str(work / "data"), True)
    relative = demo.start_up_values(os.path.relpath(exe), {}, str(work / "data"), True)
    missing = demo.start_up_values(str(work / "no-such.xbe"), {}, str(work / "data"), True)
    from_env = demo.start_up_values(None, {demo.XBE_SETTING: str(exe)}, str(work / "data"), True)
    no_loader = demo.start_up_values(str(exe), {}, str(work / "data"), False)
    (work / "data" / demo.XBE_NAME).write_bytes(b"")
    beside = demo.start_up_values(None, {}, str(work / "data"), True)
    checks.append(("PASS" if none[0] == {} and "none found" in none[1] and "--xbe" in none[1] and
                   named[0] == relative[0] == {demo.XBE_SETTING: str(exe.resolve())} and isinstance(missing, str) and
                   from_env[0] == {} and "from the environment" in from_env[1] and
                   no_loader[0] == {} and "no loader" in no_loader[1] and
                   beside[0] == {} and beside[1].startswith("from %s at the root of the data folder" % demo.XBE_NAME) and
                   "none found" not in beside[1] else "FAIL", "demo",
                   "the physics library's start-up values: --xbe's file set as %s, a file that is not there "
                   "refused, the environment's passed through, the loader's own find at the data folder's root "
                   "named, none found said, a tree with no loader said" % demo.XBE_SETTING))
    return checks


def demo_start_up_dry_run(log, env, dry, work):
    """the dry run's word on those values: with --xbe, with the environment's, with neither"""
    checks = []
    exe, loader = work / "made-up.xbe", demo.loader_in_tree(ROOT)
    p = run(dry + ["--xbe", str(exe)], log, env=env)
    p_bad = run(dry + ["--xbe", str(work / "no-such.xbe")], log, env=env)
    p_quiet = run(dry, log, env=env)
    p_env = run(dry, log, env=dict(env, **{demo.XBE_SETTING: str(exe)}))
    env_lines = p_env.stdout.splitlines()
    env_taken = dry_taken(p_env)
    prefix = "  the physics library's start-up values: "
    env_said = said_line(p_env, prefix)
    said = said_line(p_quiet, prefix)
    has_lib = (ROOT / "port" / "library").is_dir() and any(
        demo.XBE_SETTING in f.read_text(errors="replace") for f in (ROOT / "port" / "library").glob("*.c"))
    checks.append(("PASS" if loader == has_lib and p.returncode == 0 and
                   (("  %s=%s" % (demo.XBE_SETTING, exe.resolve()) in p.stdout.splitlines()) == loader) and
                   p_bad.returncode == 2 and "--xbe must name" in p_bad.stderr and
                   (("none found" in said) if loader else ("no loader" in said)) and
                   p_env.returncode == 0 and demo.XBE_SETTING not in env_taken and
                   not any(x.startswith("  %s=" % demo.XBE_SETTING) for x in env_lines) and
                   (("from the environment" in env_said) if loader else ("no loader" in env_said)) else "FAIL", "demo",
                   "demo.py's dry run with --xbe: %s; a file that is not there refused; the environment's %s passed "
                   "through as it is; without either, the dry run says %s" % ("%s set (this tree has the loader)" % demo.XBE_SETTING if loader else
                           "nothing set (this tree has no loader)", demo.XBE_SETTING,
                           "none was found" if loader else "there is no loader")))
    return checks


def demo_level(log, env, data):
    """demo.py on the way into the first campaign level: where the physics library's start-up values come from"""
    dry = dummy_dry_run(data)
    work = OUT / "demo-xbe"
    if work.exists():
        shutil.rmtree(work)
    (work / "data" / "maps").mkdir(parents=True)
    (work / "made-up.xbe").write_bytes(b"")
    checks = demo_start_up_values(work) + demo_start_up_dry_run(log, env, dry, work)
    shutil.rmtree(work)
    return checks


def tree_sound():
    """what the tree's own sound says of its queue: the text of its host output, the least and the most
    milliseconds that takes (none: not found), whether the sound device renders on a clock of its own
    (port/sound/mixer.c reads its setting), and the most demo.py allows for its own default queue:
    1000 ms with that clock, 2000 without it"""
    source = (ROOT / "port" / "sound" / "host_output.c").read_text()
    least = re.search(r"least_queue_ms\s*=\s*(\d+)", source)
    most = re.search(r"most_queue_ms\s*=\s*(\d+)", source)
    limits = (int(least.group(1)), int(most.group(1))) if least and most else None
    try:
        clock = "HALO2_PORT_SOUND_TICK_MS" in (ROOT / "port" / "sound" / "mixer.c").read_text()
    except OSError:
        clock = False
    return source, limits, clock, 1000 if clock else 2000


def dry_settings(p):
    """the settings a dry run of demo.py's says it would give the game"""
    return dict(line.strip().split("=", 1) for line in p.stdout.splitlines()
                if line.startswith("  HALO2_PORT_") and "=" in line)


def demo_queue(*given):
    """the queue demo.py sets, None when it sets none, or its refusal's text"""
    made = demo_sound.sound_settings(*given)
    return made.get("HALO2_PORT_SOUND_QUEUE_MS") if isinstance(made, dict) else made


def demo_sound_runs(log, env):
    """Check how demo.py chooses the sound output and queue length.
    The dummy driver defaults to silence unless the player asks for sound.
    A display name that points nowhere stands in for a player's display.
    That run defaults to sound. --no-sound turns it off.
    Check HALO2_PORT_SOUND_OUTPUT and the queue limits that tree_sound reads.
    These are dry runs. Nothing plays."""
    data = OUT / "demo-sound-data"
    (data / "maps").mkdir(parents=True, exist_ok=True)
    dry = dry_command(data)
    dummy = dummy_dry_run(data)
    quiet = {name: value for name, value in env.items() if not name.startswith("HALO2_PORT_SOUND")}
    _, limits, clock, _ = tree_sound()
    checks = [("PASS" if limits and demo_sound.queue_limits(ROOT) == limits else "FAIL", "demo",
               "demo.py reads the sound's queue limits from the tree's sound: %s ms" % (
                   "%d to %d" % limits if limits else "none found")),
              ("PASS" if demo_sound.sound_clock(ROOT, {}) == clock and
               not demo_sound.sound_clock(ROOT, {"HALO2_PORT_SOUND_TICK_MS": "0"}) else "FAIL", "demo",
               "demo.py reads whether the tree's sound device renders on its own clock (%s here), and takes "
               "the clock's setting at 0 as off" % ("yes" if clock else "no"))]
    checks += demo_sound_choice(log, dry, dummy, env) + demo_sound_queue(log, dummy, quiet)
    sound = dummy + ["--sound"]
    checks += demo_sound_trees(log, sound, quiet) + demo_sound_own_queue(log, sound, quiet)
    shutil.rmtree(data)
    return checks


def demo_sound_choice(log, dry, dummy, env):
    """whether a run plays, and through which output"""
    checks = []
    loud = dict(env, HALO2_PORT_SOUND_OUTPUT="pulse", HALO2_PORT_SOUND_WAV=str(OUT / "demo-no-such.wav"),
                HALO2_PORT_SOUND_QUEUE_MS="300")
    shown = dict(loud, DISPLAY=":port-window-test-no-such-display")
    runs = [run(words, log, env=given) for words, given in (
        (dummy, loud), (dry + ["--no-sound"], shown), (dry, dict(shown, HALO2_PORT_SOUND_OUTPUT="off")))]
    checks.append(("PASS" if all(p.returncode == 0 and not any(name.startswith("HALO2_PORT_SOUND") for name in dry_settings(p)) and
                                 all(name in dry_taken(p) for name in ("HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_SOUND_WAV",
                                                                    "HALO2_PORT_SOUND_QUEUE_MS")) and
                                 "  the sound: off (%s)" % why in p.stdout.splitlines() for p, why in zip(runs, (
                                     "a run that shows nothing plays nothing; --sound turns it on", "--no-sound",
                                     "HALO2_PORT_SOUND_OUTPUT=off"))) else "FAIL", "demo",
                   "demo.py is silent in a check that shows nothing, with --no-sound and with the environment's word for "
                   "it: the sound's switches, its wave file and its queue taken out of the run's environment, the dry run "
                   "says why"))
    automatic = {k: v for k, v in shown.items() if "SOUND" not in k}
    runs = [dry_settings(run(dry + words, log, env=given)).get("HALO2_PORT_SOUND_OUTPUT")
            for words, given in (([], automatic), ([], shown), (["--sound", "alsa"], shown))]
    both = run(dry + ["--sound", "--no-sound"], log, env=shown)
    checks.append(("PASS" if runs == ["auto", "pulse", "alsa"] and both.returncode == 2 and not both.stdout else "FAIL", "demo",
                   "demo.py plays the sound unasked: the auto output, or the one the environment names, or --sound's "
                   "before both (%s); --sound and --no-sound together are refused" % ", ".join(map(str, runs))))
    return checks


def demo_sound_queue(log, dry, quiet):
    """the queue of a run with sound, in this tree; quiet: an environment with no word on the sound"""
    checks = []
    _, limits, clock, most_default = tree_sound()
    default = str(min(limits[1], most_default)) if limits else "?"
    p = run(dry + ["--sound"], log, env=dict(quiet, HALO2_PORT_SOUND_WAV=str(OUT / "demo-no-such.wav")))
    s = dry_settings(p)
    # a tree whose output names its own default measured for the whole
    # game: demo.py sets no queue and the dry run says the output's own
    tree_whole = demo_sound.output_default_queue(ROOT)
    queue_ok = (s.get("HALO2_PORT_SOUND_QUEUE_MS") == default and
                "  the sound: on, through the host's auto output, with a queue of %s ms" % default in
                p.stdout.splitlines()) if tree_whole is None else (
        "HALO2_PORT_SOUND_QUEUE_MS" not in s and
        any(line.startswith("  the sound: on, through the host's auto output, with the output's own default "
                            "queue") for line in p.stdout.splitlines()))
    checks.append(("PASS" if p.returncode == 0 and s.get("HALO2_PORT_SOUND_OUTPUT") == "auto" and
                   queue_ok and "HALO2_PORT_SOUND_WAV" in dry_taken(p) and
                   "HALO2_PORT_SOUND_OUTPUT" not in dry_taken(p) else "FAIL", "demo",
                   "demo.py --sound: the host's auto output with %s, the wave file's switch taken out (it would take "
                   "the sound's place)" % ("the output's own queue of %s ms" % (tree_whole or "?") if tree_whole is not None else
                                           "a queue of %s ms (the most the tree's sound takes, up to %d %s the device's own clock)" %
                                           (default, most_default, "with" if clock else "without"))))
    p = run(dry + ["--sound", "alsa", "--sound-queue", "500", "--", "--press", "a-button@60/1"], log, env=quiet)
    s = dry_settings(p)
    command = said_line(p, "  command: ")
    checks.append(("PASS" if p.returncode == 0 and s.get("HALO2_PORT_SOUND_OUTPUT") == "alsa" and
                   s.get("HALO2_PORT_SOUND_QUEUE_MS") == "500" and command.endswith("--press a-button@60/1")
                   else "FAIL", "demo",
                   "demo.py --sound alsa --sound-queue 500: that output and queue; the link's own options after -- "
                   "still reach it"))
    p = run(dry + ["--sound", "pulse"], log, env=dict(quiet, HALO2_PORT_SOUND_QUEUE_MS="300"))
    s = dry_settings(p)
    checks.append(("PASS" if p.returncode == 0 and s.get("HALO2_PORT_SOUND_OUTPUT") == "pulse" and
                   s.get("HALO2_PORT_SOUND_QUEUE_MS") == "300" else "FAIL", "demo",
                   "demo.py --sound pulse: the environment's HALO2_PORT_SOUND_QUEUE_MS kept when --sound-queue "
                   "is not given"))
    not_refused = []
    for extra, why in ((["--sound", "--sound-queue", str(limits[0] - 1 if limits else 0)], "below the least"),
                       (["--sound", "--sound-queue", str(limits[1] + 1 if limits else 99999)], "above the most"),
                       (["--sound", "--sound-queue", "lots"], "not a number"),
                       (["--sound-queue", "500"], "for a silent run"),
                       (["--sound", "speakers"], "an output the sound does not have")):
        p = run(dry + extra, log, env=quiet)
        if p.returncode != 2 or p.stdout:
            not_refused.append(why)
    checks.append(("PASS" if not not_refused else "FAIL", "demo",
                   "demo.py refuses a sound queue below or above the tree's limits or not a number, a queue for a silent "
                   "run and an unknown output%s" % (": not refused: " + ", ".join(not_refused) if not_refused else "")))
    p = run(dry + ["--sound", "--sound-queue", str(limits[1] if limits else 2000)], log,
            env=dict(quiet, HALO2_PORT_SOUND_QUEUE_MS="1"))
    checks.append(("PASS" if p.returncode == 0 and dry_settings(p).get("HALO2_PORT_SOUND_QUEUE_MS") ==
                   str(limits[1] if limits else 2000) else "FAIL", "demo",
                   "demo.py's --sound-queue rules over the environment's queue"))
    return checks


@contextlib.contextmanager
def sound_test_tree(name, host_output):
    """Give the path of a new folder NAME for as long as the with block runs. It has a copy of demo.py and the two sound
    sources that it looks into: a host_output.c with the text HOST_OUTPUT, and a mixer.c with the setting by which demo.py
    knows a mixer that has a clock of its own. A folder of that name from before is replaced."""
    tree = OUT / name
    shutil.rmtree(tree, ignore_errors=True)
    folder = tree / "port" / "sound"
    folder.mkdir(parents=True)
    try:
        copy_demo(tree)
        (folder / "host_output.c").write_text(host_output)
        (folder / "mixer.c").write_text(MIXER_WITH_CLOCK)
        yield tree
    finally:
        shutil.rmtree(tree)


def run_sound_check(log, tree, sound, env, *, name="", extra=None):
    """Run the sound dry run in the test tree and log its extra options and output."""
    options = ""
    if extra is not None:
        sound = sound + extra
        options = " " + " ".join(extra)
    p = subprocess.run(sound, cwd=tree, capture_output=True, text=True, errors="replace", env=env)
    where = "%s, %s" % (tree, name) if name else tree
    log.append("$ (in %s) demo.py --dry-run --sound%s\n%s%s" % (where, options, p.stdout, p.stderr))
    return p


def demo_sound_trees(log, sound, quiet):
    """the queue with another tree's sound: that one's limits are taken (a queue
    with a lead takes up to 10000), the default is at most 2000 without the
    device's clock and at most 1000 with it; a tree whose limits cannot be read
    gives demo.py's own"""
    checks = []
    fake = OUT / "demo-sound-tree"
    shutil.rmtree(fake, ignore_errors=True)
    (fake / "port" / "sound").mkdir(parents=True)
    (fake / "port" / "sound" / "host_output.c").write_text(
        "enum { default_queue_ms = 200, least_queue_ms = 20, most_queue_ms = 10000 };\n")
    wide = demo_sound.queue_limits(fake)
    (fake / "port" / "sound" / "host_output.c").write_text("enum { most_queue_ms = 1500 };\n")
    unread = demo_sound.queue_limits(fake)
    (fake / "port" / "sound" / "host_output.c").write_text(
        "enum { least_queue_ms = 10, most_queue_ms = 1500 };\n")
    narrow = demo_sound.queue_limits(fake)
    missing = demo_sound.queue_limits(fake / "none")
    no_clock = demo_sound.sound_clock(fake, {})
    (fake / "port" / "sound" / "mixer.c").write_text(MIXER_WITH_CLOCK)
    ticking = demo_sound.sound_clock(fake, {})
    ticking_off = demo_sound.sound_clock(fake, {"HALO2_PORT_SOUND_TICK_MS": " 0"})
    ticking_on = demo_sound.sound_clock(fake, {"HALO2_PORT_SOUND_TICK_MS": "20"})
    shutil.rmtree(fake)
    checks.append(("PASS" if wide == (20, 10000) and unread == missing == demo_sound.QUEUE_LIMITS and narrow == (10, 1500) and
                   demo_sound.sound_settings("auto", None, {}, wide)["HALO2_PORT_SOUND_QUEUE_MS"] == "2000" and
                   demo_sound.sound_settings("auto", None, {}, narrow)["HALO2_PORT_SOUND_QUEUE_MS"] == "1500" and
                   demo_sound.sound_settings("auto", "8000", {}, wide)["HALO2_PORT_SOUND_QUEUE_MS"] == "8000" and
                   isinstance(demo_sound.sound_settings("auto", "8000", {}, narrow), str) and
                   demo_sound.sound_settings(None, "8000", {}, narrow) == {} else "FAIL", "demo",
                   "demo.py's queue with another tree's sound: its limits taken (%s), the default at most 2000 ms "
                   "(and the tree's most below that), demo.py's own limits %s when the tree's cannot be read" % (
                       wide, demo_sound.QUEUE_LIMITS)))
    checks.append(("PASS" if not no_clock and ticking and not ticking_off and ticking_on and
                   demo_queue("auto", None, {}, wide, True) == "1000" and
                   demo_queue("auto", None, {}, (10, 800), True) == "800" and
                   demo_queue("auto", None, {}, wide, False) == "2000" and
                   demo_queue("auto", None, {"HALO2_PORT_SOUND_QUEUE_MS": "4000"}, wide, True) == "4000" and
                   demo_queue("auto", "6000", {}, wide, True) == "6000"
                   else "FAIL", "demo",
                   "with the sound device's own clock in another tree's sound (its mixer.c reads the clock's "
                   "setting) the default queue is at most 1000 ms (by measures of the first level on a busy "
                   "host), and the tree's most below that; at 2000 ms without it or with the setting at 0; "
                   "--sound-queue and the environment's queue still rule"))
    # the same through demo.py's own dry run, in a made-up tree whose sound
    # has the clock, and then without it
    output = "enum { least_queue_ms = 10, most_queue_ms = 10000 };\n"
    queues = []
    with sound_test_tree("demo-sound-clock-tree", output) as tree:
        for name, extra in (("clock", {}), ("clock off", {"HALO2_PORT_SOUND_TICK_MS": "0"}), ("no clock", None)):
            if extra is None:
                (tree / "port" / "sound" / "mixer.c").unlink()
                extra = {}
            p = run_sound_check(log, tree, sound, dict(quiet, **extra), name=name)
            queues.append(dry_settings(p).get("HALO2_PORT_SOUND_QUEUE_MS") if p.returncode == 0 else "exit %d" % p.returncode)
    checks.append(("PASS" if queues == ["1000", "2000", "2000"] else "FAIL", "demo",
                   "demo.py --sound's dry run in a made-up tree: a queue of 1000 ms where its sound has the clock, "
                   "2000 ms with the clock's setting at 0 and where it has none (%s)" % ", ".join(map(str, queues))))
    return checks


def check_queue_source():
    """Check whether this tree's sound output declares a measured default queue and gives its length."""
    checks = []
    source = tree_sound()[0]
    named = re.search(r"\bwhole_game_queue_ms\b", source) is not None
    own = re.search(r"\bdefault_queue_ms\s*=\s*(\d+)", source)
    tree_default = (int(own.group(1)) if own else 0) if named else None
    checks.append(("PASS" if demo_sound.output_default_queue(ROOT) == tree_default else "FAIL", "demo",
                   "demo.py reads whether the tree's host output has a default queue measured for the whole game: "
                   "%s" % ("%d ms" % tree_default if tree_default else "the name, no number" if named else
                           "no (demo.py sets the queue itself)")))
    return checks


def recognizes_measured_queue():
    """Return True if demo.py recognizes the whole_game_queue_ms declaration correctly.
    With that name present, it returns the value of default_queue_ms or 0 if the
    number is missing. A similar name or a missing source file gives None."""
    whole = OUT / "demo-sound-whole-tree"
    shutil.rmtree(whole, ignore_errors=True)
    source = whole / "port" / "sound" / "host_output.c"
    source.parent.mkdir(parents=True)
    source.write_text(
        "enum { default_queue_ms = 250, least_queue_ms = 40, most_queue_ms = 10000 };\n"
        "enum { whole_game_queue_ms = default_queue_ms };\n")
    measured = demo_sound.output_default_queue(whole)
    source.write_text(
        "enum { least_queue_ms = 40, most_queue_ms = 10000 };\nenum { whole_game_queue_ms = 200 };\n")
    unnumbered = demo_sound.output_default_queue(whole)
    source.write_text(
        "enum { default_queue_ms = 200, least_queue_ms = 40, most_queue_ms = 10000 };\n"
        "/* not_whole_game_queue_ms */\n")
    lookalike = demo_sound.output_default_queue(whole)
    absent = demo_sound.output_default_queue(whole / "none")
    shutil.rmtree(whole)
    return measured == 250 and unnumbered == 0 and lookalike is None and absent is None


def check_queue_choices():
    """Check when the output chooses its own queue and when a setting overrides it."""
    checks = []
    limits = (40, 10000)
    defaults = [("auto", True, 250), ("pulse", False, 0), ("windows", True, 250), ("windows", False, 0)]
    checks.append(("PASS" if recognizes_measured_queue() and
                   all(demo_sound.sound_settings(output, None, {}, limits, clock, measured) ==
                       {"HALO2_PORT_SOUND_OUTPUT": output} for output, clock, measured in defaults) and
                   demo_queue("windows", None, {}, limits, True, None) == "1000" and
                   demo_queue("windows", None, {}, limits, False, None) == "2000" and
                   demo_queue("auto", None, {"HALO2_PORT_SOUND_QUEUE_MS": "600"}, limits, True, 250) == "600" and
                   demo_queue("windows", None, {"HALO2_PORT_SOUND_QUEUE_MS": "700"}, limits, True, 250) == "700" and
                   demo_queue("auto", "300", {}, limits, True, 250) == "300" and
                   isinstance(demo_sound.sound_settings("auto", "20", {}, limits, True, 250), str) and
                   demo_queue("auto", None, {}, limits, True, None) == "1000"
                   else "FAIL", "demo",
                   "with a host output whose default is measured for the whole game (whole_game_queue_ms, read "
                   "only as a whole name, its default_queue_ms read when given) demo.py leaves the queue unset, "
                   "for the windows output as for the others, with or without the clock; "
                   "the environment's queue and --sound-queue still rule and are still held to the limits; a tree "
                   "without the name keeps 1000 ms (2000 without the clock), the windows output too"))
    return checks


def check_queue_dry_runs(log, sound, quiet):
    """Check the reported queue and settings for the default and Windows outputs in a made-up tree."""
    checks = []
    output = ("enum { default_queue_ms = 200, least_queue_ms = 40, most_queue_ms = 10000 };\n"
              "enum { whole_game_queue_ms = default_queue_ms };\n")
    said = []
    with sound_test_tree("demo-sound-whole-run-tree", output) as tree:
        for extra in ([], ["--", "--windows", "--windows-run", "900"], ["--sound-queue", "500"], ["windows"],
                      ["windows", "--", "--windows-run=900"]):
            p = run_sound_check(log, tree, sound, quiet, extra=extra)
            settings = dry_settings(p)
            said.append((p.returncode, settings.get("HALO2_PORT_SOUND_QUEUE_MS"), settings.get("HALO2_PORT_SOUND_OUTPUT"),
                         said_line(p, "  the sound: ")))
    own_line = "  the sound: on, through the host's %s output, with the output's own default queue (200 ms, " \
               "measured for the whole game)"
    automatic = (0, None, "auto", own_line % "auto")
    windows = (0, None, "windows", own_line % "windows")
    checks.append(("PASS" if said[0] == said[1] == automatic and
                   said[2][:3] == (0, "500", "auto") and said[2][3].endswith("with a queue of 500 ms") and
                   said[3] == said[4] == windows else "FAIL", "demo",
                   "demo.py --sound's dry run in a made-up tree whose output names whole_game_queue_ms: no queue set "
                   "and the output's 200 ms said, with the Windows image after -- too, and with --sound windows "
                   "alone and with --windows-run=900 after --; --sound-queue 500 kept (%s)"
                   % ", ".join(str(row[1]) for row in said)))
    return checks


def demo_sound_own_queue(log, sound, quiet):
    """Check that demo.py leaves the queue unset when the host output supplies a default
    measured for the whole game. This also applies to the Windows program.
    An explicit queue or one from the environment overrides the default.
    Check the whole_game_queue_ms name in host_output.c, the queue choices and the dry runs."""
    return check_queue_source() + check_queue_choices() + check_queue_dry_runs(log, sound, quiet)
