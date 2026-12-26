# The options

Every option of `run.py` and `suite.py` in `port/menus/`, the four settings they read from the environment, and what a
script can ask for by itself.

"Script" in the second column means that the script's file can carry the option, on a line that begins with `# menus:`.
The script's value goes before the command line's.

| Setting | Where | What it does |
| --- | --- | --- |
| `HALO2_PORT_DRIVE_D` | environment | the folder with the game's data; `--data` on run.py and suite.py is the same |
| `HALO2_PORT_XBE` | environment | your copy of the game's executable, for the paths that start a game |
| `HALO2_PORT_WINPLAY_PREFIX` | environment | the Wine folder of the Windows runs, so that two people's runs do not wait for each other ([what it is](../../winplay/docs/running.md#what-a-run-is)) |
| `LP_NUM_THREADS` | environment | the threads the software renderer draws with; suite.py sets 4 when it is unset. Set it for run.py too when more than one copy plays |
| `--ready SECONDS` | run.py, suite.py (90) | the runner makes each press itself, once its screen and row are up, waiting up to SECONDS (5 to 600); see [Presses that wait](writing_a_path.md#presses-that-wait) |
| `--draw-frames WHAT` | run.py, suite.py (1s) | the port draws only one frame in N (`3`) or one in so many seconds (`1s`, 5 s at most); the game itself plays every frame |
| `--pace FACTOR` | run.py, suite.py | every wait and hold of the script times FACTOR (0.05 to 1). suite.py takes 0.1 for one copy with no game, 0.15 for the others |
| `--slack SECONDS` | run.py | so many seconds more after each game's start and for its end, for a slow machine that draws every frame |
| `--parallel` | run.py | plays the scripts of each link tag in a thread of its own |
| `--spread TAG,TAG` | run.py | with `--parallel`: shares the scripts that give no tag among these |
| `--windows` | run.py, suite.py | plays on the Windows program under Wine (run.py needs `--ready`) |
| `--relink`, `--no-relink` | run.py, suite.py | run.py: link the Windows image again and end; suite.py: play on the one that is there |
| `--times` | run.py | counts the frames from each press to its finished screen and what they went on (needs `--ready` and every frame drawn) |
| `--pictures FOLDER` | run.py, suite.py | keeps one picture of each screen a press came to (run.py needs `--ready`) |
| `--look`, `--every-frame` | run.py | keeps the run's pictures, as PNG; reads every drawn frame's numbers (pixels lit, a checksum) and keeps no picture |
| `--preferences MODE` | run.py, script | what a run with a kept map cache does with the preferences the game left there: `reset`, `frozen`, `kept`; see [Map copies and preferences](#map-copies-and-preferences) |
| `--cache NAME` | script | keeps the game's map copies under `build/play/cache/NAME` from run to run |
| `--caches`, `--tags` | run.py | the cache and the link tag of each script in the order given, in place of its own (suite.py gives them) |
| `--seconds N`, `--tag TAG` | run.py, script | the run's time limit (300); the build it uses (`menus`; two runs at once need two) |
| `--online-loopback BASE[,OTHER...]` | script | turns the port's own network on, on this machine's loopback address, with this copy's port base first and the other copies' after it |
| `--game-start` | script | the script starts a game from a lobby on purpose |
| `--campaign` | script | with `--game-start`: the path goes through the campaign's menus on purpose |
| `--saves NAME`, `--saves-new NAME` | script | starts on the saves another path left; keeps this path's saves for one, empty at first |
| `--saves-given NAME` | script | starts on a copy of saves that no path makes: lay the `u` and `t` folders of kept saves in `build/menus/saves/NAME`, or for the Windows program in `build/menus/windows/saves/NAME`; the set leaves the path out while they are not there |
| `--saves-harm KIND` | script | with `--saves`: starts on a copy with one save damaged, the one in the last folder by name (`cut`, `empty`, `zero`, `bit`, `gone`, `unnamed`) |
| `--ends SCREEN` | script | the screen the path ends on, when it is not the main menu; `any`, or `dashboard:REASON` for one that leaves the game |
| `--env NAME=VALUE`, `--link-arg`, `--graphics`, `--port-opt`, `--every` | script | handed on to port/play/run.py (`--every` on run.py too) |
| `--copies N`, `--part PART` | suite.py | copies of the game at once (3); a part of the set: `menus`, `lobbies`, `games`, `campaign`, `link-games` |
| `--resume`, `--table`, `--list`, `--keep-cache` | suite.py | go on with the last set; its table as far as it went; the groups; leave the map copies for the next set |
| `--no-guard`, `--play-arg OPTION` | run.py | does not stop a run at a campaign screen or a game start; any other option of port/play/run.py |

## Map copies and preferences

At its start the game copies six maps to its cache drives, and the first level waits for them: minutes on a loaded
machine ([why](../../runtime/docs/files.md#the-copies-of-the-maps)). `--cache` keeps the copies from run to run. The
game's preferences lie beside them, and `--preferences` says what a run does with those:

- `reset` (the default) deletes them, so the lobby opens on the game's own defaults; the game then
  copies its maps again;
- `frozen` gives every run the preferences the first such run found, and the copies stay. Fill the
  cache with a path that leaves the default game type and map (suite.py takes
  `game-split-screen-statistics`): a list opens on what was played last, and a path that counts on
  another row goes wrong;
- `kept` leaves them as the last run left them.
