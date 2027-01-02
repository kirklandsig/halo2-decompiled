"""Try room settings and shutdown orders with the window's own clock and quit request.

This test needs x86_64 because PORT_STORE on ARM64 can truncate the
address of the simulated game's options.

    python3 -B port/window/window_room_order_test.py
"""
from collections import deque
from pathlib import Path
import os
import subprocess
import tempfile


# Enable the address check after startup even in this 64-bit test. A refused
# allocation needs no actual shortage. No save result ever reaches the window.
GAME = r"""
#include "window_room.c"
static int notes, closes;
void port_window_note(const char *text) { notes++; }
void port_window_end(void) { closes++; }
void port_window_player_end(void) {}

int main(int argc, char **argv)
{
    static unsigned char options[512];
    double now = 0;
    port_room_options = PORT_STORE(options);
    options[PORT_ROOM_STATE] = PORT_ROOM_CAMPAIGN;
    port_room_start();
    if (argc == 1)
    {
        printf("%u %u %d", port_room.fits, port_room.held, notes);
        return 0;
    }
    port_room.off = 0;
    for (int i = 1; i < argc; ++i)
    {
        if (!strcmp(argv[i], "refuse"))
            port_window_room_refused();
        if (!strcmp(argv[i], "menu"))
            options[PORT_ROOM_STATE] = 3;
        int frames = !strcmp(argv[i], "wait") ? 6 : 1;
        while (frames--)
            port_window_room_step(++now);
    }
    printf("%d %d %d %.0f %.0f", port_room_state(), port_room_requests[PORT_ROOM_QUIT], closes,
        port_room.campaign ? now - port_room.since : 0, port_room.menu_since ? now - port_room.menu_since : -1);
}
"""


def search(game):
    """Try every distinct wait, mode and request through four actions."""
    pending = deque([()])
    seen = set()
    while pending:
        path = pending.popleft()
        for action in ("refuse", "menu", "wait"):
            steps = (*path, action)
            result = subprocess.run([game, *steps], env={}, capture_output=True, text=True, check=True)
            state = tuple(map(int, result.stdout.split()))
            mode, quit_requested, closes, _, menus = state
            closing = "refuse" in steps and mode == 3 and (not quit_requested or menus >= 6)
            if (closes != closing or "saved your campaign" in result.stderr or
                    (quit_requested and closes and "asked" not in result.stderr)):
                raise SystemExit(f"{steps} broke the shutdown rule, {state} {result.stderr}")
            if state not in seen and not closes and len(steps) < 4:
                pending.append(steps)
            seen.add(state)
    print(f"PASS {len(seen)} shutdown states")


def main():
    """Compile with the host compiler and check the two sizes independently."""
    Path("build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir="build") as name:
        game = Path(name) / "room"
        subprocess.run(["clang", "-Wno-ignored-attributes", "-Iport/window", "-x", "c", "-", "-o", game],
                       input=GAME, text=True, check=True)
        errors = []
        for setting, wanted in ((",48", "48 48 1"), ("48,", "48 48 1"), ("0", "0 48 0"), ("16,0", "16 0 0")):
            actual = subprocess.check_output([game], env=dict(os.environ, HALO2_PORT_WINDOW_ROOM=setting), text=True)
            if actual != wanted:
                errors.append((setting, actual))
        if errors:
            print("Wrong room settings", errors)
        search(game)
        if errors:
            raise SystemExit(1)


if __name__ == "__main__":
    main()
