# The campaign, level by level

Levels go by their order, and by the number of their trigger volumes, which is
how the driver tells them apart. Scripts, devices, globals and volumes go by
their numbers in the level. Places are in the frame the driver's log uses.
What the level's scripts wait for was read from the scripts themselves
(`link.py`'s `--script-body all`).

| Level | Volumes | Goals in `driver/levels/` | Begin it with |
| --- | --- | --- | --- |
| first | | none: a scene that ends by itself | `campaign.txt` |
| second | 7 | none: `level2.py` answers its tests | `tutorial.txt` |
| third | 52 | `level3.py`, the volumes' own numbers | `tutorial.txt` |
| fourth | 132 | `level4.py`, the numbers + 1000 | `resume=1079` |
| fifth | 117 | `level5.py`, + 2000 | `resume=2003` |
| sixth | 123 | `level6.py`, + 3000 | `resume=3003` |
| seventh | 130 | `level7.py`, + 4000 | `resume=4013` |
| eighth to fifteenth | 121, 112, 107, 79, 143, 75, 74, 81 | `later.py`, + 5000 to + 12000 | the level before, or `resume=` its first goal once a profile has come to it |

## The first and the second level

The first level is one scene, 5,732 ticks long, which the driver skips with the
A button. The second begins by itself and teaches the player. Its start-up
thread, script 76, goes through these tests:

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

Box, lift and volume 3 are the driver's parts, since a script timed in ticks
ends its legs a few tenths off, and volume 5 leaves no room for that.

## The third level

| Goal | What it waits for, and what is known of the way |
| --- | --- |
| 27, 28, 12 | the first rooms. The unit stands in 28 while a device comes down, then on a ramp in 12 until the first waves are over (global 19), 3,000 ticks at most |
| 13, 7, 8, 9, 10 | rooms and a stair with an open west side. 9 and 10 belong to script 338 |
| 0, 15 | the structure switch 0 to 2. Script 341 begins in 15, inside 0's box and a little smaller, not at the switch |
| 45, 16 | script 341's waves, behind device 418, a door above the floor; then the game saves |
| 46 | script 344's waves; devices 415 and 416 are free 900 to 1,300 ticks later |
| 2 | the switch 2 to 0, down a ramp through device 416, which shuts behind the unit |
| 43, 42 | two squads that cannot die until device 445 or 446 is 0.3 open: walked past, not fought |
| 17 | a floor up a stair; its doorway is held against the eleven or twelve that come. Two rows of weapon racks stand there (`ARMS_17`) |
| 41, 40, 39 | 39 is on a platform 1.5 up: a jump to a stair's landing, from x 31.9 and with the view within 5 degrees. Three quarters of the misses began the run-up too far back |
| 18, 24, 19, 20, 32, 34 | the lower floor to a lock (devices 440 and 439) |
| 35 | outside, over an edge at half a stick onto a ledge 1.5 wide with nothing beside it, by the door's middle |
| 4 | the switch 0 to 3, reached at a run |
| 29, 21 | a flying group has to be down to 0.35 of its strength before device 424 opens; then a platform that goes up again after 400 ticks |
| 31, 26 | the hall past 21: two platforms with a gap between them. What joins them is the moving arm of a big gun (device 412). Volume 48 under the way kills |
| 22, "last" | the lift goes down 27; the last group of eight stands at its foot, with weapons beside it |
| "end" | the closing scene, 5,223 ticks unless skipped |

## The fourth level

- **The yard.** The level begins with waves in a yard before a gate, without a place to
  go to. The driver stands in the yard's middle and goes to those that do not come
  (`HUNTS` has the ways up to them). Four weapons are kept there (`ARMS_YARD`).
- **The gate** opens once the waves are over and the player has it in view, within 30
  degrees of cutscene flag 3. Two strong enemies come out of it whom bullets do next to
  nothing to; no script waits for them, and the unit runs past.
- **On foot** to volume 43, section by section; each has a script that waits in one of
  its volumes and sets a global (`TOLD`).
- **By vehicle** from there to the end, some 1,660 of road (`ROAD`). The level's own
  script ends it in volume 65 and asks for nothing on the way. The road's bad places are
  known: containers before volume 50, a machine at 52, crates at 57, 58 and past 98,
  lips in the floor (`SLOW`), and a big vehicle at the last tunnel's end, where the unit
  gets out and walks round it (`LAST_GAP`).

## The fifth level

- **The long road** (660, `ROAD`) is driven in the empty vehicle at the start. On foot
  it is three times as slow, passes two squads, and has a hole at x 404 to 408.
- **The streets** past volume 114 have two steps: a ramp taken from the west, and a
  jump. In **the yard before volume 24** lies a weapon of six rounds that burst, which
  gets the unit through.
- **The hall before volume 29** is run, and the unit then waits in a niche out of sight
  for global 26 (`SHELTER`), 9,000 ticks at most. There is no way back through it. The
  doors on the deck open on global 33.
- **The bridge** to the end is open on one side; its way has a place every 3.5.
- **The end is on board of something that walks**: script object 102, 25 across. Volumes
  84, 85, 86 and 116 hang on it. The unit waits out of its sight until it has come to
  its last place (global 18), jumps from the rim of the ledge onto its deck (y 637.0;
  from farther back it falls short), beats the six on board from the slope's middle and
  the front stand (`level5_platform.py`), and goes down into 85. Global 3 then ends the
  level. A bursting weapon or a grenade used on board kills the one who uses it. Once
  85's wait has passed, script 263 places a second crew of five on the lower floor, and
  the game makes no checkpoint between the two: a life lost there is the whole platform
  again.
- **Two empty vehicles** (type 6771) stand on the shore before volume 90, at (226.6,
  174.0) and (214.2, 175.3). The driver does not use them.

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
- **The first room** (volume 14): its far door (370) stays shut until a group of thirty
  is beaten, or for 8,000 ticks (script 171). Weapons with a whole charge lie there; the
  unit has a blade and one gun.
- **The passage** to the shaft: of its three aisles the middle one is half shut. A
  gangway 1.9 wide goes on from it over the shaft to the lift: a fight's steps stay in
  its middle, and no weapon is fetched there or beyond it.
- **The lift** (385), 11 by 9.5 with no rail, goes down by itself in six steps once the
  unit has been on it, with or without it. So the unit first beats from the passage
  those it can see on the plate, then steps on, and a step of a fight there has to end
  on the plate. A control stands in its middle.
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
  does not fire on its way to the lift (`NO_SHOTS`), for a step of a fight there ends on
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
  places leave 0.2 beside the unit) and strikes; three blows cut a part.
