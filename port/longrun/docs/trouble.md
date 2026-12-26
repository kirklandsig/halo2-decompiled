# What a player and a PC do to it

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
| `closes-campaign` | the campaign's menu, the difficulty, the loading screen, the opening scene, a level that is played, a scene in the middle of it, its pause screen, the question behind "save and quit" | from the scene on the level is left first ([Closed in a campaign level](../../window/docs/closing.md#closed-in-a-campaign-level); the next start goes on at the save the rules of `campaign.py` name |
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
