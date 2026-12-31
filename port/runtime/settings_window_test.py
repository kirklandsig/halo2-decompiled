#!/usr/bin/env python3
"""port/runtime/settings_window_test.py: halo2-settings.exe (settings_window.py)
under Wine, with a made-up player at its controls.

    python3 port/runtime/settings_window_test.py

builds the program for each Windows C library, and beside it
windows/settings_window_test.c, the player, and the PC check's made-up graphics
cards. Wine gets a folder of the test's own and
no display: nothing shows on the desktop, and no display is needed.

It needs what settings_window.py needs, and Wine with a ready Wine folder.
Output: build/port/settings-window/. Exit status 0 when every check passes,
1 when not.
"""

import os
import pathlib
import shutil
import subprocess
import sys

sys.dont_write_bytecode = True
sys.path[:0] = [str(pathlib.Path(__file__).resolve().parent), str(pathlib.Path(__file__).resolve().parents[1])]
import pc_check_test
import settings_window
import test_settings
import test_wine_folder
from test_tools import windows_path

LIMIT_SECONDS = 600
# no driver for a display: windows are made and get their messages all the same
NO_DISPLAY = '\n[Software\\\\Wine\\\\Drivers]\n"Graphics"="null"\n'

UPDATE = b"""@echo off
if defined HALO2_PORT_TEST_STARTED goto test
echo This is the settings window test's stand-in for update.cmd. It does nothing.
pause
exit /b 0
:test
>"%HALO2_PORT_TEST_STARTED%" echo updated
""".replace(b"\n", b"\r\n")


def run(wine, env, program, *arguments):
    """Run under Wine, print stdout except lines starting with PASS and return whether the exit status was 0."""
    p = subprocess.run([wine, str(program), *arguments], env=env, cwd=str(program.parent), stdin=subprocess.DEVNULL,
                       capture_output=True, text=True, errors="replace", timeout=LIMIT_SECONDS)
    print("\n".join(line for line in p.stdout.splitlines() if not line.startswith("PASS")))
    return p.returncode == 0


def main():
    test_settings.own(settings_window.OUT / "root")
    wine, good = os.environ.get("WINE", "wine"), True
    prefix = test_wine_folder.own_prefix(test_wine_folder.callers_prefix(), settings_window.OUT / "wine")
    with open(prefix / "user.reg", "a") as registry:
        registry.write(NO_DISPLAY)
    env = {name: value for name, value in os.environ.items() if name not in ("DISPLAY", "WAYLAND_DISPLAY")}
    # the test's graphics cards: its own loader, beside the program, and never Wine's
    env.update(WINEPREFIX=str(prefix), WINEDEBUG="-all", WINEDLLOVERRIDES="vulkan-1=n")
    with test_wine_folder.kept_up(wine, env):
        for library in settings_window.pc_check.LIBRARIES:
            print("%s:" % library, flush=True)
            builder = settings_window.Builder(library, settings_window.OUT / library, build_name="test build 12")
            program = builder.program()
            good &= pc_check_test.has_details(program, "test build 12", settings_window.PURPOSE)
            # the player starts with a text window, as the port's other tests do
            player = builder.link_with_runtime("settings_window_test.exe",
                                               [builder.compile("port/runtime/windows/settings_window_test.c")])
            card = builder.compile(pc_check_test.STAND_INS, pc_check_test.FLAGS + ["-DPORT_PC_CHECK_STAND_IN"], "stand_in_card")
            builder.stand_in("vulkan-1.dll", pc_check_test.CARD_EXPORTS, [card])
            # The test doubles as the game. Both it and the update script record their start in the test's file.
            # The game also records the mouse speed it inherits and whether it starts in the settings program's folder.
            # Neither writes a file when the player tries the buttons without the test running.
            shutil.copyfile(player, builder.out / "halo2-port.exe")
            (builder.out / "update.cmd").write_bytes(UPDATE)
            good &= run(wine, env, player, windows_path(program), windows_path(builder.out / "settings \u00e9.txt"))
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
