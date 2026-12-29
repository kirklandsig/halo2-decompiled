# Way files

A way file gives [the automatic player](player_rules.md#going-there) routes and rules for one level.
Give `run.py` one `--level-way FILE` per file with `--answer-level`. See [the options needed
together](running.md#the-whole-campaign). If you give several files, each needs a different `level`
line. To resume with `--saves-from`, the first file needs both `level` and `start`.

Write one instruction per line in UTF-8. `#` starts a comment. `V` and `W` are trigger volume numbers,
`G` is the number of a script global and `S` is seconds. Write either `is` or `not` where the table
says `is/not`. Square brackets enclose optional words.

Places are relative to `start`, with x forward, y left and z up. A walking point gives the centre of the
player's character, the *unit*, about 0.35 above the floor. With no `start` the running harness uses the
first steady reading of the unit's centre and direction. The file checker uses `start 0 0 0 0` instead.

You can edit the file during a run. The harness reads it again when it changes. If it cannot read the new
file, it logs why and keeps the old rules.

| Line | What it says |
| --- | --- |
| `level N` | the file is for the level with N trigger volumes |
| `start X Y Z DEGREES` | the frame: the player's start and which way it faces. `0 0 0 0` is the world's own |
| `goals V V/W sN sN/V ...` | the volumes the story leads through, in order. `V/W`: either will do; `sN`: the level's structure N; `sN/V`: structure N by volume V, for a level that goes back to one it has left |
| `way V  x y z  x y z ...` | the places to walk when a script waits for volume V; several lines go on from each other |
| `or V N  x y z ...` | another route to V if a door stays shut. Give a `way V` too. Number the alternatives from 1 without gaps. Repeat a number to continue that route |
| `run V`, `dash V` | run past enemies where possible, taking several places in one push. A dash keeps the stick over between pushes |
| `rest V  x y z` | pause here on a run for the shield to fill. Both here and at the start of a run the wait ends after 30 s at most, sooner if hit or an enemy comes near |
| `jump V  x y z` | jump to this point of `way V` and crouch in the air (a step up of 0.9 to 1.3). Copy the point's coordinates exactly |
| `leap V  x y z [RUN]` | run from the previous point for a distance of RUN (default 1.2), then jump over a gap. Copy the landing point's coordinates exactly from `way V` |
| `hold V  global G is/not N ... [most S]` | the unit stands, and goes for nothing else, until these script globals read so, S seconds at most (default 900) |
| `after V  global G is/not N ... [most S]` | put off V until the tests pass or S seconds have elapsed (default 900). With `goals`, put off goals of the same or later rank too. Earlier goals can still be pursued |
| `onward V W [S]` | after S seconds (40) of a stand for V's script, on by the way to W; with 0, from inside V's box at once. Where no script waits for the next goal, the level's story has to be walked by such lines. A W with a `fly` line is flown to, though no script asks for it yet |
| `once V V ...` | with `goals`: skip each named goal once the unit has passed it or a later goal, even if another script asks for it |
| `over V  global G is/not N ...` | with `goals`: the goal V is past once these script globals read so, though a script asks for it: a run from a save has not seen it pass |
| `edges V V ...` | on the way to V, and in a stand after it, the unit backs away from an enemy or steps aside from a vehicle only to where it or the way has been: there are edges beside the floor. A push that gained nothing is made again with a jump there only at a place that is higher, since a jump on to a window's sill ends outside it |
| `stand V  x y z` | where to stand once the wait for V has passed. With V in an `edges` line too, the unit goes back there and stays while every other wait is too early or none is asked for: a lift's plate with no rail, a door's cover beside a ledge under fire |
| `stay V  x y z` | while a door further on is shut the unit comes no nearer than this place, 300 s at most. For doors that the level's scripts open, not for one that opens when somebody comes near |
| `look V  x y z` | while the wait for V is too early the view rests on this place |
| `use V  x y z` | a switch to operate at the end of the route to V |
| `press V  x y z` | a switch beside the way, used as the unit passes it |
| `board V  x y z ...`, `fly V  x y z ...` | `board` gives the places to look for a vehicle and `fly` the points to fly through. Each `fly V` needs a `board V` |
| `cut V [global G is/not N ...] A/B ...`, `blade V  x y z ...` | before walking on to V, cut down script object A with a blade from the position of script object B. Each `cut V` needs a `blade V` giving the places to look for blades. If it gives several places, a weapon of the same kind must lie at two of them |
| `deck V X0 Y0 Z0 X1 Y1 Z1` | the lower and upper corners of the box that counts as on board, in the moving object's own coordinates |
| `deck V WORD x y z ...` | in those same coordinates give `post` for the fighting position and `down` for the route to V. Both are required along with the box. Other words are `call`, `roof`, `off`, `hide`, `face` and `foot`. See [a complete example](../ways/level-way-3.txt) |
| `cover V X0 X1 Y0 Y1 [Z0 Z1]  x y z ...` | from inside this box a retreat goes by these places, out of the enemies' sight |
| `avoid V X Y R` | the search keeps out of this circle, and the planner goes round it where it can |
| `hole X Y Z R` | a hole within R of a place on a floor of height Z: a push whose first step would lead over it, in a retreat or a fetch too, is turned to pass by its rim |

**Checking a file.** This command examines a file's `way` lines against the level's floors, with no game
running.

    python3 port/winplay/plan.py --check FILE --data DATA

`FILE` is a way file with a `level` line. `DATA` is the folder containing `maps`. The check skips `or`
routes. For each `way` route it chooses the part of the level where the fewest legs fail. Look for
`each can be walked` or the numbers of legs the planner cannot finish without a long detour.

The check also probes for a floor at each point and 0.25 to either side along the x and y axes.
A lift or a jump can explain a warning. It lists weapons within 3.0 of a route. Places and legs
are numbered from 1.

**Ways asked for.** During a run with `--plan-ways`, put up to 40 requests in
`build/winplay/NAME/plan-now`, one `FROM TO` per line. Each end is a volume number or `X,Y,Z`
in the way file's coordinates. `FROM` may also be `here`, the unit's current place. A volume number
as `FROM` starts the route in the middle of the box, 0.6 above its floor.

    here 26
    26 12,4,0.35

The harness removes the request file and appends answers and errors to `plan-now.txt` in the same
folder. Look for `whole` or how far the route fell short. Copy the points into a `way V` line for
the destination volume, leaving out the words in parentheses. For each point marked `(jump)`, copy
its three coordinates again on a `jump V` line.
