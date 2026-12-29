# An evening, played by a program

Use `evening.py` to look for lost settings, missed presses and memory that stays in use after a game.
The `evening` plan changes settings, plays two split screen games with different players, maps and game
types, plays the campaign for 90 seconds, saves and quits, rests in the menu and resumes for 60 seconds.
It repeats the round while time remains.

It starts an existing program with no visible window. [The build and paths](trouble.md) are the same as for
`trouble.py`. Use the first command for Linux or the second for Windows under Wine.

    python3 port/longrun/evening.py --image build/port/TAG/image-run.elf --data FOLDER --xbe FILE
    python3 port/longrun/evening.py --image build/port/TAG/windows/image-ucrtbase.exe \
        --wine-prefix WINEFOLDER --data FOLDER --xbe FILE

`--only` takes other plans than `evening`. A plan begins no new round after `--seconds` (default 5,400), and the
round it is in may take up to 40 minutes more. Then the player closes the window. A fault gives the script status 1.

| Plan | What it plays |
| --- | --- |
| `evening` | the session above. Then the game is started once more on the same drives, as on the next day: the saved player, the settings and the campaign must be as they were left |
| `maps` | the campaign begun and left, then one short split screen game after another, each on the next map of the list: what each new map adds to the memory and keeps |
| `four`, `two` | split screen with four gamepads (or two), games of 6 minutes, each on the next map; half way through, one gamepad is out for 30 seconds in the middle of a game |
| `row4`, `row2` | ten games of about two minutes in a row on one map, with four gamepads or two, measured in the lobby after each: what a game keeps when it is over |

The player reads the screen from the game's memory. If the screen stays the same after a press, the
player counts the press as lost and tries again. Look in `events.tsv` for `FAULT` and
the final `END`. A part of the evening that cannot go on is a fault too, and the next part follows. A slow
machine can take longer than a step allows.

Each start gets a folder in `--out` (`build/port/longrun/starts` by default) with what the program wrote and these files.

| File | What is in it |
| --- | --- |
| `events.tsv` | all it did and saw, with the word `FAULT` where the game did not do what it should: a setting forgotten, a stick not read, a dialog that stays. Lines with `RULES` hold the campaign against [the game's own rules](campaign.md): where it was left, and where it went on |
| `stops.tsv` | the same places measured each time round (sounds playing, memory, files, threads, game ticks a second), so the first hour can be held against the last |
| `room.tsv` | the program's addresses every ten seconds: taken, the largest free piece, the machine's load |
| `holds.tsv` | what holds the addresses, by kind and size, every two minutes or every 30 seconds when the largest free piece is below 200 MB |
| `pictures/` | with `--pictures`, the measured places. They show your copy of the game: look, then delete them |

A scene is skipped with A; start does nothing while it plays. It can be skipped only once the next level
has been read, so the player waits for the scene to begin and presses again while it goes on.

## Four players

The `four` plan moves both sticks and fires for each player. It checks the left stick readings and the
settings of the three players who joined the first. Compare `ticks a second` and `largest free piece MB` in
`stops.tsv` with the `two` plan.

On a busy machine the software Vulkan driver has four views to draw. The lobby can take longer too,
since the game copies the map into its cache a piece a frame. The player waits up to five minutes for
a split screen game to start and pass tick 90.
