# The window's tests with Wine

On Linux, install the [build tools for Linux and Windows](../../docs/building.md#the-tools)
and [prepare a Wine prefix](../../link/docs/running.md#running-under-wine).
In the same terminal, from the checkout's root, run `python3 port/window/test.py --wine`.
In `build/port/window/summary.txt` look for `0 failing` on the `all` line and check
that `the Windows backend under Wine` is not listed after `skipped`.

The Windows tests that open a window use a Wine desktop that gives pixels back and shows
nothing. Alongside the [shared modes](../README.md#tests) there are these Windows checks.

| Mode | What it checks |
| --- | --- |
| `wide` | the wide picture in the window, in a size of the player's and in full screen |
| `stretch` | the picture stretched over a wider and a taller window |
| `fullscreen-display`, `display-fail`, `display-none`, `cut` | [Full screen and the display's size](desktops.md#full-screen-and-the-displays-size): each reading made to fail, a size cut to nothing |
| `pc`, `pc-old`, `pc-refused`, `session-end`, `text-window-front`, `text-window-owner`, `text-window-key`, `text-window-late` | [What a real Windows PC does](desktops.md#what-a-real-windows-pc-does), on today's Windows, one without the newer calls and one whose calls refuse; the program's text window in front |
| `held`, `held-pc`, `held-old`, `close-held`, `close-held-old`, `close-stuck` | [Held by its title bar](desktops.md#held-by-its-title-bar), in the system's real loops and in a PC's; its thread held for good: the game ends all the same |
| `windows-room`, `windows-map` | the address space check and closes, and the key map, in Windows programs |

Most modes run twice. In the first run the game's thread handles messages. In the
second (`+own`), once it finds the window, the test waits for the window's own thread
before and after showing a test frame and before reading the gamepad.

Programs in one Wine prefix share display information. The test makes a prefix of
its own in `build/port/window/wine/prefix`. Two copies of the test in the same
checkout would use the same folder.

While another program starts, Wine can briefly report a display of no size.
The area in which the pointer can move may stay empty even after the window
releases it. The close test therefore checks the last call to release the pointer too.
Either a missing display size or an empty pointer area at exit can give a
`MOMENT display` line. If a check fails and the main program logged that line,
the test retries the mode, up to three attempts in all. It never stops Wine.

## A walk repeated by hand

These walks use stand-ins for Windows and SDL. Build them from the checkout's root, then
repeat a walk with the seed, step count and thread or drawing method of the failed run.

    python3 port/window/test.py --only made-up-walk,made-up-library-walk
    HALO2_PORT_WINDOW_THREAD=1 build/port/window/made_up_walk 1 1500 v
    build/port/window/made_up_library_walk 1 1500 surface v

For `made_up_walk`, set `HALO2_PORT_WINDOW_THREAD=0` to run without the window's
own thread. Add `wine` before `v` to imitate Wine on a desktop that adds the window's
border late. For `made_up_library_walk`, replace `surface` with `renderer` to try
SDL's renderer. In either command `v` prints each step. A successful walk ends with
`no rule broken` and `done 0`.
