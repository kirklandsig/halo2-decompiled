# A run, its options and its report

What `port/play/run.py` takes, what it leaves in `build/play/NAME/`, and how two runs keep out of each other's way. [The
folder's README](../README.md#running-it) has the commands for a first run.

## Several runs at once

Two runs at the same time need a `--name` and a `--tag` each (the tag defaults
to `play-NAME`), and a `--cache` each if they keep one. A run holds a lock on
all three, and a second one on the same is refused before it writes anything,
with the holder's process number. A lock that a killed run left is taken over.
Of two runs that ask in the same moment only one gets it.

Two copies that open the network also need a port base each, more than 6
apart: the runtime adds the game's ports 1000 to 1006 to it. Without
`--online-loopback` or another `PORT_ONLINE_` setting a run stays off the
network, and the game says that there is none.
`--online-loopback BASE,OTHER` sets the loopback address, this copy's base
(`PORT_ONLINE_PORT_BASE`) and the other copies' (`PORT_ONLINE_LINK_BASES`). A
busy port stops the run before the build. Choose a free range and change the base
in **both** commands. For example, base 47300 needs UDP ports 48300 through 48306.
If a port becomes unavailable after this check, the report says the run failed
and `run.py` exits with 1.

**Network port bases** that are spoken for (`PLAY_BASES` and `OTHER_BASES` in
`harness/network.py`; the checks compare the two lists and this table):

