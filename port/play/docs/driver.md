# The driver

`run.py --drive` names `drive.py` to `link.py` as its sample module. After every sample
`link.py` calls it with what the sample read: the unit's place, facing, body and shield,
the weapons and their rounds, the enemies near it, the level's trigger volumes, doors,
lifts and globals, and the scripts that run (`driver/watches.py`). The driver writes
what it decides as new lines at the end of the run's own copy of the gamepad script
(`build/play/NAME/followed.txt`), and the port's runtime reads them as they come. The
kept script is never written.

- **A batch of lines begins with `now mark`.** Of the lines the runtime reads together,
  only the first one's `+TIME` counts from the moment of reading; the others count from
  the line before. With the mark a batch does not wait for the last hold of the batch
  before it, and its pushes keep their length when the game stood still between two
  samples.
- **The driver can be changed while a run goes.** It is loaded again when one of its
  files changes and keeps what it knows; new watches are added to the run. Files that do
  not load are told in the log, and the old driver goes on.
- **A kept script can hand over.** The lines between `# drive: hand over volume N` and
  `# drive: given back` are left out of the copy, and the lines after them are held
  until the driver has done that part (`tutorial.txt`, three times in the second level).
  Without `--drive` every line is played.
- **Samples are not free**: each stops the whole game, for some 0.03 s, and at times for
  seconds, and the sound with it: what standard error says of sound skipped or run dry
  comes, in a driven or sampled run, from those stops and not from the port. Judge the
  sound in a run without samples. To keep the stops few the driver asks for one every 4
  ticks in a fight (0.12 s at the least) and every 10 on a calm walk (a second at the
  most), and `run.py` has only the game's own thread's call chain worked out.
- **Its log** (`drive.log`) has places, distances, ticks and counts only, nothing of the
  game's data. A place is given in the level's start frame: x forward from where the
  unit starts, y to its left, z up. From the fourth level on the frame has the world's
  own axes.

A file named `save-now` put into `build/play/NAME/` asks a going run to save once the
game has a checkpoint at most 600 ticks old; with `at once` in the file, to save the
last one, however old it is.

## The driver's files

`Driver` is one class, and each file of `driver/` has a part of it with the numbers
that part goes by. No two parts may have a method of the same name (a check sees to
it). What the driver knows of the run is in the dictionary `s`, its options in `o`.

| Files | What the part does |
| --- | --- |
| `beside.py` | what `link.py` calls: loads the driver, hands it each sample, keeps its failures out of the run |
| `watches.py`, `level_state.py`, `objects.py` | the places in the game's memory that are read, and what they say: volumes, devices, globals, the unit, vehicles and machines |
| `geometry.py` | boxes, angles and distances |
| `options.py`, `menus.py`, `saves.py`, `level_changes.py` | the options; the way through the menus; saving and going back; from one level to the next |
| `goals.py`, `walk.py`, `search.py`, `runs.py` | what comes next, the known way there, the search where that fails, and the stretches that are run |
| `look.py`, `view.py`, `pace.py` | the game's own rules for the two sticks, where the view goes, and how often a sample is taken |
| `enemies.py`, `fight.py`, `steps.py`, `aim.py`, `shooting.py`, `weapons.py` | who is there, when a fight begins and ends, the feet, the aim, the trigger, and the rounds |
| `retreat.py`, `set_backs.py` | the shield, and the stand after a set back |
| `boarding.py`, `driving.py`, `flying.py` | into a vehicle, along a road, through the air |
| `later_play.py`, `later_steps.py`, `later_rides.py`, `planned_walk.py`, `conditions.py` | the eighth to the fifteenth level: their steps, their vehicles, the walk along the planner's ways, and what a step waits for |
| `other_player.py`, `shared_campaign.py` | the second player of a campaign on one copy, and a third and a fourth, who walk after the first; what the driver does for them |
| `levels/level2.py` to `level7.py`, `level5_platform.py`, `level7_top.py`, `later.py` | one level each: goals, ways, weapons, cover, and the waits that only it has |

## The driver's rules

What the driver does, by what it is for. The numbers are its options, or constants
of the same meaning in the part's file.

**Walking.**

