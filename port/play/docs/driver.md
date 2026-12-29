# The driver

The driver plays the campaign by itself. This page has its files, its rules and its
options, and how to begin from a kept save.

`run.py --drive` names `drive.py` to `link.py` as its sample module. After every sample
`link.py` calls it with what the sample read: the unit's place, facing, body and shield,
the weapons and their rounds, the enemies near it, the level's trigger volumes, doors,
lifts and globals, and the scripts that run (`driver/watches.py`). The driver writes what
it decides as new lines at the end of the run's own copy of the gamepad script
(`build/play/NAME/followed.txt`), and the port's runtime reads them as they come. The kept
script is never written.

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
- **Samples are not free**: each stops the whole game while `link.py` reads the
  watched places one by one, for some 0.03 s, and at times for seconds, and the sound
  with it: what standard error says of sound skipped or run dry comes, in a driven or
  sampled run, from those stops and not from the port. Judge the sound in a run
  without samples. To keep the stops short the driver reads the game's long lists
  itself, each in one go while the game runs. To keep them few it asks for one every 4
  ticks in a fight (0.12 s at the least) and every 10 on a calm walk (a second at the
  most), and only the call chain of the game's own thread is worked out.
- **Its log** (`drive.log`) has places, distances, ticks and counts only, nothing of the
  game's data. A place is given in the level's start frame: x forward from where the
  unit starts, y to its left, z up. From the fourth level on the axes are the world's
  own, and from the sixth on so is the origin, but for heights in the sixth and seventh,
  which are 1.57 lower in the log.

A file named `save-now` put into `build/play/NAME/` asks a going run to save once the
game has a checkpoint at most 600 ticks old; with `at once` in the file, to save the
last one, however old it is.

## The driver's files

`Driver` is one class, and most files of `driver/` have a part of it with the numbers
that part goes by. No two parts may have a method of the same name (a check sees to
it). What the driver knows of the run is in the dictionary `s`, its options in `o`.
`state.py` lists the keys of `s` by subject: who writes each, and what it means.

| Files | What the part does |
| --- | --- |
| `beside.py` | what `link.py` calls: loads the driver, hands it each sample, keeps its failures out of the run |
| `watches.py`, `level_state.py`, `objects.py` | the places in the game's memory that are read, and what they say: volumes, devices, globals, the unit, vehicles and machines |
| `state.py` | the list of what the parts keep of the run in `s` |
| `geometry.py` | boxes, angles and distances |
| `options.py`, `menus.py`, `saves.py`, `level_changes.py` | the options; the way through the menus; saving and going back; from one level to the next |
| `goals.py`, `walk.py`, `search.py`, `runs.py` | what comes next, the known way there, the search where that fails, and the stretches that are run |
| `look.py`, `view.py`, `pace.py` | the game's own rules for the two sticks, where the view goes, and how often a sample is taken |
| `enemies.py`, `swarms.py`, `fight.py`, `steps.py`, `aim.py`, `shooting.py`, `weapons.py`, `both_hands.py` | who is there, when a fight begins and ends, the feet, the aim, the trigger, the rounds, and a second weapon in the left hand |
| `retreat.py`, `set_backs.py` | the shield, the cover during a wait, and the stand after a set back |
| `boarding.py`, `driving.py`, `flying.py` | into a vehicle, along a road, through the air |
| `later_play.py`, `later_steps.py`, `later_rides.py`, `planned_walk.py`, `conditions.py` | the eighth to the fifteenth level: their steps, their vehicles, the walk along the planner's ways, and what a step waits for |
| `other_player.py`, `shared_campaign.py` | the second player of a campaign on one copy, and a third and a fourth, who walk after the first; what the driver does for them |
| `levels/level2.py` to `level7.py`, `level5_platform.py`, `level7_top.py`, `later.py` | one level each, and in `later.py` the eighth to the fifteenth: goals, ways, weapons, cover, and the waits that only it has |

## The driver's rules

What the driver does, by what it is for. The numbers are its options, or constants
of the same meaning in the part's file.

**Walking.**

