# Running it

For whoever has made [a first run](../README.md#running-it): the longer runs, the games of a few people, the campaign by
`port/play`'s driver, what a run leaves, and every option.

In all commands `DATA` is the folder that has your copy's `maps` in it, and `FILE` your copy's executable. An *answer*
is the part of the harness that does one thing which the game asks of a player, such as `--answer-view` for the look
tests. A *volume* is a box in a level that a script waits for the player to enter; they go by number. [The rules the
harness plays by](player_rules.md) has both in full.

## The whole campaign

With all the answers together the harness plays the campaign from start-up. This is the longest form:

    python3 port/winplay/run.py --script campaign --difficulty easy --script-hold 8 \
        --pad follow --answer-view --answer-device --answer-volume --answer-level --answer-revert \
        --scripts 2 --plan-ways \
        --level-way port/winplay/ways/level-way.txt --level-way port/winplay/ways/level-04.txt \
        --level-way port/winplay/ways/level-05.txt --level-way port/winplay/ways/level-06.txt \
        --level-way port/winplay/ways/level-07.txt --level-way port/winplay/ways/level-15.txt \
        --watch-every 0.1 --graphics software --env HALO2_PORT_DRAW_FRAMES=11 --every 10 \
        --keep-saves mine --seconds 9000 --data DATA --xbe FILE --name campaign

`--watch-every 0.1` matters in a fight: the view is steered at each read. `HALO2_PORT_DRAW_FRAMES=11` draws one frame
in eleven, so that the software renderer does not hold the game back. A later run can begin from a save of that one
([Saves](#saves)):

    python3 port/winplay/run.py ... --save-at 90,85 --keep-saves mine     # saves before volumes 90 and 85
    python3 port/winplay/run.py ... --saves-from mine-90 --seconds 1800   # the same options, no --script, no --difficulty

Afterwards:

    python3 port/winplay/run.py --report-only --name campaign     # a finished run's report once more
    python3 port/winplay/run.py --compare first build/play/first/report.json    # against a Linux run
    python3 port/winplay/run.py --clean            # deletes every kept frame, save and scratch folder
    python3 port/winplay/run.py --delete-prefix    # deletes the harness's Wine prefix, 1.4 GB

## Games of a few people

    python3 port/link.py --compiler clang --tag T --game-opt 2 --port-opt 3 --no-loops --windows
    python3 port/winplay/games.py --tag T --players split --library both --data DATA --xbe FILE --name split
    python3 port/winplay/games.py --tag T --players network --library msvcrt --data DATA --xbe FILE --name network

The first command makes the images, for `games.py` builds nothing.

`games.py` goes through the menus to a lobby with all players, sets the score to win and the time limit in the lobby's
own game options, starts the game, plays every player until it is over, waits for the results, goes back to the lobby
and starts the next one, once for each of `--ends`. Over the network each player has a program of its own: a host and,
with `--guests 2`, two that join it. The account, `build/winplay/NAME/games.txt`, has the second each
game began, its results came and the lobby was back, how it ended, and WHOLE only when every program did all of that and
none crashed. The first run copies the maps, about a minute; `--keep` keeps the drives with those copies and
`--drives-from RUN/COPY` starts the next run with them.

## The campaign by port/play's driver

    python3 port/winplay/driven.py --tag T --library ucrtbase --difficulty easy --seconds 7200 \
        --keep-saves mine --data DATA --xbe FILE --name sitting
    python3 port/winplay/driven.py --tag T --opt menus=saved --opt resume=GOAL --saves-from mine \
        --data DATA --xbe FILE --name onward
    python3 port/winplay/driven.py --tag T --script split-campaign --difficulty easy --seconds 7200 \
        --data DATA --xbe FILE --name two

`port/play/drive.py` knows its own ways and waits through the campaign and plays them on the Linux program from inside
`port/link.py`. `driven.py` hands it the same readings of the Windows program, so what it finds on one holds on the
other. [Its options](../../play/docs/driver.md#the-drivers-options) (`--opt`) and its log are the same. The account of a
run is `build/winplay/NAME/driven.txt`, and the log is `drive.log` beside it. The last of the
three is the campaign for two on one split screen: the driver makes the presses of both gamepads through the split
screen lobby, plays the first player as in the campaign for one, and walks the second one after it. `--opt players=3` or
`4` adds the others, which the program allows as an experiment; `--opt resume=GOAL` begins with the level that has the
goal.

**What `driven.py` adds to the driver.** The files of `driver_rules/` have rules for the later levels, each a class
whose methods stand before the driver's own. One is left out where the driver lacks what it goes by; the driver's log
names those that play.

- `arms.py`, **the weapon in hand**: a blade counts as empty, and of a weapon that fires from a charge the charge alone
  counts. With nothing left in either hand no trigger is pulled.
- `arms.py`, **weapons that lie about**: with 24 rounds or fewer, or 60 that are all in one weapon, the unit looks
  through the game's own list of objects for the nearest weapon within 12 that has more in it than it has left. It walks
  straight only where the floor is known to go on, else by a planned way, and never to one more than 0.9 below, for
  there may be no way back up. For a second weapon it goes only while nobody is near and it has not been hit for a
  while. With 12 rounds or fewer it asks only for the second of these, fetches one within 4 before the fight goes on,
  and fires only from within 4.5. After four in a minute that left it with nothing in hand it goes on without.
- `armoured.py`: **armored enemies**, a squad of two at most, from whose units five blows took nothing; the pair of
  the twelfth level's last hall is known as such. The small creatures of a swarm never count as armored, for blows go
  over them. While others are near, the unit steps back from armored ones, farther than from others, fires, and throws
  a grenade every 60 ticks from 3 to 8 away, which it fetches where they lie. With nobody else to fight, or with
  nothing in hand, it runs on past them: no volume asks for their end.
- `armoured.py`, **grenades**: before a place where the level sends in the next enemies the unit fetches those that lie
  about until it has four, each as long as the nearest enemy is two and a half times as far away and nothing has hit the
  unit for a while. Those enemies come close together, and a grenade does several times what shots do in the same time.
- `arms.py`, **on what moves**: where a level holds the unit still, on a ship or a lift, it fires as far as 14 and never
  goes back along its own trail. An enemy there is where its body is, and not where the game last noted it. On a car it
  fetches weapons from the car's own deck, but only along the line that the car's middle goes, which the level's list has.
- `last_fight.py`: the last opponent can be hurt only while one of the level's numbers counts down, two to three seconds
  in every seven or so. Between these times the unit walks round the floor's outer ring, away from blows it does not
  survive, to an opening from which its next shots will reach. On the ledge before that floor it does not fight: a step
  to the side there is a fall. The file also has the way out of the spaces under the walkway of the hall before, which
  the planner does not know.
- `boarding.py`: the ninth level's last fight, which is won on the opponent's car. The level's script looks for 150
  ticks after a player has boarded it; if the opponent has any strength left by then, the player is thrown off and the
  next one comes whole. So the car goes before its guards while it is in reach, and on it the unit does nothing but
  strike.
- `stretches.py`: **hard stretches**, by what the level's own script does there. Where it sends in new enemies until
  the player has reached the next volume, the unit runs, armed first where a weapon lies near. It stops only for an
  enemy at arm's length that holds it up and, before the ninth level's hall, for the squad with blades, and never for
  the small creatures of a swarm. At other places it beats
  everybody near it first but armored ones and those whom it could not get to and who do not see it, or waits a step
  back for those who come. It goes back there at once, too, when the game has put it back to a checkpoint ahead of
  that place. Where a level's list has the step `keep`, it runs back to that place from anywhere: on the tenth level's
  way to volume 51 and beside the eleventh's valley until the game has made its checkpoint, and in the twelfth's last
  fight until that is over.
- `checkpoint.py`: a script asks for a checkpoint once, and the game then has eight seconds to find the player safe
  three times in a row. While it waits the unit stands still, or goes back once by the places it came by, out of the
  sight of whoever is in the way; for a request without an end it stops no longer than for another. A unit that walks on
  begins each of its lives before that room. On a lift or a car it stops for nothing, and what it was carried away from
  is no way back.

**Could the unit be hurt?** The account, `build/winplay/NAME/driven.txt`, gives the ticks of play in which nothing
could harm the player's unit, by the game's own mark on it. A saved game keeps that mark. In a run from the save of one
that had set it, nothing harms the unit either, and winning there does not show that the driver can.

**How a long run holds up.** `driven.py` writes a row into `held.tsv` every ten minutes (`--record`): the program's
memory, resident and its own; the addresses taken below 4 GB and the largest free piece; the host's open files, threads
and mapped pieces; and the open files of Wine's server, which keeps the program's own handles for it. All programs in
one prefix share that server, so a long sitting is best given a prefix of its own (`HALO2_PORT_WINPLAY_PREFIX`).

Two copies of the port on one computer need a network port base each. The harness gives every run a base of its own that
nobody else holds when it starts. For two copies that are to find each other set the bases by hand, with
`--env PORT_ONLINE_PORT_BASE=N` and `--env PORT_ONLINE_LINK_BASES=...` ([what they
are](../../docs/settings.md#more-on-some-of-them)).

## What a run is

**The image.** `run.py` calls `port/link.py --windows` with the options a player's program is built with and the tag
that `--tag` names. One build makes an image for each C library: `msvcrt`, the older system library, and `ucrtbase`,
today's. `--library` says which one runs. The harness builds again only when other settings are asked for, or with
`--rebuild`. `--image FILE` runs an image from elsewhere, with its map beside it. When the link refuses, the harness
stops before Wine starts and says which option of the link lets it go on, or gives the link's own words where none does.

**Wine.** No window can open: `DISPLAY` and `WAYLAND_DISPLAY` are taken out of the environment of every Wine command,
so Wine has no display driver. Wine runs in a prefix of the harness's own, made at the first run, in
`halo2-port-winplay/prefix` in the user's cache folder. A prefix has a link to the whole disk in it, so it is kept
outside the checkout, where nothing that searches the checkout can follow it. A folder inside the checkout is refused,
and so are Wine's default prefix, the home folder, and any folder with things in it that the harness did not make: it
knows its own by a file it writes there. It never runs `wineboot` and never stops a Wine server by name.
`--delete-prefix` waits up to a minute for the server of the last run to end by itself.

**The settings the program gets.** The data folder as `d:`, a fresh scratch folder for the drives the game writes, the
gamepad script, the renderer, the time limit, and the executable's path when one is given. Host paths are spelled for
Wine's `Z:` drive. No other `HALO2_PORT_` setting of the caller's reaches the run, so no window and no sound; `--env`
adds one on purpose. The harness counts the data folder's files and bytes and notes its newest change time before and
after a run, and says whether they are the same. It never names the executable, or anything read from it, in a report.

**The time limit** is the program's own: it ends itself with status 5. The harness stops only what it started, by its
process group, and only when the program is still there `--grace` seconds after its limit, when its first press came too
early and the run begins again ([Presses](player_rules.md#presses)), or when the harness itself is stopped. The scratch
folders are deleted each time.

**What a run leaves** is `build/winplay/NAME/`:

| File | What is in it |
| --- | --- |
| `report.txt`, `report.json` | the settings; how far the run came; where and why it stopped; each part's account |
| `frames/` | the frames kept. They show the user's data: look at them, describe them in words, delete them |
| `progress.tsv` | every frame number seen, with its run second |
| `level-live.tsv` | what the level answer does, a row a step, as it happens: run second, body and shield, rounds |
| `scripts-live.tsv` | the level's script threads as they change; `scripts.tsv` and `samples.tsv` at the end |
| `watch.tsv`, `answer.tsv`, `device.tsv`, `volume.tsv`, `level.tsv` | the values read and the pushes made, one table for each answer |
| `room.tsv` | once a minute: memory held below 4 GB, and the largest free piece of it |
| `stdout.txt`, `stderr.txt` | the program's lines |
| `settings.json`, `gamepad-script.txt`, `link.out` | the run's options; the changed copy of the gamepad script, where there is one; the link's words, where the harness built |
| `files.tsv`, `script-bodies.txt` | with `--trace-files` the files the game opened; with `--script-bodies` every script's body |

Two files a person can put there while the run goes: `save-now` asks for a save at once, and `plan-now` asks the
planner for ways ([Way files](way_files.md), under "Ways asked for").

**Where it stopped.** At a crash the report gives the start-up's own account read by the image's map: the exception,
the function, offset and source file, the address read or written, and the callers on the stack (only words that follow
a call instruction in the image's own code). A program that ends by a signal of the host's leaves no such account; with
`--fault-record` the host writes its own record, which the harness reads into the report and deletes. That record holds
no memory of the process: only registers, the mapped ranges and the mapped files' names, and the harness makes sure of
it before the host may write one. Such ends are faults on threads that the host's graphics driver makes for itself with
the Vulkan renderer, which Wine cannot take. With `--graphics software` there are no such threads. An end by signal 11
right at the time limit, after the program's last line, is Wine losing the exit status, and no fault.

**Comparing.** `--compare` puts two runs' frames side by side: those kept under one number, those with the same checksum
under any number, and screens with the same count of lit pixels. Each kept frame has two counts against the one before:
pixels that differ at all, and color values that differ by 16 levels or more. The first says whether the picture moved,
the second whether it is another picture.

## Saves

The harness saves as a player does, with the pause screen's save and quit, and goes on from the menus. The game keeps
its newest checkpoint, **not the place the unit stands at**, and what was done after it has to be done again: a save too
early can cost a won room. `--save-at V,W` saves before the waits of these volumes are gone for, or before the first
wait after them at which the game's checkpoint is at most 30 s old, by the game's own record of it; `--keep-saves NAME`
keeps a copy of the player's profile each time, in `build/winplay/saves/NAME-V`; `--saves-from NAME-V` begins a run
there. Such a run is in play within minutes, where a run from start-up needs hours to the later levels. A save that the
Linux build's run made can be used too: copy its two folders to `build/winplay/saves/NAME-V`.

## Reading the game's own values

`--watch SPEC` reads one value of the running game every `--watch-every` seconds, through `/proc`. A spec is a global's
name in the game's source, then steps, then a kind.

| Step | What it does |
| --- | --- |
| `+N` | adds N to the address |
| `->N` | reads the pointer there and adds N |
| `@N`, `#N` | the object whose handle is there, N into its data or into its header |
| `%N` | the device group whose index is there |
| `!N` | the tag whose index is there, N into its data |

Kinds: `u8`, `u16`, `u32`, `u64`, `i16`, `i32`, `f32`, `f32x2`, `f32x3`, `f32x4`, and `unit`, an object's center by its
handle. `camera` and `player` are ready-made specs. `sound-work` counts the game's calls for sound work.

`--scripts` reads the script threads with port/link.py's own reader, and `--script-bodies` every script's body once a
level. Neither stops the process.

## Every setting

| Option | Default | What it does |
| --- | --- | --- |
| `--name NAME` | `play` | the run's folder under `build/winplay/` |
| `--tag TAG` | `winplay` | the link's tag, `build/port/TAG` |
| `--library msvcrt/ucrtbase/both` | `msvcrt` | which C library's image runs; `both`: one after the other, then compared |
| `--image FILE` | | run this image, build nothing |
| `--rebuild` | | build anew |
| `--port-opt N` | 3 | the link's own option of that name |
| `--define`, `--link-arg` | | passed on to the link (`--link-arg=--game-opt --link-arg=1` for a game that is optimized less) |
| `--allow-left-out`, `--allow-missing` | | an image for a scratch run although files or names are lacking |
| `--jobs N` | 12 | compilers at once |
| `--data FOLDER` | `$HALO2_PORT_DRIVE_D` | the folder that holds `maps` |
| `--no-data` | | run without it |
| `--xbe FILE` | `$HALO2_PORT_XBE` | the player's own executable |
| `--xbe-beside` | | do not name it to the program; put it beside the data by a link, so that the program finds it itself |
| `--graphics vulkan/software` | `vulkan` | the renderer |
| `--seconds N`, `--grace N` | 120, 180 | the time limit, and how long after it the harness waits before it stops the program |
| `--env NAME=VALUE` | | a setting for the program |
| `--prefix FOLDER` | `$HALO2_PORT_WINPLAY_PREFIX`, else the cache folder | the Wine prefix |
| `--wine COMMAND` | on the path | which Wine |
| `--wine-debug CHANNELS` | `-all` | Wine's debug channels |
| `--trace-files` | | list each file the game opened, by Wine's file channel; half as fast |
| `--fault-record` | | the host's record of an end by a signal |
| `--new-threads` | | a line for each thread as it begins and ends |
| `--script NAME` | | a gamepad script of port/play, or a path |
| `--script-delay`, `--title-margin` | `auto`, 5 | see [Presses](player_rules.md#presses) |
| `--script-hold N` | 0 | the least a press is held |
| `--difficulty easy/normal/heroic/legendary` | `normal` | taps added before the press on the difficulty screen |
| `--then`, `--then-at`, `--then-repeat` | | the second script |
| `--pad script/follow` | `script` | who plays the pad |
| `--answer-view` | | the look tests |
| `--answer-device` | | the tutorial's control |
| `--answer-volume` | | the second level's volumes |
| `--answer-revert` | | the look tests again after a death there |
| `--answer-level` | | the later levels |
| `--level-way FILE` | | a way file; once for each level |
| `--plan-ways [FILE]` | off; `port/online/menu_fight.py` with no FILE | planned ways, and who can be seen |
| `--level-cell N`, `--level-fine N` | 1, 0.5 | the searches' cells; 0 turns one off |
| `--save-at`, `--keep-saves`, `--saves-from` | | see [Saves](#saves) |
| `--frames`, `--exact-frame`, `--every N`, `--at`, `--png` | | which frames to keep |
| `--watch SPEC`, `--watch-every N` | , 1 | values read |
| `--scripts [N]`, `--script-bodies`, `--script-places` | off; 2 with no N | the script threads read every N seconds; their bodies; every thread's place |
| `--dry-run`, `--report-only`, `--compare A B`, `--clean`, `--delete-prefix` | | no run |
| `games.py --players split/network`, `--ends LIST` | split; pause,score,time | one program for two, or one for each player; how the games end, one after another |
| `games.py --guests N` | 1 | over the network: how many programs join the host's game |
| `games.py --score N`, `--time-limit N`, `--game-seconds N` | 5, 300, 45 | the score to win; the time limit in seconds, the nearest the game offers; the play before the pause screen ends a game |
| `games.py --keep`, `--drives-from RUN/COPY` | | keep the drives; begin with a kept run's |
| `games.py --draw-frames`, `--frame-every N` | 1s, 10 | `HALO2_PORT_DRAW_FRAMES`; seconds between two kept pictures |
| `driven.py --driver FILE`, `--script NAME`, `--opt NAME=VALUE` | port/play's, tutorial | the driver, the script it begins with, its options |
| `driven.py --record N`, `--sample N`, `--every N` | 600, 0.12, 20 | seconds between two rows of what the program holds, two readings, two kept pictures |
| `driven.py --draw-frames`, `--keep-root` | 11 | `HALO2_PORT_DRAW_FRAMES`; keep the drives |

`games.py` and `driven.py` have `--tag`, `--library`, `--data`, `--xbe`, `--seconds`, `--env`, `--wine`, `--name` and
`--dry-run` as `run.py` has them, `driven.py` its `--difficulty`, `--graphics`, `--saves-from` and `--keep-saves` too.
Their time limits are 3,600 and 1,800 seconds. They build nothing. Five things differ. The default names are `games` and
`driven`. The default tag of `games.py` is `winplay-games`. `driven.py` runs one C library and does not take `both`. Its
default renderer is `software`. Its `--keep-saves NAME` makes one copy, `NAME`, as the run ends.

The harness reads three settings from the environment: `HALO2_PORT_DRIVE_D`, `HALO2_PORT_XBE` and
`HALO2_PORT_WINPLAY_PREFIX`.
