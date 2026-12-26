# port/longrun: long sessions, and what a player and a PC do to the game

A player leaves the game on for an evening and a menu on for days, closes the window in the middle of
something, and has a PC that sleeps. This folder tries all of that:

| Script | What it does | Needs |
| --- | --- | --- |
| `test.py` | starts the graphics device's counters just below the edge of their 32 bits, so that days pass in a second | clang; one to three minutes |
| `evening_test.py` | the rules, the readers and the made-up players of the scripts below, with no game | clang; some seconds |
| `evening.py` | plays the whole game for hours as a person does, and measures it | your copy of the game's data |
| `trouble.py` | closes the window on every screen, puts the PC to sleep, takes the sound card away, closes or fills the folder of the saves | the same |
| `campaign.py` | holds a campaign's saves against the game's own rules | the same |
| `keys.py` | presses every key and button of the window's default map in a real game, and checks what the game did | the same |

No script opens a window you can see. Their parts:

| Folder | What is in it |
| --- | --- |
| `person/` | the made-up player: what it reads of the running game (`reading.py`, `screens.py`, `body.py`), its hands (`hands.py`, `keyboard.py`), and the ways it knows (`menus.py`, `games.py` and one file for each kind of trouble) |
| `rules/` | what must come of each thing: every rule gives the faults it finds |
| `starts/` | one start of the game as a player's start file does it, on Linux and under Wine, and the options of `trouble.py` and `keys.py` |
| `tests/` | the checks of `evening_test.py`, by subject |
| `host/` | what is put before the game, or tries that: a clock, a sound card, gamepads |

## Counters that come round

    python3 port/longrun/test.py            # every edge
    python3 port/longrun/test.py --list     # the counters it starts late

A counter of 32 bits may come round when everything that compares two of its values takes their
difference: `(long)(a - b) >= 0`, never `a >= b`. A table indexed by a counter needs a size that is a
power of two. Picking the oldest entry of a table by the smallest number is a comparison as well; the
counters used for that have 64 bits.

The test copies `port/` to `build/port/longrun/`, gives each counter there a start value from the
environment, and compares the device's own test programs with a run from zero: the same pictures and
counts, no longer wait, no run that never ends. The port's own files are only read. An edge that does
not hold fails the test.

The times are for play without a break: a level gives about 570 draws a frame and shows 30 frames a
second at most.

| Name in the test | What it counts | Its 32 bits are full after | What a fault there would do |
| --- | --- | --- | --- |
| `draws` | the pixel stage's draws on the graphics card | about 3 days in a level | the textures in use push each other out of their table and are made anew every frame: less than half the frames a second, from then on |
| `queued` | the draws queued for the processor's own drawing | 3 to 11 days in a level | the game stops for good, every thread asleep |
| `blanks` | the display's blanks that pace the game | 828 days | the game stops for good when a frame is late just there |
| `given` | the pieces of work handed to the card | about 550 days | one visibility test read too early: a light's glow wrong for a frame |
| `images` | the uses of the card's images | about 1.5 days in a level | a draw loses its image to its own depth buffer, and the processor draws it |
| `epoch` | the changes seen in the game's memory | 35 days at least | a texture that has changed is drawn as it was |

One more run stops the program for some seconds, as a PC's sleep does: the blanks missed meanwhile are
left out, neither given to the game at once nor counted.

## Counters that need no care

| Counter | Comes round after | Why nothing happens |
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

## An evening, played by a program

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

**The test** (`python3 port/longrun/evening_test.py`; no data, no window) checks

- the places in memory the player reads, and the names of the game's records, against the game's headers;
- the made-up gamepads against a small reader, and the player against a made-up game that forgets a
  setting and loses a press;
- the measure of the addresses, and `campaign.py`'s rules against made-up campaigns;
- `trouble.py`: its way to the first screens, each of its rules, the clock and the card it puts before the
  game, the program that is gone in the middle of a save, the folders it closes and the small disk it fills;
- `keys.py`: that no key of the default map is left out, and each of its rules on made-up readings.

## Four players

The plan `four` plays such games. The numbers here are from one game of ten minutes on one map, with every
gamepad walking, looking about and shooting, every frame drawn by the software Vulkan driver with 8 threads:

| | Linux | The Windows program under Wine |
| --- | --- | --- |
| the game's pace, in ticks a second (its own is 30) | 18, by the minute 15 to 22 | 11, by the minute 7 to 16 |
| the machine's load beside it, on 32 processors | 12 to 41 | 35 to 51 |
| addresses taken after the first minute, and at the end | 2,298 and 2,383 MB | 3,223 and 3,263 MB |
| the largest free piece, at its smallest | 1,207 MB | 379 MB |
| the four gamepads, looked at 147 times | each stick read where it was put, no player's settings changed | the same |
| the window closed at the end | gone after 0.6 s | gone after 2.3 s |