- **The floor swings with each cut**, and nothing harms the other parts until global 30
  is set again. With two cut it hangs 3.7 to the side and 10 degrees over, so every way
  is turned by the matrix the game keeps for the object (`swung`), and is walked in
  steps of 14 ticks at most.
- **The fight there** is won with the blade: five at once, up to ten more a round, and
  up to eight that fly. Who comes within 2.2 on the unit's own level is struck first
  (`strike`); a blow at one that flies would carry the unit off the floor. The game
  makes a checkpoint with two parts cut.
- **Down again** (`down7`): after the third cut global 3 is set, and another object
  (393) carries the floor, 2.5 lower. The lift's plate waits at that height, and its
  control (361) has power once the floor has stopped.
- **The core once more** (`core8`): script 278 places five squads there, but volume 49
  behind the open north door begins the next script, which takes them away: so straight
  to that door. Then 10 down a shaft (`fall7`), and round under the core to its south
  side (volumes 50, 51), between the pillars and the outer wall. Nobody is fought on
  that way and nothing is fired.
- **Before volume 53** squad 87 waits with blades, and one blow of theirs ends a unit
  with a full shield. They are fought from afar. No step of that fight may leave the
  landing (`under_core`), and what blocks a step is not jumped at there (`brink`).
- **The flight**: a scene behind volume 53 puts the unit in a flying vehicle, which it
  flies low along a line (`FLIGHT`) to the hall of the building the sixth level ends in
  (`fly7`, to volume 54), at full speed: flown slowly the vehicle climbs, and comes to
  rest on a beam. A scene takes the unit out there.
