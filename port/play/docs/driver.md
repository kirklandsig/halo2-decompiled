# The driver

On Linux the driver has finished each of the first seven levels on easy. The
[later levels needed help](reached.md#how-far-each-level-was-played). See [Running it](../README.md#running-it)
to try it, or read on for its rules, options and how to start from a save.

With `--drive`, `run.py` asks `link.py` to call `drive.py` after each look at the
running game's memory. Each such look is a sample. The driver reads the place, facing,
body and shield of the character it controls (the unit),
the weapons and their rounds, the enemies near it, the level's trigger volumes, doors,
lifts and globals, and the scripts that run (`driver/watches.py`). The driver writes what
it decides as new lines at the end of the run's own copy of the gamepad script
(`build/play/NAME/followed.txt`), and the port's runtime reads them as they come. The kept
script is never written.

- **The driver puts `now mark` before a batch that begins with `+TIME`.**
  Without the mark, if the runtime reads two batches together, the second counts
  [time](../../runtime/docs/gamepad_script.md) from the start of the first batch's last command.
- **The driver can be changed during a run.** A change to `drive.py` or any Python
  file under `driver/` or `planner/` reloads the driver. It keeps the state of the run
  and adds any new places to watch in memory. Look for `drive.py loaded again` in
  `drive.log`. If the new driver fails to load, the log says why and the old one goes on.
- **A kept script can hand over.** The lines between `# drive: hand over volume N` and
  `# drive: given back` are left out of the copy, and the lines after them are held
  until the driver has done that part (`tutorial.txt`, three times in the second level).
  Without `--drive` the walks stay in the script.
- **Samples can interrupt the sound.** `link.py` stops the game while it reads the
  watched places in memory. The stops can account for reports of sound skipped or
  run dry. Judge the sound without `--sample` or `--drive`. Look for `held still by`
  in `drive.log` to see how long the stops took.
  The driver reads long lists itself while the game runs, each in one go. Only the
  main thread's call chain is worked out. The driver aims for a sample every 4 game
  ticks in a fight and every 10 on a calm walk. By default the interval is at least
  0.12 s and at most 0.4 s in a fight or 1 s on a calm walk. `--sample` sets the minimum.
- **Reading places in `drive.log`.** The `pos` in the half-minute status line
  and places marked `world` use world coordinates. Places written with `z` before the
  height use the driver's coordinates. In the third level x is forward from the
  unit's start, y left and z up. The fourth and fifth use world axes with a common
  origin (`level4.START`). The sixth and seventh use world x and y, with heights
  1.57 below world heights. From the eighth on all three are world coordinates.

To ask for a save during a solo run, put an empty file named `save-now` in
`build/play/NAME/`. The driver waits for a checkpoint at most 600 ticks old, counting
from tick 0 if it knows of none. Put `at once` alone in the file to skip the age check.
The driver removes the file when it starts the save. To keep the save after the run,
start the run with [`--keep-saves`](#runs-from-a-kept-save).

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

The numbers below are the default options or constants in the files above.
A tick is one step of the game. There are 30 in a second of game time.

**Walking.**

- From the third level on, each level has a list of goals. See
  [how the goals are numbered](levels.md). A trigger volume is a box that a level's script
  can test for a player. The driver stays in the box long enough for the test,
  or passes the goal if the script has already gone on (`script_is_past`).
  Other goals wait for a wave to end, a door to open or a lift to come down.
- From the third to the seventh level `WAYS` gives the known routes as lists
  of places. A place with a height must be reached within 0.6 of it. `LEADS`
  gives ways back onto a route from where fights end or the game saves.
  From the eighth level on the driver [plans as it goes](levels.md#the-eighth-to-the-fifteenth-level).
- On a known route the driver can try a blocked push again with a jump or step
  to the side. After four pushes without gaining more than 0.2 it tries to rejoin
  the route elsewhere. If the known routes fail, it searches a grid of the floor
  for a while. A short step can be tried again. When the driver gives up on a step
  it closes the way between those two cells in both directions.
- The search keeps out of boxes that kill. A trigger volume can carry a kill
  number, and a unit inside it dies whatever its shield; the driver reads which
  are on (`kills`).
- The unit slows to half a stick at a known drop. A follower does so for drops
  deeper than 1.5. At a place marked `"jump"` the unit jumps with one push
  and crouches in the air, reaching 1.3 up where a plain jump reaches 1.08.
- Where there is nothing beside the floor (`EDGES`, `NARROW`), and everywhere on the later
  levels, a fight's steps go only to where there is floor. A blow throws the unit up to 1.6,
  straight back or aslant. So on the later levels a step away from an enemy leaves 2.0 of floor
  behind the unit where it can, and near an edge it goes along the edge or round the enemy.
  Nearer than 0.8 to a fall the unit steps in if it can gain at least 0.3 of room.
  A dodge must stay at least 0.8 from a fall or, if already nearer, come no closer.
  The map of the floor can draw the outside of a platform like a wall. So a wall with a fall
  within 2.0 behind it, and no floor before that, counts as a fall itself.
- The game takes the move stick's direction relative to the view at each tick.
  When the view turns more than 5 degrees during a step, the driver sets the stick
  again every other tick to keep the step straight (`hold_way`).
- On numbered goals in the fourth to seventh levels, `shut_in` watches for
  4,500 ticks inside a square 14 across. If the last checkpoint is older than
  the stay and no fight is on, the driver goes back to it by the pause screen,
  twice a goal at most. It leaves out planned waits and the goals in `NO_PEN`.

**The shield.** The unit normally retreats when its shield falls below 0.45.
It takes a route to cover from `COVER` or follows its trail back, favoring places
where its shield was full and the enemies are farther away. A lift or a fall clears
the trail. If the unit keeps taking hits on the trail it can go farther back.
In known cover it stays put. If it moves less than 1 in 60 ticks on the way back,
it stops and can fight from there.

The unit normally goes forward again when its shield reaches 0.95 or the retreat
has lasted more than 900 ticks. It retraces its steps, leaving out unsafe places
on narrow floors and at the rim of the ledge before the fifth level's platform
(`has_floor`). On the later levels it plans a new way if a fight has taken it to
the other side of a pit.

Some stretches are run instead, with no fight and no way back (`RUSH`): open ground
where standing costs more than going on. On such a run the driver tries to start each push
while the last is still held, without turning the view first. If it loses at least 0.15 of its
body strength in cover and has done no harm for more than 60 ticks, it can run toward a
numbered goal, normally for up to 400 ticks or until its shield reaches 0.95. With a low
shield it rests if it passes within 7 of the goal's cover (`rests_on_run`).

**After the game restores a checkpoint** the driver takes up the goals again from that
tick. It normally waits up to 600 ticks for the shield to reach 0.99. On a repeat restore it
usually waits at least 300 ticks and can turn toward the suspected attacker. The driver blames
the nearest enemy that saw the unit when it took the hit. The wait ends and the turn is
canceled
if the shield is below 0.7 and has fallen more than 0.02 from its best reading during
the wait. A unit on a run skips the wait with at least 0.6 of its shield. On a repeat
restore the unit normally goes to nearby cover before fighting (`cover_first`).
It skips that walk on a run or when `early` applies.

After two repeat restores in a row that each lost fewer than 400 ticks, `early`
drops the minimum wait. The unit can fight an enemy that sees it from 14 away
before the first hit. On counts 5, 9, 13 and so on the driver tries the usual rules again.

**When and whom it fights.** An enemy is an actor of neither the player's team nor a
friendly one. Normally the driver looks within 9.0. With a weapon whose rounds burst it
aims at the feet. Off the fifth level's platform it can begin from 16 away if an enemy sees it
(`fight_reach`, `aims_below`). With a target in reach and no rest due it normally fights if
the unit took a hit in the last 150 ticks, an enemy is within 4.0, or three enemies see the
unit. It reads what each enemy knows
(`include/ai/props.h`). It favors nearby enemies that see the unit and usually keeps its
target until another comes much closer. Beyond 2.2 it can give up after four harmless bursts.
It also leaves a stationary target after eight bursts if the unit has gone over 250 ticks
without taking a hit. Where a script waits for the group to fall, the driver can try again.
A script can keep an enemy alive for a while by holding its body strength just above zero.
The driver passes over an enemy whose body and shield
together are that low, but not at zero (`past_harm`). Within 2.2 the unit normally steps back.
Within 1.5 it can strike a blow. It throws grenades at groups or a strong enemy and steps
from side to side under fire. The game gives a seated enemy's position relative to
the vehicle or mounted gun. To find the enemy in the world, the driver reads the
center of the body in world coordinates and takes a point 0.35 below it. The unit
fires at a seated enemy from a distance. It approaches on foot only when a goal
calls for boarding the vehicle (`later_rides.py`).

**Swarms.** From the seventh level on small creatures come by the dozen, run at the unit
and burst on it, each for a seventh of its shield on easy. A swarm's leader, if any, has
no unit. `swarms.py` finds individual creatures among the level's objects. The unit
fires at them lower and at arm's length too, for a blow goes over them. It throws them
no grenades. Only on later levels can it hunt them. It walks on past those on another floor,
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
turn, the slowing of the view near a target (the game's aim help), and pauses
in the game, during which the driver sends nothing. The unit also fires while it walks (`moving`), but
at nobody far above or below it while it brings a tilted view back to level, or it would
never get there. The move stick has the same dead zone on each axis: `move_stick` allows
for it, or a walk would go up to 16 degrees beside its way.

**Rounds and weapons.** The driver reads the rounds of both weapons, or the charge of an
energy weapon. The game's own definition of each weapon tells it whether that is a blade,
and whether it fires once a pull of the trigger and how soon again (`make_of`). Such a
weapon is pulled as fast as it fires; any other is held. An energy weapon that is held too
long overheats and stays dead for some 75 ticks. So the driver lets go at 0.7 of that heat, or
sooner if one more shot would overheat it, but never below 0.05. It normally fires again once
the heat in both hands is below 0.3 (`mind_the_heat`). The unit changes an empty weapon for
the other. On levels three to seven it normally draws a blade when out of ammunition
and can keep it in hand with two rounds or fewer in the other weapon. On the seventh
level's top floor it draws one to fight and cut the parts. For blows it prefers the blow button because
the trigger makes it leap, which can take it over an edge.

On levels three to seven the driver looks for a weapon when both are dry. To replace a
dry spare with 1 to 60 rounds in hand, it waits for at least 0.9 of its shield and
more than 150 ticks since the last hit. Normally there must
also be no enemy within 9 on the same floor. The driver looks within 7 on that floor
for a weapon with at least 12 rounds (`WORTH`). `ARMS` gives routes to weapons the
level keeps. The driver normally tries these when both weapons together are down to
200 rounds. `ARMS_UNDER` changes that limit for some goals. After two trips in vain
to one weapon the driver leaves it alone unless both weapons are dry. Two pushes in a row that
move the unit less than 0.2 each can make the driver skip a waypoint or end the trip. The unit
leaves cover by the way it came in before going for a weapon lying nearby. With both weapons
dry it can take a route in `ARMS` once more
than 60 ticks have passed since the last hit. At goals in `RUN_DRY` it can take
that route under fire too, and fights only enemies within 1.2.

In a fight on the fifth level the driver fires explosive rounds only when the view is on the
target and the target is at least 2 away. It holds fire if the enemy is known to
have no sight of the unit, or if the unit is on the platform. With nothing left, or a blade kept in the
hand, the unit runs on or goes in for blows. On levels three to seven it can load a magazine
less than half full outside a fight when nobody is near. The game itself can reload in the
middle of a fight when too few rounds remain for a shot. The button that loads is the action
button, so it is let be while that is held at a control.

**A weapon in each hand.** In a lull on levels three to seven, the unit can take a weapon
within 3 for its free hand if the loaded weapon in its right hand pairs with it and
both fire the same way (`both_hands.py`). It does not look for a weapon for the left hand on the fifth level's
platform or its approach. With two weapons it pulls both triggers together. The left trigger throws no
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
different enemies, it aims where the enemy is now. With no such enemy it fires at the nearest
one if the view is on it and it is within 22 horizontally. It avoids shots closer than 5.5
because the blast can reach the unit. For up to 900 ticks it stops to fire at three or more
enemies ahead within 16 that see the unit. It backs off if the nearest is
closer than 10 (`before_group`).

**Slow stretches.** The driver can look down during a quiet wait or walk to
give the game less to draw. Outside fights `pace.py` measures the last 15 to
20 s. Below 2.5 ticks a second it tries to read the threads' times twice, at
least 20 s apart, then turns the view to the right. The threshold falls to
1 tick a second when looking down or following the walk with the view.

## The driver's options

Give `run.py` a `--script` and `--drive`, then `--drive-opt NAME=VALUE` as often
as needed. A wrong option name is refused before the run. See
[The scripts](scripts.md) before setting `menus` yourself. Doing so leaves the
script's own menu presses in place.

| Option | Default | What it does |
| --- | --- | --- |
| `resume` | none | the goal before which a kept save stands, by its number or its name (`cut7`), or a level's first goal to begin it by the level list: 27 the third, 1079 the fourth, 2003 the fifth, 3003 the sixth, 4013 the seventh, and for the later ones the first goal in `levels/later.py`'s lists (5008 the eighth) |
| `menus` | set by `run.py` for scripts in `MENU_SCRIPTS` with `--menus screens`, otherwise none | `new`, `saved`, `levels`, `shared` or `shared-kept`. Append `:easy`, `:normal`, `:heroic` or `:legendary` to choose a difficulty |
| `players` | 2 | how many play the campaign on one copy (`split-campaign`); 3 and 4 set `HALO2_PORT_CAMPAIGN_PLAYERS` |
| `skip`, `level2` | 1, 1 | press A through closing scenes up to the seventh level, the sixth level's opening scenes and the seventh's core and flight scenes (also the first level and the third's opening scene with `menus`); the driver answers the second level's look tests and walks to volumes 5, 0 and 3 between scripted presses |
| `save_at`, `save_by` | none | goals before which the driver saves the game and goes on (`--keep-saves` sets it to 2); a second of the run at which it saves |
| `ways` | none | a file of ways in `port/winplay`'s form. Its ways take the place of the known ones to the same goals, and the others stay |
| `hints` | 1 | walk the known ways; with 0 the search finds each by itself |
| `cell`, `avoid` | 1, one place | the search's grid, and places it keeps out of (x,y,radius, split by `/`) |
| `jump`, `face` | 43, 46 | the goals from which a blocked step is made again with a jump, and the view goes the way the walk does |
| `ride`, `take`, `fight` | 1, 1, 1 | drive vehicles; go for other weapons; fight |
| `fight_range`, `fight_near` | 9, 4 | who begins a fight ("When and whom it fights") |
| `step_away`, `melee` | 2.2, 1.5 | the distances of a step back and of a blow |
| `charge`, `dry` | 4, 4 | full bursts before the unit may close for a blow (sooner with empty weapons or a blade), and before it leaves a target alone that loses nothing |

## Runs from a kept save

To try a change part way through the campaign, first keep a single player's save.
The driver's `save` method chooses Save and Quit on the pause screen. The game
tries to restore its **selected checkpoint** and writes the resulting state to the
profile. The driver loads it again and plays on. At the end of the run
`--keep-saves door` copies the saved files to `build/play/saves/door/`.

With `--drive`, `--keep-saves` also asks the driver to save before goal 2.
To choose other goals give their numbers or names separated by commas, as in
`--drive-opt save_at=43,42`. An empty `--drive-opt save_at=` turns off saves by goal.

From the third level on, the driver waits at least 60 ticks after the way to the
chosen goal opens. If the last known checkpoint is over 600 ticks old, it keeps
trying at that goal and the next two. It can miss the save altogether.
`--drive-opt save_by=900` asks for a save once 900 seconds of the run have passed,
without checking the checkpoint's age.

From the repository's root, with `COPY` and `FILE` as in [Running it](../README.md#running-it):

    python3 port/play/run.py --script tutorial --drive --difficulty easy \
        --seconds 7200 --keep-saves door --no-trace --data COPY --xbe FILE --name walk

Look in `build/play/walk/drive.log` for `saving and quitting before goal 2`
and then `the save goes on`. If the first message names a later goal, replace
`2` in `resume=2` below with that goal. Wait for the run to end and check that
the count before `saved game files kept as door` is greater than zero. The count
alone cannot tell you whether the campaign was saved. Reusing `door` replaces
the kept files.

    python3 port/play/run.py --script resume --drive --drive-opt resume=2 \
        --seconds 1800 --saves-from door --no-trace --data COPY --xbe FILE --name again

Look for `from a kept save, at goal 2` in `build/play/again/drive.log`, with
the goal you gave to `resume`.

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

`COPY` is the disc image, or the folder that contains `maps/`. `--volumes` selects
a level by its [count of trigger volumes](levels.md). `--structure` selects one
part of its collision mesh. The six bounds of `--region` are x low and high,
y low and high, z low and high. `--` ends the options so the first x can be
negative. Each place after it is `x,y,z` in the same coordinates as the region,
or a trigger volume number. In this example a number would mean the box's center.

For this example expect counts of surfaces and places to stand, then a route
between each pair of consecutive points. Look for the places and actions to
put in `WAYS`, or `no way` where the search failed. The exit status is 1 if
any route falls short. The grid comes from
`port/online/menu_fight.py`. Check the route in play for loose objects, shut
doors, enemies and open edges.

To inspect the region without planning a route, leave out `--` and the places
after it. Add any of these options before `--` if you keep the places.

- `--list` shows the machines. Use the number after `machine` in the output
  for `--machines`, which adds their shapes where they were placed.
- `--weapons` lists the weapons the level keeps in the region.
- `--boxes 21,26` prints the corners and heights of those two volumes.

`--frame` takes the origin's world x, y and z and the facing in degrees.
For the sixth and seventh levels give `--frame 0,0,1.57,0` to match places
written with `z` in the log, or `--frame 0,0,0,0` to match `WORLD_WAYS`.

From the eighth level on, `ways.py` uses [the driver's planner](levels.md#the-eighth-to-the-fifteenth-level).
Give places in world coordinates. The route search ignores `--region`, `--machines`,
`--jump` and `--drop`.
