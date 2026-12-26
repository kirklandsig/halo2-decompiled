# The rules the harness plays by

How [run.py](../README.md#running-it) chooses the next gamepad press. An *answer* is the part of the harness
that plays through one of the game's tests or waits. The *unit* is the character it moves.
Distances are in the game's own units. The harness counts a shield of 0.95 or more as full.

## Presses

The game reads the gamepad once for each frame it draws, and takes a press as it goes down, by the screen that is up at
that moment. A press is lost when no frame is drawn while it is down, or when it goes down before its screen is there. A
busy machine draws a menu frame every few seconds, so:

- **`--script-delay auto`**, the default, delays the script only enough to put the first press at least 5 s
  after the slowest of the last 12 starts with the same graphics and file tracing settings. It reads
  `build/winplay/title-times.tsv` and assumes 21.4 s to the title if none match. If the frames show that
  the title could not have taken the first press, the harness starts again up to twice. To measure this,
  ask for frames with `--every`, `--at` or `--frames`.
- **`--script-hold 8`** extends shorter `press` steps in the first script to 8 s so a slow frame is less
  likely to miss them.

The run reads a changed copy of the script; port/play's file stays as it is. `--then` puts a second script after the
first, `--then-repeat` repeats it to the time limit.

**Who plays the pad** (`--pad`): `script`, the program's own script reader, as port/play uses it; `follow`, the same
reader on a copy that it goes on reading, to which the harness adds lines while the run goes; `live`, the harness
itself, through a stand-in gamepad library. `script` is the default. `--answer-view` works with `live` by
watching the camera. Answering by the level's counts or going on to the control needs `follow`.
An answer holds the stick for a number of gamepad reads. When a frame takes less than two game ticks,
the harness allows two ticks per read so the game has time to act on the push.

## The first two levels

To play on after the menus, add these options to the [campaign command](../README.md#running-it).
Allow more time with `--seconds`. The report gives the answers in the order they ran.

    --pad follow --answer-view --answer-device --answer-volume --volume-next --answer-revert

For the later levels also add `--answer-level --scripts`. Give each [way file](way_files.md) with
`--level-way FILE`. Add `--plan-ways` to let the harness find routes over the level's floors.

- **`--answer-view`**: the second level asks the player to look up, down, up and down. Each answer is a few short taps
  of the look stick, judged by the level's own two counts (`--look-by counts`): once the view is 15 degrees past level
  the way asked, the test passes. Looking the wrong way can select inverted look. The harness shortens its
  taps at 8 degrees and waits for the count without tapping at 30 degrees.
  Then the player walks, in a widening square, until the next answer takes over.
- **`--answer-device`** walks to the tutorial's control and faces it. The harness tries places 0.75, 0.6 and
  0.45 from its centre, first in front and then from other angles. It waits until the control can be used
  and presses the action button. A device group reading of 0.99 or more counts as success.
- **`--answer-volume`**, **`--volume-next`**: walks back by the player's own path into the volume the level waits for
  next, is lifted to the next floor, and walks into the volume there. A ride ends the level.
- **`--answer-follow`** walks after the guide once the control is used. Choose it in place of
  `--answer-volume` and `--volume-next`. It cannot lead into `--answer-level`.
- **`--answer-revert`**: should the player die there, the look tests come again and are answered again.

## What a level waits for (`--answer-level`)

From the third level on, one answer plays every level. A level's story goes on when its scripts' waits pass, and most
wait for the player's unit to stand in a box, a *trigger volume*. With `--scripts` the harness reads the script threads
as they run, and with them the volume each one tests.

- The unit enters a volume a script is testing. Three successive readings of the scripts without that test
  tell the harness that the wait has passed.
- **Order.** A `goals` line lists the volumes and changes of structure to pursue, in order. Without it the
  harness prefers a volume with a route near the unit. If several qualify, it favours one whose route
  passes through fewer of the others before comparing priority and distance.
- **Standing.** When the script that waited goes on to something else (a squad's end, a machine), the unit stands where
  the wait passed until the script waits for a volume again or ends. The usual limit is 600 s on one step.
  For the first 1,800 s of the stand, a change of script function or expression restarts that timer.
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
- **A set back.** A fall of more than 50 ticks from the game's highest time usually means a return to a
  checkpoint. The harness reads the waits anew and lets the shield recover. A hit ends the rest early.
  A new count of trigger volumes means another level if the clock fell too, or if two reads agree on the
  new count. The clock can also go back when the opening scene ends.
- **Nothing to go for.** If no goal has been asked for in 6 s, the harness looks for a nearby route marked
  `onward V W 0`. It tries each such route once between returns to a checkpoint. The unit can still retreat
  to let its shield recover.

## Going there

1. **A route from the way file.** The harness first joins routes whose ends and starts are within 2.0
   horizontally and 0.6 in height. It looks for the nearest point on the joined route within 6.0
   horizontally and 0.6 in height of the unit. If the unit is already heading past it, it takes the next point.
2. **A planned way** (`--plan-ways`): `plan.py` reads the level's collision mesh from the running game and finds steps,
   drops and jumps to a place in the box. On the way to a weapon it can include the floor of an object
   carrying a volume. Loose crates and vehicles are absent from the mesh. If one blocks the unit, the
   harness reads its position and asks the planner to go round it next time. It allows four plans per wait.
   If the unit has moved more than 1.0 horizontally since the request (0.5 near edges), it can discard
   the answer and try again without using up a plan. It does this at most three times in a row and
   never on a moving deck.
3. **A straight walk**, then **a search** over cells 1.0 wide (`--level-cell`), each open until a step into it fails,
   and a finer one near a box on another floor (`--level-fine`). The search ends as soon as the unit comes across the
   file's way.

The harness points the move stick at the next place. It estimates how long to hold it from the distance
earlier pushes moved the unit. It steers by the unit's own record. `--camera-walk` uses the camera,
whose direction can be as old as the last frame drawn.

After three pushes in a row that gain nothing, or eight tries at one place, the harness can skip a place
almost reached or go back one place. It allows up to three steps back on a route from the file and none
on a planned route. After a fall it looks for a nearby place at the unit's new height.

**Doors** are machines, and no part of the mesh. The harness reads each door's state. At a shut one the unit stands
beside it for up to 25 s, since most open for a unit that is near. A way left at a door that stayed shut is taken up
again when the door opens. Where the file has another way (`or`), that one is tried. A door whose own flag says that it
opens for nobody (a script lets one of two go, by chance) is not waited at: the other way is taken at once.

**The clock.** A unit that does not get on for 240 s goes back to the level's checkpoint, by the game's own save and
quit. After a fall it allows 12 s to find a way back. If the unit is still more than 2.0 below the way
with no route or plan pending, it goes back to the checkpoint. Progress includes a new place, the next
place of a way, a wait passed, a script that does something else, a fight, a weapon fetched. The clock stands still at a
door that a group keeps shut, for 900 s at one door. Three times in a row from one checkpoint at most; then it is let
be. `--no-go-back` turns this off.

## Fights

- **Who is an enemy**: a biped whose team is not at peace with the player's, by the game's own table of teams. On the
  sixth level the player's allies change. The planner checks lines of sight every 0.4 s. On ordinary
  ground the unit can fight an enemy until the planner reports it hidden. On a moving deck it needs
  a recent sighting. An enemy within 1.5 horizontally and 0.6 in height always counts as seen.
- **When.** A fight usually begins within 4.0. The range extends to 6.5 for 8 s after a hit, for enemies
  seen with a shield of at least 0.3, on a deck or during a hunt. The unit usually runs past enemies
  on a route marked `run` unless one blocks it.
- **The aim** is by the game's own rule for the look stick (dead zone, curve, speed, the help near an enemy), read from
  the running game and worked backward ten times a second, with the enemy's own movement led. The view comes from the
  player's control record. A push lasts three frames at the least: the game holds the stick for the whole of one, and on
  a busy machine shorter pushes would swing the view to and fro.
- **Fire.** The unit holds the trigger for automatic fire. While aiming it pulls every 8 ticks for single
  shots and every 13 for bursts. If it cannot read the trigger type, it uses separate pulls when the
  most rounds it has seen loaded is 1 to 40. It lets go at 60% of maximum heat or on shutdown and
  fires again at 25%. It tries to finish an enemy whose shield is down. It throws up to three grenades
  per fight at a shielded enemy or a group, from 2.8 to 7.5 away (4.5 to 7.5 on a deck).
- **Distance.** The unit backs away while firing at a shielded enemy within 3.5 if it has room behind it.
  With nothing loaded it strikes an enemy within 1.1.
- **Retreat** (`--no-retreat` turns it off). With a shield under 0.45 the unit can retreat if no visible
  enemy is within 3.0, or 2.0 with cover nearby. It stays put within 2.5 of the box's centre. It goes back along
  its own track to where its shield was last whole, or by a `cover` line's places, stands until it is whole again, and
  goes on. A track begins anew at a jump or a fall; one shorter than 4.0 is replaced by the way's own places, for 8.0.
  With nowhere to go back to the fight goes on.
- **Weapons.** The unit changes an empty weapon and reloads when nobody is near. With 40 rounds or fewer
  in all, or 10 or fewer in one weapon, it looks for a better one within 6.0. With up to 150 rounds it
  can plan a detour of up to 14.0 in direct distance when safe. It rejects a route longer than both
  4.0 and three times the direct distance.
  A weapon marked as carried is left alone. Otherwise the harness considers loose weapons and those
  held by crates or machines. A full charge counts as 80 rounds. If the charge stays unchanged for at
  least 4 s and 20 firing reads, the harness treats that kind as empty and avoids it except for a `cut` line.
- **Vehicles** that will pass near the unit are stepped aside from.
- **A door held open.** A door does not shut while a unit that is not marked dead is in its reach, and a script may wait
  for the shut door behind the player. When the unit itself is what holds it, it goes on into the volume, to a place out
  of reach. With the unit 20 s in a waited volume and an enemy at the open door, the enemy is gone for, 90 s at most,
  also one with nothing left of its body that only seems dead; then the unit goes back into the volume.
- **When the walk resumes.** A fight ends when no eligible enemy remains in range. If none is close enough
  to start a fight, the unit moves on once it has gone 8 s without being hit and more than 3 s without
  hurting an enemy. The usual limit is 60 s. While waiting for a script, the unit can fight longer if
  its shots still do damage.

**On board of an object** (`deck` lines) the fight has rules of its own, since its floors have edges: one post where
enemies come singly, no backing away and no retreat, the roof or a pillar to hide at while the shield fills, a grenade
down the slope to call those below, and down into the volume only when it is quiet.

**A switch** is marked by `use` at a route's end or `press` beside the route. The unit faces the switch,
tries to get within 0.7 and holds the action button for 10 reads. For `press` the harness watches nearby
switches and machines other than known doors. It goes on when one moves or after one round of four tries.

**In the air** (`fly` and `board` lines). The unit walks to a vehicle by the `board` line's place that nobody drives,
takes its seat from behind, and flies along the `fly` line's places: the move stick ahead, the view on the next place,
by the same rule as the aim. At the last place it leaves the seat. Fights, retreats and waits stand still meanwhile.
While the wait that leads to a flight is too early (`after`) the unit stays by the vehicles and goes after nobody.