- **Up through that building** (volumes 57 to 83, `UP`), the sixth level's way turned
  round, to the room of the last fight (`boss7`), which ends the level. The more come
  the longer a fight lasts, so the unit runs through. Only at the foot of the ramp
  before volume 67 does it wait, behind a corner that no shot reaches, until three have
  gone up it (`RAMP_LEE`).
- **The last room**: three as strong as the unit's own kind, and only squad 135 counts
  (`ONLY`). The others have their shields back a moment after the fire has gone over to
  another.

## The eighth to the fifteenth level

These have no ways written down. `levels/later.py` has only what each level's scripts
wait for, in their order, and plans the way from one to the next while the
game runs:

- **A goal that is a number** is a trigger volume. It counts as passed once
  the unit has stood in it for 45 ticks, more than the 30 between two looks of
  a script.
- **A goal with a name** has steps: `wait` for something, `use` a control,
  `stand` in a place, `hold` still on a ship or a lift, `board` the car an
  enemy sits in, `leap` crouched from one place to another, or `fall` into a
  shaft or walk straight on where the floors know no way. A step ends by what a
  script or a device says, by presses, ticks or the unit's height; some send it
  back to the goal's first step.
- **A flight** has three: `take` a parked vehicle once the game offers its seat,
  `fly` along a line, to and fro at its end until what is waited for has come,
  and `land`. The fifteenth level's (`fly15`) goes from the platform round to
  the gate, which the great car shoots open.
- **A shaft of the tenth level** is gone down again when its piston has carried
  the unit back up.
- **Boarding**: the action button beside the car, then blows; a tank wants a
  grenade put into it, every second press. With nobody left in it, off again.
- **The last goal of each** (`over8` to `over15`) presses nothing: the level's
  own last script runs its scene and begins the next level. A button would skip
  the scene, so the walk presses none while any scene plays.

The way is planned by a process of its own, over the floors of the map file,
from where the unit stands. A place that held the unit costs more in the next
plan, and so do comrades in the way (but not in every third plan for a goal that
held it) and the edge of a deep drop. A door that nothing in the level ever
opens (with red lights) is a wall in the structures it stands in. Where a level
goes over to another structure in several places, the nearest that leads on is
taken, and not the one the unit has just come back through.

