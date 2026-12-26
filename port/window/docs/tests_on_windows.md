# The window's tests with Wine

**With Wine** the Windows program runs on a desktop of Wine's own with no display driver, which
gives pixels back and shows nothing. Beside the modes above in their Windows form there are:

| Mode | What it checks |
| --- | --- |
| `wide` | the wide picture in the window, in a size of the player's and in full screen |
| `fullscreen-display`, `display-fail`, `display-none`, `cut` | [Full screen and the display's size](desktops.md#full-screen-and-the-displays-size): each reading made to fail, a size cut to nothing |
| `pc`, `pc-old`, `pc-refused`, `session-end`, `text-window-front` and its three others | [What a real Windows PC does](desktops.md#what-a-real-windows-pc-does), on today's Windows, one without the newer calls and one whose calls refuse; the program's text window in front |
| `held`, `held-pc`, `held-old`, `close-held`, `close-stuck` | [Held by its title bar](desktops.md#held-by-its-title-bar), in the system's real loops and in a PC's; its thread held for good: the game ends all the same |
| `windows-room` | the watch and the closes in a Windows program |

Most run twice, with the window's thread (`+own`), whose messages the test lets it handle at each
frame and read, and without. While a program starts, Wine cuts the pointer's room to nothing and
does not give it back, so the tests ask for the window's last call on the pointer. Two such runs in
one Wine prefix disturb each other, so give each a prefix of its own that needs no update. A mode
whose log shows such a moment is run again, three times at most. Nothing of Wine is ever stopped.

## A walk repeated by hand

A walk is repeated by hand with its program: `build/port/window/made_up_walk SEED STEPS v` prints each
step (`HALO2_PORT_WINDOW_THREAD` chooses the thread), and `made_up_library_walk SEED STEPS surface|renderer v`
the library's.
