"""port/window/demo_test.py: the checks of demo.py, with stand-ins for the link and the game, so that nothing is built and no
game runs: its options and refusals, the way into the first level, which card draws, the sound's settings. What it does
around a run is in demo_run_test.py, what it reads out of a run's log in demo_log_test.py. test.py runs them all."""

import contextlib
import importlib.util
import io
import os
import re
import shutil
import subprocess
import sys

from demo_log_test import demo_logs
from demo_run_test import (demo_end, demo_kept_drives, demo_ways_out, demo_window_opens, demo_windows_folder,
                           demo_windows_run, made_up_elf, said_line, WINDOW_LIBRARY_NAME, WINDOW_LIBRARY_SETTING)
from test_tools import CLEARED, demo_module, literal, OUT, ROOT, run, WINDOW

# a stand-in for the host's Vulkan loader, for demo.py's word on
# what will draw the game (demo_cards)
TEST_VULKAN = "window_test_vulkan.c"


def demo_environment():
    """what demo.py is started with here: none of the port's settings but a sound output and a script, which it must take out
    of a run, and a made-up 32-bit form of the window library (an ELF header alone), so that the checks read the same on a
    host without the library"""
    env = {name: value for name, value in os.environ.items() if name not in CLEARED and not name.startswith("HALO2_PORT")}
    env.update(HALO2_PORT_SOUND_OUTPUT="pulse", HALO2_PORT_GAMEPAD_SCRIPT="presses.txt", LC_ALL="C")
    made_up_library = OUT / "demo-library" / "made-up-32" / WINDOW_LIBRARY_NAME
    made_up_elf(made_up_library, 32, 3)
    env[WINDOW_LIBRARY_SETTING] = str(made_up_library)
    return env


def demo_checks(log):
    """demo.py without a build or a run: what its dry run says it would set, and everything it reads"""
    checks = []
    demo, env = demo_module(), demo_environment()
    data = OUT / "demo-data"
    (data / "maps").mkdir(parents=True, exist_ok=True)
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data)]
    p = run(dry, log, env=env)
    checks.append(("PASS" if p.returncode == 2 and "no display" in p.stderr and not p.stdout else "FAIL", "demo",
                   "demo.py refuses to start where there is no display (exit %d)" % p.returncode))
    p = run(dry + ["--driver", "dummy"], log, env=dict(env, DISPLAY=":port-window-test-no-such-display"))
    lines = p.stdout.splitlines()
    fake = OUT / "demo-fake-tree"
    checks += demo_controls(log, demo, lines) + demo_dry_run(log, dry, env, p) + demo_builds(log, dry, env, p)
    checks += demo_options(log, dry, env, lines) + demo_in_tree(log, demo, env, data, lines, fake)
    checks += demo_level(log, demo, env, data, lines, fake)
    checks += demo_end(log, demo, env, data, fake)
    checks += demo_window_opens(log, demo, env, data, fake)
    checks += demo_kept_drives(log, demo, env, data, fake)
    checks += demo_windows_run(log, demo, env, data, fake)
    checks += demo_windows_folder(log, demo, env, fake)
    checks += demo_build_name(demo) + demo_cards(log, demo, env, data)
    shutil.rmtree(fake)
    shutil.rmtree(data)
    p = run([sys.executable, "port/window/demo.py", "--dry-run", "--data", str(OUT / "demo-data"), "--driver", "dummy"],
            log, env=env)
    checks.append(("PASS" if p.returncode == 2 and "maps folder" in p.stderr else "FAIL", "demo",
                   "demo.py refuses a data folder with no maps folder in it (exit %d)" % p.returncode))
    refused = demo.data_refused(__file__)
    checks.append(("PASS" if all(part in refused for part in ("tools/xiso_extract.py", os.path.basename(__file__),
                                                              "--data copy")) else "FAIL",
                   "demo", "demo.py tells how to unpack a disc image and use the folder"))
    checks += demo_sound(log, demo, env) + demo_logs(log, demo) + demo_ways_out(log)
    shutil.rmtree(OUT / "demo-library", ignore_errors=True)
    return checks


def demo_controls(log, demo, lines):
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
    taken = next((line for line in lines if "taken out of the run's environment" in line), "")
    checks.append(("PASS" if p.returncode == 0 and "  HALO2_PORT_WINDOW=1" in lines and
                   "  HALO2_PORT_WINDOW_SCALE=auto" in lines and "  HALO2_PORT_GRAPHICS=vulkan" in lines else "FAIL",
                   "demo", "demo.py's dry run: the window on at the largest scale that fits the display, the faster "
                   "drawing path"))
    p3 = run(dry + ["--driver", "dummy", "--scale", "3"], log, env=env)
    p0 = run(dry + ["--driver", "dummy", "--scale", "0"], log, env=env)
    checks.append(("PASS" if p3.returncode == 0 and "  HALO2_PORT_WINDOW_SCALE=3" in p3.stdout.splitlines() and
                   p0.returncode == 2 and "--scale is auto or a whole number" in p0.stderr else "FAIL", "demo",
                   "demo.py's --scale: a whole number is passed on as it is, 0 refused"))
    checks.append(("PASS" if all(name in taken for name in ("HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_GAMEPAD_SCRIPT"))
                   else "FAIL", "demo", "demo.py's dry run: the sound's switch and a scripted gamepad are taken out"))
    checks.append(("PASS" if "  SDL_VIDEODRIVER=dummy" in lines and "DISPLAY" in taken else "FAIL", "demo",
                   "demo.py's dry run with --driver dummy: the library's driver set and the display's variable taken out"))
    return checks


def demo_builds(log, dry, env, p):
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
    # the game's files and the port's own optimised, by the link's two options, and neither of
    # them with --unoptimised
    plain = run(dry + ["--driver", "dummy", "--unoptimised"], log, env=env)
    plain_command = said_line(plain, "  command: ")
    folders = [run([sys.executable, "port/window/demo.py", "--dry-run", "--windows-folder",
                    str(OUT / "demo-no-such-folder")] + words, log, env=env) for words in ([], ["--unoptimised"])]
    folder_commands = [said_line(made, "  command: ") for made in folders]
    checks.append(("PASS" if " --game-opt 2 --port-opt 3 " in command and plain.returncode == 0 and
                   "port/link.py" in plain_command and "-opt" not in plain_command and
                   [made.returncode for made in folders] == [0, 0] and
                   " --game-opt 2 --port-opt 3 " in folder_commands[0] and
                   "port/link.py" in folder_commands[1] and "-opt" not in folder_commands[1] and
                   not (OUT / "demo-no-such-folder").exists() else "FAIL", "demo",
                   "demo.py's dry run asks the link for the optimised build (--game-opt 2 --port-opt 3), and for "
                   "neither with --unoptimised; --windows-folder's dry run the same"))
    checks.append(("PASS" if command and "--flag" not in command else "FAIL", "demo",
                   "demo.py's link command adds no compile flag of its own (port/compat gives the game's min and max)"))
    return checks