- A level is a list of goals: trigger volumes that its scripts wait for, and
  waits of other kinds (a wave beaten, a door free, a lift down). A goal is
  passed when the unit is inside its box, or when the scripts show that they
  have gone past it (`script_is_past`).
- To each goal there is a known way (`WAYS`), a list of places. A place with a
  height must be reached within 0.6 of it. `LEADS` has more lines that lead onto
  a way from where fights end or the game saves.
- A push that moves nothing is made again with a jump, then with a step to the
  side. Four pushes that bring the unit no nearer send it to another place of
  the way. When several have failed, a search over a grid of the floor takes
  over for a while, in which a step that does not arrive shuts that edge.
- The search keeps out of boxes that kill. A trigger volume can carry a kill
  number, and a unit inside it dies whatever its shield; the driver reads which
  are on (`kills`).
- Over a drop the unit goes at half a stick. A place marked `"jump"` is taken
  with one push, the jump button, and the crouch button in the air, which
  reaches 1.3 up where a plain jump reaches 1.08.
- Where there is nothing beside the floor (`EDGES`, `NARROW`), a fight's steps
  go only to where there is floor.
- A unit that has been shut in one small place for 4,500 ticks, with no fight
  and no wait on, goes back to its last checkpoint by the pause screen, twice a
  goal at most (`shut_in`; not where a fight lasts longer than that,
  `NO_PEN`).

**The shield.** Under 0.45 of it the unit goes back along the places it came
by, to the latest where its shield was full, or to a place of `COVER` known to
be out of sight, and stands until it is full. Some stretches are run instead,
with no fight and no way back (`RUSH`): open ground where standing costs more
than going on.

**After a set back** (the game restored its last checkpoint) the unit stands
until its shield is full, turned to where it was hit from. When two lives from
one checkpoint were each lost within 400 ticks it stands in someone's view:
then the unit does not wait there, and fights from as far as 14 off before the
first hit, but for every fourth such life (`early`).

**When and whom it fights.** An enemy is an actor of neither the player's team nor a
friendly one. A fight begins for one within 9.0 after a hit, for one within 4.0 without,
or for three that see the unit. The target is the nearest that sees it. Which enemies
see the unit is read from what each one knows (`include/props.h`), so one behind a wall
is passed over. One that loses nothing to four full bursts is left alone, unless a
script waits for its group to fall. Within 2.2 the unit steps back, within 1.5 it
strikes a blow. Grenades go at two or more standing together. Under fire it steps from
side to side.