- A level has a list of goals. A trigger volume is a box that a level's script
  can test for a player. The driver stays in the box long enough for the test,
  or passes the goal if the script has already gone on (`script_is_past`).
  Other goals wait for a wave to end, a door to open or a lift to come down.
- From the third to the seventh level `WAYS` gives the known routes as lists
  of places. A place with a height must be reached within 0.6 of it. `LEADS`
  gives ways back onto a route from where fights end or the game saves.
  From the eighth level on the driver [plans as it goes](levels.md#the-eighth-to-the-fifteenth-level).
- A push that moves nothing is made again with a jump, then with a step to the
  side. Four pushes that bring the unit no nearer send it to another place of
  the way. When several have failed, a search over a grid of the floor takes
  over for a while, in which a step that does not arrive shuts that edge.
- The search keeps out of boxes that kill. A trigger volume can carry a kill
  number, and a unit inside it dies whatever its shield; the driver reads which
  are on (`kills`).
- Over a drop the unit goes at half a stick, and so does a player who follows
  it. A place marked `"jump"` is taken with one push, the jump button, and the
  crouch button in the air, which reaches 1.3 up where a plain jump reaches
  1.08.
- Where there is nothing beside the floor (`EDGES`, `NARROW`), and everywhere on the later
  levels, a fight's steps go only to where there is floor. A blow throws the unit up to 1.6,
  straight back or aslant. So on the later levels a step away from an enemy leaves 2.0 of floor
  behind the unit where it can, and near an edge it goes along the edge or round the enemy.
  Nearer than 0.8 to a fall the unit steps in from it, and it dodges to no such place.
  The map of the floor can draw the outside of a platform like a wall. So a wall with a fall
  within 2.0 behind it, and no floor before that, counts as a fall itself.
- The game takes the move stick from the view as it is at each tick. While the view turns,
  the driver sets the stick again every other tick, or a step would bend (`hold_way`).
- On numbered goals in the fourth to seventh levels, `shut_in` watches for
  4,500 ticks inside a square 14 across. If the last checkpoint is older than
  the stay and no fight is on, the driver goes back to it by the pause screen,
  twice a goal at most. It leaves out planned waits and the goals in `NO_PEN`.

**The shield.** Under 0.45 of it the unit goes back along the places it came by,
to the latest where its shield was full, or to a place of `COVER` known to be
out of sight, and stands until it is full. If it is still hit there it goes on
to an older of those places. A walk back that gains no ground for 60 ticks ends where
the unit is, and the unit fights from there. A lift or a fall ends the list of them, for there is
no way back up. Then it walks forward again by the same places, but not to one beside a
narrow floor of the towers, where it had slipped off, nor to the rim of the ledge before
the fifth level's platform (`has_floor`). On the later levels it gives that way up where a
fight has led it to the other side of a pit, and plans a new one.

Some stretches are run instead, with no fight and no way back (`RUSH`): open ground
where standing costs more than going on. On such a run each push of the stick takes over
from the last one while that is still held, and the view does not turn first, so the
unit never stands still between two looks at the game. A unit that is still hit where it
went back to, and does no harm from there, runs on as well, for 400 ticks or until its
shield is full again. A run that passes within 7 of the goal's cover with a low shield
rests there first (`rests_on_run`).

**After the game restores a checkpoint** the driver takes up the goals again from that
tick. It normally waits up to 600 ticks for a full shield. On a repeat restore it waits at
least 300 ticks and turns toward the last hit if it knows where that came from. A shield
that falls below 0.7 during the wait ends it and cancels the turn. A unit that runs for it
does not wait if it has 0.6 of its shield. The game may have made the checkpoint in view
of enemies. So on a repeat restore the unit goes to a place of `COVER` near it first,
before any fight, and waits there (`cover_first`).

After two repeat restores in a row that each lost fewer than 400 ticks, `early`
drops the minimum wait. The unit can fight an enemy that sees it from 14 away
before the first hit. On counts 5, 9, 13 and so on the driver tries the usual rules again.

**When and whom it fights.** An enemy is an actor of neither the player's team nor a
friendly one. Normally the driver looks within 9.0. With a weapon whose rounds burst it
begins from 16 away, before a group is near, and aims at the feet (`fight_reach`,
`aims_below`). It fights if the unit took a hit in the last 150 ticks, an enemy is
within 4.0, or three enemies see the unit. It reads what each enemy knows
(`include/ai/props.h`). It favours nearby enemies that see the unit and usually keeps its
target until another comes much closer. It leaves a target alone if four full bursts do
no harm while the target stays in place. Where a script waits for the group to fall, the
driver can try again. A script can also protect an enemy from death for a while: its
body then stops just above zero. The driver passes over an enemy whose body and shield
together are that low, but not at zero (`past_harm`). Within 2.2 the unit steps back,
within 1.5 it strikes a blow. It throws grenades at groups or a strong enemy and steps
from side to side under fire. The game counts the place of whoever sits in a vehicle or
at a mounted gun from there, so for these the driver takes a point 0.35 below the middle
of the body, which the game keeps for the world. In a fight it fires at them and does
not go to them on foot. Only a goal that boards an enemy's vehicle sends the unit there
(`later_rides.py`).

**Swarms.** From the seventh level on small creatures come by the dozen, run at the unit
and burst on it, each for a seventh of its shield on easy. A whole swarm is one actor
without a unit, so `swarms.py` finds the creatures among the level's objects. The unit
fires at them lower and at arm's length too, for a blow goes over them. It throws them
no grenade and does not go to look for them. It walks on past those on another floor,
and past all of them once it has nothing left to fire (`out_of_reach`). They head
straight for their target and ask nothing about walls
(`src/ai/swarms/swarm_creature_steering.cpp`), so in a corner they run against one for as long as
the target is behind it. That is the original's own.

**Aim.** How the look stick turns the view is the game's own rule
(`src/players/input_gamepads.cpp`, `input_gamepad_mapping.cpp` and `player_control_read_gamepad`
in `src/players/player_control_gamepad_input.cpp`), and the driver does the same sums with
numbers read from the running game (`look.py`): a dead zone, a stretch of the two axes
together, a curve to a share of the look speed, and a speeding up while an axis is held.
Each sample of a fight works out the push again, to where the target will be when the
push ends. Three things have to be counted in: the time from a written line to the first
turn, the slowing of the view near a target (the game's aim help), and stands of the
game, during which nothing is sent. The unit also fires while it walks (`moving`), but
at nobody far above or below it while it brings a tilted view back to level, or it would
never get there. The move stick has the same dead zone on each axis: `move_stick` allows
for it, or a walk would go up to 16 degrees beside its way.

**Rounds and weapons.** The driver reads the rounds of both weapons, or the charge of an
energy weapon. The game's own definition of each weapon tells it whether that is a blade,
and whether it fires once a pull of the trigger and how soon again (`make_of`). Such a
weapon is pulled as fast as it fires; any other is held. An energy weapon that is held too
long overheats and stays dead for some 75 ticks. So the driver lets go at 0.7 of that heat,
or sooner if one more shot would overheat it, and fires again at 0.3 (`mind_the_heat`). A
dry weapon is changed for the other. A blade is carried and drawn only when nothing else is
left to fire, and it strikes by the blow's button: the trigger's blow is a leap, which can
end over an edge.

From the third to the seventh level the driver looks for a weapon when both are dry, or in
a lull when the spare is dry and the one in hand has 60 rounds or fewer. A lull has no
enemy within 9 on the same floor, for that one may be chasing the unit. It looks on the
same floor within 7 and checks how much ammunition is left (`WORTH`). `ARMS` gives routes
to weapons the level keeps, for when both weapons together are down to 200 rounds; after
two trips in vain to one the driver leaves it alone unless both weapons are dry. A trip
whose pushes hardly move the unit has a wall before it and ends, for the walk to the goal
knows ways round. Out of a cover the unit first goes back the way it came in. A dry unit
fetches one once nothing has hit it for 60 ticks. At the goals in `RUN_DRY` it goes under
fire too, and fights only whoever is within 1.2 of it.

In the fifth level the driver holds fire with a weapon that bursts until the view is on
the target and the target is at least 2 away. With nothing left, or a blade kept in the
hand, the unit runs on or goes in for blows. While nobody is near or fought it loads a
magazine that is less than half full, for the game itself loads an empty one only, in the
middle of a fight. The button that loads is the action button, so it is let be while that
is held at a control.

**A weapon in each hand.** From the third to the seventh level an unhurt unit whose left
hand is free takes a second weapon that lies within 3 in such a lull, if the game lets
both be held together and both fire the same way for a pull of the trigger
(`both_hands.py`). It then pulls both triggers together. The left trigger throws no
grenade meanwhile, and a blow would drop the left weapon, so the unit fires at an enemy
at arm's length too and strikes only once both are empty. It goes to the weapons that
the level keeps only then too, for the button that changes weapons puts the left one
down.

**Vehicles.** In the fourth and fifth levels the driver looks near the road for an upright,
still vehicle of a known kind with nobody driving. It stands beside the driver's door,
looks at it and holds the action button. `boarding.py` walks to within 0.25 of the spot
beside the seat, or tries from within 1.25 of the seat where it comes no nearer. The game
checks the distance from the eye to the seat's marker, the aim, the angle of approach and
the relative speed against the seat's limits (`vehicle_seat_accepts_approach` in
`src/characters/unit_object_type.cpp`). The driver then follows a planned road (`ROAD`) by turning the
view to a place ahead. It lets go of the stick as the vehicle tips over, backs out when it
is held, goes round what held it and round other vehicles, slows before lips in the floor,
and gets out when nothing helps. One that lies on its side beside the unit is turned up
again with the action button. A seat it did not ask for (a gun on a stand) is left at once.

The fourth level's vehicles turn with the view, so their guns fire ahead only.
The fifth level's vehicle follows the move stick relative to the view. It can follow
the road while its gun turns toward the nearest enemy in range that sees the unit,
even one behind it. The driver waits at least 40 ticks between shots. It fires when
the horizontal aim is within 2.5 degrees of the target or within 0.35 at the
target's distance. It aims where the enemy will be six ticks later if it goes on as it
did between the last two looks. If those were more than 30 ticks apart, or at two
different enemies, it aims where the enemy is now. With no such enemy it fires at
the nearest one if the view happens to be on it. It avoids shots closer than 5.5
because the blast can reach the unit. So the vehicle does not drive into a group: before
three or more enemies ahead that see the unit it backs off to 10, stands there and
fires, for 900 ticks at the most (`before_group`).

**Slow stretches.** The driver can look down during a quiet wait or walk to
give the game less to draw. Outside fights `pace.py` measures the last 15 to
20 s. Below 2.5 ticks a second it tries to read the threads' times twice, at
least 20 s apart, then turns the view to the right. The threshold falls to
1 tick a second when looking down or following the walk with the view.

## The driver's options

`--drive-opt NAME=VALUE`, as often as needed; a wrong name is refused before
the run. The ones a person may want:

| Option | Default | What it does |
| --- | --- | --- |
| `resume` | none | the goal before which a kept save stands, by its number or its name (`cut7`), or a level's first goal to begin it by the level list: 27 the third, 1079 the fourth, 2003 the fifth, 3003 the sixth, 4013 the seventh, and for the later ones the first goal in `levels/later.py`'s lists (5008 the eighth) |
| `menus` | set by `run.py` | the way through the menus and the difficulty: `new:easy`, `saved`, `levels:easy` |
| `players` | 2 | how many play the campaign on one copy (`split-campaign`); 3 and 4 set `HALO2_PORT_CAMPAIGN_PLAYERS` |
| `skip`, `level2` | 1, 1 | the scenes up to the seventh level's end (the first and the third level's opening ones only with `menus`) skipped with the A button; the second level's tests, lift and volume 3 done by the driver |
| `save_at`, `save_by` | none | goals before which the driver saves the game and goes on (`--keep-saves` sets it to 2); a second of the run at which it saves |
| `ways` | none | a file of ways in `port/winplay`'s form. Its ways take the place of the known ones to the same goals, and the others stay |
| `hints` | 1 | walk the known ways; with 0 the search finds each by itself |
| `cell`, `avoid` | 1, one place | the search's grid, and places it keeps out of (x,y,radius, split by `/`) |
| `jump`, `face` | 43, 46 | the goals from which a blocked step is made again with a jump, and the view goes the way the walk does |
| `ride`, `take`, `fight` | 1, 1, 1 | drive vehicles; go for other weapons; fight |
| `fight_range`, `fight_near` | 9, 4 | who begins a fight ("When and whom it fights") |
| `step_away`, `melee` | 2.2, 1.5 | the distances of a step back and of a blow |
| `charge`, `dry` | 4, 4 | full bursts before the unit goes up to a target, and before it leaves one alone that loses nothing |