def demo_options(log, dry, env, lines):
    """the options for the window: each sets its one setting, and nothing is set without it"""
    checks = []
    p = run(dry + ["--driver", "dummy", "--fullscreen"], log, env=env)
    checks.append(("PASS" if p.returncode == 0 and "  HALO2_PORT_WINDOW_FULLSCREEN=1" in p.stdout.splitlines() else
                   "FAIL", "demo", "demo.py --fullscreen sets HALO2_PORT_WINDOW_FULLSCREEN=1"))
    p = run(dry + ["--driver", "dummy", "--renderer", "surface"], log, env=env)
    pr = run(dry + ["--driver", "dummy", "--renderer", "fastest"], log, env=env)
    checks.append(("PASS" if p.returncode == 0 and "  HALO2_PORT_WINDOW_RENDERER=surface" in p.stdout.splitlines() and
                   not any("HALO2_PORT_WINDOW_RENDERER" in line for line in lines) and pr.returncode == 2 else "FAIL",
                   "demo", "demo.py --renderer surface sets HALO2_PORT_WINDOW_RENDERER=surface; without it nothing is "
                   "set (the window's own auto); another word is refused"))
    p = run(dry + ["--driver", "dummy", "--filter", "sharp"], log, env=env)
    pr = run(dry + ["--driver", "dummy", "--filter", "smooth"], log, env=env)
    checks.append(("PASS" if p.returncode == 0 and "  HALO2_PORT_WINDOW_FILTER=sharp" in p.stdout.splitlines() and
                   not any("HALO2_PORT_WINDOW_FILTER" in line for line in lines) and pr.returncode == 2 else "FAIL",
                   "demo", "demo.py --filter sharp sets HALO2_PORT_WINDOW_FILTER=sharp; without it nothing is set "
                   "(the window's own nearest); another word is refused"))
    p = run(dry + ["--driver", "dummy", "--vsync"], log, env=env)
    pv = run(dry + ["--driver", "dummy", "--vsync=2"], log, env=env)
    checks.append(("PASS" if p.returncode == 0 and "  HALO2_PORT_WINDOW_VSYNC=1" in p.stdout.splitlines() and
                   not any("HALO2_PORT_WINDOW_VSYNC" in line for line in lines) and pv.returncode == 2 else "FAIL",
                   "demo", "demo.py --vsync sets HALO2_PORT_WINDOW_VSYNC=1; without it nothing is set (no wait); it "
                   "takes no value"))
    # the walk key's part of the stick's travel
    p = run(dry + ["--driver", "dummy", "--walk", "0.3"], log, env=env)
    pw = run(dry + ["--driver", "dummy", "--walk", "0"], log, env=env)
    pe = run(dry + ["--driver", "dummy"], log, env=dict(env, HALO2_PORT_WINDOW_WALK="0.7"))
    checks.append(("PASS" if p.returncode == 0 and "  HALO2_PORT_WINDOW_WALK=0.3" in p.stdout.splitlines() and
                   not any("HALO2_PORT_WINDOW_WALK" in line for line in lines) and pw.returncode == 2 and
                   "--walk is a number above 0 and up to 1" in pw.stderr and pe.returncode == 0 and
                   not any("HALO2_PORT_WINDOW_WALK" in line for line in pe.stdout.splitlines()
                           if "taken out" in line) and
                   any("left shift, held" in line and "walk" in line for line in lines) else "FAIL", "demo",
                   "demo.py --walk 0.3 sets HALO2_PORT_WINDOW_WALK=0.3; without it nothing is set (the window's own "
                   "half) and the environment's own value is not taken out; 0 is refused; the controls name the "
                   "walk key"))
    p = run(dry + ["--driver", "dummy", "--title-rate"], log, env=env)
    pe = run(dry + ["--driver", "dummy"], log, env=dict(env, HALO2_PORT_WINDOW_TITLE_RATE="1"))
    checks.append(("PASS" if "  HALO2_PORT_WINDOW_TITLE_RATE=0" in lines and p.returncode == 0 and
                   "  HALO2_PORT_WINDOW_TITLE_RATE=1" in p.stdout.splitlines() and pe.returncode == 0 and
                   "  HALO2_PORT_WINDOW_TITLE_RATE=1" in pe.stdout.splitlines() else "FAIL", "demo",
                   "demo.py's dry run leaves the game's frame rate out of the title (HALO2_PORT_WINDOW_TITLE_RATE=0); "
                   "--title-rate sets 1, and the environment's own value passes through"))
    return checks


