# What a player and a PC do to it

`trouble.py` checks what survives a closed window, sleep, a lost sound card or a failed save.
It starts an existing program with no visible window. `evening.py` and `keys.py` use the same start.

1. From the repository's root, [build the program](../../docs/building.md#what-each-command-makes).
   `TAG` is the name you gave `--tag`. For Windows keep the `.map` beside the `.exe` and use
   [a Wine prefix you have started](../../link/docs/running.md#running-under-wine) for `WINEFOLDER`.
2. `FOLDER` is the folder containing your `maps` folder. `FILE` is your `default.xbe`.
3. Use the first command for Linux or the second for Windows under Wine. The third lists the cases.

       python3 port/longrun/trouble.py --image build/port/TAG/image-run.elf --data FOLDER --xbe FILE
       python3 port/longrun/trouble.py --image build/port/TAG/windows/image-ucrtbase.exe \
           --wine-prefix WINEFOLDER --data FOLDER --xbe FILE
       python3 port/longrun/trouble.py --list

`--only` takes case names from the tables below. `--place` selects a place within a `closes` case or `signed-out`, for example
`--only closes-menus --place title`, or who begins in `gamepads`. `--list` prints the exact spellings, which are in `rules/places.py`.
`--jobs` sets how many copies can run at once, two by default.

`--out DIR` gives each start a folder with the program's output and the player's `events.tsv`.
A case with a fault gives the script status 1. The script deletes the drives it made unless you give `--keep`.

**The window closed.** One start after another on the same drives; each finds the player, the settings and
the campaign as the start before left them, goes on to the next place and closes the window there.

| Case | Where | What must come of it |
| --- | --- | --- |
| `closes-menus` | while a new player's name is typed, the title, the list of players, the main menu, the settings, the controller's page with a change taken, the moment the profile is written, the sign-in, the lobby, its list of maps | the program ends as at Ctrl+C, no crash, and its end is not cut off; the next start finds the settings as before the change or with it, nothing else; no half written file lies beside the saves |
| `closes-campaign` | the campaign's menu, the difficulty, the loading screen, the opening scene, a level that is played, a scene in the middle of it, its pause screen, the question behind "save and quit" | from the opening scene onwards the game [leaves the level first](../../window/docs/closing.md#closed-in-a-campaign-level). The test allows 45 seconds for the program to end. The next start resumes at [the expected save](campaign.md) |
| `closes-own-scene` | a scene of a level's own in its middle, two seconds into it; and in the next start, once the scene is over | the same; the next start goes on from the save that the scene made as it began, the scene ends, and the level is played on |
| `closes-together` | a level; in the next start a level that two play on one screen, which the game never saves; and once more the first player's own | the second close ends the program at once, and the player's own campaign goes on where it was left before |
| `closes-shared` | a split screen game's loading screen, the game, its pause screen, the statistics | as in the menus |

A software Vulkan driver can hold up the end by some seconds: the program lets it finish the shaders in hand.
The window is hidden by then. After 15 seconds the program cuts its end off and says so in the log. That is a fault here.

**The PC.**

| Case | What is done | What must come of it |
| --- | --- | --- |
| `gamepads`, `gamepad first` | the keyboard is there, and a gamepad is switched on at the title. Gamepads go and come back in the main menu, the settings, the sign-in, the lobby, a split screen game, a level, its opening scene and its pause screen; two are out at once; new ones come in the middle of a game, and a fourth beside the keyboard | whoever presses first is player one; the game asks for a player's gamepad as the [table below](#what-the-game-asks-for-when-a-gamepad-goes) says, and for nobody else's; A closes the question; the sticks are read afterwards; the fourth plays for the keyboard's player, and when it goes a key answers for it |
| `gamepads`, `keyboard first` | somebody begins with the keyboard, and a friend comes with a gamepad and plays along on one screen; that gamepad goes and comes back in the game | the gamepad is player two and moves nothing in player one's menu; the rest as above |
| `sleep-stop` | the program stopped for 40 seconds and let go again, as a laptop's lid does it: in the main menu, a loading screen, the opening scene, a level with the stick held, its pause screen, a split screen game | the game is where it was, at 30 ticks a second at the most: it neither goes on in its sleep nor makes up for it; the pause screen still stands |
| `sleep-night` | the steady clock eight hours further on in the same places, the program not stopped (Windows counts a sleep that way) | the same |
| `card` | the sound card gone in a level for 8 seconds and back; gone for 3 and back with six speakers; and back with two | the game goes on meanwhile, one line says that the card is gone and one that a card plays again (the first time; all are counted at the end), sounds play after it |

**The saves.** In the folder cases a level is left with room for its save, gone on with, and left again with
the folder as the table says; then a setting is changed. After that the folder is as before, and the
campaign goes on.

| Case | What is done | What must come of it |
| --- | --- | --- |
| `folder-closed` | the saves' folder made read-only for the program alone, as a disk the system closed after an error | the player is told; the save from before is whole and the campaign goes on with it; then saving works again |
| `folder-marked` | the folder and its files marked against writing, as those that came back from a backup | the runtime takes the marks off: the save and the setting are written, and the campaign goes on with the new save |
| `folder-no-new` | the folder alone: no new file, but those there can be written | the save gets its place all the same, in the file that is there, and the campaign goes on with it |
| `folder-full` | a small disk that is filled | the save from before is not lost; where a write failed, the player is told |
| `signed-out` | Windows signs its user out, as when the PC is shut down: in the main menu after a level was saved and left; and in the next start, in that level. Only the Windows program is told of it | the program ends by itself, within the five seconds that Windows waits; [nothing is saved](../../window/docs/closing.md#closed-in-a-campaign-level) in the level, and the third start goes on with the save from before |
| `killed-saving` | the program gone at once as a level's save is written, as the Task Manager ends a program: 0, 5 and 40 ms after the save's new file is there, in three starts | each next start goes on with the save from before or with the new one, whole, and no file of the saves is gone; the last start, left as usual, clears away what the ended ones left |

A full disk need not cause a failed save. The runtime can give up its reserve or write over the existing
file. The game's menus look the same after a failed campaign save. Look for `port runtime: drives:` in
the program's output. [Saved games](../../runtime/docs/saves.md#saved-games) explains the fallback and
what can still be lost if the program ends during that write.

**How it is done.**

- The player closes the window by adding a `close` step to the window's key script while the game runs.
- The opening scene in `closes-campaign` is the game's own. For the scene in the middle of the level,
  the player sets nine of the ten flags that `cutscene_begin` sets. The camera stays where it is, but the game
  sees a scene playing.
- The scene in `closes-own-scene` is the level's: its camera, its figures, its words. A level is chosen from
  the campaign's list (the profile is given the levels it needs for that), and its first script's thread is
  given the level's own script for beginning at that part, which nothing in the game calls. The volume that
  begins the scene when a player steps into it is made as large as the level. All else the level does itself.
- `host/stand_in_clock.c` is loaded before the C library and adds the seconds in a file to the steady clock,
  for its readers and its waits.
- The gamepads of `gamepads` and `keys-own` are made by `pads.py`, and the port finds, reads and loses them by itself.
  For the Linux program they are terminal pairs in the folder that `HALO2_PORT_INPUT_DIR` names, and
  `host/stand_in_pads.c`, loaded before the C library, answers for them as a gamepad's driver does. The Windows program
  gets another gamepad library than the system's (`HALO2_PORT_GAMEPAD_LIBRARY`): `host/stand_in_pads_windows.c`, which
  reads the gamepads' states from a file.
- The small disk of `folder-full` and the read-only folder of `folder-closed` are mounts that the program alone sees
  (`unshare`, `nsenter`). They need a system that lets a user make such mounts.
- A press stays down until the game has read it, or for five seconds past its time. The game reads a gamepad once a frame
  and can miss a shorter press on a busy machine.
- `host/stand_in_card.c` is the sound test's stand-in for the sound server's library, or for Windows's wave
  output, with a card that is taken away when a file asks for it. The same file can ask it to end the
  program in the middle of a save. So the program ends itself, and nothing has to be ended from outside.
  For `signed-out` it sends the program's windows the two messages that Windows sends them, and ends what is
  left of the program when they are answered.

**The Windows program** needs Wine and a Wine folder of yours that has been started before. Each case gets
one of its own, with that folder's registry copied and its drive C: linked, so that cases side by side and
other Wine programs do not disturb each other. The game runs on a desktop of Wine's own that shows nothing,
and ends itself: by the window's close, or at the time limit it is given (`HALO2_PORT_WINDOWS_SECONDS`)
when something went wrong. Nothing of Wine is ever stopped. The clock is moved for Wine's own server too,
which counts the game's waits.

## What the game asks for when a gamepad goes

The case `gamepads` tries most of these. A gamepad is required if a player is signed in on it
or a window needs it (`controller_flag_for_reconnect` in `src/players/player_slot_state.cpp`).

| where | a required gamepad | a gamepad nobody needs |
| --- | --- | --- |
| menus, lobby, statistics | a dialog names the port and asks for it back; A closes it, once every gamepad asked for is in again | nothing |
| split screen game | the same dialog; the game goes on behind it | nothing |
| campaign level, and its pause screen | the same dialog, and the level stands still | nothing |
| a campaign scene | the scene goes on. The question waits until the scene ends and comes only if the gamepad is still missing | nothing |

With two out, the dialog names one at a time. A closes it once both are back.
When the [keyboard shares a gamepad's port](../../window/docs/controls.md), a key can answer for it.
Out and in again within one look of the game: nothing is asked. A gamepad
that arrives in a game is seen, and its start button does nothing there:
players join in the lobby.