Laying a large structure's floors out takes a minute or two, so they are kept in
`build/play/grids` (from the player's data: `--clean` deletes them), and those of
the next structures are laid out ahead. By hand, from a place to a trigger volume:

    python3 port/play/ways.py --data FOLDER --volumes 107 -- -441.8,31.1,15.7 5

What is not among the floors has to be told: a bridge, a car or a ship that
comes to rest (`machines`: where it was placed, or so far from there; before one
that still moves a goal of its own waits), a column that carries whoever stands
in it upwards (`carried`), and carriers, ramps, gangways that move and tubes that
carry along them (a `fall` step straight over or through them).

**Beside a shaft** the walk is careful: it stands still while the view makes a
wide turn, and a unit pushed off its line goes back onto it before it goes on.
No fight step, side step or jump goes where the floor round the unit ends in a
fall. Where the planner knows no floor any step will do, but in the goals a
level names under `edges`: there only one back to where the unit has walked.
Where the floors end short of a goal the unit hops once toward it, crouched,
from the second time on.

**A control answers** when the line of sight goes through it, from 0.95 away or less, and
most only from their front (`src/player_interaction.cpp`, `src/devices.cpp`). So the
driver steps up to it, aims on both axes before it holds the button, and goes round it
when three presses did nothing. One that rides on a lift is looked for from the lift's
foot: from farther off the game's own record can still have it where it began.

## How far each level was played

`--drive` plays the game from its start-up to the end of the seventh level.
These are the furthest points it has won its way to, on easy, headless; a person
at a pad goes the same way.

| Level | Played to | How surely |
| --- | --- | --- |
| first, second | their ends | every run |
| third | its end | most lives go at volumes 31 and 26, and at the group round the last lift's foot |
| fourth | its end | some four lives, most in the vehicle or on the way to it |
| fifth | its end | at its best in 27 minutes; several tries at the walking platform |
| sixth | its end | without a life lost, at its best in 27 minutes |
| seventh | its end | in parts, each from the save the one before it made. In one piece from its start to volume 74, in 44 minutes and with fourteen lives lost: 25 minutes to the top floor of its core, 12 from there to the end of the flight. Most lives go on that floor and on the ramp before volume 67 |

**Every level of the campaign has been played.** The eighth to the fifteenth were gone
through goal by goal from their starts, with test settings that are not part of the
driver: nothing harmed the unit, the enemies near it were weak, and in a few places the
unit was put on past a long way or back after a fall. All else came by the levels' own
scripts, the end of each and the start of the next too. That shows what the port runs
there, not that anybody can win it. By this driver alone a unit without those settings
dies too often in all eight; with the rules for weapons, checkpoints and boarding that
`port/winplay` puts into it, one has won seven of them on the Windows program, all but the
twelfth.

**One level after another in one program**: all fifteen begin and run by the level list,
in the Linux and the Windows program. Of the 4 GB of addresses the port's own drawing
takes 0.8 GB on Linux and 1.2 GB on Windows, on every level. A graphics driver that
draws on the processor needs more with each: 2.7 GB on the fifteenth when each is only
looked at for a minute, 3.4 GB on the ninth when they are played through. A new start
gives the room back.

**The campaign for two on one copy** begins on all thirteen levels that two can choose.
Without any aid a pair has played the third level to its end. With the test settings
above pairs have played all the others: the sixth and twelfth in good part, the tenth to
its last fight, the other nine from start to end, in the Linux or the Windows program;
the end of a level led into the next one with both there. Three, with the same settings,
have gone through the sixth and the seventh level from start to end. Two copies on one
computer play the first ticks of a match over the system link; split screen starts a
match on one copy.

**No run stops at a fault of the game.** What ends a try is a life lost, a fall or a
wait the driver does not understand.

### Open places

- **The third level before volumes 31 and 26.** The game may make its checkpoint in view
  of two that shoot from 11 away; set back there again and again, the driver fights
  before the first hit (`early`, `restored`).
- **The fifth level's platform** is won about one time in four: six on its upper floor
  against one unit, and after volume 85 a second crew of five.
- **Bad saves on the seventh level.** The game makes checkpoints in the middle of two
  fights there, with few rounds or a low shield left: at *the lift* and in *the hall
  under the ledge*. A run loses no life there, or up to fourteen.
- **Somebody on the plate of the core's lift.** The driver fights nobody on its way
  there, and two of squads 60 to 63 on the plate ended a unit in 150 ticks.
- **The top floor of the seventh level's core** (`cut7`) has no cover to wait for the
  shield in: it costs four to fourteen lives.
- **From volume 63 to 76** of the seventh level the unit passes between two sides that
  fight along a corridor and a narrow ramp: some seven lives.
- **The eighth to the fifteenth level by an ordinary unit**, without `port/winplay`'s
  rules: the driver knows no cover and no weapons there.
- **Harder settings.** The driver's rules were made on easy. On normal it came to the
  third level's volume 39 in 90 minutes, 29 lives lost. On heroic it has played with the
  test settings above alone: the first two levels, the eighth, thirteenth and fourteenth
  whole, most of the ninth, part of the third, the twelfth to its last fight and the
  fifteenth to its flight.
- **Two copies past the first seconds of a match**: no driver plays it.
- **A busy machine.** Under some 10 frames a second a push of the look stick is rough
  and fights go worse ("held still by the sampler" in the report).