def demo_in_tree(log, demo, env, data, lines, fake):
    """the tree: demo.py builds in the tree itself, and only where the
    graphics device calls the window; elsewhere a run is refused. A made-up tree is left at FAKE for the checks after"""
    checks = []
    in_tree = demo.device_hands_frames(ROOT)
    said = next((line for line in lines if line.startswith("port window demo: ")), "")
    checks.append(("PASS" if ("built in this tree" in said) == in_tree and
                   ("not runnable in this tree" in said) == (not in_tree) and
                   in_tree == any("port_window_present(" in f.read_text(errors="replace")
                                  for f in (ROOT / "port" / "graphics").glob("*.c")) else "FAIL", "demo",
                   "demo.py's dry run says whether this tree can run it: %s (the graphics device here %s the window)"
                   % ("built in this tree" if in_tree else "not runnable here", "calls" if in_tree else
                      "does not call")))
    fake = OUT / "demo-fake-tree"
    if fake.exists():
        shutil.rmtree(fake)
    (fake / "port" / "graphics").mkdir(parents=True)
    (fake / "port" / "window").mkdir(parents=True)
    shutil.copy(WINDOW / "demo.py", fake / "port" / "window" / "demo.py")
    (fake / "port" / "graphics" / "graphics_target.c").write_text("void port_target_present(void)\n{\n}\n")
    p = subprocess.run([sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy",
                        "--seconds", "1"], cwd=fake, capture_output=True, text=True, errors="replace", env=env)
    log.append("$ (in %s) demo.py --data ... --driver dummy --seconds 1\n%s%s" % (fake, p.stdout, p.stderr))
    refused = p.returncode == 2 and "does not hand its frames to the window" in p.stderr and not p.stdout and \
        not (fake / "build").exists()
    p = subprocess.run([sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy", "--dry-run"],
                       cwd=fake, capture_output=True, text=True, errors="replace", env=env)
    dry_said = p.returncode == 0 and "not runnable in this tree" in p.stdout
    (fake / "port" / "graphics" / "graphics_target.c").write_text(
        "void port_target_present(void)\n{\n\tport_window_present(0, 0, 0, 0, 0);\n}\n")
    p = subprocess.run([sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy", "--dry-run"],
                       cwd=fake, capture_output=True, text=True, errors="replace", env=env)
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


def demo_cards(log, demo, env, data):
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
    program, why = demo.card_program()
    checks.append(("PASS" if p.returncode == 0 and pl.returncode == 0 and program and why is None and
                   demo.elf_kind(str(program)) == demo.ELF_32_X86 else "FAIL", "demo",
                   "the program that lists the graphics devices builds with no warning, a 32-bit x86 program as the "
                   "game is (%s)" % (why or os.path.relpath(str(program), str(ROOT)))))
    if not program or pl.returncode:
        return checks
    # (env has no setting of the port's, so that demo.py's own show: the program asked is given the tests' root)
    here = dict(env, LD_LIBRARY_PATH=str(base), **{demo.ROOT_SETTING: os.environ[demo.ROOT_SETTING]})
    checks += demo_card_list(demo, here) + demo_card_choice(demo) + demo_card_runs(log, demo, here, data, base)
    checks += demo_card_drivers(demo, base) + demo_card_advice(demo) + demo_card_line(demo, base)
    # this host, for the report
    devices, why = demo.graphics_devices(dict(env, **{demo.ROOT_SETTING: os.environ[demo.ROOT_SETTING]}))
    log.append("this host's graphics devices for a 32-bit program: %s" % (devices or why))
    shutil.rmtree(base, ignore_errors=True)
    return checks


def demo_card_list(demo, here):
    """the devices as the program lists them, or why it has none"""
    checks = []
    own, package, _, soft = MADE_UP_CARDS
    listed = [demo.graphics_devices(asked(here, devices)) for devices in ([own, soft], [soft], [package, own, soft],
                                                                    [(0, "x\ty")], [soft] * 20)]
    checks.append(("PASS" if listed == [([own, soft], None), ([soft], None), ([package, own, soft], None),
                                        ([(0, "x y")], None), ([soft] * 16, None)] else "FAIL", "demo",
                   "demo.py lists the devices a loader gives, in its order, each with its kind and name (a tab in a "
                   "name made a space; the first 16, as the graphics device takes)"))
    none = demo.graphics_devices(asked(here, []))
    refused = demo.graphics_devices(dict(here, PORT_WINDOW_TEST_LOADER="refuse"))
    absent = demo.graphics_devices(here, loader="libport-window-absent-vulkan.so.1")
    fault = demo.graphics_devices(dict(here, PORT_WINDOW_TEST_LOADER="fault"))
    waits = demo.graphics_devices(dict(here, PORT_WINDOW_TEST_LOADER="wait"), seconds=1)
    checks.append(("PASS" if none[0] == refused[0] == absent[0] == [] and "give no device" in none[1] and
                   "found no driver a 32-bit program can load (its error -9)" in refused[1] and
                   "no Vulkan loader a 32-bit program can load" in absent[1] and fault[0] is None and
                   "signal 11" in fault[1] and waits[0] is None and "did not answer in 1 s" in waits[1] else "FAIL",
                   "demo", "and says why when it gets none: no device, no driver, no loader; and when a driver faults "
                   "or never answers (the program is stopped after its time), that they are not known"))
    return checks


def demo_card_choice(demo):
    """the device a run takes: the graphics device's rule, and a card of its
    own named over one in the processor's package"""
    checks = []
    own, package, virtual, soft = MADE_UP_CARDS
    twin = (2, "Made-up Graphics")
    cases = [
        ([own, soft], "", (0, None)), ([soft, own], "", (1, None)), ([soft], "", (0, None)), ([], "", (None, None)),
        ([package, own, soft], "", (1, own[1])), ([virtual, soft], "", (0, None)), ([virtual, own], "", (1, own[1])),
        ([package, soft], "", (0, None)), ([package, twin], "", (0, None)),
        ([package, own, soft], "Graphics", (0, None)), ([package, own, soft], "llvmpipe", (2, None)),
        ([package, own, soft], "no such", (None, None)),
    ]
    wrong = ["%s, %r: %s" % (devices, wanted, demo.device_choice(devices, wanted))
             for devices, wanted, want in cases if demo.device_choice(devices, wanted) != want]
    checks.append(("PASS" if not wrong else "FAIL", "demo",
                   "the device a run takes: the first that is not a software one, else the first (the graphics "
                   "device's own rule), but a card of its own named over one in the processor's package or a virtual "
                   "machine's, when its name leads there; or the first whose name holds the name asked for: %d cases%s"
                   % (len(cases), " (wrong: %s)" % "; ".join(wrong) if wrong else "")))
    # the rule's words in the graphics device, which this copies: a change
    # there must come here too
    # (the function stands in one of two forms, by the graphics device's state)
    forms = {"port_vulkan_pick": ("strstr(properties.deviceName, wanted) != NULL",
                                  "properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU", "chosen < 0 && software >= 0"),
             "port_vk_choose": ("strstr(one.name, wanted)", "VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3",
                                "VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2", "VK_PHYSICAL_DEVICE_TYPE_CPU ? 0 : 1",
                                "if (rank > best)")}
    device = (ROOT / "port" / "graphics" / "graphics_vulkan.c").read_text(errors="replace")
    picks = [(name, re.search(r"static int %s\([^;{]*\)\n\{.*?\n\}\n" % name, device, re.S)) for name in forms]
    picks = [(name, found.group(0)) for name, found in picks if found]
    # (where both stand, one calls the other: the one with the setting in it picks)
    whole = [name for name, text in picks if 'getenv("%s")' % demo.CARD_SETTING in text and all(word in text for word in forms[name])]
    checks.append(("PASS" if whole else "FAIL", "demo", "the graphics device still picks by those rules (%s in port/graphics)" %
                   (", ".join(whole) or "no function that does")))
    return checks


def demo_card_runs(log, demo, here, data, base):
    """the dry run's words, --card, --cards, a refused run"""
    checks = []
    own, package, _, soft = MADE_UP_CARDS
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy"]

    def said(p):
        lines = p.stdout.splitlines()
        at = next((i for i, line in enumerate(lines) if line.startswith("  what draws the game: ")), None)
        return "" if at is None else lines[at][len("  what draws the game: "):]

    p1 = run(dry, log, env=asked(here, [own, soft]))
    p2 = run(dry, log, env=asked(here, [package, own, soft]))
    p3 = run(dry + ["--card", "Graphics"], log, env=asked(here, [package, own, soft]))
    p4 = run(dry, log, env=asked(here, [own, soft], HALO2_PORT_VULKAN_DEVICE="llvmpipe"))
    p5 = run(dry + ["--graphics", "software"], log, env=dict(here, PORT_WINDOW_TEST_LOADER="fault"))
    p6 = run(dry + ["--graphics", "software", "--card", "x"], log, env=here)
    setting = "  %s=" % demo.CARD_SETTING
    checks.append(("PASS" if said(p1) == "Made-up Card 9000 (a graphics card); also here: %s (a software driver: the "
                   "processor draws) (--card NAME takes another)" % soft[1] and setting not in p1.stdout and
                   said(p2).startswith("Made-up Card 9000 (a graphics card), named for the run by demo.py: the game's "
                                       "own choice would be Made-up Graphics; also here: ") and
                   setting + own[1] in p2.stdout.splitlines() and
                   said(p3).startswith("Made-up Graphics (a graphics card in the processor's package), by the name "
                                       "asked for") and setting + "Graphics" in p3.stdout.splitlines() and
                   said(p4).startswith("%s (a software driver: the processor draws), by the name asked for" % soft[1])
                   and said(p5).startswith("the port's own software path") and p6.returncode == 2 and
                   "goes with the default --graphics vulkan" in p6.stderr and
                   all(p.returncode == 0 for p in (p1, p2, p3, p4, p5)) else "FAIL", "demo",
                   "demo.py's dry run says what draws the game and what else is here, names the card of its own for "
                   "the run where the game would take another, takes --card and the environment's name, and asks no "
                   "loader with --graphics software (where --card is refused)"))
    fresh = "no-card-%d" % os.getpid()
    p1 = run(dry + ["--card", "No Such Card"], log, env=asked(here, [own, soft]))
    p2 = run([sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy", "--seconds", "1",
              "--tag", fresh, "--root", str(base / "drives"), "--card", "No Such Card"], log, env=asked(here, [own, soft]))
    checks.append(("PASS" if p1.returncode == 0 and "has the name asked for, No Such Card" in said(p1) and
                   said(p1).endswith("a run stops here, before the build") and p2.returncode == 2 and not p2.stdout and
                   "nothing was built or started" in p2.stderr and "Made-up Card 9000" in p2.stderr and
                   not (ROOT / "build" / "port" / fresh).exists() and not (base / "drives").exists() else "FAIL",
                   "demo", "demo.py --card with a name no device has: a run is refused (exit 2, nothing built), with "
                   "the devices there are; the dry run says so"))
    cards = [sys.executable, "port/window/demo.py", "--cards"]
    p1 = run(cards, log, env=asked(here, [package, own]))
    p2 = run(cards, log, env=dict(here, PORT_WINDOW_TEST_LOADER="refuse"))
    lines = p1.stdout.splitlines()
    checks.append(("PASS" if p1.returncode == 0 and len(lines) == 3 and "<-" not in lines[1] and
                   lines[2] == "  Made-up Card 9000 (a graphics card)  <- a run draws on this one" and
                   p2.returncode == 1 and p2.stdout.startswith("no graphics device for the game here: ") else "FAIL",
                   "demo", "demo.py --cards lists them, marks the one a run takes and stops (0); with none it says why "
                   "(1); no data folder needed"))
    return checks


def demo_card_drivers(demo, base):
    """the host's cards and drivers, for a player with no card drawing (made up, so the checks read the same on any host)"""
    checks = []
    pci = base / "pci" / "devices"
    made_up_card(pci, 1, "0x060000", "0x8086", "")                  # not a display's
    made_up_card(pci, 2, "0x030000", "0x8086", "i915")
    made_up_card(pci, 3, "0x030200", "0x10de", "nvidia")
    made_up_card(pci, 4, "0x030000", "0x15ad", "vmwgfx")
    found = demo.host_cards(str(pci))
    checks.append(("PASS" if found == [("Intel", "i915"), ("NVIDIA", "nvidia"), (None, "vmwgfx")] and
                   demo.host_cards(str(base / "none")) == [] else "FAIL", "demo",
                   "demo.py reads the host's graphics cards from the kernel's list: maker and kernel driver (%s)"
                   % found))
    manifests, d32, d64 = base / "icd", base / "lib32", base / "lib64"
    manifests.mkdir()
    for name, bits in (("libboth.so", (32, 64)), ("libonly64.so", (64,)), ("libonly32.so", (32,)), ("libgone.so", ())):
        for n in bits:
            made_up_elf((d32 if n == 32 else d64) / name, n, 3 if n == 32 else 62)
        (manifests / (name + ".json")).write_text('{"ICD": {"library_path": "%s"}}' % name)
    # one driver in two manifests, a form each, named by its path
    for n, folder in ((32, d32), (64, d64)):
        made_up_elf(folder / "libpath.so", n, 3 if n == 32 else 62)
        (manifests / ("path%d.json" % n)).write_text('{"ICD": {"library_path": "%s"}}' % (folder / "libpath.so"))
    (manifests / "broken.json").write_text("{")
    (manifests / "other.json").write_text('{"ICD": 3}')
    missing = demo.drivers_only_64([str(manifests), str(base / "none")], cache=lambda name: [],
                                   dirs=[str(d32), str(d64)])
    checks.append(("PASS" if missing == ["libonly64.so"] else "FAIL", "demo",
                   "demo.py finds the Vulkan drivers a host has in their 64-bit form alone, by the loader's manifests "
                   "(a driver in both forms, in one manifest or two, is not one; a broken manifest is passed over): %s"
                   % missing))
    return checks


def demo_card_advice(demo):
    """what such a player is told to install"""
    checks = []
    nvidia = demo.card_advice([("NVIDIA", "nvidia"), (None, "vmwgfx")], ["libGLX_nvidia.so.0"], "550.163.01")
    unknown = demo.card_advice([("NVIDIA", "nvidia")], [])
    mesa = demo.card_advice([("NVIDIA", "nouveau"), ("AMD", "amdgpu")], [])
    nothing = demo.card_advice([(None, "vmwgfx")], [])
    second = demo.second_card_advice([("Intel", "i915"), ("NVIDIA", "nvidia")], ["libGLX_nvidia.so.0"], "550.1")
    checks.append(("PASS" if any("libnvidia-gl-550:i386" in line for line in nvidia) and
                   any("64-bit form alone: libGLX_nvidia.so.0" in line for line in nvidia) and
                   not any("mesa-vulkan-drivers" in line for line in nvidia) and
                   any("libnvidia-gl-NNN:i386" in line and "NNN: the installed" in line for line in unknown) and
                   not any("NNN" in line for line in nvidia + second) and
                   any("mesa-vulkan-drivers:i386" in line for line in mesa) and
                   not any("libnvidia-gl" in line for line in mesa) and len(nothing) == 1 and
                   "nothing to install" in nothing[0] and "vmwgfx" in nothing[0] and
                   any("libnvidia-gl-550:i386" in line for line in second) and
                   demo.second_card_advice([("Intel", "i915")], ["libGLX_nvidia.so.0"]) == [] and
                   demo.second_card_advice([("NVIDIA", "nvidia")], []) == [] else "FAIL", "demo",
                   "what a player is told to install for a card that cannot draw: NVIDIA's driver by its installed "
                   "number, the Mesa drivers for the others (nouveau's card too), nothing on a host with no such "
                   "card; and for an NVIDIA card beside the one that draws, when only its 32-bit form is missing"))
    return checks


def demo_card_line(demo, base):
    """after a run: the graphics device's own line from the log"""
    checks = []
    out = base / "run"
    out.mkdir()
    (out / "run.log").write_text("image-run.elf\n# standard error\ngraphics: Vulkan backend on (Made-up Card 9000), "
                                 "depth buffer: made up\nport window: made up\n")
    printed = io.StringIO()
    with contextlib.redirect_stdout(printed):
        demo.report_run(out, 0.0, {})
    (out / "run.log").write_text("image-run.elf\n# standard error\ngraphics: Vulkan backend off, the headless device "
                                 "goes on: made up\nport window: made up\n")
    printed_off = io.StringIO()
    with contextlib.redirect_stdout(printed_off):
        demo.report_run(out, 0.0, {})
    checks.append(("PASS" if "  graphics: Vulkan backend on (Made-up Card 9000), depth buffer: made up" in
                   printed.getvalue().splitlines() and "software path" not in printed.getvalue() and
                   "  graphics: Vulkan backend off, the headless device goes on: made up" in
                   printed_off.getvalue().splitlines() and "its own software path" in printed_off.getvalue() else
                   "FAIL", "demo",
                   "after a run demo.py prints the graphics device's own line on what drew it, from the run's log, "
                   "and says what it means when no device did"))
    return checks


def demo_build_name(demo):
    """the start file for Windows of a build that has a name"""
    checks = []
    named, plain = demo.windows_texts({}, "test build 5")[0], demo.windows_texts({})[0]
    look = named.find('find.exe" "port build: test build 5" <')
    checks.append(("PASS" if "echo Halo 2, the native port: test build 5." in named and
                   named.find('set "HALO2_PORT_DATA_CHECK=1"') < look < named.find("goto samebuild") and
                   "%s, is not the one of test build 5." % demo.WINDOWS_PROGRAM in named and "port build" not in plain and
                   "goto done" in named[look:named.find(":samebuild\r\n")] and
                   not re.search(r"@[A-Z_]+@", named + plain) else "FAIL", "demo",
                   "the start file of a build with a name says it, and looks for it in the program's first line, so "
                   "that an older program that stayed in the folder is told and not started; one without a name has none "
                   "of it"))
    return checks


def demo_own_answer(log, demo, env, data, fake):
    """demo.py where the game source fills a stand-in's global itself (made-up
    game files in a made-up tree whose link offers the stand-in for
    g_484b38): a start-up registration's record that takes the global's
    address is found, with its place, in src/*.cpp and include/*.h;
    comments, strings, a logical and, a field's address through the global
    and a longer name are not; the dry run then leaves the stand-in out and
    names the place, and a stand-in given after -- is passed as given with
    a note"""
    checks = []
    src = fake / "src"
    include = fake / "include"
    src.mkdir(parents=True, exist_ok=True)
    include.mkdir(parents=True, exist_ok=True)
    (src / "made_up_a.cpp").write_text(
        "// a record { create, 0, &g_484b38 } in a comment\n/* &g_484b38 */\nchar const *text = \"&g_484b38\";\n"
        "void a()\n{\n\tif (b && g_484b38) c();\n\tif (b&&g_484b38) c();\n\tlong *size = &g_484b38->size;\n"
        "\tvoid *other = &g_484b38_other;\n}\n")
    look_alikes = demo.own_answers(fake)
    record = "s_havok_registration g_made_up = { create, 0, (c_sized_reference_base **)&g_484b38 };\n"
    (src / "made_up_b.cpp").write_text("// a made-up registration\n\n" + record)
    found = demo.own_answers(fake)
    (src / "made_up_b.cpp").unlink()
    (include / "made_up.h").write_text("void *made_up = (void *)& ::g_484b38;\n")
    in_header = demo.own_answers(fake)
    (include / "made_up.h").unlink()
    checks.append(("PASS" if look_alikes == {} and found == {"g_484b38": "src/made_up_b.cpp:3"} and
                   in_header == {"g_484b38": "include/made_up.h:1"} and demo.own_answers(OUT / "demo-no-such-tree") ==
                   {} else "FAIL", "demo",
                   "demo.py finds where the game source fills g_484b38 itself: a start-up registration's record that "
                   "takes its address (src/*.cpp and include/*.h, with its file and line), and not in a comment, a "
                   "string, a logical and, a field's address through it or a longer name (look-alikes %r, record "
                   "%r, header %r)" % (look_alikes, found, in_header)))
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy"]

    def dry_run(extra):
        p = subprocess.run(dry + extra, cwd=fake, capture_output=True, text=True, errors="replace", env=env)
        log.append("$ (in %s) demo.py --dry-run --data ... --driver dummy %s\n%s%s" % (fake, " ".join(extra),
                                                                                       p.stdout, p.stderr))
        out = p.stdout.splitlines()
        return (p.returncode, next((x for x in out if x.startswith("  command: ")), ""),
                next((x for x in out if x.startswith("  the first level: ")), ""),
                [x for x in out if x.startswith("  note: ")])

    without = dry_run([])
    (src / "made_up_b.cpp").write_text("// a made-up registration\n\n" + record)
    own = dry_run([])
    given = dry_run(["--", "--stand-in", "g_484b38"])
    shutil.rmtree(src)
    shutil.rmtree(include)
    checks.append(("PASS" if without[0] == 0 and without[1].count("--stand-in g_484b38") == 1 and
                   "the link's stand-in for stop 8" in without[2] and not without[3] and
                   own[0] == 0 and "--stand-in" not in own[1] and
                   own[2] == "  the first level: no stand-in for stop 8, the physics solver's scratch block "
                             "(g_484b38): the game source fills it itself, through a start-up registration "
                             "(src/made_up_b.cpp:3)" and not own[3] and
                   given[0] == 0 and given[1].count("--stand-in g_484b38") == 1 and given[1].count("--stand-in") == 1
                   and "given after --" in given[2] and len(given[3]) == 1 and
                   "src/made_up_b.cpp:3" in given[3][0] and "makes no block of its own" in given[3][0] else "FAIL",
                   "demo", "demo.py's dry run in a made-up tree whose link offers the stand-in for stop 8: passed "
                   "with only look-alikes in the game files; left out where a registration fills the global, with "
                   "the place named (%r); given after -- it is passed once, as given, with one note that the game's "
                   "own block is then not made (%r)" % (own[2], given[3])))
    return checks


def demo_stand_ins(log, demo, env, dry, lines):
    """the link's stand-in for stop 8 passed while the tree's link offers it, as the link itself reads its stand-ins"""
    checks = []
    spec = importlib.util.spec_from_file_location("port_window_link", ROOT / "port" / "link.py")
    link = importlib.util.module_from_spec(spec)
    try:
        spec.loader.exec_module(link)
        offered = link.stand_ins_offered(ROOT)
    except Exception as e:              # noqa: BLE001 (any failure of another part's file is reported, not raised)
        offered = None
        log.append("port/link.py could not be read for its stand-ins: %r" % e)
    ours = [name for name, _ in demo.stand_ins(ROOT)]
    # the globals this tree's game source fills itself (there may be none): their stand-ins are left out
    own_here = demo.own_answers(ROOT)
    passed = [name for name in ours if name not in own_here]
    command = next((line for line in lines if line.startswith("  command: ")), "")
    level = next((line for line in lines if line.startswith("  the first level: ")), "")
    wanted = [name for name, _ in demo.STAND_INS if offered is not None and name in offered]
    checks.append(("PASS" if offered is not None and ours == wanted and
                   all(command.count("--stand-in " + name) == 1 for name in passed) and
                   command.count("--stand-in") == len(passed) and
                   all(name in level for name in ours) and
                   all(where in level for where in own_here.values()) and
                   (ours or own_here or "offers none" in level) else "FAIL", "demo",
                   "demo.py passes the link's stand-ins for the first level that the tree's link offers (%s), each "
                   "once, except where the game source fills the global itself (%s), and its dry run names them"
                   % (", ".join(ours) or "none here", ", ".join("%s at %s" % kv for kv in sorted(own_here.items()))
                      or "none here")))
    p_none = run(dry + ["--no-stand-ins"], log, env=env)
    p_given = run(dry + ["--", "--stand-in", "g_484b38"], log, env=env)
    p_given2 = run(dry + ["--", "--stand-in=g_484b38"], log, env=env)
    command_none = next((x for x in p_none.stdout.splitlines() if x.startswith("  command: ")), "")
    command_given = next((x for x in p_given.stdout.splitlines() if x.startswith("  command: ")), "")
    command_given2 = next((x for x in p_given2.stdout.splitlines() if x.startswith("  command: ")), "")
    checks.append(("PASS" if p_none.returncode == 0 and "--stand-in" not in command_none and
                   (not passed or "--no-stand-ins" in p_none.stdout) and
                   p_given.returncode == 0 and command_given.count("--stand-in g_484b38") == 1 and
                   p_given2.returncode == 0 and command_given2.count("g_484b38") == 1 and
                   (not ours or "given after --" in p_given.stdout) else "FAIL", "demo",
                   "demo.py --no-stand-ins leaves the stand-in out; a stand-in given after -- is passed once, as given"))
    return checks


def demo_stand_ins_read(log, demo, env, data, fake):
    """the stand-ins' file of a made-up tree: both forms of the test, another name alone, no file"""
    checks = []
    stand = fake / "port" / "link" / "stand_ins.cpp"
    stand.parent.mkdir(parents=True, exist_ok=True)
    stand.write_text("#ifdef PORT_LINK_STAND_IN_g_484b38\n#endif\n")
    plain = demo.stand_ins(fake)
    stand.write_text("#if defined(PORT_LINK_STAND_IN_g_484b38)\n#endif\n")
    defined = demo.stand_ins(fake)
    stand.write_text("#ifdef PORT_LINK_STAND_IN_g_other\n#endif\n")
    other = demo.stand_ins(fake)
    stand.write_text("#ifdef PORT_LINK_STAND_IN_g_484b38\n#endif\n")
    checks += demo_own_answer(log, demo, env, data, fake)
    stand.unlink()
    checks.append(("PASS" if [n for n, _ in plain] == [n for n, _ in defined] == ["g_484b38"] and other == [] and
                   demo.stand_ins(fake) == [] else "FAIL", "demo",
                   "demo.py reads the offered stand-ins as the link does (#ifdef and #if defined), and passes none "
                   "the tree's link does not offer or when it has no stand-ins' file"))
    return checks


def demo_start_up_values(demo, work):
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
    checks.append(("PASS" if none[0] == {} and "none found" in none[1] and "stop 9" in none[1] and
                   named[0] == relative[0] == {demo.XBE_SETTING: str(exe.resolve())} and isinstance(missing, str) and
                   from_env[0] == {} and "from the environment" in from_env[1] and
                   no_loader[0] == {} and "no loader" in no_loader[1] and
                   beside[0] == {} and beside[1].startswith("from %s at the root of the data folder" % demo.XBE_NAME) and
                   "none found" not in beside[1] else "FAIL", "demo",
                   "the physics library's start-up values: --xbe's file set as %s, a file that is not there "
                   "refused, the environment's passed through, the loader's own find at the data folder's root "
                   "named, none found said (stop 9), a tree with no loader said" % demo.XBE_SETTING))
    return checks


def demo_start_up_dry_run(log, demo, env, dry, work):
    """the dry run's word on those values: with --xbe, with the environment's, with neither"""
    checks = []
    exe, loader = work / "made-up.xbe", demo.loader_in_tree(ROOT)
    p = run(dry + ["--xbe", str(exe)], log, env=env)
    p_bad = run(dry + ["--xbe", str(work / "no-such.xbe")], log, env=env)
    p_quiet = run(dry, log, env=env)
    p_env = run(dry, log, env=dict(env, **{demo.XBE_SETTING: str(exe)}))
    env_lines = p_env.stdout.splitlines()
    env_taken = next((x for x in env_lines if "taken out of the run's environment" in x), "")
    env_said = next((x for x in env_lines if x.startswith("  the physics library's start-up values: ")), "")
    said = next((x for x in p_quiet.stdout.splitlines()
                 if x.startswith("  the physics library's start-up values: ")), "")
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


def demo_level(log, demo, env, data, lines, fake):
    """demo.py on the way into the first campaign level: the link's stand-in for stop 8, and where the physics library's
    start-up values come from (stop 9). lines: the dry run's in this tree with --driver dummy; fake: a made-up tree"""
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy"]
    checks = demo_stand_ins(log, demo, env, dry, lines) + demo_stand_ins_read(log, demo, env, data, fake)
    work = OUT / "demo-xbe"
    if work.exists():
        shutil.rmtree(work)
    (work / "data" / "maps").mkdir(parents=True)
    (work / "made-up.xbe").write_bytes(b"")
    checks += demo_start_up_values(demo, work) + demo_start_up_dry_run(log, demo, env, dry, work)
    shutil.rmtree(work)
    return checks


def tree_sound():
    """what the tree's own sound says of its queue: the text of its host output, the least and the most
    milliseconds that takes (none: not found), whether the sound device renders on a clock of its own
    (port/sound/mixer.c reads its setting), and the queue demo.py then sets: 1000 ms at the most with that
    clock, 2000 without it"""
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


def dry_taken(p):
    """its line on what it takes out of the run's environment"""
    return next((line for line in p.stdout.splitlines() if "taken out of the run's environment" in line), "")


def demo_queue(demo, *given):
    """the queue demo.py sets, or its refusal's text"""
    made = demo.sound_settings(*given)
    return made.get("HALO2_PORT_SOUND_QUEUE_MS") if isinstance(made, dict) else made


def demo_sound(log, demo, env):
    """demo.py's sound: on, but with --no-sound or in a check that shows
    nothing (--driver dummy, which every run here has: a run with sound asks
    for it, or names a display that is not there); the host output
    (HALO2_PORT_SOUND_OUTPUT) and its queue, within the limits the tree's
    sound takes (tree_sound). Dry runs only: nothing plays"""
    data = OUT / "demo-sound-data"
    (data / "maps").mkdir(parents=True, exist_ok=True)
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy"]
    quiet = {name: value for name, value in env.items() if not name.startswith("HALO2_PORT_SOUND")}
    _, limits, clock, _ = tree_sound()
    checks = [("PASS" if limits and demo.queue_limits(ROOT) == limits else "FAIL", "demo",
               "demo.py reads the sound's queue limits from the tree's sound: %s ms" % (
                   "%d to %d" % limits if limits else "none found")),
              ("PASS" if demo.sound_clock(ROOT, {}) == clock and
               not demo.sound_clock(ROOT, {"HALO2_PORT_SOUND_TICK_MS": "0"}) else "FAIL", "demo",
               "demo.py reads whether the tree's sound device renders on its own clock (%s here), and takes "
               "the clock's setting at 0 as off" % ("yes" if clock else "no"))]
    checks += demo_sound_choice(log, dry, env) + demo_sound_queue(log, demo, dry, quiet)
    checks += demo_sound_trees(log, demo, data, quiet) + demo_sound_own_queue(log, demo, data, quiet)
    shutil.rmtree(data)
    return checks


def demo_sound_choice(log, dry, env):
    """whether a run plays, and through which output"""
    checks = []
    loud = dict(env, HALO2_PORT_SOUND_OUTPUT="pulse", HALO2_PORT_SOUND_WAV=str(OUT / "demo-no-such.wav"),
                HALO2_PORT_SOUND_QUEUE_MS="300")
    shown = dict(loud, DISPLAY=":port-window-test-no-such-display")
    runs = [run(words, log, env=given) for words, given in (
        (dry, loud), (dry[:-2] + ["--no-sound"], shown), (dry[:-2], dict(shown, HALO2_PORT_SOUND_OUTPUT="off")))]
    checks.append(("PASS" if all(p.returncode == 0 and not any(name.startswith("HALO2_PORT_SOUND") for name in dry_settings(p)) and
                                 all(name in dry_taken(p) for name in ("HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_SOUND_WAV",
                                                                    "HALO2_PORT_SOUND_QUEUE_MS")) and
                                 "  the sound: off (%s)" % why in p.stdout.splitlines() for p, why in zip(runs, (
                                     "a run that shows nothing plays nothing; --sound turns it on", "--no-sound",
                                     "HALO2_PORT_SOUND_OUTPUT=off"))) else "FAIL", "demo",
                   "demo.py is silent in a check that shows nothing, with --no-sound and with the environment's word for "
                   "it: the sound's switches, its wave file and its queue taken out of the run's environment, the dry run "
                   "says why"))
    runs = [dry_settings(run(dry[:-2] + words, log, env=dict(given, **more))).get("HALO2_PORT_SOUND_OUTPUT") for words, given, more in (
        ([], {k: v for k, v in shown.items() if "SOUND" not in k}, {}), ([], shown, {}), (["--sound", "alsa"], shown, {}))]
    both = run(dry[:-2] + ["--sound", "--no-sound"], log, env=shown)
    checks.append(("PASS" if runs == ["auto", "pulse", "alsa"] and both.returncode == 2 and not both.stdout else "FAIL", "demo",
                   "demo.py plays the sound unasked: the auto output, or the one the environment names, or --sound's "
                   "before both (%s); --sound and --no-sound together are refused" % ", ".join(map(str, runs))))
    return checks


def demo_sound_queue(log, demo, dry, quiet):
    """the queue of a run with sound, in this tree; quiet: an environment with no word on the sound"""
    checks = []
    _, limits, clock, most_default = tree_sound()
    default = str(min(limits[1], most_default)) if limits else "?"
    p = run(dry + ["--sound"], log, env=dict(quiet, HALO2_PORT_SOUND_WAV=str(OUT / "demo-no-such.wav")))
    s = dry_settings(p)
    # a tree whose output names its own default measured for the whole
    # game: demo.py sets no queue and the dry run says the output's own
    tree_whole = demo.output_default_queue(ROOT)
    queue_ok = (s.get("HALO2_PORT_SOUND_QUEUE_MS") == default and
                "  the sound: on, through the host's auto output, with a queue of %s ms" % default in
                p.stdout.splitlines()) if tree_whole is None else (
        "HALO2_PORT_SOUND_QUEUE_MS" not in s and
        any(line.startswith("  the sound: on, through the host's auto output, with the output's own default "
                            "queue") for line in p.stdout.splitlines()))
    checks.append(("PASS" if p.returncode == 0 and s.get("HALO2_PORT_SOUND_OUTPUT") == "auto" and
                   queue_ok and "HALO2_PORT_SOUND_WAV" in dry_taken(p) and
                   "HALO2_PORT_SOUND_OUTPUT" not in dry_taken(p) else "FAIL", "demo",
                   "demo.py --sound: the host's auto output with a queue of %s ms (the most the tree's sound takes, "
                   "up to %d %s the device's own clock), the wave file's switch taken out (it would take the sound's "
                   "place)" % (default, most_default, "with" if clock else "without")))
    p = run(dry + ["--sound", "alsa", "--sound-queue", "500", "--", "--press", "a-button@60/1"], log, env=quiet)
    s = dry_settings(p)
    command = next((line for line in p.stdout.splitlines() if line.startswith("  command: ")), "")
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
    refused = []
    for extra, why in ((["--sound", "--sound-queue", str(limits[0] - 1 if limits else 0)], "below the least"),
                       (["--sound", "--sound-queue", str(limits[1] + 1 if limits else 99999)], "above the most"),
                       (["--sound", "--sound-queue", "lots"], "not a number"),
                       (["--sound-queue", "500"], "for a silent run"),
                       (["--sound", "speakers"], "an output the sound does not have")):
        p = run(dry + extra, log, env=quiet)
        if p.returncode != 2 or p.stdout:
            refused.append(why)
    checks.append(("PASS" if not refused else "FAIL", "demo",
                   "demo.py refuses a sound queue below or above the tree's limits or not a number, a queue for a silent "
                   "run and an unknown output%s" % (": not refused: " + ", ".join(refused) if refused else "")))
    p = run(dry + ["--sound", "--sound-queue", str(limits[1] if limits else 2000)], log,
            env=dict(quiet, HALO2_PORT_SOUND_QUEUE_MS="1"))
    checks.append(("PASS" if p.returncode == 0 and dry_settings(p).get("HALO2_PORT_SOUND_QUEUE_MS") ==
                   str(limits[1] if limits else 2000) else "FAIL", "demo",
                   "demo.py's --sound-queue rules over the environment's queue"))
    return checks


def demo_sound_trees(log, demo, data, quiet):
    """the queue with another tree's sound: that one's limits are taken (a queue
    with a lead takes up to 10000), the default stays at 2000 without the
    device's clock and 1000 with it; a tree whose limits cannot be read
    gives demo.py's own"""
    checks = []
    fake = OUT / "demo-sound-tree"
    shutil.rmtree(fake, ignore_errors=True)
    (fake / "port" / "sound").mkdir(parents=True)
    (fake / "port" / "sound" / "host_output.c").write_text(
        "enum { default_queue_ms = 200, least_queue_ms = 20, most_queue_ms = 10000 };\n")
    wide = demo.queue_limits(fake)
    (fake / "port" / "sound" / "host_output.c").write_text("enum { most_queue_ms = 1500 };\n")
    unread = demo.queue_limits(fake)
    (fake / "port" / "sound" / "host_output.c").write_text(
        "enum { least_queue_ms = 10, most_queue_ms = 1500 };\n")
    narrow = demo.queue_limits(fake)
    missing = demo.queue_limits(fake / "none")
    no_clock = demo.sound_clock(fake, {})
    (fake / "port" / "sound" / "mixer.c").write_text('static const char *tick = "HALO2_PORT_SOUND_TICK_MS";\n')
    ticking = demo.sound_clock(fake, {})
    ticking_off = demo.sound_clock(fake, {"HALO2_PORT_SOUND_TICK_MS": " 0"})
    ticking_on = demo.sound_clock(fake, {"HALO2_PORT_SOUND_TICK_MS": "20"})
    shutil.rmtree(fake)
    checks.append(("PASS" if wide == (20, 10000) and unread == missing == demo.QUEUE_LIMITS and narrow == (10, 1500) and
                   demo.sound_settings("auto", None, {}, wide)["HALO2_PORT_SOUND_QUEUE_MS"] == "2000" and
                   demo.sound_settings("auto", None, {}, narrow)["HALO2_PORT_SOUND_QUEUE_MS"] == "1500" and
                   demo.sound_settings("auto", "8000", {}, wide)["HALO2_PORT_SOUND_QUEUE_MS"] == "8000" and
                   isinstance(demo.sound_settings("auto", "8000", {}, narrow), str) and
                   demo.sound_settings(None, "8000", {}, narrow) == {} else "FAIL", "demo",
                   "demo.py's queue with another tree's sound: its limits taken (%s), the default at most 2000 ms "
                   "(and the tree's most below that), demo.py's own limits %s when the tree's cannot be read" % (
                       wide, demo.QUEUE_LIMITS)))
    checks.append(("PASS" if not no_clock and ticking and not ticking_off and ticking_on and
                   demo_queue(demo, "auto", None, {}, wide, True) == "1000" and
                   demo_queue(demo, "auto", None, {}, (10, 800), True) == "800" and
                   demo_queue(demo, "auto", None, {}, wide, False) == "2000" and
                   demo_queue(demo, "auto", None, {"HALO2_PORT_SOUND_QUEUE_MS": "4000"}, wide, True) == "4000" and
                   demo_queue(demo, "auto", "6000", {}, wide, True) == "6000"
                   else "FAIL", "demo",
                   "with the sound device's own clock in another tree's sound (its mixer.c reads the clock's "
                   "setting) the default queue is at most 1000 ms (by measures of the first level on a busy "
                   "host), and the tree's most below that; at 2000 ms without it or with the setting at 0; "
                   "--sound-queue and the environment's queue still rule"))
    # the same through demo.py's own dry run, in a made-up tree whose sound
    # has the clock, and then without it
    tree = OUT / "demo-sound-clock-tree"
    shutil.rmtree(tree, ignore_errors=True)
    (tree / "port" / "window").mkdir(parents=True)
    (tree / "port" / "sound").mkdir(parents=True)
    shutil.copy(WINDOW / "demo.py", tree / "port" / "window" / "demo.py")
    (tree / "port" / "sound" / "host_output.c").write_text("enum { least_queue_ms = 10, most_queue_ms = 10000 };\n")
    (tree / "port" / "sound" / "mixer.c").write_text('static const char *tick = "HALO2_PORT_SOUND_TICK_MS";\n')
    queues = []
    for name, extra in (("clock", {}), ("clock off", {"HALO2_PORT_SOUND_TICK_MS": "0"}), ("no clock", None)):
        if extra is None:
            (tree / "port" / "sound" / "mixer.c").unlink()
            extra = {}
        p = subprocess.run([sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy",
                            "--sound"], cwd=tree, capture_output=True, text=True, errors="replace",
                           env=dict(quiet, **extra))
        log.append("$ (in %s, %s) demo.py --dry-run --sound\n%s%s" % (tree, name, p.stdout, p.stderr))
        queues.append(dry_settings(p).get("HALO2_PORT_SOUND_QUEUE_MS") if p.returncode == 0 else "exit %d" % p.returncode)
    shutil.rmtree(tree)
    checks.append(("PASS" if queues == ["1000", "2000", "2000"] else "FAIL", "demo",
                   "demo.py --sound's dry run in a made-up tree: a queue of 1000 ms where its sound has the clock, "
                   "2000 ms with the clock's setting at 0 and where it has none (%s)" % ", ".join(map(str, queues))))
    return checks


def demo_sound_own_queue(log, demo, data, quiet):
    """a host output whose own default is measured for
    the whole game (the name whole_game_queue_ms in its host_output.c):
    demo.py then leaves the queue unset, for the Windows image too
    (no dry spell under Wine through the default)"""
    checks = []
    source = tree_sound()[0]
    named = re.search(r"\bwhole_game_queue_ms\b", source) is not None
    own = re.search(r"\bdefault_queue_ms\s*=\s*(\d+)", source)
    tree_default = (int(own.group(1)) if own else 0) if named else None
    checks.append(("PASS" if demo.output_default_queue(ROOT) == tree_default else "FAIL", "demo",
                   "demo.py reads whether the tree's host output has a default queue measured for the whole game: "
                   "%s" % ("%d ms" % tree_default if tree_default else "the name, no number" if named else
                           "no (demo.py sets the queue itself)")))
    whole = OUT / "demo-sound-whole-tree"
    shutil.rmtree(whole, ignore_errors=True)
    (whole / "port" / "sound").mkdir(parents=True)
    (whole / "port" / "sound" / "host_output.c").write_text(
        "enum { default_queue_ms = 250, least_queue_ms = 40, most_queue_ms = 10000 };\n"
        "enum { whole_game_queue_ms = default_queue_ms };\n")
    measured = demo.output_default_queue(whole)
    (whole / "port" / "sound" / "host_output.c").write_text(
        "enum { least_queue_ms = 40, most_queue_ms = 10000 };\nenum { whole_game_queue_ms = 200 };\n")
    unnumbered = demo.output_default_queue(whole)
    (whole / "port" / "sound" / "host_output.c").write_text(
        "enum { default_queue_ms = 200, least_queue_ms = 40, most_queue_ms = 10000 };\n"
        "/* not_whole_game_queue_ms */\n")
    lookalike = demo.output_default_queue(whole)
    absent = demo.output_default_queue(whole / "none")
    shutil.rmtree(whole)
    forty = (40, 10000)
    checks.append(("PASS" if measured == 250 and unnumbered == 0 and lookalike is None and absent is None and
                   demo.sound_settings("auto", None, {}, forty, True, 250) == {"HALO2_PORT_SOUND_OUTPUT": "auto"} and
                   demo.sound_settings("pulse", None, {}, forty, False, 0) == {"HALO2_PORT_SOUND_OUTPUT": "pulse"} and
                   demo.sound_settings("windows", None, {}, forty, True, 250) ==
                   {"HALO2_PORT_SOUND_OUTPUT": "windows"} and
                   demo.sound_settings("windows", None, {}, forty, False, 0) ==
                   {"HALO2_PORT_SOUND_OUTPUT": "windows"} and
                   demo_queue(demo, "windows", None, {}, forty, True, None) == "1000" and
                   demo_queue(demo, "windows", None, {}, forty, False, None) == "2000" and
                   demo_queue(demo, "auto", None, {"HALO2_PORT_SOUND_QUEUE_MS": "600"}, forty, True, 250) == "600" and
                   demo_queue(demo, "windows", None, {"HALO2_PORT_SOUND_QUEUE_MS": "700"}, forty, True, 250) == "700" and
                   demo_queue(demo, "auto", "300", {}, forty, True, 250) == "300" and
                   isinstance(demo_queue(demo, "auto", "20", {}, forty, True, 250), str) and
                   demo_queue(demo, "auto", None, {}, forty, True, None) == "1000" and
                   not hasattr(demo, "windows_image")
                   else "FAIL", "demo",
                   "with a host output whose default is measured for the whole game (whole_game_queue_ms, read "
                   "only as a whole name, its default_queue_ms read when given) demo.py leaves the queue unset, "
                   "for the windows output as for the others, with or without the clock; "
                   "the environment's queue and --sound-queue still rule and are still held to the limits; a tree "
                   "without the name keeps 1000 ms (2000 without the clock), the windows output too"))
    tree = OUT / "demo-sound-whole-run-tree"
    shutil.rmtree(tree, ignore_errors=True)
    (tree / "port" / "window").mkdir(parents=True)
    (tree / "port" / "sound").mkdir(parents=True)
    shutil.copy(WINDOW / "demo.py", tree / "port" / "window" / "demo.py")
    (tree / "port" / "sound" / "host_output.c").write_text(
        "enum { default_queue_ms = 200, least_queue_ms = 40, most_queue_ms = 10000 };\n"
        "enum { whole_game_queue_ms = default_queue_ms };\n")
    (tree / "port" / "sound" / "mixer.c").write_text('static const char *tick = "HALO2_PORT_SOUND_TICK_MS";\n')
    said = []
    for extra in ([], ["--", "--windows", "--windows-run", "900"], ["--sound-queue", "500"], ["windows"],
                  ["windows", "--", "--windows-run=900"]):
        p = subprocess.run([sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy",
                            "--sound"] + extra, cwd=tree, capture_output=True, text=True, errors="replace", env=quiet)
        log.append("$ (in %s) demo.py --dry-run --sound %s\n%s%s" % (tree, " ".join(extra), p.stdout, p.stderr))
        line = next((line for line in p.stdout.splitlines() if line.startswith("  the sound: ")), "")
        said.append((p.returncode, dry_settings(p).get("HALO2_PORT_SOUND_QUEUE_MS"), dry_settings(p).get("HALO2_PORT_SOUND_OUTPUT"),
                     line))
    shutil.rmtree(tree)
    own_line = "  the sound: on, through the host's %s output, with the output's own default queue (200 ms, " \
               "measured for the whole game)"
    checks.append(("PASS" if said[0][:3] == (0, None, "auto") and said[0][3] == own_line % "auto" and
                   said[1][:3] == (0, None, "auto") and said[1][3] == own_line % "auto" and
                   said[2][:3] == (0, "500", "auto") and said[2][3].endswith("with a queue of 500 ms") and
                   said[3][:3] == (0, None, "windows") and said[3][3] == own_line % "windows" and
                   said[4][:3] == (0, None, "windows") and said[4][3] == own_line % "windows" else "FAIL", "demo",
                   "demo.py --sound's dry run in a made-up tree whose output names whole_game_queue_ms: no queue set "
                   "and the output's 200 ms said, with the Windows image after -- too, and with --sound windows "
                   "alone and with --windows-run=900 after --; --sound-queue 500 kept (%s)"
                   % ", ".join(str(row[1]) for row in said)))
    return checks
