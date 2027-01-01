# The campaign, level by level

Use this page to follow a goal in `drive.log` or change the way the driver
gets there. The driver tells levels apart by their counts of trigger volumes.
A volume is a box in which a level's script looks for a player. A global is
a value the scripts share. A device can be a door, lift or control. A structure
is a part of the level the game loads together.

Scripts, devices, globals and volumes are numbered within each level. The table
gives the number added to a volume to make a goal. Where `drive.log` says
`inside volume 4013`, read volume 13 of the seventh level.

For `resume=4013` read `--drive-opt resume=4013`. This tells the driver which
goal to begin with. In the single player's level list the right level must
already be selected. See [Runs from a kept save](driver.md#runs-from-a-kept-save).

For places see [the driver's log](driver.md). Heights given here for the sixth
and seventh levels are world heights, 1.57 above those in the log.

To read the level's own scripts, add `--link-arg=--script-body=all` to the
[example with `--drive`](../README.md#running-it). At the end of the run look
in `build/play/walk/script-bodies.txt`. Replace `walk` if you changed `--name`.
With [link.py directly](../../link/docs/running.md), give `--run SECONDS`,
`--sample SECONDS` and `--script-body all`. Look beside `run.txt`.

| Level | Volumes | Goals in `driver/levels/` | Begin it with |
| --- | --- | --- | --- |
| first | 0 | none: a scene that ends by itself | `campaign.txt` |
| second | 7 | none: `level2.py` answers its tests | `tutorial.txt` |
| third | 52 | `level3.py`, the volumes' own numbers | `tutorial.txt` or `resume=27` |
| fourth | 132 | `level4.py`, the numbers + 1000 | `resume=1079` |
| fifth | 117 | `level5.py`, + 2000 | `resume=2003` |
| sixth | 123 | `level6.py`, + 3000 | `resume=3003` |
| seventh | 130 | `level7.py`, + 4000 | `resume=4013` |
| eighth to fifteenth | 121, 112, 107, 79, 143, 75, 74, 81 | `later.py`, + 5000 to + 12000 | the level before, or `resume=` its first goal once a profile has come to it |

## The first and the second level

`campaign.txt` makes its last press at the choice of difficulty. Use
`--script tutorial --drive` to play on. The driver normally skips the first
level's scene with A. The second begins by itself. Its first script (76)
takes the player through these tests:

1. **Four look tests** (scripts 61 and 62): up, down, up, down. A push has to
   begin after its test began and end before the next one does, 12 to 29 ticks
   later. An early push can reverse the look direction. Holding a push into
   the next test resets the count. The driver watches which test script 76
   is waiting in and pushes the stick up for 61 and down for 62.
2. **A walk test** and **a test of the place**: within 2.5 of a mark behind a
   console 5 away, round a table and a row of crates.
3. **The control's test** (script 70). The control has no power until the unit
   has stood in volume 5, a box 0.72 wide in front of it. It is then used by
   looking at it from its front, near enough, with the action button.
4. **The lift** (volume 0) and, on the level above, **volume 3**. A car then
   takes the unit to the level's end.

With `--drive`, `tutorial.txt` also hands the driver the walks
into volumes 5, 0 and 3. A walk timed in ticks can end a few tenths off,
enough to miss volume 5.

The next `level5 mark` in `tutorial.txt` begins play in the **third** level.
The runtime has counted the menus, the first and second levels, the third
level's opening scene and the start of play after that scene.

## The third level

| Goal | What it waits for, and what is known of the way |
| --- | --- |
| 27, 28, 12 | the first rooms. The goal `"device"` between 28 and 12 waits in 28 for a device to come down. On the ramp in 12 the driver waits for global 21, then until global 19 is set, global 37 is clear or 3,000 more ticks pass |
| 13, 7, 8, 9, 10 | rooms and a stair with an open west side. 9 and 10 belong to script 338 |
| 0, 15 | the structure switch 0 to 2. Script 341 begins in 15, inside 0's box and a little smaller, not at the switch |
| 45, 16 | script 341's waves, behind device 418, a door above the floor; then the game saves |
| 46 | script 344's waves; devices 415 and 416 are free 900 to 1,300 ticks later |
| 2 | the switch 2 to 0, down a ramp through device 416, which shuts behind the unit |
| 43, 42, 17 | the driver fights squads 61 and 62 only within arm's reach until device 445 or 446 is at least 0.3 open |
| 17 | a floor up a stair; its doorway is held against the eleven or twelve that come. Two rows of weapon racks stand there (`ARMS_17`) |
| 41, 40, 39 | 39 is on a platform 1.5 up. For the jump to the stair's landing, `WAYS[39]` gives the run-up at (31.9, -58.5) and the jump toward (31.9, -60.4) |
| 18, 24, 19, 20, 32, 34 | the lower floor to a lock (devices 440 and 439) |
| 35 | outside, over an edge at half a stick onto a ledge 1.5 wide with nothing beside it, by the door's middle |
| 4 | the switch 0 to 3, reached at a run |
| 29, 21 | a flying group has to be down to 0.35 of its strength before device 424 opens; then a platform that goes up again after 400 ticks |
| 31, 26 | the hall past 21: two platforms with a gap between them. What joins them is the moving arm of a big gun (device 412). Volume 48 under the way kills |
| 22, "last" | the lift goes down 15, to 27 below the start; the last group of eight stands at its foot, with weapons beside it |
| "end" | the closing scene, 5,223 ticks unless skipped |

## The fourth level

- **The yard.** The driver stands at `YARD`, inside both 79 and 67. Script 377
  looks for the player in 67. `HUNTS` gives routes to enemies that stay back.
  `ARMS_YARD` gives one route to weapons on the floor and two up the west ramp.
- **The gate** opens once the waves are over and the player has it in view, within 30
  degrees of the point marked by cutscene flag 3. Two strong enemies come out.
  Shots from the front do little harm. No script waits for them to die, so the
  unit runs past them.
- **On foot** to volume 43, section by section; each has a script that waits in one of
  its volumes and sets a global (`TOLD`). Marksmen stand round the crossing at 19
  and 23 and as far as 29: that stretch is run through.
- **By vehicle** from volume 43 to the end (`ROAD`). At 84 script 180 wakes
  the last section's script (178), which waits for 63, 69, 62 and 64 in turn.
  Script 412 ends the level at 65. Watch for containers before volume 50,
  a machine at 52, crates at 57, 58 and past 98,
  lips in the floor (`SLOW`), and a big vehicle at the last tunnel's end, where the unit
  gets out and walks round it (`LAST_GAP`).

## The fifth level

- **The long road** (660, `ROAD`) is driven in the empty vehicle at the start. On foot
  it is three times as slow, passes two squads, and has a hole at x 404 to 408.
- **The streets** past volume 114 have two steps: a ramp taken from the west, and a
  jump. A group at the south end of the street with volumes 69 to 72 sees all of it but
  the northwest corner (`COVER_STREET`). The way to volume 23, with a drop of 3.3 on it,
  is run: marksmen and the walking platform look down on it. **The yard before volume
  24** is fought for while the unit has rounds. At the entrance the unit tries
  to take the weapon with six explosive rounds. The two enemies there stand up
  to almost anything else. A vehicle with a crew of three crosses the yard.
  Script 356 keeps two of the crew alive until the vehicle has crossed, then
  makes them get out.
- **The hall before volume 29** is crossed at a run. At goal 2032 the unit
  waits in a niche for global 26, which opens the door beyond volume 29.
  The driver waits at most 9,000 ticks. A vehicle that comes through the hall sees into almost all of the
  niche, so the unit crouches in its northwest corner behind a low wall (`SHELTER`,
  `CROUCHED`) and does not fire at the crew. There is no way back through the hall. The
  doors on the deck open on global 33.
- **The bridge** is open on one side. After volume 66 the unit heads back toward
  `PASSAGE` until global 18 says the walking platform has stopped.
- **The jump onto the platform** normally starts at `LEDGE` (1077.3, 637.4, -7.17).
  If the unit is within 0.5 of the ledge's height, `at_rim` brings it within 0.35 of the
  chosen spot before the jump. From farther back the jump falls short. A friend in the way can
  stop the jump too.
  If the unit is at the rim more than 0.35 and at most 3.9 west of `LEDGE` and near enough to
  jump, `free_rim` first checks the rim just there. It then tries `LEDGE` and two spots
  farther west (`BESIDE_LEDGE`), clear of the crates and the mounted gun there. If a push
  toward a spot moves the unit less than 0.1, the driver skips it in that list for 600 ticks.
  If no spot is clear, `free_rim` returns `LEDGE`.
- **The platform** is script object 102. Volumes 84, 85, 86 and 116 move with it.
  The unit fights the upper crew, goes down into 85, then returns to the front.
  Script 263 places a second crew below. `call_up` in `level5_platform.py`
  draws them up with a shot or a grenade down the slope. The driver avoids
  firing a bursting weapon on deck. There is no checkpoint between crews.
  Global 3 marks the end of the fight.

## The sixth level

A tower, gone down from its top floor (z 75) to its lowest (z 26.5). The unit plays for
the other side here, so other teams are its friends (`FRIENDS`).

- Two opening scenes, each normally skipped with the A button. The unit begins with a blade in
  hand.
- **A lock** (volume 5) whose first door stays open for whoever is near it: the unit
  stands at its far end.
- **Narrow floors with nothing beside them**, down to a lift (222) that goes by the
  action button. Its position reads 0 up and 1 down. The control answers only a unit
  that looks at it, so the view is turned to it before each press. Enemies come up by it while
  the unit waits there. The passage to its east is out of their sight (`COVER_LIFT`).
- **The room at its foot** has a control to be used before the later waves come (script
  313). It works only for a unit that looks at it. Once the control has been
  used, a unit low on ammunition can reach the weapon in the middle of the
  room from either side (`ARMS_ARENA`). With both weapons empty it goes
  even under fire. A strong enemy can kill it with one blow through a full
  shield. So from the open middle the unit fires even at enemies that have
  yet to see it (`AMBUSH`).
- **The lower halls** (volumes 47 to 71). The game may make its checkpoint in the
  doorway before the ramp hall (volume 54), in view of seven enemies. On either side of
  it a passage lies out of their sight (`COVER`), behind a doorway less than 0.8 wide
  (`LEADS`). Its far end drops off into nothing. Out of there a dry unit goes to the
  weapon in the hall's west end. Then a room whose gallery has two doors, one of which
  opens at random: each is stood before in turn.
- **A flight** (`FLIGHT`) from there to a landing. Script 383 asks once whether the unit
  is in volume 80 and then waits 9,400 ticks at most before it sets global 27. So the
  vehicle dips into 80, goes back to the room where nobody shoots, and lands when the
  global is set. Some twenty hold the landing, so the unit runs through to volume 121,
  which ends the level.

## The seventh level

The same tower, from the landing's door in.

- **A corridor** to volume 13 with two walls across it, each open at one end.
- **The first room** (volume 14). The driver goes on when script 171 ends,
  script 168 is running or the far door (370) is at least half open
  (`in_first_room`). Weapons with a whole charge lie there. The unit has
  a blade and one gun.
- **The passage** to the shaft: of its three aisles the middle one is half shut. A
  gangway 1.9 wide goes on from it over the shaft to the lift: a fight's steps stay in
  its middle, and no weapon is fetched there or beyond it.
- **The lift** (385), 11 by 9.5, goes down in six steps once the unit steps
  aboard. It keeps going if the unit steps off. So the unit first fights
  from the passage, aiming to clear the lift before boarding.
  Once aboard, each step in a fight must end on the lift's plate. The curb
  round the plate has openings to the west, south and east, each with a sill
  0.3 lower. A unit that slides onto a sill jumps back toward the middle at
  once (`off_the_lip`). A control stands in the middle of the plate.
- **A bridge** 2.0 wide leads to the west side hall, whose weapons a unit with nothing
  left runs for.
- **The hall under the ledge** (volume 21): a jump 2.0 down, with no way back up. The
  unit's stand is an alcove at the north end (`YARD`). Script 224 sends the waves and
  then frees the south door (367).
- **The room between two doors** (volume 22). Script 208 waits until every player is in
  it and door 367 has shut again, goes over to another structure, and frees door 356 on
  the south side. So the unit stands clear of the first door, in a corner beside the
  second (`DOOR`): the doorway is seen from 17 away. The squads beyond are of two sides
  and fight one another. Unless already past the door, the unit waits at least 300 ticks
  after the door is free and leaves when its shield has recovered.
- **Round the core**: a passage (24), then two ways to its south side, by the west (26,
  29, 30) and by the east (25, 27, 28), each with squads that are placed as the player
  comes into its volumes. The driver takes the west one, up a ramp from z 20 to 25, and
  so never meets the east's. Volume 31, where both meet, ends the reinforcements. The
  level keeps no weapon on the way: what the unit fires there it brings or takes from
  the fallen.
- **The core** (from volume 32): script 252 places two squads in it and waits until both
  have fallen (`core7`). A scene follows, which leaves the unit inside on the lower
  floor, and the game makes a checkpoint.
- **The core's upper floor** (volume 35, z 30) is reached through the middle and up two
  ramps, round a post between them. Until a player is there script 251 sends squads 60
  to 63, up to 25 of them, from a room to its north, whose door (387) opens from inside
  only. Three that fly (squad 66) come down the shaft: the driver passes them by, and
  does not fire on its way to the lift (`NO_PASSING_SHOTS`), for a step of a fight there ends on
  the floor below.
- **The core's lift** (372): its plate comes down to a ramp from the upper floor once a
  player has been on that floor, and goes up by the control on it (360, `ride7`),
  through volume 46, to about z 93, where the game makes a checkpoint. The control
  answers from 0.95 away, not from 1.05.
- **The top floor** (script 274, `cut7`): a plate in the middle, a ring round it 1.5
  higher, three necks between the two, and nothing below. It is one object (392), hung
  from a point 22 over it by three parts (378 to 380). Only a blade harms them; each has
  a mark on it (objects 93, 92 and 91), and three blades lie there. The driver fetches
  one and chooses the mark with the shortest route over the floor. `WEB`
  gives the crossings with the floor at rest. At the narrowest places the
  unit has 0.2 to spare. Three blows cut a part. The cut throws
  the unit straight away from the mark at five times its run, and it slows down only bit
  by bit (`biped_apply_damage_impulse` marks it as slipping). So it strikes from a place
  beside the mark and farther out (`STANDS`), where the wall behind the ring stops it.
- **The floor swings with each cut**, and nothing harms the other parts until global 30
  is set again. With two cut it hangs 3.7 to the side and 10 degrees over, so every way
  is turned by the matrix the game keeps for the object (`swung`), and is walked in
  steps of 14 ticks at most.
- **The fight there** is won with the blade: five at once, up to ten more a round, and
  up to eight that fly. The unit waits for them where the floor is wide: in the middle
  before the first cut, at the last mark after the third. `strike` picks the
  nearest enemy within 1.0 at the unit's height. It uses the B button for
  the blow. The trigger makes the unit leap at the enemy and can carry it
  over the edge. The blade stays in hand, for a change of weapon takes 60 ticks. The game may
  make no checkpoint before the unit is down again.
- **Down again** (`down7`): after the third cut global 3 is set, and another object
  (393) carries the floor, 2.5 lower. The lift's plate waits at that height, and its
  control (361) has power once the floor has stopped.
- **The core once more** (`core8`): script 278 places five squads there, but volume 49
  behind the open north door begins the next script, which takes them away: so straight
  to that door. Then 10 down a shaft (`fall7`), and round under the core to its south
  side (volumes 50, 51), between the pillars and the outer wall. To keep
  enemies from pushing it off, the unit stops for up to 600 ticks to shoot
  those within 4 at its height that can see it (`clears_landing`).
- **Before volume 53** squad 87 waits with blades, and one blow of theirs ends a unit
  with a full shield. They are fought from afar. No step of that fight may leave the
  landing (`under_core`), and what blocks a step is not jumped at there (`brink`).
- **The flight.** After the unit enters volume 53, a scene puts it in a flying vehicle,
  sometimes before the driver registers the entry. The unit flies it low along a line
  (`FLIGHT`) to the hall of the building the sixth level ends in (`fly7`, to volume 54),
  at full speed: flown slowly the vehicle climbs, and comes to rest on a beam. A scene
  takes the unit out there.
- **Up through that building** from volume 57 to 83 (`UP`), along the sixth
  level's way in reverse, to the last fight (`boss7`). More enemies come as a
  fight goes on, so the unit runs through. Before 67 it skips the wait if already at world
  height 28.8 or higher. Otherwise it leaves from within 2 of `RAMP_LEE` after 1,200 ticks
  including the walk back, or after 120 if squads 109 and 110 are gone and its shield has
  recovered. It fights whoever
  shoots at it from the first landing, and some twenty small creatures that come
  down from there ([Swarms](driver.md#the-drivers-rules)). Those also bring back
  enemies that the unit has beaten.
- **The last room**: three as strong as the unit's own kind, and the driver picks only members
  of squad 135 for fights and hunts while it finds any (`ONLY`). The others have their shields
  back a moment after the fire has gone over to another. After the run up the building the
  unit often has nothing left to fire. Twenty
  weapons stand in the room, and script 363 puts one of eighteen of them back every 600
  ticks. The unit takes one of the four on the middle floor first (`ARMS_LAST`).

## The eighth to the fifteenth level

`driver/levels/later.py` gives the goals in order and the special steps each
level needs. `planner/floors.py` finds routes between them during play.

- **A numbered goal** is a trigger volume. The driver normally stays inside
  for 45 ticks with the unit's feet and its middle: the game asks for the
  middle. Goals marked `at once` and a volume just before the closing scene can
  pass sooner. `volume not read` in the log means the goal passed without a
  check that the unit reached it.
- **A named goal** has steps, except at the level's end. During `wait` the
  unit can go after enemies while it waits for a condition. `use` works a
  control. `stand` goes to a place and then after enemies near it. `keep`
  stays at the given place. `hold` keeps position on a moving platform. `aboard`
  circles the ship's middle to avoid enemies. `board` gets onto an enemy's vehicle.
  `leap` jumps crouched, `spring` takes a running jump. `fall` goes down a
  shaft, or straight on where no floor is known. For conditions that end or restart a step see
  `conditions.py`. Examples include a script or device change, a checkpoint,
  a count of presses or ticks, a height or entry into a volume.
- **A flight** has three: `take` a parked vehicle once the game offers its seat,
  `fly` along a line, to and fro at its end until what is waited for has come,
  and `land`. The fifteenth level's (`fly15`) goes from the platform round to
  the gate, which the great car shoots open.
- **A shaft of the tenth level** is gone down again when its piston has carried
  the unit back up.
- **Boarding.** The driver presses the action button beside the vehicle.
  Once aboard, `on_car` in `later_rides.py` leaves at least 40 ticks between
  attacks. After 100 ticks it uses grenades in alternate 40-tick intervals
  counted from boarding. A tank needs one inside. After 60 ticks it tries
  to get off if it can read the actors and none of the crew's squads is
  within 7 of the unit.
- **The last goal of each level** (`over8` to `over15`) releases the sticks
  and leaves the closing scene to the level's own script. During a scene the walk
  to a numbered volume stops to avoid skipping it. After the last level the
  game returns to the title.

A separate process plans from the unit's position. Obstacles that blocked the unit,
nearby people and deep drops cost extra. After two blocked routes to a goal and every
three blocks thereafter, the planner ignores people, rules out jumps and removes any
requested limit on drops. Permanently shut doors count as walls.

Where several passages lead to another structure, the driver weighs the
distance to each passage and from there to the goal. Going back through
the same passage costs extra.

The planner keeps the grids made from the player's data in `build/play/grids`
and can build the next grids ahead of time with at least 16 GiB of free memory.
See [Cleaning up](../README.md#running-it) before using `run.py --clean`.
It deletes the grids **and all kept saves**.

To try a route by hand, run this from the repository's root. Replace `COPY`
with the disc image or the folder containing `maps/`. The tenth level has 107
volumes. The example uses structure 0, the default. After `--` come the
start in world coordinates and the destination's volume number, without the
7,000 added for the goal.

    python3 port/play/ways.py --data COPY --volumes 107 -- -441.8,31.1,15.7 5

`there` means the route reaches volume 5. `near` gives a partial route.
`no floor` means the planner could not place the start. The exit status is
1 if any route falls short. For earlier levels see
[Planning a way](driver.md#planning-a-way-wayspy).

For floors missing from the mesh, `machines` in `later.py` gives script object
numbers and any shift from the original places. A separate goal can wait
for a bridge or ship to stop. `carried` marks a column that lifts the unit.
A `fall` step can take it straight across a moving gangway or through a tube.

**Beside a shaft** the walk is careful: it stands still while the view makes a
wide turn, and a unit pushed off its line goes back onto it before it goes on.
The driver checks the floor before a fight step or side step. On a car it allows only a step
back toward the center line. Elsewhere, until the planner has told it that floor, it allows
only a step back toward the unit's own trail. Over a drop of more than 1.5 it goes with half a
stick, and so does a player who follows it. If a partial route ends near a goal other than an
enemy,
the unit can walk straight toward it for up to 300 ticks. From the second block at that goal
it tries a crouched hop on such a route if safe, turning a quarter farther each time from the fifth.

**Using a control.** The driver tries to stand between 0.4 and 0.95 away horizontally
(`step_before` in `later_steps.py`). The game checks the unit's and control's
bounds, whether the unit looks at the control and from the right side, and
whether the control can be used (`src/players/player_interaction.cpp`,
`src/objects/devices.cpp`). The driver aims on both axes before holding the button. It
tries another place after three unsuccessful presses or a blocked approach.
At `lift14` it first goes to the foot of the lift. From farther off the game
can still report the control at the top.
