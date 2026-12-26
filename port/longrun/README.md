# port/longrun: long sessions, and what a player and a PC do to the game

A player leaves the game on for an evening and a menu on for days, closes the window in the middle of something, and has
a PC that sleeps. This folder tries all of that:

| Script | What it does | Needs |
| --- | --- | --- |
| `test.py` | starts the graphics device's counters just below the edge of their 32 bits, so that days pass in a second | clang; one to three minutes |
| `evening_test.py` | the rules, the readers and the made-up players of the scripts below, with no game | clang; some seconds |
| `evening.py` | plays the whole game for hours as a person does, and measures it | your copy of the game's data |
| `trouble.py` | closes the window on every screen, puts the PC to sleep, takes the sound card away, closes or fills the folder of the saves | the same |
| `campaign.py` | holds a campaign's saves against the game's own rules | the same |
| `keys.py` | presses every key and button of the window's default map in a real game, and checks what the game did | the same |

No script opens a window you can see. A made-up player reads the running game's memory, waits for the screen each press
is meant for, and writes down every place where the game did not do what its own rules say. Every script but the first
two ends with status 1 when it found a fault.

## The files

| Folder | What is in it |
| --- | --- |
| `person/` | the made-up player: what it reads of the running game (`reading.py`, `screens.py`, `body.py`), its hands (`hands.py`, `keyboard.py`), and the ways it knows (`menus.py`, `games.py` and one file for each kind of trouble) |
| `rules/` | what must come of each thing: every rule gives the faults it finds |
| `starts/` | one start of the game as a player's start file does it, on Linux and under Wine, and the options of `trouble.py` and `keys.py` |
| `tests/` | the checks of `evening_test.py`, by subject |
| `host/` | what is put before the game, or tries that: a clock, a sound card, gamepads |

## What is surprising here

- **A counter of 32 bits may come round** where everything that compares two of its values takes their difference. The
  test starts each counter just below its edge, so that days pass in a second ([which ones](docs/counters.md)).
- **Where a campaign goes on can look like lost progress,** and is the game's own rule: leaving goes back to the last
  save first and keeps that ([the rules](docs/campaign.md)).
- **The game's 4 GB of addresses are used up by the graphics driver** where the processor draws, not by the game
  ([what holds them](docs/addresses.md)).

## The tests

| Command | What it tests |
| --- | --- |
| `python3 port/longrun/test.py` | the counters: a run from zero and one from just below each edge give the same pictures and counts, no longer wait, and an end. It works on a copy of `port/` in `build/port/longrun/`. `--list` names the counters |
| `python3 port/longrun/evening_test.py` | the scripts, with no game: the places in memory they read, against the game's headers; the made-up gamepads; the player against a made-up game that forgets a setting and loses a press; each rule of `campaign.py`, `trouble.py` and `keys.py` on made-up readings; that no key of the default map is left out |

## Where the rest is

| Page | What it has |
| --- | --- |
| [Counters of a long session](docs/counters.md) | [Counters that come round](docs/counters.md#counters-that-come-round), [Counters that need no care](docs/counters.md#counters-that-need-no-care) |
| [An evening, played by a program](docs/evening.md) | the plans, what one leaves, gamepads of the system's own, [Four players](docs/evening.md#four-players); [Four players](docs/evening.md#four-players) |
| [What a player and a PC do to it](docs/trouble.md) | the window closed on every screen, sleep, the sound card gone, a closed or full folder; [What the game asks for when a gamepad goes](docs/trouble.md#what-the-game-asks-for-when-a-gamepad-goes) |
| [A campaign, held against the game's own rules](docs/campaign.md) | the lines of `campaign.py` and the game's rule behind each |
| [Every key, in a real game](docs/keys.md) | the cases of `keys.py` |
| [What holds the addresses](docs/addresses.md) | where a 32-bit program's addresses go, by kind |
