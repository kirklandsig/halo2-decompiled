# Way files

A way file is plain text with one line for each thing the harness should know. `#` begins a comment. Places are three
numbers, x forward, y left and z up, in the frame of the level's `start` line; each is a place of the unit's centre,
0.35 over the floor. A file is for one level, known by its count of trigger volumes. `--level-way` is given once for
each file. A file changed while a run goes on is read again before the next wait.

| Line | What it says |
| --- | --- |
| `level N` | the file is for the level with N trigger volumes |
| `start X Y Z DEGREES` | the frame: the player's start and which way it faces. `0 0 0 0` is the world's own |
| `goals V V/W sN sN/V ...` | the volumes the story leads through, in order. `V/W`: either will do; `sN`: the level's structure N; `sN/V`: structure N by volume V, for a level that goes back to one it has left |
| `way V  x y z  x y z ...` | the places to walk when a script waits for volume V; several lines go on from each other |
| `or V N  x y z ...` | the Nth other way to V, for when a door on the way before it stays shut |
| `run V`, `dash V` | the way is run: several places a push, no fight, begun with a whole shield. A dash keeps the stick over between pushes |
| `rest V  x y z` | on such a way, a place to stand at until the shield is whole |
| `jump V  x y z` | the leg to this place is a jump, crouched in the air: a step up of 0.9 to 1.3 |
| `leap V  x y z [RUN]` | the leg to this place is a run of RUN (1.2) and a jump over a gap |
| `hold V  global G is/not N ... [most S]` | the unit stands, and goes for nothing else, until these script globals read so, 900 s at most |
| `after V  global G is/not N ... [most S]` | the wait for V is too early until then; the others are gone for |
| `onward V W [S]` | after S seconds (40) of a stand for V's script, on by the way to W; with 0, from inside V's box at once. Where no script waits for the next goal, the level's story has to be walked by such lines. A W with a `fly` line is flown to, though no script asks for it yet |
| `once V V ...` | goals that are gone for once, whichever script asks for them again |
| `over V  global G is/not N ...` | the goal V is past once these script globals read so, though a script asks for it: a run from a save has not seen it pass |
| `edges V V ...` | on the way to V, and in a stand after it, the unit backs away from an enemy or steps aside from a vehicle only to where it or the way has been: there are edges beside the floor. A push that gained nothing is made again with a jump there only at a place that is higher, since a jump on to a window's sill ends outside it |
| `stand V  x y z` | where to stand once the wait for V has passed. With V in an `edges` line too, the unit goes back there and stays while every other wait is too early or none is asked for: a lift's plate with no rail, a door's cover beside a ledge under fire |
| `stay V  x y z` | while a door further on is shut the unit comes no nearer than this place, 300 s at most. For doors that the level's scripts open, not for one that opens when somebody comes near |
| `look V  x y z` | while the wait for V is too early the view rests on this place |
| `use V  x y z` | a switch at the way's end that sets going what carries the unit on |
| `press V  x y z` | a switch beside the way, used as the unit passes it |
| `board V  x y z ...`, `fly V  x y z ...` | where vehicles stand that the way to V is flown in, and the flight's places |
| `cut V [global G is/not N ...] A/B ...`, `blade V  x y z ...` | things that hang there and that only a blade takes anything from: script object A, struck from where script object B is. They are struck down before the walk to V goes on. The second line says where such blades lie; with more places than one, only a kind of weapon that lies at two of them counts as a blade |
| `deck V ...` | the box and the places of a fight on an object that moves, in that object's frame |
| `cover V X0 X1 Y0 Y1 [Z0 Z1]  x y z ...` | from inside this box a retreat goes by these places, out of the enemies' sight |
| `avoid V X Y R` | the search and the planner keep out of this circle |
| `hole X Y Z R` | a hole within R of a place on a floor of height Z: every push that would lead over it, in a fight, a retreat or a fetch too, is turned to pass by its rim |

**Checking a file.** `plan.py --check FILE --data DATA` reads the user's own copy of the level in place, with no game
running, and prints numbers only: the legs that cannot be walked on the level's floors, the places with no floor or an
edge within 0.25, and the weapons that lie within 3.0 of the way, with how near it passes. It takes 10 to 40 s. Jumps,
leaps, and legs over machines and objects are listed as legs that cannot be walked, and should be. A place on a lift's
platform is listed as one with no floor.

**Ways asked for.** With `--plan-ways` a file `plan-now` in the run's folder is answered in `plan-now.txt`. Each line is
`FROM TO`, each a volume's number or `X,Y,Z`; FROM may be `here`. The answers are places ready for a way file.
