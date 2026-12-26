# The films in front of the menus

The game shows a film before its title and over a menu nobody touches. A runner that presses by the clock loses its
presses to it.

## Films, for other runners

The game opens a film before its title screen and takes no other press while it plays, so a runner
that presses by the clock loses its first presses to it. `films.py` ends it for any runner: put
port/menus on Python's path, import `films`, and give it the running program's memory
(`/proc/PID/mem`, opened with `buffering=0`), the place of `films.FILM` by the program's own symbols,
and a function that makes one short press of `films.BUTTON` on the first gamepad. Its first lines say
how. A button ends a film only where the game allows it (`bink_playback_poll_frame_and_skip`).

## The opening film

On the console the opening film has nothing under it: it ends, by itself or by a button, the picture stays black for
three seconds, and then the menu fades in with its music. The game does this only when its copy of the menu's map is not
there as it starts ([the copies of the maps](../../runtime/docs/files.md#the-copies-of-the-maps)). `opening.py` holds a
program to that order, at a first start and at a later one on the same folder:

    python3 port/menus/opening.py --image build/port/TAG/image-run.elf --root build/menus/opening-root
    python3 port/menus/opening.py --image .../image-msvcrt.exe --windows --root ... --press 8

It reads the game's memory from outside: whether a film is shown, whether the menu's map runs, its
title screen, whether its music was asked for, and the menu's own time, by which the game keeps the
picture black and fades it in. It keeps the game off the network, and neither listens to the sound nor
looks at the picture. `--press` ends the film at that second; one before the menu's map is copied does
nothing, as on the console. With `HALO2_PORT_KEEP_COPIES=1` in the environment it shows what a start
with a kept copy does. Where the Windows program finds a place in memory taken and starts itself again
(port/runtime/places_windows.c), the reading goes on in the second process and says so.

The exit status is 0 when every start had that order, 1 when one had not, and 2 when one could not be
judged: the films' decoder (on Windows two files beside the program,
[port/library/README.md](../../library/README.md)), the data's films (`bink`, beside `maps`) or the
program's map file is missing, and the words say which. A start with no film is timed all the same:
the game counts to 100 % on its loading screen while it copies the menu's map, and the three seconds
of black follow.

## The film over an idle menu

75 seconds after the last press, or after the last film, the game opens another over its title or its
main menu, and over no other screen (`attract_movie_due`); none while it still copies maps. The music
stops before it and comes back after it. Any of ten buttons ends it, and the screen behind it does not
take that press (`window_manager_dispatch_controller_event`). The seconds are the menus' own, which run
slower than the clock's on a machine too slow for them. `idle-film` holds the game to all of this.
