# The options

Every option of `run.py` and `suite.py` in `port/menus/`, the four settings they read from the environment, and what a
script can ask for by itself.

"Script" in the second column means that the script's file can carry the option, on a line that begins with `# menus:`.
Where both give a value, the script's is used.

| Setting | Where | What it does |
| --- | --- | --- |
| `HALO2_PORT_DRIVE_D` | environment | the image of your disc, or the folder with the game's data (for the Windows program only the folder); `--data` on run.py and suite.py is the same |
| `HALO2_PORT_XBE` | environment | your copy of the game's executable, for the paths that start a game |
| `HALO2_PORT_WINPLAY_PREFIX` | environment | the Wine folder of the Windows runs, so that two people's runs do not wait for each other ([what it is](../../winplay/docs/running.md#what-a-run-is)) |
| `LP_NUM_THREADS` | environment | the threads the software renderer draws with; suite.py sets 4 when it is unset. Set it for run.py too when more than one copy plays |
| `--ready SECONDS` | run.py, suite.py (90) | the runner makes each press itself, once its screen and row are up, waiting up to SECONDS (5 to 600); see [Presses that wait](writing_a_path.md#presses-that-wait) |
| `--draw-frames WHAT` | run.py, suite.py (1s) | the port draws only one frame in N (`3`) or one in so many seconds (`1s`, 5 s at most); the game itself plays every frame |
| `--pace FACTOR` | run.py, suite.py | every wait and hold of the script times FACTOR (0.05 to 1). suite.py takes 0.1 for one copy with no game, 0.15 for the others, 0.25 for a path that it plays again |
| `--parallel` | run.py | plays the scripts of each link tag in a thread of its own |
| `--windows` | run.py, suite.py | plays on the Windows program under Wine (run.py needs `--ready`) |
| `--relink`, `--no-relink` | run.py, suite.py | run.py: link the Windows image again and end; suite.py: play on the one that is there |
| `--film-decoder FOLDER` | run.py, suite.py | with `--windows`: puts [the films' decoder](../../library/docs/movies.md#the-windows-decoder) from FOLDER beside the program, if it is not there; without a decoder there, or in the Windows system folder, the program shows none of the game's films |
| `--times` | run.py | counts the frames from each press to its finished screen and what they went on (needs `--ready` and every frame drawn) |
| `--pictures FOLDER` | run.py, suite.py | keeps one picture for each press, of the screen it came to or of the level itself (run.py needs `--ready`) |
| `--look` | run.py | keeps the run's pictures, as PNG |
| `--preferences MODE` | run.py, script | what a run with a kept map cache does with the preferences the game left there: `reset`, `frozen`, `kept`; see [Map copies and preferences](#map-copies-and-preferences) |
| `--cache NAME` | script | keeps the game's map copies under `build/play/cache/NAME` from run to run |
| `--caches`, `--tags` | run.py | the cache and the link tag of each script in the order given, in place of its own (suite.py gives them) |
| `--seconds N`, `--tag TAG` | run.py, script | the run's time limit (300); the build it uses (`menus`; two runs at once need two) |
| `--online-loopback BASE[,OTHER...]` | script | turns the port's own network on, on this machine's loopback address, with this copy's port base first and the other copies' after it |
| `--game-start` | script | the script starts a game from a lobby on purpose |
| `--campaign` | script | with `--game-start`: the path goes through the campaign's menus on purpose |
| `--saves NAME`, `--saves-new NAME` | script | starts on the saves another path left; keeps this path's saves for one, empty at first |
| `--saves-harm KIND` | script | with `--saves`: starts on a copy with one save damaged, the one in the last folder by name (`cut`, `empty`, `zero`, `bit`, `gone`, `unnamed`), or there twice (`twin`) |
| `--ends SCREEN` | script | the screen the path ends on, when it is not the main menu; `any`, or `dashboard:REASON` for one that leaves the game |
| `--env NAME=VALUE` | script | a setting of the port's for this path's program |
| `--every SECONDS` | run.py | how often the newest frame is kept (3) |
| `--copies N`, `--part PART` | suite.py | copies of the game at once (3); a part of the set: `menus`, `lobbies`, `games`, `campaign`, `link-games` |
| `--resume`, `--table`, `--list`, `--keep-cache` | suite.py | go on with the last set; its table as far as it went; the groups; leave the map copies for the next set |
| `--no-guard`, `--play-arg OPTION` | run.py | does not stop a run at a campaign screen or a game start; any other option of port/play/run.py |
| `--check`, `--dry-run`, `--table-only` | run.py | plays nothing: checks the scripts' format; prints each run's command; writes the tables again from the last runs |
| `--clean` | run.py | plays nothing: deletes port/play's pictures, scratch folders, kept saves and floor grids, and the map copies that no run is using |

## Map copies and preferences

The game has room for six map copies on its cache drives and makes each when it needs that map. A lobby or a level
waits for its own: minutes on a loaded
machine ([why](../../runtime/docs/files.md#the-copies-of-the-maps)). `--cache` keeps the copies from run to run. The
game's preferences lie beside them, and `--preferences` says what a run does with those:

- `reset` (the default) deletes them, so the lobby opens on the game's own defaults; the game then
  copies its maps again;
- `frozen` gives every run the preferences the first such run found, and the copies stay. Fill the
  cache with a path that leaves the default game type and map (suite.py takes
  `game-split-screen-statistics`): a list opens on what was played last, and a path that counts on
  another row goes wrong;
- `kept` leaves them as the last run left them.

**Languages on one cache.** Japanese, Korean and Chinese have fonts of their own, which the game copies to the cache
drive in place of the others. Its preferences say which ones are there. `frozen` puts older preferences back, so after a
run in one of these languages the next run in any other shows no text at all. Play them with a `--cache` of their own.
