# port/longrun: what a long session wears out

A player leaves the game on for an evening and a menu on for days. This
folder holds the list of the port's counters that come round (how long each
takes, and what happens then) and a test that starts the graphics device's
counters just below their edge, so that days pass in a second.

    python3 port/longrun/test.py            # one to three minutes
    python3 port/longrun/test.py --list     # the counters it starts late

The test copies `port/` to `build/port/longrun/`, gives each counter there a
start value from the environment, and compares the device's own test
programs with a run from zero. It needs no game data and no window. The
port's own files are only read.

An edge whose mend is not in the port's sources yet is printed as "waits for
its mend" and does not fail the test. Once the mend is in, the same result
fails it.

## The rule

A counter of 32 bits may come round when everything that compares two of its
values takes their difference: `(long)(a - b) >= 0`, never `a >= b`. A table
indexed by a counter needs a size that is a power of two. Picking the oldest
of a table by the smallest number is a comparison as well.

## Counters that break something

Rates: a level gives about 570 draws a frame, and a level is shown at 30
frames a second at most. "Days" are of play without a break.

| counter | where | comes round after | what the player then sees |
| --- | --- | --- | --- |
| pixel stage draws | the Vulkan backend | about 3 days in a level | the game gets slow and stays so: 10 frames a second instead of 25 in a campaign level, 19 instead of 28 on a split screen map (below) |
| queued draws | the software path | 3 days at 30 frames a second, 11 at 8 | the game can stop for good, every thread asleep: it did in 17 of 24 runs of the test, whose draws keep the queue full. Two crossings in the whole game, one in the menus and one in a level, played on |
| vertical blanks | the device's frame pace | 828 days | the game can stop for good when a frame is late just there (4 of 16 runs of the test) |
| submissions | the Vulkan backend | about 550 days | one visibility test may be read too early (a light's glow wrong for a frame) |
| image uses | the Vulkan backend | about 1.5 days in a level | with all 24 images in use, a draw may lose its own image to its depth buffer; the software path then draws it: slower for a moment, the picture right (read in the code; no difference in one run across the edge) |
| memory epochs | the memory's change marks | 35 days at least | nothing found in one run across the edge |

The first of them, measured: textures last used before the edge look newer
than all others and keep their places in a table that is always full, so the
textures in use push each other out and are made anew. Two runs of 18
minutes over the same levels, half the frames drawn, on the software Vulkan
driver, two other copies of the game running beside each:

| after the edge | campaign level | split screen map |
| --- | --- | --- |
| frames a second, visit by visit | 6.0 to 15.9, mean 10.3 | 5.8 to 30.1, mean 18.5 |
| the same with the mend | 22.7 to 26.9, mean 25.1 | 27.0 to 30.2, mean 28.3 |
| textures made anew a frame | 23.25 | 5.02 |
| the same with the mend | 0.08 | 0.02 |

It had not got better 17 minutes after the edge.

One fault needs no counter to come round. When the program is stopped, or a
Windows PC sleeps, the vertical blanks missed meanwhile come all at once
after it: 1,291 within 11 ms after a stop of 22 seconds. In the game a
sleep of 8 hours, simulated, gave 110 game ticks a second for the next six
seconds instead of 30.

## Counters that are safe

| counter | edge | why |
| --- | --- | --- |
| the game's milliseconds | 49.7 days | the console's own edge; the port only takes differences |
| the performance counter, file times, the sound device's frames, voice phases, gamepad times | centuries | 64 bits |
| the reverberation's frame count | 24.9 hours | used through power-of-two masks alone (the sound test gives the same bytes from just below the edge) |
| the online code's milliseconds | 49.7 days | differences alone (the online test passes from just below the edge) |
| frames handed over | 4.5 years | differences alone |
| the draw streams' stamps | 2^32 draws | the table is cleared when the stamp comes round |
| the window's status microseconds | 71 minutes | unsigned differences of a short time |
| the sound file's length | 6.2 hours at two speakers | the file is closed whole at 4 GB and the sound goes on as silence; only when a file is asked for |
| handles, address regions, video blocks | 4,096, 1,024 and 4,096 at a time | given back when closed |

## Tables that only grow

The Vulkan backend keeps every pixel shape (2,048) and every pipeline
(4,096) it has made until the game ends; a draw that needs one more is drawn
by the software path. Twenty loads over the menus, two campaign levels and a
split screen game made 226 shapes and 233 pipelines, nearly all of them the
first time each map was seen.

What a pipeline costs is the driver's business. The software Vulkan driver
keeps 5.4 MB of the program's own memory for each (the heap in use and the
pipelines rose together, correlation 0.9998, over 100 looks at one run), so
there the addresses of a 32-bit program run out long before the table is
full: after about 15 loads over three maps the Windows program had 929 MB of
them left (its pipelines were not counted). With the room cut to 40 MB, the
game closed at the next load with a fault inside that driver.

