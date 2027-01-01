# The films in front of the menus

A film can take a press meant for a menu. Here is how to wait for a film in a gamepad runner
and how to check when the game shows one.

## Films, for other runners

Put `port/menus` on Python's path and import `films`. At startup call

    seconds, intervals = films.pass_films(mem, address, tap, there)

Open `/proc/PID/mem` in binary mode with `buffering=0` for `mem`. Look up `films.FILM`
(`g_movie_player_state`) in the running program's symbols for `address`. `tap()` makes one short
press of `films.BUTTON` on the first gamepad. `there()` returns true when the title screen is up.

The call tries to skip each film as soon as the game allows it. It waits for the title with no
film playing. Both the time to the title and each film's `[start, end]` are in seconds from the
call. After 300 seconds it returns `None` for the time to the title. A film still playing then
has `None` for its end. To watch for films throughout a run, see the example in
[films.py](../films.py).

## The opening film

The opening film ends and the menu's music starts. The picture stays black for three seconds, then
the menu fades in. The menu's map must wait for the film only when the game has to copy it. By
default the port makes the game copy it at every start
([the copies of the maps](../../runtime/docs/files.md#the-copies-of-the-maps)).

`opening.py` checks that order on two starts using the same folder. Put the films in `bink`
beside `maps`. Check that you have [the decoder](../../library/docs/movies.md). For Windows put
[the decoder's two files](../../library/docs/movies.md#the-windows-decoder) and the same build's
`image-msvcrt.map` beside `image-msvcrt.exe`.

From the repository's root use the first command for Linux or the second for Windows under Wine.
Replace `TAG` with the [build name](../../docs/building.md#what-each-command-makes) you gave
`port/link.py` with `--tag`. Set `HALO2_PORT_DRIVE_D` to the folder containing `maps` and `bink`.

    python3 port/menus/opening.py --image build/port/TAG/image-run.elf --root build/menus/opening-root
    python3 port/menus/opening.py --image build/port/TAG/windows/image-msvcrt.exe --windows --root build/menus/opening-root --press 8

It reads the game's memory from outside: whether a film is shown, whether the menu's map runs, its
title screen, whether its music was asked for, and the menu's own time, by which the game keeps the
picture black and fades it in. It keeps the game off the network unless a `PORT_ONLINE_` variable is set.
It neither listens to the sound nor looks at the picture. `--press 8` tries to end the film at 8 s. A
press released before the copy finishes does nothing. With `HALO2_PORT_KEEP_COPIES=1` a later start can use
the kept copy. The menu's map then runs behind the film, so the black and the fade can be over before the
film is. The title and its music still wait for the film's end.

If the Windows program finds a place in memory taken and starts itself again
(port/runtime/places_windows.c), the reading goes on in the second process and says so.

The exit status is 0 when every start had that order. It is 1 for a wrong order or a missing
film with no known cause. Otherwise it is 2 if a start could not be checked, for instance when no
film played and the game said why. Read the message to see which.

## The film over an idle menu

After 75 seconds without input the game can show a film over the title or the main menu.
The wait starts again after a film. The screen must have the focus, with no party active and
no map being copied (`attract_movie_due`). The wait goes by the menus' clock, which can run slow.

A, B, X, Y, black, white, either trigger, Start or Back ends the film. The screen behind it does not take that press
(`window_manager_dispatch_controller_event`). `idle-film` lets the title's film finish, ends two
on the main menu with start and A, and checks that none opens over the settings. It checks that the game
withdraws and renews its request for music and that the screen and its focus stay as they were.

To try it on Linux, replace `FOLDER` with the folder containing `maps` and `bink`.

    python3 port/menus/run.py idle-film --data FOLDER --ready 90

Look for `as the script is written: yes` in `build/menus/idle-film.txt`.
For Windows see [how to give the runner the decoder](paths.md#on-the-windows-program).
