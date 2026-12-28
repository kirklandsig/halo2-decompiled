# What has been played under the checkers, and what they cost

Under both, unless a row says otherwise. Every finding is in the list.

| Played | How far |
| --- | --- |
| The menus and the films | every path of `port/menus` for one copy but one of the campaign's five: with no game (profiles, every kind of variant with all its options, a player's and a gamepad's pages, the lobbies) and those that start one (every type and its settings, teams, weapons, the vehicles and who may drive with a flag or a bomb, rounds, extra time, games that end even, by score or by the clock with one to four players, lives and what they are worth, the markers, two games in a row, gamepads pulled out, variants that are edited and kept, the statistics); the three films, each to its end |
| The campaign alone, each level | its start, a checkpoint and the change to the next, with the unit put from trigger volume to trigger volume (`states.py --tour`); a saved game loaded and saved again; one that is damaged, cut short, empty or gone; a checkpoint that cannot be read back, or that finds no room on the disk, with the way back to it and "save and quit" after it |
| The campaign alone, from the third level on | stretches of each level along its own way, driven by `play/`'s driver with a unit that nothing harms, so that scripts, fights, lifts, doors and checkpoints run as in play; five of the levels with one that can be killed, four of them on the hardest difficulty |
| The campaign for two on one screen | the third level, the first that two can choose, to its end by its own way, on the hardest difficulty too, where one death sends both back; stretches of the twelve behind it, by the tick on the hardest difficulty too. The players are killed one at a time and together, come back beside each other or at the last checkpoint, and go on in a later sitting from the level they had come to |
| The campaign for four on one screen, an experiment of the port's | the third level to its end by its own way, into the fourth; the seventh's first hall, and its flight, which a test's hand starts; stretches of all 13 levels, by the tick, and each level's trigger volumes with the first player put into them (`states.py --tour`); each player's pause screen, and the way back to the last save |
| Games of four on one screen | one of each of the seven types, each on another map; on the Vulkan renderer with the wide picture under the undefined-behaviour checker alone |
| System link, two and three copies | twelve maps, the seven types: both weapons, grenades and blows on foot; a player who joins a game in progress; a host that vanishes, and one that leaves by its pause list; games that end by score, by time and by the host, the results and a second game; voice chat with a made-up headset in the lobby and near and far in the map, a muted player, a team's radio; a bad line that delays, reorders and loses packets; a network that goes away for 1 to 40 seconds, by its cable, by its address or with a PC that sleeps |
| The menus of two and three copies | every path of `port/menus`: guests who come late, between two games or as two players on one copy, teams, a second game of another type, the lead given away, hosts and leaders that quit or whose program stops in a game, at the results or in the lobby, and the copy that takes over. On the Windows program, with its one checker, 12 of the 22 pairs |
| Map packs | the ten cases of `port/menus/packs.py`: one map and several, bad records, a pack for each fault, sixty at once, and system link with the pack on both and on one; and packs with a right sum whose names have no end, whose maps have numbers at both ends of what a number holds, and whose pictures are noise |
| Vehicles, on one screen and over system link | a driver with a gunner, with a passenger and with both: driven, fired from, blown up with all aboard, and taken over by another player, who may be thrown out in turn |
| A stranger on the network | damaged and made-up packets by the ten thousand, sent at a host and at a client |
| Under the race detector alone, on Linux | the campaign for four, 30 seconds of each of its 13 levels with their trigger volumes; its opening on the Vulkan renderer; one player's campaign that is saved, left and loaded again with one for two played in between; a game of each of the seven types for four on one screen; system link with two and with three copies: whole games, a second type, a guest who comes late, a host that quits or that vanishes, and the copy that takes over; the films; the tests of `runtime/`, `library/`, `sound/`, `window/`, `link/start_test.py`, and of the online part the system link, the home network and the online service |
| Under the race detector alone, on the Windows program | the same stretches of the campaign for four and the same seven games; the same saved campaign; system link with two copies: a whole game, and a host that quits; a profile whose settings are all changed, and the program started again on it; the Windows parts of the tests of `runtime/` and `sound/` |

## What it costs

A build of the whole game takes a third to nearly twice as long again. The program's file grows from 7 MB to 50 with
both checkers. They cost the game's own thread two to three times its processor time, and the address checker 0.4 GB of
memory. With software graphics the picture sets the pace, so a run shows little of it. The race detector takes 0.4 GB
too, and the game plays 10 to 20 ticks a second with it, where 30 are its own pace.

A 32-bit program has 4 GB of addresses, and the address checker and a Vulkan driver that draws on the processor can
use them up between them. A new campaign on a loaded machine ended so, in the driver's library, as the second map
began: the checked game held 3.0 GB with no free piece above 16 MB, the port's own build 2.3 GB with one of 1.2 GB.
The report is `out of memory`, and `--sort` calls it new: it is no fault of the game's. `--graphics software` behind
the `--` draws without that driver, and the same campaign goes on in 1.5 GB.