A person's evening gets there. Every map seen for the first time takes about
100 MB more of the addresses with that driver, a map seen before takes
little. On Linux 90 minutes over eight split screen maps and the campaign's
beginning left 94 MB in one piece. The Windows program under Wine, where Wine
holds some 700 MB itself, ended after 35 minutes with 18 MB left, and once
more after 15 minutes of the plan `maps` (below), each time with a fault on
one of the driver's own threads and no word to the player. With the port's
software drawing the same evening stays at about 1.2 GB. A graphics card's
own driver was not measured.

`HALO2_PORT_RASTER_FLIGHT` must be a power of two for the software queue to
come round safely (its default is).

## An evening, played by a program

`evening.py` plays the whole game in one session as a person does: it
changes settings and saves them, plays two split screen games with a change
of players, map and game type between them, begins the campaign, leaves it
half way, rests in the menu, goes on where it left off, and starts again
until its time is over. It needs your own copy of the game's data and runs
inside `port/link.py`'s run, which calls it once a second:

    echo "100000 pad 2 release" > pad.txt; echo "100000 pad 3 release" >> pad.txt
    HALO2_PORT_GAMEPAD_SCRIPT=$PWD/pad.txt HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1 \
    python3 port/link.py --compiler clang --game-opt 2 --port-opt 3 --run 5700 --sample 1 \
        --sample-module "port/longrun/evening.py evening $PWD/pad.txt OUT 5000"

It waits for the screen each press is meant for, read from the running
game, so a slow machine only makes it slower. A press with no answer is made
again and counted as lost. `events.tsv` has all it did and saw, with the
word `FAULT` where the game did not do what it should: a setting forgotten,
a stick not read, a dialog that stays, a campaign that goes on elsewhere.
`stops.tsv` measures the same places each time round (sounds playing,
memory, files, threads, game ticks a second), so the first hour can be held
against the last. With `HALO2_PORT_FRAME_FILE` set it also keeps pictures
of those places. They show your copy of the game: look, then delete them.
`room.tsv` has the program's addresses every ten seconds (taken, the largest
free piece, the machine's load) and `holds.tsv` what holds them, by kind and
size, every two minutes ("What holds the addresses").

Where a campaign goes on is the game's own rule, and it can look like lost
progress. Leaving goes back to the last save first and keeps that; only when
the level has saved nothing yet does it keep the very place. Going on makes
a save of its own. So the first time a new campaign is left it goes on where
it was left, and after that where it last went on, until the level's next
checkpoint. `events.tsv` has both game times (`CONTINUED`).

The two lines in the script's file keep the second and third gamepad's
ports for the program. The window's keyboard would take one of them
otherwise.

