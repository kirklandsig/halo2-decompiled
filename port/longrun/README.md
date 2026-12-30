# port/longrun: long sessions, and what a player and a PC do to the game

Use these tests on Linux to check long sessions, saves, controls and what happens when a player closes
the window or the PC sleeps. The first two tests need [the Linux build tools](../docs/building.md#the-tools)
and no game data. The others run the game. `campaign.py` builds it through `port/play/run.py`.
For `evening.py`, `trouble.py` and `keys.py`, [build the program first](docs/trouble.md).

| Script | What it does | Needs |
| --- | --- | --- |
| `test.py` | starts 32-bit and 64-bit graphics counters just below 2^32 and tests a simulated sleep | clang; one to three minutes |
| `evening_test.py` | the rules, the readers and the made-up players of the scripts below, with no game | clang; some seconds |
| `evening.py` | measures play on Linux or under Wine. By default it repeats menus, settings, split screen and short campaign sessions for 90 minutes, finishes the round and starts the game again | your copy of the game's data |
| `trouble.py` | closes the window at selected points, ends the game during a save and simulates missing gamepads or sound, sleep, a closed or full save folder and Windows sign-out | the same |
| `campaign.py` | holds a campaign's saves against the game's own rules | the same |
| `keys.py` | tries every default key and button, checks the effects of most presses and tests custom bindings, mouse aiming and a gamepad alongside the keyboard | the same |

The runs need no visible window. A made-up player reads the game's memory and waits for the right screen
before each press. `trouble.py` simulates sleep, lost devices and signing out of Windows
([how](docs/trouble.md)). A failed check gives a script status 1.
If the selected Vulkan device cannot start, `test.py` skips four counters and, if nothing else fails,
[ends with status 3](docs/counters.md#counters-that-come-round).

## The files

| Folder | What is in it |
| --- | --- |
| `person/` | the made-up player (`player.py`): what it reads of the running game (`reading.py`, `screens.py`, `body.py`), its hands (`hands.py`, `keyboard.py`), and the ways it knows (`menus.py`, `games.py`, the plans of an evening in `plans.py` and one file for each kind of trouble) |
| `rules/` | what must come of each thing: every rule gives the faults it finds |
| `starts/` | one start of the game as a player's start file does it, on Linux and under Wine, and the options that `evening.py`, `trouble.py` and `keys.py` share |
| `tests/` | the checks of `evening_test.py`, by subject |
| `host/` | what is put before the game, or tries that: a clock, a sound card, gamepads |

## What is surprising here

- **A counter can reach 2^32 in days.** [The counter test](docs/counters.md) starts just below that point.
- **Save and quit can look like lost progress.** [The campaign rules](docs/campaign.md) explain where play resumes.
- **The software Vulkan driver shares the game's 4 GB of addresses.** A long session can run short of
  [one large enough free block](docs/addresses.md).

## The tests

Run from the repository's root. Look for `0 edges failed, 0 not run` from `test.py` and `0 failed`
from `evening_test.py`.

| Command | What it tests |
| --- | --- |
| `python3 port/longrun/test.py` | works on a copy of `port/` in `build/port/longrun/`. It compares pictures and counts across 2^32 with runs from zero. Separate checks allow four blanks per swap after adjustment and 60 in the first 0.2 seconds after waking. `--list` names the counters |
| `python3 port/longrun/evening_test.py` | the scripts, with no game: the places in memory they read, against the game's headers; the made-up gamepads of both systems; the player against a made-up game that forgets a setting and loses a press, and its own choices: how it walks, looks for a weapon and picks a vehicle; each rule of `campaign.py`, `trouble.py` and `keys.py` on made-up readings; that no key of the default map is left out. A subject's name, such as `gamepads`, runs that one alone |

## Where the rest is

| Page | What it has |
| --- | --- |
| [Counters of a long session](docs/counters.md) | [Counters that come round](docs/counters.md#counters-that-come-round), [Counters that need no care](docs/counters.md#counters-that-need-no-care) |
| [An evening, played by a program](docs/evening.md) | the plans, the files they write and [Four players](docs/evening.md#four-players) |
| [What a player and a PC do to it](docs/trouble.md) | closing the window at selected points, termination during a save, sign-out, gamepads, sleep, lost sound and save folder problems; [What the game asks for when a gamepad goes](docs/trouble.md#what-the-game-asks-for-when-a-gamepad-goes) |
| [A campaign, held against the game's own rules](docs/campaign.md) | the lines of `campaign.py` and the game's rule behind each |
| [Every key, in a real game](docs/keys.md) | the cases of `keys.py` |
| [What holds the addresses](docs/addresses.md) | where a 32-bit program's addresses go, by kind |
