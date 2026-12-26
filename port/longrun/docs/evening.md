# An evening, played by a program

`evening.py` plays the whole game in one session as a person does. It changes settings and saves them,
plays two split screen games with a change of players, map and game type between them, begins the
campaign, leaves it half way, rests in the menu, goes on where it left off, and starts again until its
time is over. It runs inside `port/link.py`'s run, which calls it once a second:

    echo "100000 pad 2 release" > pad.txt; echo "100000 pad 3 release" >> pad.txt
    HALO2_PORT_GAMEPAD_SCRIPT=$PWD/pad.txt HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1 \
    python3 port/link.py --compiler clang --game-opt 2 --port-opt 3 --run 5700 --sample 1 \
        --sample-module "port/longrun/evening.py evening $PWD/pad.txt OUT 5000"

The two lines in the script's file keep the second and third gamepad's ports for the program; the
window's keyboard would take one of them otherwise. The word after `evening.py` is the plan:

| Plan | What it plays |
| --- | --- |
| `evening` | the session above |
| `plugs` | gamepads pulled out and put back in the menus, a lobby, a split screen game, the campaign and its pause screen; both at once; a second and a third one arriving in the middle |
| `late` | the game begun with the keyboard (the window's scripted keys), then a first gamepad put in at the main menu, then three more |
| `maps` | the campaign begun and left, then one short split screen game after another, each on the next map of the list: what each new map adds to the memory and keeps |
| `four`, `two` | split screen with four gamepads (or two), games of 6 minutes, each on the next map; half way through, one gamepad is out for 30 seconds in the middle of a game |
| `row4`, `row2` | ten games of a minute in a row on one map, with four gamepads or two, measured in the lobby after each: what a game keeps when it is over |
| `again` | the game started once more on the drives an evening left (both runs with the same `--port-root`, the evening with `--keep-run-files`, or `link.py` deletes what it saved; the evening's `OUT` in place of the seconds): the saved player, the settings and the campaign must be as they were left |

It waits for the screen each press is meant for, read from the running game, so a slow machine only makes
it slower. A press with no answer is made again and counted as lost. What it leaves in `OUT`:

| File | What is in it |
| --- | --- |
| `events.tsv` | all it did and saw, with the word `FAULT` where the game did not do what it should: a setting forgotten, a stick not read, a dialog that stays, a campaign that goes on elsewhere |
| `stops.tsv` | the same places measured each time round (sounds playing, memory, files, threads, game ticks a second), so the first hour can be held against the last |
| `room.tsv` | the program's addresses every ten seconds: taken, the largest free piece, the machine's load |
| `holds.tsv` | what holds them, by kind and size, every two minutes |
| pictures of the measured places | with `HALO2_PORT_FRAME_FILE` set. They show your copy of the game: look, then delete them |

Where a campaign goes on is the game's own rule, and it can look like lost progress. Leaving goes back to
the last save first and keeps that; only when the level has saved nothing yet does it keep the very place.
Going on makes a save of its own. So the first time a new campaign is left it goes on where it was left,
and after that where it last went on, until the level's next checkpoint. `events.tsv` has both game times
(`CONTINUED`).

A scene is skipped with A, not with start: start opens the pause screen behind it. It can be skipped only
once the next level has been read, so the player waits for the scene to begin and presses again while it
goes on.

**Gamepads of the system's own.** `plugs` and `late` can use gamepads that the runtime's Linux code finds,
reads and loses, in place of the script. `pads.py` makes them from terminal pairs, and
`host/stand_in_pads.c`, loaded ahead of the C library, answers for them as a gamepad's driver does. Set
`HALO2_PORT_INPUT_DIR` to an empty folder, `LD_PRELOAD` to the library `pads.build(FOLDER)` makes, and no
gamepad script. `plugs` wants its first gamepad to be player one, so give it no window: the window opens
before the game asks for its gamepads, and its keyboard then has the first port, whatever is plugged in.
These gamepads hold a button until the game has read it: it reads a gamepad once a frame, and the
runtime forgets a press that began and ended in a frame of more than a second.
Each answers only on the terminal it was made with. The system gives a closed terminal's number out again,
and a game that read another program's terminal would take a part of what is written there.

## Four players

The plan `four` plays such games, with every gamepad walking, looking about and shooting. With the software Vulkan
driver, which draws four views on the processors, a game goes at half its pace or less on a busy machine, and under Wine
the largest free piece of addresses falls to some 380 MB. Each stick was read where it was put, and no player's settings
changed. With a graphics card nothing has been measured.

On a busy machine the lobby waits longer as well, since the game copies the map into its cache a piece a frame: ten
seconds from the press to the game with 38 frames a second, the countdown included, and more than four minutes with two
or three.