| plan | what it plays |
| --- | --- |
| `evening` | the session above |
| `plugs` | gamepads pulled out and put back in the menus, a lobby, a split screen game, the campaign and its pause screen; both at once; a second and a third one arriving in the middle |
| `late` | the game begun with the keyboard (the window's scripted keys), then a first gamepad put in at the main menu, then three more |
| `maps` | the campaign begun and left, then one short split screen game after another, each on the next map of the list: what each new map adds to the memory and keeps |
| `four`, `two` | split screen with four gamepads (or two), games of 6 minutes, each on the next map; half way through the seconds one gamepad is out for 30 seconds in the middle of a game |
| `row4`, `row2` | ten games of a minute in a row on one map, with four gamepads or two, measured in the lobby after each: what a game keeps when it is over |
| `again` | the game started once more on the drives an evening left (`--port-root`, and the evening's `OUT` in place of the seconds): the saved player, the settings and the campaign must be as they were left |

`plugs` and `late` can use gamepads the runtime's own Linux code finds, reads
and loses, in place of the script. `pads.py` makes them from terminal pairs,
and `host/stand_in_pads.c`, loaded ahead of the C library, answers for them
as a gamepad's driver does. Set `HALO2_PORT_INPUT_DIR` to an empty folder,
`LD_PRELOAD` to the library `pads.build(FOLDER)` makes, and no gamepad
script. `plugs` wants its first gamepad to be player one, so give it no
window: the window opens before the game asks for its gamepads, and its
keyboard then has the first port, whatever is plugged in.
These gamepads hold a button for 0.9 seconds: the game reads a gamepad once
a frame, so a press that begins and ends within one long frame is not seen.

    python3 port/longrun/evening_test.py      # some seconds; no data, no window

checks the places in memory the files read, and the names of the game's
records they look for, against the game's own headers; the made-up gamepads
against a small reader; the player against a made-up game that forgets a
setting and loses a press; the measure of the addresses; `campaign.py`'s
rules against made-up campaigns; and `trouble.py` (next section): its way to
the first screens, each of its rules, the clock and the card it puts before
the game, the folder it closes and the small disk it fills.

A scene is skipped with A, not with start: start opens the pause screen
behind it. It can be skipped only once the next level has been read, so the
player waits for the scene to begin and presses again while it goes on.

## What a player and a PC do to it

    python3 port/longrun/trouble.py --image build/port/TAG/image-run.elf --data FOLDER --xbe FILE
    python3 port/longrun/trouble.py --image build/port/TAG/windows/image-ucrtbase.exe \
        --wine-prefix WINEFOLDER --data FOLDER --xbe FILE
    python3 port/longrun/trouble.py --list

starts the linked game as a player's start file does, headless, and does
what no evening does: the window closed on every screen, a PC that sleeps, a
sound card that goes, a folder that takes no save. `evening.py`'s player
finds the screens; the window is closed by a step of the window's key script
that is written while the game runs. `--only` takes the names, `--place` the
places of a `closes` case, `--jobs` the copies at a time (2). It exits with
1 when a case has a fault, and deletes the drives it made.

| case | what is done | what must come of it |
| --- | --- | --- |
| `closes-menus` | the window closed while a new player's name is typed, at the title, in the list of players, the main menu, the settings, the controller's page with a change taken, in the moment the profile is written, at the sign-in, in the lobby, in its list of maps | the program ends as at Ctrl+C within 10 seconds, no crash; the next start on the same drives finds the player, and the settings as before the change or with it, nothing else |
| `closes-campaign` | the campaign's menu, the difficulty, the loading screen, the opening scene, a level that is played, a scene in the middle of it, its pause screen, the question behind "save and quit" | from the scene on the level is left first (`port/window/README.md`, "Closed in a campaign level"); the next start goes on at the save the rules of `campaign.py` name |
| `closes-shared` | a split screen game's loading screen, the game, its pause screen, the statistics | as in the menus |
| `sleep-stop` | the program stopped for 40 seconds and let go again, as a laptop's lid does it: in the main menu, a loading screen, the opening scene, a level with the stick held, its pause screen, a split screen game | the game is where it was, at 30 ticks a second at the most: it neither goes on in its sleep nor makes up for it; the pause screen still stands |
| `sleep-night` | the steady clock eight hours further on in the same places, the program not stopped (Windows counts a sleep that way) | the same |
| `card` | the sound card gone in a level for 8 seconds and back; gone for 3 and back with six speakers; and back with two | the game goes on meanwhile, one line says that the card is gone and one that a card plays again (the first time; all are counted at the end), sounds play after it |
| `folder-closed` | the drives' folders made read-only in a level; the level left, a setting changed; then open again | the player is told; the save from before is whole and the campaign goes on with it; then saving works again |
| `folder-full` | the same with a small disk that is filled | the save from before is not lost; where a write failed, the player is told |

With the software Vulkan driver, on a busy machine, every case comes out as
the table asks, for the Linux program and for the Windows program under Wine:

- **The closes** take 0.4 to 4.3 seconds to the end in the menus, a loading
  screen, a split screen game and its statistics, and 7 to 18 where a level is
  left first. A level goes on at its last save in the next start. One that has
  no save yet keeps the very place, a scene that plays included.
- **Asleep** for 40 seconds, or eight hours on the clock, the game goes on by 0
  to 16 ticks and then runs at its own pace (30 ticks a second at the most); the
  pause screen's level stands still.
- **With the card away** for 8, 3 and 3 seconds the level goes on, and the ten
  sounds of the place play after it.
- **With the folder closed** a level's save cannot be written, and the one
  before it stays, whole. On a full disk a save that is there already is written
  over where it lies, so nothing is lost and there may be nothing to tell. The
  game's own menus say nothing when a level's save fails; the port's line does.

The scene in the middle of a level is made: a level's script begins one by a
call that sets nine marks in the game's records, and `trouble.py` sets the
same nine from outside. The camera stays where it is; for the game a scene
plays.

`host/stand_in_clock.c` is loaded before the C library and adds the seconds
in a file to the steady clock, for its readers and its waits;
`host/stand_in_card.c` is the sound test's stand-in for the sound server's
library, or for Windows's wave output, with a card that is taken away when a
file asks for it.

**The Windows program** needs Wine and a Wine folder of yours that has been
started before. Each case gets one of its own, with that folder's registry
copied and its drive C: linked, so that cases side by side and other Wine
programs do not disturb each other. The game runs on a desktop of Wine's own
that shows nothing, and ends itself: by the window's close, or at the time
limit it is given (`HALO2_PORT_WINDOWS_SECONDS`) when something went wrong.
Nothing of Wine is ever stopped. The clock is moved for Wine's own server
too, which counts the game's waits.

## What holds the addresses

A 32-bit program has 4,096 MB of addresses. The plan `maps` under Wine, on
the software Vulkan driver, with the graphics part giving unused pipelines
back, eight minutes in:

| what | MB | in how many pieces |
| --- | --- | --- |
| the C library's heap, nearly all of it the driver's pipelines | about 1,030 | 750 of 1 MB, and one large |
| textures of 4 MB and more, and three rings of 64 MB | 526 | 61 |
| smaller textures, targets, buffers | 451 | 2,715 |
| Wine's own reserve, which the host's driver cannot use | 677 | 1 |
| libraries and programs | 315 | 398 |
| the game's fixed memory and the port's large pieces | 302 | 15 |
| the threads' stacks, of which 0.1 to 1.9 MB each are used | 129 | 15 |

The largest free piece falls to about 360 MB in the first minutes and then
stays between 300 and 360: 30 minutes over the campaign's opening and 13
games on the lobby's 11 maps, and an evening of 48 minutes, both ran to
their end. A texel takes 16
bytes on that driver, so the textures stand at the graphics part's bound of
805 MB. More than half of what the heap's 1 MB pieces hold is free (350 to
500 MB of 608, on Linux), in blocks of 8 to 64 KB between ones in use, and
cannot be given back; fewer heaps, or large blocks taken outside them, came
out no better.

With no hole left that is large enough, the driver still says success and
gives an address of all bits set; the write to it is the fault that ended
the evenings above. When the free piece gets too small, the window's part
says so and closes the game where nothing is lost (`port/window/README.md`,
"When the addresses run out").

## A campaign, held against the game's own rules

`campaign.py` starts `port/play/run.py`, whose level driver plays, and looks
on between the run and the driver. It reads the game's record of its last
save beside the game's time and writes a line to `progress.tsv` for each
step that touches the progress, with the word `FAULT` where the game did not
do what its code says:

    python3 port/longrun/campaign.py --leave 4600 --out OUT --script pad.txt --drive \
        --difficulty easy --seconds 5000 --xbe FILE --data FOLDER --keep-saves FOLDER

| line | the game's rule |
| --- | --- |
| `SAVED` | a checkpoint keeps the game time it is made at (`0x123e20`) |
| `SET BACK` | a death, and going back to the last save, come back to exactly that time on the same map (`0x12ba30`, `0x123f60`); so does the end of a level's opening scene, to the save made at its first tick |
| `BEGUN AGAIN` | with no save yet in the level, it begins again |
| `LEFT` | save and quit goes back to the last save first and keeps that (`0x1241b0`) |
| `WENT ON` | going on comes back to the time the profile has, on the same map, and makes a save of its own there (`0x1240b0`) |
| `NEW LEVEL` | a new level has no save of the level before |

`DIED` stands before a `SET BACK` that a death made: the player's unit is
gone then. `--leave SECONDS` saves, leaves and closes the game
from the menu. `OUT/kept.tsv` then says what the profile must hold; a second
run on the same saves with `--kept` of that file holds it against what the
game goes on with.

## What the game asks for when a gamepad goes

From the game's own code, and seen in the runs:

| where | the gamepad of a player who is signed in | one with no player |
| --- | --- | --- |
| menus, lobby, statistics | a dialog names the port and asks for it back; A closes it, once every gamepad asked for is in again | nothing |
| split screen game | the same dialog; the game goes on behind it | nothing |
| campaign level, and its pause screen | the same dialog, and the level stands still | nothing |
| a scene that plays | nothing: the scene goes on, and the gamepad is read again when it is back | nothing |

With two out, the dialog names one at a time and closes when both are back.
Out and in again within one look of the game: nothing is asked. A gamepad
that arrives in a game is seen, and its start button does nothing there:
players join in the lobby.