## Runs from a kept save

To try a change part way through the campaign, first keep a single player's save.
`save` chooses Save and Quit on the pause screen. The game writes its **last
checkpoint** to the profile. The driver loads it again and plays on.

`--keep-saves door` asks the driver to save before goal 2 unless you give
`--drive-opt save_at=` with your own goals, their numbers or names split by commas. This
works from the third level on. The driver waits 60 ticks after the way opens. If the last
known checkpoint is over 600 ticks old, it can put the save off to either of the next two
goals. `save_by` takes a time in seconds from the start of the run and makes no check on
the checkpoint's age.

From the repository's root, with `COPY` and `FILE` as in [Running it](../README.md#running-it):

    python3 port/play/run.py --script tutorial --drive --difficulty easy \
        --seconds 7200 --keep-saves door --no-trace --data COPY --xbe FILE --name walk

Look in `build/play/walk/drive.log` for `saving and quitting before goal 2`
and then `the save goes on`. If the save came later, use the goal in the first
message below. Wait for `saved game files kept as door` at the end of the run.
That message alone says only that the files were copied. Reusing `door` replaces them.

    python3 port/play/run.py --script resume --drive --drive-opt resume=2 \
        --seconds 1800 --saves-from door --no-trace --data COPY --xbe FILE --name again