**Aim.** How the look stick turns the view is the game's own rule
(`src/input_gamepads.cpp`, `input_gamepad_mapping.cpp`, `player_control_read_gamepad`),
and the driver does the same sums with numbers read from the running game (`look.py`): a
dead zone, a stretch of the two axes together, a curve to a share of the look speed, and
a speeding up while an axis is held. Each sample of a fight works out the push anew, to
where the target will be when the push ends. Three things have to be counted in: the
time from a written line to the first turn, the slowing of the view near a target (the
game's aim help), and stands of the game, during which nothing is sent. The unit also
fires while it walks (`moving`). The move stick has the same dead zone on each axis:
`move_stick` allows for it, or a walk would go up to 16 degrees beside its way.

**Rounds and weapons.** The driver reads the rounds of both weapons, or the charge of an
energy weapon. A dry one is changed for the other. With one dry and nobody near it
looks, on the first seven levels, through the game's objects for a weapon that lies
within 7 with something left in it, or goes to one that the level keeps (`ARMS`, with
the way to each). A weapon that bursts is not fired within 2 of the target, nor before
the view is on it: its blast kills the one who fires it. A blade counts as no rounds; it
is told by four pulls that spend nothing. With nothing left the unit runs on or goes in
for blows.

**Vehicles.** From the fourth level on the driver looks through the game's objects for
an empty, upright, still vehicle of a known kind near the way. It stands beside the
driver's door, looks at it and holds the action button. The game asks for three things
there: the unit within 1.25 of the seat's marker, looking at it, and on the side it is
entered from (`vehicle_seat_accepts_approach`). Then it drives along a planned road
(`ROAD`) by turning the view to a place ahead. It lets go of the stick as the vehicle
tips over, backs out when it is held, goes round what held it and round other vehicles,
slows before lips in the floor, and gets out when nothing helps. One that lies on its
side beside the unit is turned up again with the action button. A seat it did not ask
for (a gun on a stand) is left at once.

**Slow stretches.** In a long stand and on a calm walk the view goes down to
the floor, which draws in half the time. Under 2.5 ticks a second for 20 s the
driver logs what the threads do.

## The driver's options

`--drive-opt NAME=VALUE`, as often as needed; a wrong name is refused before
the run. The ones a person may want:

| Option | Default | What it does |
| --- | --- | --- |
| `resume` | none | the goal before which a kept save stands, by its number or its name (`cut7`), or a level's first goal to begin it by the level list: 1079 the fourth, 2003 the fifth, 3003 the sixth, 4013 the seventh, and for the later ones the first goal in `levels/later.py`'s lists (5008 the eighth) |
| `menus` | set by `run.py` | the way through the menus and the difficulty: `new:easy`, `saved`, `levels:easy` |
| `players` | 2 | how many play the campaign on one copy (`split-campaign`); 3 and 4 set `HALO2_PORT_CAMPAIGN_PLAYERS` |
| `skip`, `level2` | 1, 1 | the closing scenes skipped with the A button; the second level's tests, lift and volume 3 done by the driver |
| `save_at`, `save_by` | none | goals before which the driver saves the game and goes on (`--keep-saves` sets it to 2); a second of the run at which it saves |
| `ways` | none | a file of ways in `port/winplay`'s form in place of the known ones |
| `hints` | 1 | walk the known ways; with 0 the search finds each by itself |
| `cell`, `avoid` | 1, one place | the search's grid, and places it keeps out of (x,y,radius, split by `/`) |
| `jump`, `face` | 43, 46 | the goals from which a blocked step is made again with a jump, and the view goes the way the walk does |
| `ride`, `take`, `fight` | 1, 1, 1 | drive vehicles; go for other weapons; fight |
| `fight_range`, `fight_near` | 9, 4 | who begins a fight ("When and whom it fights") |
| `step_away`, `melee` | 2.2, 1.5 | the distances of a step back and of a blow |
| `charge`, `dry` | 4, 4 | full bursts before the unit goes up to a target, and before it leaves one alone that loses nothing |

## Runs from a kept save

A change to the driver is tried from the place it is for, not from start-up.
The pause screen's last entry saves and quits, and that is what the driver
does (`save`): it writes the game's **last checkpoint** to the profile,
not the present moment. So a save waits until that checkpoint is at most 600
ticks old. Saving, quitting and loading again take about 100 s, and the run
goes on from there.

    python3 port/play/run.py --script tutorial --drive --difficulty easy \
        --seconds 7200 --keep-saves door ...            # saves before volume 2 of the third level
    python3 port/play/run.py --script resume --drive --drive-opt resume=2 \
        --seconds 1800 --saves-from door ...            # begins there

Any number of runs can begin from one kept save. It keeps its own difficulty.

**From a level's start by the level list.** A profile that has come to a level
can begin it with no save there. The copy that `--keep-saves` makes of a run
that got into the level is enough:

    python3 port/play/run.py --script level-list --drive --difficulty easy \
        --drive-opt resume=4013 --seconds 2700 --saves-from seven ...

The list opens on the last level the profile played.

## Planning a way (`ways.py`)

`ways.py` plans a way over floors where no run has been yet:

    python3 port/play/ways.py --data FOLDER --volumes 52 --structure 3 \
        --region=-46,25,-88,-45,-16,2 --machines 23,0,7 -- \
        -7.7,-67.1,-13.0 -41.0,-53.8,-12.0 -42.6,-56.2,-12.0

It reads the player's map file in place (the level is the one with that many
trigger volumes), lays one structure's collision mesh out on a grid with
`port/online`'s `menu_fight.py`, and prints the cheapest way in the start's
frame, as `WAYS` has them. It prints numbers only.
`--machines` adds the shapes of doors, lifts and other machines, which the mesh
leaves out; `--list`, `--boxes` and `--weapons` print the machines, trigger
volumes and kept weapons of a region.

It does not know loose things (crates, containers, parked vehicles, scenery),
shut doors or enemies, and one of those stood wherever a run was held on a
planned way. A way over an open edge needs a place every 3.