The pace is the software driver's, which draws four views on the processors; it falls when other programs
want them too. With a graphics card nothing has been measured.

On a busy machine the lobby waits longer as well, since the game copies the map into its cache a piece a
frame. From the press to the game it is ten seconds with 38 frames a second, the countdown included, and
more than four minutes with two or three.

## What a player and a PC do to it

    python3 port/longrun/trouble.py --image build/port/TAG/image-run.elf --data FOLDER --xbe FILE
    python3 port/longrun/trouble.py --image build/port/TAG/windows/image-ucrtbase.exe \
        --wine-prefix WINEFOLDER --data FOLDER --xbe FILE
    python3 port/longrun/trouble.py --list

starts the linked game as a player's start file does, headless. `evening.py`'s player finds the screens;
the window is closed by a step of the window's key script that is written while the game runs. `--only`
takes the names below, `--place` the places of a `closes` case, `--jobs` the copies at a time (2). It exits
with 1 when a case has a fault, and deletes the drives it made.

**The window closed.** One start after another on the same drives; each finds the player, the settings and
the campaign as the start before left them, goes on to the next place and closes the window there.

| Case | Where | What must come of it |
| --- | --- | --- |
| `closes-menus` | while a new player's name is typed, the title, the list of players, the main menu, the settings, the controller's page with a change taken, the moment the profile is written, the sign-in, the lobby, its list of maps | the program ends as at Ctrl+C within 10 seconds, no crash; the next start finds the settings as before the change or with it, nothing else; no half written file lies beside the saves |
| `closes-campaign` | the campaign's menu, the difficulty, the loading screen, the opening scene, a level that is played, a scene in the middle of it, its pause screen, the question behind "save and quit" | from the scene on the level is left first (`port/window/README.md`, "Closed in a campaign level"); the next start goes on at the save the rules of `campaign.py` name |
| `closes-own-scene` | a scene of a level's own in its middle, two seconds into it; and in the next start, which goes on without the scene | the same; the level is played on, and the scene, which had made a save as it began, is not shown again |
| `closes-together` | a level; in the next start a level that two play on one screen, which the game never saves; and once more the first player's own | the second close ends the program at once, and the player's own campaign goes on where it was left before |
| `closes-shared` | a split screen game's loading screen, the game, its pause screen, the statistics | as in the menus |

**The PC.**

| Case | What is done | What must come of it |
| --- | --- | --- |
| `sleep-stop` | the program stopped for 40 seconds and let go again, as a laptop's lid does it: in the main menu, a loading screen, the opening scene, a level with the stick held, its pause screen, a split screen game | the game is where it was, at 30 ticks a second at the most: it neither goes on in its sleep nor makes up for it; the pause screen still stands |
| `sleep-night` | the steady clock eight hours further on in the same places, the program not stopped (Windows counts a sleep that way) | the same |
| `card` | the sound card gone in a level for 8 seconds and back; gone for 3 and back with six speakers; and back with two | the game goes on meanwhile, one line says that the card is gone and one that a card plays again (the first time; all are counted at the end), sounds play after it |

**The saves.** In the folder cases a level is left with room for its save, gone on with, and left again with
the folder as the table says; then a setting is changed. After that the folder is as before, and the
campaign goes on.

| Case | What is done | What must come of it |
| --- | --- | --- |
| `folder-closed` | the saves' folder and its files made read-only | the player is told; the save from before is whole and the campaign goes on with it; then saving works again |
| `folder-no-new` | the folder alone: no new file, but those there can be written | the save gets its place all the same, in the file that is there, and the campaign goes on with it |
| `folder-full` | a small disk that is filled | the save from before is not lost; where a write failed, the player is told |
| `killed-saving` | the program gone at once as a level's save is written, as the list of tasks ends it: 0, 5 and 40 ms after the save's new file is there, in three starts | each next start goes on with the save from before or with the new one, whole, and no file of the saves is gone; the last start, left as usual, clears away what the ended ones left |

With the software Vulkan driver, on a busy machine, every case comes out as the tables ask, for the Linux
program and for the Windows program under Wine:

- **The closes** take 0.4 to 4.3 seconds to the end in the menus, a loading screen, a split screen game and
  its statistics, and a level that two play, and 7 to 34 where a level is left first, the longest with four
  programs for each of the machine's processors. A level goes on at its last save in the next start. One that
  has no save yet keeps the very place, a scene that plays included.
- **Asleep** for 40 seconds, or eight hours on the clock, the game goes on by 0 to 16 ticks and then runs at
  its own pace (30 ticks a second at the most); the pause screen's level stands still.
- **With the card away** for 8, 3 and 3 seconds the level goes on, and the ten sounds of the place play after
  it.
