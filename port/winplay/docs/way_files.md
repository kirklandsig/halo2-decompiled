# Way files

A way file gives [the automatic player](player_rules.md#going-there) routes and rules for one level.
Give `run.py` one `--level-way FILE` per file with `--answer-level`. See [the options needed
together](running.md#the-whole-campaign). If you give several files, each needs a different `level`
line. To resume with `--saves-from`, the first file needs both `level` and `start`.

Write one instruction per line in UTF-8. `#` starts a comment. `V` and `W` are trigger volume numbers,
`G` is the number of a script global and `S` is seconds. Tests read only the low byte of a global.
Write either `is` or `not` where the table says `is/not`. Square brackets enclose optional words.

Except on a `deck`, places are relative to `start`, with x forward, y left and z up. A walking point gives
the center of the player's character, the *unit*, about 0.35 above the floor. With no `start` the harness
uses the unit's center and heading once steady in the horizontal plane. After 10 s it gives up waiting.
The file checker uses `start 0 0 0 0` instead.

You can edit the file during a run. The harness checks the current file's modification time when choosing a wait,
searching or standing. It reads changes without resetting the frame. If it cannot read the new
file, it logs why and keeps the old rules.

| Line | What it says |
| --- | --- |
| `level N` | the file is for the level with N trigger volumes |
| `start X Y Z DEGREES` | the frame's origin and heading in the world. `0 0 0 0` is the world's own |
| `goals V V/W sN sN/V ...` | the volumes and structures to reach in order. `V/W` allows either volume, `sN` goes up to structure N and `sN/V` goes to N by volume V, even on a return |
| `way V  x y z  x y z ...` | the places to walk when a script waits for volume V; several lines go on from each other |
| `or V N  x y z ...` | another route to V if a door stays shut. Give a `way V` too. Number the alternatives from 1 without gaps. Repeat a number to continue that route |
| `run V`, `dash V` | run past enemies where possible, taking several places in one push. A dash can keep the stick over between pushes |
| `rest V  x y z` | pause at the nearest point within 1.0 if the run continues. Here and at the start of a run, wait up to 30 s for 95 percent shield, less if body and shield together drop by more than 0.05 or an enemy comes within 6.5 |
| `jump V  x y z` | jump from the previous point and crouch in the air. Copy the landing point's coordinates exactly from `way V` |
| `leap V  x y z [RUN]` | if over 0.5 from the landing, run about RUN (default 1.2) from the previous point, then jump. Copy the landing point's coordinates exactly from `way V` |
| `hold V  global G is/not N ... [most S]` | put other waits aside until the tests pass or the script stops asking for V, S seconds at most (default 900). The unit can still fight |
| `after V  global G is/not N ... [most S]` | until the tests pass or S seconds elapse (default 900), defer V and, with `goals`, goals of the same or later rank. The rule no longer applies once the player is known to be past V |
| `onward V W [S]` | start toward W after standing for V's script for S seconds (default 40). Zero starts the route inside V or as its wait passes. With `goals` it also lets the player [resume a nearby route](player_rules.md#what-a-level-waits-for---answer-level). With `fly W` the unit can board near `way W` before a script asks for W |
| `once V V ...` | with `goals`, skip each named volume once the unit has passed it or a later volume goal, even if another script asks for it |
| `over V  global G is/not N ...` | with `goals`, skip V while these script globals match, even if a script asks for it. This can mark progress made before a save |
| `edges V V ...` | on the way to V or standing after it, check footing against the track and marked ways before backing away or dodging a vehicle. After two blocked pushes, retry with an unmarked jump only if the point is over 0.15 higher |
| `stand V  x y z` | where to stand once the wait for V has passed. With `edges` and no `onward` for V, the unit can return to this spot nearby while it waits, for example on a lift without a rail |
| `stay V  x y z` | wait at the nearest point of the file's way for up to 300 s while a door further on is shut. For doors that the level's scripts open, not for one that opens when somebody comes near |
| `look V  x y z` | where to look while `after` defers V, or at `stand V` with `edges` and no `onward` |
| `use V  x y z` | a switch for V's wait. Use it when nearby with no route active |
| `press V  x y z` | a switch beside the way, used as the unit passes it |
| `board V  x y z ...`, `fly V  x y z ...` | `board` gives the places to look for a vehicle and `fly` the points to fly through. Each `fly V` needs a `board V` |
| `cut V [global G is/not N ...] A/B ...`, `blade V  x y z ...` | if the tests pass before V, approach and aim at nearby script object B to cut down A with a blade. Each `cut V` needs a `blade V` giving the places to look for blades. With several places, look for the same kind of weapon within 1.5 of at least two |
| `deck V X0 Y0 Z0 X1 Y1 Z1` | the lower and upper corners of the box that counts as on board, in the moving object's own coordinates |
| `deck V WORD x y z ...` | in those same coordinates give `post` for the fighting position and `down` for the route to V. Both are required along with the box. Other words are `call`, `roof`, `off`, `hide`, `face` and `foot`. See [a complete example](../ways/level-05.txt) |
| `cover V X0 X1 Y0 Y1 [Z0 Z1]  x y z ...` | a retreat starting in this box follows these places toward cover, whatever the target volume |
| `avoid V X Y R` | the search skips cells centered in this circle. The planner charges extra for steps there |
| `hole X Y Z R` | mark a hole of radius R in the floor at height Z. The player can steer an untimed first step around its rim, even during a retreat or a fetch |

**Checking a file.** This command examines a file's `way` lines against the level's floors, with no game
running.

    python3 port/winplay/plan.py --check FILE --data DATA

`FILE` is a way file with a `level` line. `DATA` is the folder containing `maps`. The check skips `or`
routes. For each `way` route it chooses the part of the level where the fewest legs fail. Look for
`each can be walked` or the numbers of legs the planner cannot finish without a long detour.

The check probes for any collision surface near each point and 0.25 to either side along the world's x and y axes.
A lift or a jump can explain a warning. It lists weapons within 3.0 of a leg. Places and legs
are numbered from 1.

**Ways asked for.** With `--plan-ways` and a way file, put up to 40 requests in
`build/winplay/NAME/plan-now`, one `FROM TO` per line. Each end is a volume number or `X,Y,Z`
in the way file's coordinates. `FROM` may also be `here`, the unit's last recorded place. A volume
number as `FROM` takes x and y from the box's center and z from its starting corner plus 0.6.

    here 26
    26 12,4,0.35

Once it has a frame and a unit, the harness removes the request file and appends answers and errors
to `plan-now.txt` there. Look for `whole`, the horizontal distance left or an error. Copy the points into
a `way V` line for the destination volume, leaving out the words in parentheses. For each point marked
`(jump)`, copy its three coordinates again on a `jump V` line.
