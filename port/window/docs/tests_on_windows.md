# The window's tests with Wine

On Linux, [prepare a Wine prefix](../../link/docs/running.md#running-under-wine).
From the checkout's root run `python3 port/window/test.py --wine`. Check
`build/port/window/summary.txt` for `0 failing` and make sure the Windows tests were
not skipped.

The Windows tests that open a window use a Wine desktop that gives pixels back and shows
nothing. Alongside the [shared modes](../README.md#tests) there are these Windows checks.

| Mode | What it checks |
| --- | --- |
| `wide` | the wide picture in the window, in a size of the player's and in full screen |
| `stretch` | the picture stretched over a wider and a taller window |
| `fullscreen-display`, `display-fail`, `display-none`, `cut` | [Full screen and the display's size](desktops.md#full-screen-and-the-displays-size): each reading made to fail, a size cut to nothing |
| `pc`, `pc-old`, `pc-refused`, `session-end`, `text-window-front` and its three others | [What a real Windows PC does](desktops.md#what-a-real-windows-pc-does), on today's Windows, one without the newer calls and one whose calls refuse; the program's text window in front |
| `held`, `held-pc`, `held-old`, `close-held`, `close-held-old`, `close-stuck` | [Held by its title bar](desktops.md#held-by-its-title-bar), in the system's real loops and in a PC's; its thread held for good: the game ends all the same |
| `windows-room` | the watch and the closes in a Windows program |

Most run twice, with the window's thread (`+own`), whose messages the test lets it handle at each
frame and read, and without. While a program starts, Wine cuts the pointer's room to nothing and
does not give it back, so the tests ask for the window's last call on the pointer. Two such runs in
one Wine prefix disturb each other, so give concurrent runs separate prefixes. If a check
fails and the same run logged `MOMENT display` because the display reported no size, the
test retries that mode. It makes at most three attempts in all. It never stops Wine.

## A walk repeated by hand

These walks use stand-ins for Windows and SDL. Build them from the checkout's root, then
repeat a walk with the seed, step count and thread or drawing method of the failed run.

    python3 port/window/test.py --only made-up-walk,made-up-library-walk
    HALO2_PORT_WINDOW_THREAD=1 build/port/window/made_up_walk 1 1500 v
    build/port/window/made_up_library_walk 1 1500 surface v

The word `wine` before `v` walks as under Wine, on a desktop that makes the window's frame late.
Use `0` to try the Windows calls without the window's own thread, or `renderer` to try
SDL's renderer. `v` prints each step. A successful walk ends with `no rule broken`
and `done 0`.
