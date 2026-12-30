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

Without `--only` the script plays `evening`. To try another plan, add `--only four`, for example.
Each plan plays at least one round. After `--seconds` (default 5,400) it begins no further round.
It has up to 40 minutes more to finish and close the window. The second start of `evening` has
40 minutes of its own. A fault gives the script status 1.

| Plan | What it plays |
| --- | --- |
| `evening` | the session above. Then the game is started once more on the same drives, as on the next day: the saved player, the settings and the campaign must be as they were left |
| `maps` | the campaign begun and left, then one short split screen game after another, each on the next map of the list: what each new map adds to the memory and keeps |
| `four`, `two` | split screen with four gamepads (or two), about 6 minutes on each map in turn. Once past halfway through the session, the player checks between walks for over 90 seconds left in the game. It then unplugs a pad, waits for the dialog and leaves the pad out for another 30 seconds |
| `row4`, `row2` | up to ten games on one map, with four gamepads or two. Each aims for a minute of play, checked after each 50-second walk. The player measures memory back in the lobby after each game |
| `level4`, `level2` | the campaign begun and left; then a campaign level with four gamepads (or two) on one screen for six minutes, one unplugged as above in the middle, quit from the pause screen, which leads to the title; then the first player's own campaign, which must go on where it was left. The game lets two play a level; `level4` starts it with [the setting for four](../../docs/settings.md) |

The player reads the screen from the game's memory. If a press meant to bring up another screen
times out with the display unchanged, the player records `LOST` and tries again. Look in `events.tsv`
for `FAULT` and the final `END`. If the player gives up on part of the evening, it records a fault
and tries the next part. A slow machine can take longer than a step allows.

Each start gets a folder in `--out` (`build/port/longrun/starts` by default) with what the program wrote and these files.

| File | What is in it |
| --- | --- |
| `events.tsv` | all it did and saw, with the word `FAULT` where the game did not do what it should: a setting forgotten, a stick not read, a dialog that stays. Lines with `RULES` hold the campaign against [the game's own rules](campaign.md): where it was left, and where it went on |
| `stops.tsv` | the same places measured each time round (sounds playing, memory, files, threads, game ticks a second), so the first hour can be held against the last |
| `room.tsv` | the program's addresses every ten seconds: taken, the largest free piece, the machine's load |
| `holds.tsv` | what holds the addresses, by kind and size, every two minutes or every 30 seconds when the largest free piece is below 200 MB |
| `pictures/` | with `--pictures`, the measured places. They show your copy of the game: look, then delete them |

The player looks every six seconds and presses A whenever it sees a scene. Start does nothing there,
and A can skip the scene only once the next level has been read.

## Four players

The `four` and `level4` plans move both sticks and fire for each player. They check the left stick readings
and the settings of the three players who joined the first. In `stops.tsv` compare `ticks a second`
and `largest free piece MB` for `four` against `two`, and for `level4` against `level2`.
[What holds the addresses](addresses.md) explains why the size of the largest free piece matters.

On a busy machine the software Vulkan driver has four views to draw. The lobby can take longer too,
since the game copies the map into its cache a piece a frame. The player waits up to five minutes for
a split screen game to start and pass tick 90.