- **With the folder closed** a level's save cannot be written, and the one before it stays, whole. Where only
  a second file has no place, on a full disk or in a folder that takes no new one, a save that is there
  already is written over where it lies, so nothing fails and there may be nothing to tell. The game's own
  menus say nothing when a level's save fails; the port's line does.
- **Gone in the middle of a save**, 0 and 5 ms after its new file is there, the program leaves the save from
  before and one unfinished file beside it, which the next save clears away. At 40 ms it can be
  either: the new save already, or the one from before.

**How it is done.**

- The scene in `closes-campaign` is made: a level's script begins one by a call that sets nine marks in the
  game's records, and `trouble.py` sets the same nine from outside. The camera stays where it is; for the
  game a scene plays.
- The scene in `closes-own-scene` is the level's: its camera, its figures, its words. A level is chosen from
  the campaign's list (the profile is given the levels it needs for that), and its first script's thread is
  given the level's own script for beginning at that part, which nothing in the game calls. The volume that
  begins the scene when a player steps into it is made as large as the level. All else the level does itself.
- `host/stand_in_clock.c` is loaded before the C library and adds the seconds in a file to the steady clock,
  for its readers and its waits.
- `host/stand_in_card.c` is the sound test's stand-in for the sound server's library, or for Windows's wave
  output, with a card that is taken away when a file asks for it. The same file can ask it to end the
  program in the middle of a save. So the program ends itself, and nothing has to be ended from outside.

**The Windows program** needs Wine and a Wine folder of yours that has been started before. Each case gets
one of its own, with that folder's registry copied and its drive C: linked, so that cases side by side and
other Wine programs do not disturb each other. The game runs on a desktop of Wine's own that shows nothing,
and ends itself: by the window's close, or at the time limit it is given (`HALO2_PORT_WINDOWS_SECONDS`)
when something went wrong. Nothing of Wine is ever stopped. The clock is moved for Wine's own server too,
which counts the game's waits.

## What holds the addresses

A 32-bit program has 4,096 MB of addresses for the game, the graphics driver and the system's own parts
in it. On a graphics card the driver keeps most of its memory elsewhere; no card has been measured here.
Where the processor draws (the software Vulkan driver), everything the driver makes is in the program:

- Each pipeline, a way to draw that a material needs, takes 5.4 MB there. The graphics part keeps 160 of
  them at most where the processor draws and 1,024 on a card. Beyond that, one unused for 20 seconds is
  given back, and one unused for ten minutes goes in any case (`HALO2_PORT_VULKAN_PIPELINES`,
  `port/graphics/README.md`).
- A texel takes 16 bytes there, and the textures stand at the graphics part's bound of 805 MB.

Under Wine, eight minutes into the plan `maps`:

| What | MB | In how many pieces |
| --- | --- | --- |
| the C library's heap, nearly all of it the driver's pipelines | about 1,030 | 750 of 1 MB, and one large |
| textures of 4 MB and more, and three rings of 64 MB | 526 | 61 |
| smaller textures, targets, buffers | 451 | 2,715 |
| Wine's own reserve, which the host's driver cannot use | 677 | 1 |
| libraries and programs | 315 | 398 |
| the game's fixed memory and the port's large pieces | 302 | 15 |
| the threads' stacks, of which 0.1 to 1.9 MB each are used | 129 | 15 |

The largest free piece falls to about 360 MB in the first minutes and stays between 300 and 360 from
there: 30 minutes over the campaign's opening and 13 games on the lobby's 11 maps, and an evening of 48
minutes, both ran to their end. More than half of what the heap's 1 MB pieces hold is free (350 to 500 MB
of 608, on Linux), in blocks of 8 to 64 KB between ones in use, and cannot be given back; fewer heaps, or
large blocks taken outside them, come out no better. With the port's own drawing, which
needs no driver (`HALO2_PORT_GRAPHICS` unset), an evening stays at about 1.2 GB.

With no hole left that is large enough, the driver still says success and gives an address of all bits
set; writing there ends the program. The window's part sees the free piece get small before that, says so
and closes the game where nothing is lost (`port/window/README.md`, "When the addresses run out").

## A campaign, held against the game's own rules

`campaign.py` starts `port/play/run.py`, whose level driver plays, and looks
on between the run and the driver. It reads the game's record of its last
save beside the game's time and writes a line to `progress.tsv` for each
step that touches the progress, with the word `FAULT` where the game did not
do what its code says:

    python3 port/longrun/campaign.py --leave 4600 --out OUT --script campaign --drive \
        --difficulty easy --seconds 5000 --xbe FILE --data FOLDER --keep-saves NAME