| Base | Taken by |
| --- | --- |
| 47300, 47400 | port/play: the two copies in [System link with two copies](scripts.md#system-link-with-two-copies) |
| 47500, 47600 and 48720, 48820 | port/play: a second and a third pair beside them |
| 51300 | port/menus: its scripts for one copy |
| 51500, 51600, 51700, 51800, 51900 | port/menus: its copies that play together. Where the ports of a call's bases are taken, it moves them up by 10 to 90 |
| 52100, 52200 | port/menus: the two copies that play a map pack |

## Settings

| Option | What it does |
| --- | --- |
| `--script NAME` | the gamepad script, by its name in `scripts/` or a path |
| `--seconds N` | the time limit (120); 0 for none |
| `--name`, `--tag` | the run's folder and the build's folder |
| `--data COPY` | the image of the player's disc, or the folder that contains `maps`; only read (default: `HALO2_PORT_DRIVE_D` from the environment); `--no-data` for none |
| `--xbe FILE` | the player's executable (default: `HALO2_PORT_XBE` from the environment). Without either the game looks for `default.xbe` in COPY |
| `--drive`, `--drive-opt NAME=VALUE` | the driver beside the run, and its options ([The driver's options](driver.md#the-drivers-options)) |
| `--menus screens` or `timed` | with `--drive`: each menu press made once its screen is up (the default), or at the script's seconds |
| `--difficulty easy`, `normal`, `heroic`, `legendary` | the campaign's difficulty. The screen opens on the one chosen last, which a kept cache remembers; `run.py` counts its steps from there. With `--drive` the report gives the difficulty the game played, and says `NOT the one asked for` when it is another one |
| `--cache NAME` | keeps the game's cache drives (`z:` and `n:`) from run to run ([The lobby's wait for the map copies](scripts.md#the-lobbys-wait-for-the-map-copies)) |
| `--forget-preferences`, `--freeze-preferences` | with `--cache`: delete the game's preferences file first (its map copies go with it), or put back the one saved the first time (the copies stay) |
| `--keep-saves NAME`, `--saves-from NAME` | keep the run's saved games, or begin from kept ones ([Runs from a kept save](driver.md#runs-from-a-kept-save)) |
| `--frames N,N`, `--exact-frame`, `--at S,S`, `--every S`, `--png` | which frames to keep: by number, by second, every so often; with a PNG copy |
| `--sample S` | `link.py` samples the game every S seconds; the report then has the time per frame by function. With `--drive` S is 0.12 unless you give it, and the driver asks for fewer samples in calm play |
| `--profile-from S`, `--profile-to S` | the stretch that the time per frame is taken over |
| `--watch PLACE` | `link.py`'s watch of a place in the game's memory, one value a sample |
| `--online-loopback BASE,OTHER` | the native network on the loopback address, as above |
| `--graphics vulkan` or `software`, `--port-opt N` | what draws, the graphics card or the processor (`vulkan`); how far the port's own C files are optimized (3) |
| `--define`, `--link-arg`, `--jobs` | passed to `link.py` as they are |
| `--env NAME=VALUE` | a setting of the port for this run |
| `--no-trace` | no list of the files the game opened. The trace slows the menus several times over, so nearly every run wants this |
| `--keep-display` | leave `DISPLAY` and `WAYLAND_DISPLAY` in the run's environment, so that a window can open |
| `--dry-run`, `--report-only`, `--clean` | only print; only write the report again; only delete |

Two settings of other folders matter for a long run (`--env`):

- `HALO2_PORT_DRAW_FRAMES=10s` draws one frame in ten seconds. The game's
  ticks do not wait for the drawing then. Without a graphics card it runs about
  three times as fast so. Draw every frame only for pictures of water, sky or
  moving things.
- `MESA_SHADER_CACHE_DIR=FOLDER` keeps the graphics driver's built shaders from
  run to run. With an empty folder the game stands still again and again while
  they are built.

## The report

`build/play/NAME/report.txt` (and `report.json`) says:

- the settings, the frames presented and the last second reached;
- **how long the sampler held the game still**: the number of stops, their
  sum, their share of the run, the middle one and the longest. `link.py` stops
  the whole process to read it, and that time is not the game's own slowness;
- where the run stopped: at a fault its function, offset, source file and call
  chain; at the time limit what the main thread was doing;
- each gamepad step: the second it reached the game, its screen, its frames;
- with `--sample`, the time per frame by game function and by the call into
  the port, and with kept frames the graphics device's work per frame;
- with `--drive`, the driver's milestones: levels, goals passed, set backs,
  saves, and the difficulty the game played;
- the kept frames, and unless `--no-trace` every file the game opened.

If a level or a pack was refused, open `build/play/NAME/run.log`. Search for
`port link: game data:` for a level file or `port runtime: map packs: fault:` for a pack.
If the log only has the last part, look in `build/port/TAG/run-stderr.txt` before
reusing the tag. Follow [the pack number](../../docs/map_packs.md) through the details.
Keep these logs private. They can include local paths.

To rebuild a finished run's report, use `python3 port/play/run.py --name NAME --report-only`.
It needs `run.txt` in the run folder. If the build failed before play began, read
`report.txt` or `link.out` there for the last lines from the build.

The trace labels maps on `d:` as map A, map B and so on. The key stays in
`build/play/map-letters.tsv`. A letter is independent of the file number within a pack. Beside
the report lie `link.py`'s own files (`run.txt`, `progress.tsv`,
`run.log`, `files.tsv`, `samples.tsv`, `scripts.tsv`, `watch.tsv`,
`script-bodies.txt`) and the driver's `drive.log`. In
that log a line every half minute gives the tick, the place and the goal, and
how long the sampler held the game in that half minute, so that a slow stretch
can be told from a sampled one.

## Watching the game from outside

`--watch` takes a place in the game's memory as a chain of its globals
(`python3 port/link.py --help` has the form, under its own `--watch`). The ones a
new watch most often needs:

| What | Place |
| --- | --- |
| the player's unit | `unit=g_player_records->0x44->0x2c` |
| an object's record, by the unit's number | `g_object_headers->0x44->8+[unit&0xffff]*12->` and an offset: place `0x64:float3`, facing `0x18c:float3`, body and shield `0xe4:float4` |
| a script global N | `g_hs_global_values->0x44->(0x20ec + 8 * N)`, its low half |
| the trigger volumes | from `g_scenario->0x10c`, 0x44 bytes each: forward at 0xc, up at 0x18, position at 0x24, size at 0x30 |
| a device group N | `g_device_groups->0x44->(4 + 12 * N)` |
| the actors | the first 32 records of `g_actors`, 0x888 bytes each (`include/ai/squads/squads.h`) |

`driver/watches.py` has many more, most with the source file that gives their layout.
