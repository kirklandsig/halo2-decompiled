# The campaign, level by level

Use this page to follow a goal in `drive.log` or change the way the driver
gets there. The driver tells levels apart by their counts of trigger volumes.
A volume is a box in which a level's script looks for a player. A global is
a value the scripts share. A device can be a door, lift or control. A structure
is a part of the level the game loads together.

Scripts, devices, globals and volumes are numbered within each level. The table
gives the number added to a volume to make a goal. Goal 4013 is volume 13 of
the seventh level. For `resume=4013` read `--drive-opt resume=4013` and see
[Runs from a kept save](driver.md#runs-from-a-kept-save).

For places see [the driver's log](driver.md). Heights given here for the sixth
and seventh levels are world heights, 1.57 above those in the log.

To read the level's own scripts, add `--link-arg=--script-body=all` to a driven
run and look in `build/play/NAME/script-bodies.txt`. With `link.py` directly,
give both `--sample SECONDS` and `--script-body all`.

| Level | Volumes | Goals in `driver/levels/` | Begin it with |
| --- | --- | --- | --- |
| first | | none: a scene that ends by itself | `campaign.txt` |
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
   later. One held on into the next test, or made before the first, turns the
   look round or takes another branch of the script. The driver answers each
   test as the thread comes to it.
2. **A walk test** and **a test of the place**: within 2.5 of a mark behind a
   console 5 away, round a table and a row of crates.
3. **The control's test** (script 70). The control has no power until the unit
   has stood in volume 5, a box 0.72 wide in front of it. It is then used by
   looking at it from its front, near enough, with the action button.
4. **The lift** (volume 0) and, on the level above, **volume 3**. A car then
   takes the unit to the level's end.

The driver answers the look tests. `tutorial.txt` also hands it the walks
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
| 43, 42 | two squads that cannot die until device 445 or 446 is 0.3 open: walked past, not fought |
| 17 | a floor up a stair; its doorway is held against the eleven or twelve that come. Two rows of weapon racks stand there (`ARMS_17`) |
| 41, 40, 39 | 39 is on a platform 1.5 up. For the jump to the stair's landing, `WAYS[39]` gives the run-up at (31.9, -58.5) and the jump toward (31.9, -60.4) |
| 18, 24, 19, 20, 32, 34 | the lower floor to a lock (devices 440 and 439) |
| 35 | outside, over an edge at half a stick onto a ledge 1.5 wide with nothing beside it, by the door's middle |
| 4 | the switch 0 to 3, reached at a run |
| 29, 21 | a flying group has to be down to 0.35 of its strength before device 424 opens; then a platform that goes up again after 400 ticks |
| 31, 26 | the hall past 21: two platforms with a gap between them. What joins them is the moving arm of a big gun (device 412). Volume 48 under the way kills |
| 22, "last" | the lift goes down 27; the last group of eight stands at its foot, with weapons beside it |
| "end" | the closing scene, 5,223 ticks unless skipped |

## The fourth level

- **The yard.** The driver stands at `YARD`, inside both 79 and 67. Script 377
  looks for the player in 67. `HUNTS` gives routes to enemies that stay back.
  `ARMS_YARD` gives one route to weapons on the floor and two up the west ramp.
- **The gate** opens once the waves are over and the player has it in view, within 30
  degrees of cutscene flag 3. Two strong enemies come out of it whom bullets do next to
  nothing to; no script waits for them, and the unit runs past until both are behind it.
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
  jump. The way to volume 23, with a drop of 3.3 on it, is run: marksmen and the walking
  platform look down on it. **The yard before volume 24** is fought for while the unit has
  rounds. A weapon of six rounds that burst lies there, which gets it through.
- **The hall before volume 29** is run, and the unit then waits in a niche out of sight
  for global 26 (`SHELTER`), 9,000 ticks at most. There is no way back through it. The
  doors on the deck open on global 33.
- **The bridge** is open on one side. After volume 66 the unit goes back to
  `PASSAGE` and waits for global 18. The walking platform has then stopped.
- **The jump onto the platform** starts at `LEDGE` (1077.3, 637.4, -7.17).
  `at_rim` brings the unit within 0.35 of the rim before the jump. From farther
  back it falls short.
- **The platform** is script object 102. Volumes 84, 85, 86 and 116 move with it.
  The unit fights the upper crew, goes down into 85, then returns to the front.
  Script 263 places a second crew below. `call_up` in `level5_platform.py`
  draws them up with a shot or a grenade down the slope. The driver avoids
  firing a bursting weapon on deck. There is no checkpoint between crews.
  Global 3 marks the end of the fight.

## The sixth level

A tower, gone down from its top floor (z 75) to its lowest (z 26.5). The unit plays for
the other side here, so other teams are its friends (`FRIENDS`).

- Two opening scenes, each skipped with the A button. The unit begins with a blade in
  hand.
- **A lock** (volume 5) whose first door stays open for whoever is near it: the unit
  stands at its far end.
- **Narrow floors with nothing beside them**, down to a lift (222) that goes by the
  action button. Its position reads 0 up and 1 down. The control answers only a unit
  that looks at it, so the view is turned to it before each press.
- **The room at its foot** has a control to be used before the later waves come (script
  313). It works only for a unit that looks at it.
- **The lower halls** (volumes 51 to 71), then a room whose gallery has two doors, one
  of which opens at random: each is stood before in turn.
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
- **The lift** (385), 11 by 9.5, goes down by itself in six steps once the unit has been
  on it, with or without it. So the unit first beats from the passage those it can see on
  the plate, then steps on, and a step of a fight there has to end on the plate. A curb
  runs round that. To the west, south and east it is open, with a sill 0.3 lower: a unit
  that has slid onto one jumps back toward the middle before it does anything else
  (`off_the_lip`), or it would drop off. A control stands in the plate's middle.
- **A bridge** 2.0 wide leads to the west side hall, whose weapons a unit with nothing
  left runs for.
- **The hall under the ledge** (volume 21): a jump 2.0 down, with no way back up. The
  unit's stand is an alcove at the north end (`YARD`). Script 224 sends the waves and
  then frees the south door (367).
- **The room between two doors** (volume 22). Script 208 waits until every player is in
  it and door 367 has shut again, goes over to another structure, and frees door 356 on
  the south side. So the unit stands clear of the first door, in a corner beside the
  second (`DOOR`): the doorway is seen from 17 away. The squads beyond are of two sides
  and fight one another, so it waits 300 ticks more before it goes.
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
  one, walks to the nearest mark by a graph of the still floor (`WEB`, whose narrowest
  places leave 0.2 beside the unit) and strikes; three blows cut a part. The cut throws
  the unit straight away from the mark at five times its run, and nothing slows it for a
  second (`biped_apply_damage_impulse` marks it as slipping). So it strikes from a place
  beside the mark and farther out (`STANDS`), where the wall behind the ring stops it.
- **The floor swings with each cut**, and nothing harms the other parts until global 30
  is set again. With two cut it hangs 3.7 to the side and 10 degrees over, so every way
  is turned by the matrix the game keeps for the object (`swung`), and is walked in
  steps of 14 ticks at most.
- **The fight there** is won with the blade: five at once, up to ten more a round, and
  up to eight that fly. The unit waits for them where the floor is wide: in the middle
  before the first cut, at the last mark after the third. Who comes within 1.0 on its
  own level is struck first (`strike`), by the button: the trigger's blow is a leap at
  the enemy, and one has carried the unit ten across that floor and over its edge. The
  blade stays in hand all the while, for a change of weapon takes 60 ticks. The game may
  make no checkpoint before the unit is down again.
- **Down again** (`down7`): after the third cut global 3 is set, and another object
  (393) carries the floor, 2.5 lower. The lift's plate waits at that height, and its
  control (361) has power once the floor has stopped.
- **The core once more** (`core8`): script 278 places five squads there, but volume 49
  behind the open north door begins the next script, which takes them away: so straight
  to that door. Then 10 down a shaft (`fall7`), and round under the core to its south
  side (volumes 50, 51), between the pillars and the outer wall. There the unit stops
  only to shoot at whoever comes within 4 on its level, for they push it off
  (`clears_landing`).
- **Before volume 53** squad 87 waits with blades, and one blow of theirs ends a unit
  with a full shield. They are fought from afar. No step of that fight may leave the
  landing (`under_core`), and what blocks a step is not jumped at there (`brink`).
- **The flight**: a scene behind volume 53 puts the unit in a flying vehicle, at times
  before the driver has counted the volume. The unit flies it low along a line
  (`FLIGHT`) to the hall of the building the sixth level ends in (`fly7`, to volume 54),
  at full speed: flown slowly the vehicle climbs, and comes to rest on a beam. A scene
  takes the unit out there.
- **Up through that building** from volume 57 to 83 (`UP`), along the sixth
  level's way in reverse, to the last fight (`boss7`). More enemies come as a
  fight goes on, so the unit runs through. Before 67 it waits behind the corner
  at `RAMP_LEE` for up to 1,200 ticks. After 120 ticks it can leave if neither
  squad 109 nor 110 is in sight and the shield has recovered. It fights whoever
  shoots at it from the first landing, and some twenty small creatures that come
  down from there ([Swarms](driver.md#the-drivers-rules)). Those also bring back
  enemies that the unit has beaten.
- **The last room**: three as strong as the unit's own kind, and only squad 135 counts
  (`ONLY`). The others have their shields back a moment after the fire has gone over to
  another.

## The eighth to the fifteenth level

`driver/levels/later.py` gives the goals in order and the special steps each
level needs. `planner/floors.py` finds routes between them during play.

- **A numbered goal** is a trigger volume. The driver normally stays inside
  for 45 ticks. Goals marked `at once` and a volume immediately before the
  closing scene can pass sooner. `volume not read` in the log means the driver
  passed the goal without checking that the unit reached it.
- **A named goal** has steps. `wait` waits for a condition, `use` works a
  control and `stand` goes to a place. `hold` keeps still and `aboard` keeps
  near the middle of a moving vehicle. `board` gets onto an enemy's vehicle.
  `leap` jumps crouched and `spring` takes a running jump. `fall` goes down
  a shaft or straight on where the planner finds no floor.
  A step can end on a script or device change, a count of presses or ticks,
  or a height. Some steps send the driver back to the first step.
- **A flight** has three: `take` a parked vehicle once the game offers its seat,
  `fly` along a line, to and fro at its end until what is waited for has come,
  and `land`. The fifteenth level's (`fly15`) goes from the platform round to
  the gate, which the great car shoots open.
- **A shaft of the tenth level** is gone down again when its piston has carried
  the unit back up.
- **Boarding.** Press the action button beside the vehicle. Once aboard,
  `on_car` in `later_rides.py` strikes at intervals of 40 ticks. On a tank
  it can alternate blows with grenades after 100 ticks. The unit gets off
  when nobody is left inside.
- **The last goal of each** (`over8` to `over15`) presses nothing: the level's
  own last script runs its scene and begins the next level. A button would skip
  the scene, so the walk presses none while any scene plays.

A separate process plans from where the unit stands. A place that blocked
the unit costs more in the next plan. So do nearby people on either side and
the edge of a deep drop. On every third try after a block the planner ignores
people and rules out jumps. Permanently shut doors count as walls.

Where several passages lead to another structure, the driver weighs the
distance to each passage and from there to the goal. Going back through
the same passage costs extra.

The planner keeps the grids made from the player's data in `build/play/grids`
and begins the next structures ahead of time. `run.py --clean` deletes the
grids **and all kept saves, caches and runs**.

To try a route by hand, give the folder containing `maps/`, the count of
volumes, a start in world coordinates and the volume's own number. This
example uses structure 0, the default.

    python3 port/play/ways.py --data FOLDER --volumes 107 -- -441.8,31.1,15.7 5

`there` means the route reaches volume 5. `near` gives a partial route.
`no floor` means the planner could not place the start. `no way` means
the search failed.

For floors missing from the mesh, `machines` in `later.py` gives script object
numbers and any shift from the original places. A separate goal can wait
for a bridge or ship to stop. `carried` marks a column that lifts the unit.
A `fall` step can take it straight across a moving gangway or through a tube.

**Beside a shaft** the walk is careful: it stands still while the view makes a
wide turn, and a unit pushed off its line goes back onto it before it goes on.
The driver checks the floor before a fight step, side step or jump. Until the
planner has told it that floor, it allows only a step back toward the unit's own
trail. Over a drop of more than 1.5 it goes with half a stick, and so does a
player who follows it. If the floor ends short of the goal, the unit tries a hop
toward it. It adds a crouch from the second try and can change direction from
the fourth.

**Using a control.** The driver aims to stand 0.95 away horizontally
(`step_before` in `later_steps.py`). The game checks the unit's and control's
bounds, the line of sight from the eye, the side of approach and whether the
control can be used (`src/player_interaction.cpp`, `src/devices.cpp`).
The driver aims on both axes before holding the button. It tries another
place after three unsuccessful presses or a blocked approach. For a control
on a lift it first goes to the lift's foot. From farther off the game can
still report the control's starting place.

## How far each level was played

These are the furthest points reached with `--script tutorial --drive` and
runs from kept saves, on easy, with no window.

| Level | Played to | How surely |
| --- | --- | --- |
| first, second | their ends | every run |
| third | its end | once with no life lost; in other runs most lives go at volumes 31 and 26, and at the group round the last lift's foot |
| fourth | its end | at best to volume 88 with no life lost, else some four, most in the vehicle or on the way to it |
| fifth | its end | several tries at the walking platform |
| sixth | its end | without a life lost |
| seventh | its end | in one run from its start with six lives lost: in the hall under the ledge, twice round the core, at its north door, on the last ramp and in the last fight |

**Every level of the campaign has been played.** The eighth to the fifteenth were gone
through goal by goal from their starts, with test settings that are not part of the
driver: nothing harmed the unit, the enemies near it were weak, and in a few places the
unit was put on past a long way or back after a fall. All else came by the levels' own
scripts, including the end of each level and the start of the next. Without
those settings the driver alone dies too often in all eight. For runs with
the extra rules for weapons, checkpoints and boarding see
[the Windows results](../../winplay/docs/reached.md).

**One level after another in one program.** All fifteen start from the level
list on Linux and Windows. With software drawing, the graphics driver can
hold more address space after each level. Restarting the program frees it.
See [What holds the addresses](../../longrun/docs/addresses.md).

**The campaign for two on one copy** begins on all thirteen levels that two can choose.
Without any aid a pair has played the third level to its end. With the test settings
above pairs have played all the others: the sixth in good part, the tenth to its last
fight, the other ten from start to end, in the Linux or the Windows program; the end of
a level led into the next one with both there. Three, with the same settings, have gone
through the sixth and the seventh level from start to end, and four through the third as
far as its volume 29. Two copies on one computer play the first ticks of a match over
the system link; split screen starts a match on one copy.

**What stopped these runs.** The unit died or fell, or the driver waited for
a condition it did not understand. No game fault ended these runs.

**What a player's hands do in the campaign** was tried once each at the start of the
fourth, fifth and sixth level on Linux, by the gamepad alone, and read in the unit's record:

| Done | What came of it |
| --- | --- |
| the light | lights the wall ahead; off again by the same button, or by itself after 4 s where the level's script has not switched the lights on |
| crouch, jump, a grenade | as deep as it goes and back; 1.08 up; one fewer |
| zoom | the rifle's one level, and off again |
| a second weapon in the left hand | taken by the held button; each trigger fires its own; one press loads both; a blow lets the left one fall |
| the other side's camouflage | on for 7 s, ready again after 10 more; firing ends it |
| a trade with a friend | the two weapons change hands, for one of a kind that the unit does not carry, face to face within a step |
| two friends shot | the others open fire on the player |
| in a vehicle | friends get into its other seats by themselves |
| weapons of levels 4 and 6, vehicles of level 5 | 11 and 12 kinds taken, fired, loaded and struck with, enemies' own among them; five kinds driven, four of which fired |

### Open places

- **The third level before volumes 31 and 26.** The game may make its checkpoint in view
  of two that shoot from 11 away; set back there again and again, the driver fights
  before the first hit (`early`, `restored`).
- **The fifth level's platform.** Both crews have to be beaten on one life.
- **Bad saves on the seventh level.** At the lift and in the hall under the
  ledge the game can make a checkpoint in a fight with few rounds or a low shield. One on
  the lift with three rounds left took the unit's life again and again.
- **The plate of the core's lift.** The driver avoids fighting on the way there.
  Enemies from squads 60 to 63 can reach the plate first.
- **The top floor of the seventh level's core** (`cut7`) has no cover in which
  to wait for the shield. It was won five times, three of them in the first life there.
- **From volume 63 to 76** of the seventh level the unit passes between two
  sides fighting along a corridor and a narrow ramp.
- **Small creatures in a corner.** At that ramp's foot up to eleven creatures ran
  against the walls in one point of a corner for half a minute, 1.5 from the unit.
  Their steering (`src/swarm_creature_steering.cpp`) heads straight for the target and
  asks nothing about walls, so the console's should do the same. Nobody has compared.
- **The eighth to the fifteenth level by an ordinary unit**, without `port/winplay`'s
  rules: the driver knows no cover and no weapons there.
- **Harder settings.** The driver's rules were made on easy. On normal it played the
  third level to its end with eight lives lost and the fourth with 18, most of them
  between volumes 17 and 29. The fifth it left in the yard before volume 24, whose far
  end three strong enemies hold, and it lost seven before volume 11 of the sixth. The
  heroic runs used the test settings above.
- **Two copies past the first seconds of a match**: no driver plays it.
- **A busy machine.** Under some 10 frames a second a push of the look stick is rough
  and fights go worse ("held still by the sampler" in the report).
