# The rules the harness plays by

What the harness does on its own, and the numbers it goes by. Distances are in the game's own units.

## Presses

The game reads the gamepad once for each frame it draws, and takes a press as it goes down, by the screen that is up at
that moment. A press is lost when no frame is drawn while it is down, or when it goes down before its screen is there. A
busy machine draws a menu frame every few seconds, so:

- **`--script-delay auto`**, the default, moves the whole script later by the title screen's time as measured in this
  machine's earlier runs (`build/winplay/title-times.tsv`), 5 s after the latest of the newest 12. A run whose first
  press the title screen cannot have taken is started again, twice at most. This needs a frame asked for (`--every`).
- **`--script-hold 8`** holds every press at least 8 s, so that it spans two frames.

The run reads a changed copy of the script; port/play's file stays as it is. `--then` puts a second script after the
first, `--then-repeat` repeats it to the time limit.

**Who plays the pad** (`--pad`): `script`, the program's own script reader, as port/play uses it; `follow`, the same
reader on a copy that it goes on reading, to which the harness adds lines while the run goes; `live`, the harness
itself, through a stand-in gamepad library built from port/runtime's test, whose record it writes. The answers below
need `follow`. A line's length is given in the game's own reads of the pad, or in its ticks where frames come fast, so a
push is equally long at any speed of the machine.

## The first two levels

Each answer goes on where the one before it ends.

- **`--answer-view`**: the second level asks the player to look up, down, up and down. Each answer is a few short taps
  of the look stick, judged by the level's own two counts (`--look-by counts`): once the view is 15 degrees past level
  the way asked, the test passes. A push held too long counts as a wish for inverted look, so taps end at the threshold.
  Then the player walks, in a widening square, until the next answer takes over.
- **`--answer-device`**: walks to the tutorial's control, stands before its front within 0.72 of its middle (the game
  switches it on only then), looks at it, and presses the action button until its device group reads 1.
- **`--answer-volume`**, **`--volume-next`**: walks back by the player's own path into the volume the level waits for
  next, is lifted to the next floor, and walks into the volume there. A ride ends the level.
- **`--answer-follow`** instead walks after the level's guide. It is not needed to get on.
- **`--answer-revert`**: should the player die there, the look tests come again and are answered again.

## What a level waits for (`--answer-level`)

From the third level on, one answer plays every level. A level's story goes on when its scripts' waits pass, and most
wait for the player's unit to stand in a box, a *trigger volume*. With `--scripts` the harness reads the script threads
as they run, and with them the volume each one tests.

- It goes for a waited volume, stands in it until no thread has tested it for three reads in a row, and takes the next.
- **Order.** With `goals` in the way file only those volumes are gone for, in that order. Without them a volume that has
  a way near the unit goes first, then the nearest.