Look for `from a kept save, at goal 2` in `build/play/again/drive.log`.

Any number of runs can begin from one kept save. It keeps its own difficulty.

**From a level's start by the level list.** For this example use a run kept
with `--keep-saves seven`. Its profile needs a saved campaign so the second
campaign entry opens the level list. The seventh level must be available and
selected when the list opens. The game remembers the last choice.

    python3 port/play/run.py --script level-list --drive --difficulty easy \
        --drive-opt resume=4013 --seconds 2700 --saves-from seven \
        --no-trace --data COPY --xbe FILE --name list

The driver presses A on the selected row. `resume=4013` tells it which goal
to play first. It does not move the selection. Look for `at goal 4013` in
`build/play/list/drive.log`.

## Planning a way (`ways.py`)

`ways.py` plans a way over floors where no run has been yet:

    python3 port/play/ways.py --data COPY --volumes 52 --structure 3 \
        --region=-46,25,-88,-45,-16,2 --machines 23,0,7 -- \
        -7.7,-67.1,-13.0 -41.0,-53.8,-12.0 -42.6,-56.2,-12.0

`COPY` is the disc image, or the folder that contains `maps/`. `--volumes` selects a level by its count of trigger
volumes. `--structure` selects one part of its collision mesh. The six bounds
of `--region` are x low and high, y low and high, z low and high. `--` ends
the options so the first x can be negative.

For this example expect counts of surfaces and places to stand, then a route
between each pair of consecutive points. Look for the places and actions to
put in `WAYS`, or `no way` where the search failed. The grid comes from
`port/online/menu_fight.py`. Check the route in play for loose objects, shut
doors, enemies and open edges.

`--list` shows the machines in the region. Give `--machines` their machine
numbers, not their script object numbers. It adds their shapes where they
were placed. `--weapons` lists the region's kept weapons. `--boxes 21,26`
prints the corners and heights of those two volumes.

For the sixth and seventh levels give `--frame 0,0,1.57,0` to match the driver's
log, or `--frame 0,0,0,0` to match `WORLD_WAYS`. For the later levels see
[the other planner](levels.md#the-eighth-to-the-fifteenth-level).