| line | the game's rule |
| --- | --- |
| `SAVED` | a checkpoint keeps the game time it is made at (`game_state_write_next_copy`) |
| `SET BACK` | a death, and going back to the last save, come back to exactly that time on the same map (`main_perform_revert`, `game_state_restore_last_save`); so does the end of a level's opening scene, to the save made at its first tick |
| `BEGUN AGAIN` | with no save yet in the level, it begins again |
| `LEFT` | save and quit goes back to the last save first and keeps that (`game_state_save_to_profile`) |
| `WENT ON` | going on comes back to the time the profile has, on the same map, and makes a save of its own there (`game_state_load_from_profile`) |
| `NEW LEVEL` | a new level has no save of the level before |

`DIED` stands before a `SET BACK` that a death made: the player's unit is
gone then. `--leave SECONDS` saves, leaves and closes the game
from the menu. `OUT/kept.tsv` then says what the profile must hold; a second
run on the same saves (`--saves-from NAME`) with `--kept` of that file holds it
against what the game goes on with.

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

## Every key, in a real game

    python3 port/longrun/keys.py --image build/port/TAG/image-run.elf --data FOLDER --xbe FILE
    python3 port/longrun/keys.py --image build/port/TAG/windows/image-ucrtbase.exe \
        --wine-prefix WINEFOLDER --data FOLDER --xbe FILE

The window's own tests show that a key moves the right part of a gamepad. This one shows that the game then
does what `port/window/README.md` ("The controls") tells the player. No gamepad is there, but in `keys-own`: the
window's scripted keyboard and mouse do everything, from the title on. One key after another is pressed, and the
player's own records are read from the game's memory before, during and after it.

| Case | Where | Keys and what must come of them |
| --- | --- | --- |
| `keys-campaign` | a campaign level that begins with two weapons and four grenades; the profile is given the levels for that, and the player two grenades of the second kind | the ways, the walk and the crouch at less than full speed; the view with the mouse and with keys; the jump; the shot, the reload with R and with E; the other weapon with 1 and both ways of the wheel; the zoom; the strike; the throw, and the other kind of grenade; the light on and off; the pause screen, its rows, both ways out of it |
| `keys-shared` | a split screen game of one player | the lobby's settings opened and left with the arrow keys, Enter and Backspace; the list of scores while Tab is held; a weapon off the ground into the left hand with 1 held, a shot from each hand, the left one put down, R tapped to reload; at a weapon on the ground E held, which must put that one into the right hand; the pause screen and its rows |
| `keys-ride` | the same on another map, one with vehicles near the start | E held at a free seat, which the game offers on that side of the vehicle alone, must put the player on that very seat, and E held once more must let the player out. At the wheel W must drive it ahead; on the seat beside it the left mouse button fires the player's own weapon; at the gun the mouse turns the view and the left button fires the gun. A vehicle that lies on its back must stand on its wheels after E is held at it |
| `keys-switch` | the same on a map with a switch | E held, once the game has the switch in reach, must turn it |
| `keys-own` | the level of `keys-campaign`, with a file of own keys, `HALO2_PORT_WINDOW_MOUSE_AIM=1` and `HALO2_PORT_WINDOW_PLAYER=first` in the player's `settings.txt` | each key does what the file gives it, and a key it took away does nothing; the view turns by the mouse's way, to 0.7 of a degree. On Linux a made-up gamepad is the same player's: its buttons and sticks count beside the keys and at the same moment, the game asks for it when it is pulled out, Enter answers, the keys alone play on, and it plays again once it is back |

The way to the switch, or to a vehicle behind something, is worked out from the map's own floors, as the
running game holds them (`port/online/menu_fight.py`). The floors do not show what stands on them, and the
start places are random: from some of them on the switch's map a thing is in the way that the player does
not get round. The case then ends with "no switch came into reach" and says nothing of the key: run it again. The vehicle on its back is made: the script gives
the physics library's body a push upwards and a spin, as a blast does, while the player drives it. All
that follows is the game's own. The vehicle can come down on the player, who dies of it; the script then
walks back to it from where the next body stands.

For each press in play the script waits up to 40 s for the window to report it, then allows up to
40 s for 75 game ticks (2.5 s), stopping the tick wait when paused. A failed check ends the script
with status 1. The options and start are those of `trouble.py`.

Two of the game's own rules make a press that is a little too long do something else, on a slow machine
sooner than on a fast one, so the script taps where they apply:

- E and R are one button to the game, and it counts that button as held from about a fifth of a second
  on. R pressed longer than that beside a weapon takes the weapon, as E does. For the same reason the
  script presses E only once the game's own search has found the weapon, or a seat, in reach. "Held" is
  0.7 s of the game's own time, however long a slow machine takes for them.
- A direction held for a quarter of a second counts again in every menu. The lobby's two buttons stand in
  a ring, so there the second step leads back to the first, as if the press had been lost.

What it cannot tell is whether a press feels right, and whether the picture shows it. The rules read numbers:
that the light is on, and not that the wall ahead gets brighter.