- **Standing.** When the script that waited goes on to something else (a squad's end, a machine), the unit stands where
  the wait passed until that script waits for a volume again or ends, 600 s at most and longer while the script gets on.
  The game moves a machine only while a player sees its part of the level, so walking off can stop the story. From 75 s
  on the view is turned now and then for the same reason.
- **A squad's end.** When a script counts the living, the unit goes for them after 20 s, by straight pushes and then by
  planned ways. If nobody is found for 60 s it looks three times as far, and after 150 s it goes back to the checkpoint,
  but not where the next goal is a flight that is still too early.
- **A change of structure.** A level is made of parts, and a script may wait for another part to be the current one. The
  level's own table says which volume changes it, and the unit goes there.
- **To be out of a volume.** Some waits pass only with the unit outside. It walks the file's way, which ends outside.
- **A volume on an object** goes where the object goes. Its place is worked out as the game does it, and the wait is
  taken up while the object stands.
- **A wait that can never pass** (a block that always ends in false) is left alone and named in the report.
- **A set back.** When the game's clock falls, the level went back to a checkpoint. All waits are read anew, and the
  unit stands until its shield is whole before it walks on, unless it is hit there. When the count of trigger volumes
  changes too, it is another level. The fall at the end of a level's opening scene is no set back.
- **Nothing to go for.** On a level with goals, when no script has asked for one for 6 s, the unit joins a way on that
  begins at once (`onward V W 0`) and passes near it, each once after a set back. It goes back for its shield there too.

## Going there

1. **The way file's way**, when one of its places is within 6.0 of the unit at its height. It is joined at the nearest
   place, with every way of the file that leads into it before it.
2. **A planned way** (`--plan-ways`): `plan.py` reads the level's collision mesh from the running game and finds steps,
   drops and jumps to a place in the box. It costs 0.1 to 10 s. For a way to a weapon the floors of an object that
   carries a volume's box count too: an arena can be one. Loose crates and vehicles are not in the mesh; what stands on
   a leg that holds the unit is read from the game and kept clear of in the next plan. Four plans for a wait. A plan
   that is answered after the unit has left the place it was asked from is dropped and asked for again.
3. **A straight walk**, then **a search** over cells 1.0 wide (`--level-cell`), each open until a step into it fails,
   and a finer one near a box on another floor (`--level-fine`). The search ends as soon as the unit comes across the
   file's way.

A push is the move stick straight at the next place, as long as the distance needs by what earlier pushes moved the
unit. It is judged from the unit's own record and not from the camera, whose direction is as old as the last frame drawn
(`--camera-walk` goes by the camera). Three pushes that gain nothing lead one place back; after three such steps the way
is left. A unit that falls off a way goes on from the nearest place at its height.

**Doors** are machines, and no part of the mesh. The harness reads each door's state. At a shut one the unit stands
beside it for up to 25 s, since most open for a unit that is near. A way left at a door that stayed shut is taken up
again when the door opens. Where the file has another way (`or`), that one is tried. A door whose own flag says that it
opens for nobody (a script lets one of two go, by chance) is not waited at: the other way is taken at once.

**The clock.** A unit that does not get on for 240 s goes back to the level's checkpoint, by the game's own save and
quit; so does one that dropped 2.0 or more off its way where no way leads up again. Getting on is: a new place, the next
place of a way, a wait passed, a script that does something else, a fight, a weapon fetched. The clock stands still at a
door that a group keeps shut, for 900 s at one door. Three times in a row from one checkpoint at most; then it is let
be. `--no-go-back` turns this off.

## Fights

- **Who is an enemy**: a biped whose team is not at peace with the player's, by the game's own table of teams. On the
  sixth level the player's friends are others than on the levels before it, and the table knows. With a planner, only
  one that a free line reaches counts, checked every 0.4 s; without one, everybody near does.
- **When**: with one within 4.0, or within 6.5 after a hit, 7.0 for one with a shield. The walk stops. A way that is run
  does not stop for a fight unless it is blocked.
- **The aim** is by the game's own rule for the look stick (dead zone, curve, speed, the help near an enemy), read from
  the running game and worked backward ten times a second, with the enemy's own movement led. The view comes from the
  player's control record. A push lasts three frames at the least: the game holds the stick for the whole of one, and on
  a busy machine shorter pushes would swing the view to and fro.
- **Fire**: the trigger is held while the view is on the enemy, for a weapon that fires on while it is held. One that
  gives a shot a pull is pulled every 8 of the game's ticks, one that gives a few a pull every 13. The weapon's own
  definition says which it is; where that cannot be read, a magazine of 40 or fewer means pulls. A weapon that heats is
  let go at 0.6 of its most and fired again at 0.25. An enemy whose shield is down is finished first. Grenades go at a
  shielded enemy or a group, 2.8 to 7.5 away, three a fight.
- **Distance**: from an enemy with a shield the unit walks backward while it fires, since one stroke of such an enemy
  kills. One within 1.1 is struck when nothing is loaded.
- **Retreat** (`--no-retreat` turns it off): with a shield under 0.45 and no enemy within 3.0 the unit goes back along
  its own track to where its shield was last whole, or by a `cover` line's places, stands until it is whole again, and
  goes on. A track begins anew at a jump or a fall; one shorter than 4.0 is replaced by the way's own places, for 8.0.
  With nowhere to go back to the fight goes on.
- **Weapons**: the one in hand is changed when it is empty and loaded when nobody is near. With 40 rounds or fewer the
  unit goes to a weapon within 6.0, with 150 or fewer and nobody about to one within 14.0 by a planned way. One whose
  way is over 4.0 and more than three times as long as the weapon is away is let be: it lies on another floor. The game
  gives rounds to a unit that passes within 0.66 of a weapon of a kind it holds. It takes an item for free only when its
  own flag says so or a crate or a machine holds it. A charge counts as rounds, 80 when whole. A kind that is held full
  is not gone for, and a weapon with a charge that fires nothing in 4 s of the trigger (a blade) counts as empty and is
  not picked up again, but for a `cut` line.
- **Vehicles** that will pass near the unit are stepped aside from.
- **A door held open.** A door does not shut while a unit that is not marked dead is in its reach, and a script may wait
  for the shut door behind the player. When the unit itself is what holds it, it goes on into the volume, to a place out
  of reach. With the unit 20 s in a waited volume and an enemy at the open door, the enemy is gone for, 90 s at most,
  also one with nothing left of its body that only seems dead; then the unit goes back into the volume.
- **After** 60 s, or when nobody is within 4.0 and nothing has hit the unit for 8 s, the walk goes on; not while the
  shots still tell on somebody within 6.5, whose shield would be whole again at the next meeting.

**On board of an object** (`deck` lines) the fight has rules of its own, since its floors have edges: one post where
enemies come singly, no backing away and no retreat, the roof or a pillar to hide at while the shield fills, a grenade
down the slope to call those below, and down into the volume only when it is quiet.

**A switch** is used from within 0.7 with the view on it, the action button held for 10 reads: at a way's end by a `use`
line, in the middle of a way by a `press` line. After a `press` the harness looks at the level's machines nearby and
goes on once one has moved; if none does it presses again, 6 times at most.

**In the air** (`fly` and `board` lines). The unit walks to a vehicle by the `board` line's place that nobody drives,
takes its seat from behind, and flies along the `fly` line's places: the move stick ahead, the view on the next place,
by the same rule as the aim. At the last place it leaves the seat. Fights, retreats and waits stand still meanwhile.
While the wait that leads to a flight is too early (`after`) the unit stays by the vehicles and goes after nobody.
