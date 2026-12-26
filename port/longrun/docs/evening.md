# An evening, played by a program

Use `evening.py` to look for lost settings, missed presses and memory that stays in use after a game.
The `evening` plan changes settings, plays two split screen games with different players, maps and game
types, plays the campaign for 90 seconds, saves and quits, rests in the menu and resumes for 60 seconds.
It repeats the round while time remains.

From the repository's root, with your `maps` folder and `default.xbe` in `copy`, try the following.
Use a fresh folder for `OUT`. The first command replaces `pad.txt`.

    echo "100000 pad 2 release" > pad.txt; echo "100000 pad 3 release" >> pad.txt
    HALO2_PORT_DRIVE_D="$PWD/copy" HALO2_PORT_GRAPHICS=vulkan \
    HALO2_PORT_GAMEPAD_SCRIPT="$PWD/pad.txt" HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1 \
    python3 port/link.py --compiler clang --game-opt 2 --port-opt 3 --run 5700 --sample 1 \
        --sample-module "port/longrun/evening.py evening $PWD/pad.txt OUT 5000"

The two lines reserve ports 2 and 3 for the script. The runtime reads new presses as `evening.py`
appends them. Start with a fresh `pad.txt` for each run.

`--sample 1` calls `evening.py` once a second. The words after the file are the plan, the gamepad
script, the output folder and, for a timed plan, its length in seconds (default 5,400). Here the plan
starts no new round after 5,000 seconds. `--run 5700` gives it time to finish the last one.

| Plan | What it plays |
| --- | --- |
| `evening` | the session above |
| `plugs` | gamepads pulled out and put back in the menus, a lobby, a split screen game, the campaign and its pause screen; both at once; a second and a third one arriving in the middle |
| `late` | the game begun with the keyboard (the window's scripted keys), then a first gamepad put in at the main menu, then three more |
| `maps` | the campaign begun and left, then one short split screen game after another, each on the next map of the list: what each new map adds to the memory and keeps |
| `four`, `two` | split screen with four gamepads (or two), games of 6 minutes, each on the next map; half way through, one gamepad is out for 30 seconds in the middle of a game |
| `row4`, `row2` | ten games of a minute in a row on one map, with four gamepads or two, measured in the lobby after each: what a game keeps when it is over |
| `again` | the game started once more on the drives an evening left (both runs with the same `--port-root`, the evening with `--keep-run-files`, or `link.py` deletes what it saved; the evening's `OUT` in place of the seconds): the saved player, the settings and the campaign must be as they were left |

The player reads the screen from the game's memory. If the screen stays the same after a press, the
player counts the press as lost and tries again. Look in `OUT/events.tsv` for `FAULT`, `GAVE UP` and
the final `END`. A slow machine can take longer than a step allows.

For `again`, keep the first run's drives as described above. Check that `OUT/kept.tsv` exists, then
use `again $PWD/pad.txt OUT2 OUT` after `evening.py`. `OUT2` receives the new reports.

| File | What is in it |
| --- | --- |
| `events.tsv` | all it did and saw, with the word `FAULT` where the game did not do what it should: a setting forgotten, a stick not read, a dialog that stays, a campaign that goes on elsewhere |
| `stops.tsv` | the same places measured each time round (sounds playing, memory, files, threads, game ticks a second), so the first hour can be held against the last |
| `room.tsv` | the program's addresses every ten seconds: taken, the largest free piece, the machine's load |
| `holds.tsv` | what holds the addresses, by kind and size, every two minutes or every 30 seconds when the largest free piece is below 200 MB |
| pictures of the measured places | with `HALO2_PORT_FRAME_FILE` set. They show your copy of the game: look, then delete them |

`CONTINUED` in `events.tsv` gives the tick before leaving and the tick on return. The second can be
earlier. See [the campaign's rules for saving and resuming](campaign.md).

A scene is skipped with A, not with start: start opens the pause screen behind it. It can be skipped only
once the next level has been read, so the player waits for the scene to begin and presses again while it
goes on.

**Gamepads of the system's own.** `plugs` and `late` can use gamepads that the runtime's Linux code finds,
reads and loses, in place of the script. `pads.py` makes them from terminal pairs, and
`host/stand_in_pads.c`, loaded ahead of the C library, answers for them as a gamepad's driver does. Set
`HALO2_PORT_INPUT_DIR` to an empty folder and `LD_PRELOAD` to the full path of `stand_in_pads.so`.
To build it in the current folder, run

    python3 -c 'from port.longrun import pads; print(pads.build("."))'

Leave `HALO2_PORT_GAMEPAD_SCRIPT` unset and put `-` in place of `$PWD/pad.txt` after the plan name.
For `plugs` leave the window off so that the first gamepad gets port 1. For `late` enable the window
with `HALO2_PORT_WINDOW=1`, use `SDL_VIDEODRIVER=dummy` and give
[`HALO2_PORT_WINDOW_KEY_SCRIPT`](../../window/docs/scripts_and_counts.md#a-scripted-keyboard-and-mouse)
a script that reaches the main menu within 120 seconds.

A tap stays down until the game has read it or five seconds have passed. The game reads a gamepad once
a frame and can miss a shorter press on a busy machine.
Each answers only on the terminal it was made with. The system gives a closed terminal's number out again,
and a game that read another program's terminal would take a part of what is written there.

## Four players

The `four` plan moves both sticks and fires for each player. It checks the left stick readings and the
players' settings. Compare `ticks a second` and `largest free piece MB` in `stops.tsv` with the `two` plan.

On a busy machine the software Vulkan driver has four views to draw. The lobby can take longer too,
since the game copies the map into its cache a piece a frame. The player waits up to five minutes for
a split screen game to start and pass tick 90.
