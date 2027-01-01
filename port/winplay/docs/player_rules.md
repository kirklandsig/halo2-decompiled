# The rules the harness plays by

How [run.py](../README.md#running-it) chooses the next gamepad press. An *answer* is the part of the harness
that plays through one of the game's tests or waits. The *unit* is the character it moves.
A *deck* is a floor on a moving object that the unit fights aboard.
Distances are in the game's own units. The harness counts a shield of 0.95 or more as full.

## Presses

The game reads the gamepad once per main loop frame and also during loading. A press between reads is lost.
The title can take a press before its first visible frame. On a busy machine menu frames can be several
seconds apart. Two options help.

- **`--script-delay auto`**, the default, takes the slowest of the last 12 recorded title times in `build/winplay/title-times.tsv`
  with matching graphics and file tracing settings, or 21.4 s if none match. With game data it delays the script by whole
  seconds so the first `press` or `down` comes at least 5 s later (`--title-margin`). If the frames show the title could
  not have taken the first press, the harness starts again up to twice. Ask for frames with `--every`, `--at`
  or `--frames`.
- **`--script-hold 8`** extends shorter `press` steps in the first script to 8 s. It applies only where
  `press` follows the time directly and the hold is in seconds or left out.

The run uses a copy when it changes or follows the script. The file in `port/play` stays as it is. By default `--then`
starts a second script 10 s after the first ends, at zero if the first has no steps. `--then-repeat` repeats it until the time limit or
2,000 rounds. A script shorter than 1 s runs only once.

**Who plays the pad** (`--pad`): `script`, the program's own script reader, as port/play uses it, is the default;
`follow` is the same reader on a copy that it goes on reading, to which the harness adds lines while the run goes. The
answers below need `follow`.
An answer holds the stick for a number of gamepad reads. When a frame takes less than two game ticks,
the harness allows two ticks per read so the game has time to act on the push.

## The first two levels

Use `--pad follow` and leave out `--then`. Begin with `--answer-view`. Add `--answer-device` for the
control, then `--answer-volume` for the walk to the lift. `--answer-revert` needs only `--answer-view`
of those three. [The whole campaign](running.md#the-whole-campaign) has the command with all the answers.
The report gives them in the order they ran.

- **`--answer-view`**: the second level asks the player to look up, down, up and down. Each answer is a few short taps
  of the look stick, judged by the level's own two counts: once the view is 15 degrees past level
  the way asked, the test passes. Looking the wrong way can select inverted look. The harness shortens its
  taps at 8 degrees and waits for the count without tapping at 30 degrees.
  Then the player repeats a widening square until the next answer takes over.
- **`--answer-device`** walks to the tutorial's control and faces it. The harness tries places 0.75, 0.6 and
  0.45 from its center, first in front and then from other angles. It waits until the control can be used
  and presses the action button. A device group reading of 0.99 or more counts as success.
- **`--answer-volume`** walks back by the player's own path into the volume the level waits for
  next, is lifted to the next floor, and walks into the volume there. A ride ends the level.
- **`--answer-revert`** starts the answers again from the first look test when the game goes back to a
  checkpoint in the tutorial, up to eight times in a run.

## What a level waits for (`--answer-level`)

From the third level on, one answer plays every level. `--answer-level` needs `--answer-volume` and
`--scripts`. Most of the level's scripts wait for the player's unit to stand in a box, a *trigger volume*,
before the story goes on. The harness reads the running script threads to find which volume each tests.

- The unit enters a volume a script is testing. Three successive readings of the scripts without that test
  tell the harness that the wait has passed.
- **Order.** A `goals` line in the level's [way file](way_files.md) lists the volumes and changes of
  structure to pursue, in order. Without it the
  harness prefers a volume with a route near the unit. It favors routes with fewer nearby routes leading into them,
  then compares priority, whether it knows the box and distance.
- **Standing.** While a script waits for a squad's end or a machine, the unit usually stays where the wait passed
  or at the point marked `stand`. A new goal can end the stand. The usual limit is 600 s on one step.
  For the first 1,800 s of the stand, a change of script function or expression restarts that timer.
  The game mostly moves a machine only while its part of the level is within a player's sight, so walking off can stop
  the story. From 75 s on the unit also looks round now and then.
- **A squad's end.** When a script counts the living, the unit goes for them after 20 s, by straight pushes at one in
  sight and by planned ways to the others. After 60 s without contact or other activity it looks three times as far,
  and after 150 s it goes back to the checkpoint. Waiting for a flight resets this timer.
- **A change of structure.** A level is made of parts, and a script may wait for another part to be the current one. The
  level's own table says which volume changes it, and the unit goes there.
- **To be out of a volume.** Some waits pass only with the unit outside. It walks the file's way out, or else past the
  nearest side of the box.
- **A volume on an object** goes where the object goes. Its place is worked out as the game does it, and the wait is
  taken up while the object stands.
- **A wait that can never pass** (a block that always ends in false) is left alone and named in the report.
- **A set back.** A fall of more than 50 ticks from the game's highest time usually means a return to a
  checkpoint. The harness reads the waits anew and lets the shield recover. A hit ends the rest early.
  A new count of trigger volumes means another level if the clock also fell by more than 50 ticks,
  or if two reads agree on the new count. The clock can also go back when the opening scene ends.
- **Nothing to go for.** With a `goals` line, if the unit has had no target for 6 s, the harness looks for
  a nearby route marked `onward V W 0`. It tries each destination once between returns to a checkpoint.
  The unit can still retreat to let its shield recover.

## Going there

1. **A route from the way file.** The harness first joins routes whose ends and starts are within 2.0
   horizontally and 0.6 in height. It looks for the nearest point on the joined route within 6.0
   horizontally and 0.6 in height of the unit. It skips to the next point if within 0.6 of its height
   and closer to it horizontally than the chosen point is.
2. **A planned way** (`--plan-ways`): `plan.py` reads the level's collision mesh from the running game and finds steps,
   drops and jumps to a place in the box. On the way to a weapon it can include the floor of an object
   carrying a volume. Loose crates and vehicles are absent from the mesh. If one blocks the unit, the
   harness reads its position and asks the planner to go round it next time. It allows four plans per wait.
   If the unit has moved more than 1.0 horizontally since the request (0.5 near edges), it can discard
   the answer and try again without using up a plan. It does this at most three times in a row and
   never on a moving deck.
3. **A straight walk**, then **a search** over cells 1.0 wide (`--level-cell`), and a finer one over cells
   0.5 wide near a box on another floor (`--level-fine`). On the wider grid an unvisited cell that cannot
   be entered from three sides counts as a wall. If no route remains, the search lets the unit try failed
   steps again, up to twice per grid. After 8 s it can rejoin a route from the file.

The harness points the move stick at the next place. It estimates how long to hold it from the distance
earlier pushes moved the unit.

After three pushes in a row that gain too little, or eight tries at one place, the harness can skip a place
almost reached or go back one place. It allows up to three steps back on a route from the file and none
on a planned route. After a fall it looks for a nearby place at the unit's new height.

**Doors** are machines, and no part of the mesh. The harness reads each door's state. At a shut one the unit usually
waits beside it for up to 25 s, since most open for a unit that is near. A way left at a door that stayed shut is taken up
again when the door opens. Where the file has another way (`or`), that one is tried. A door whose own flag says that it
opens for nobody makes the unit take the first alternative free of such doors, if there is one.

**The clock.** On a trip with a target or a script wait, 240 s without progress sends the unit back to the checkpoint
by the game's own save and quit. After a fall it allows 12 s to find a way back. If the unit is still more than 2.0 below the way
with no route or plan pending, it goes back to the checkpoint. Progress includes a new place, fewer places
left than before on any route to that volume, a wait passed, a script that does something else, a fight, a weapon fetched. A shut door
resets the timer for up to 900 s if other units are there or a script waits on a living count or
average vitality. The harness goes back to one checkpoint at most three times in a
row. After that this rule no longer sends the unit back.

## Fights

- **Who is an enemy.** A biped whose team is not at peace with the player's, by the game's own table of
  teams. On the sixth level the player's allies change. With `--plan-ways` the harness asks the planner
  about lines of sight at most once every 0.4 s. A sighting counts for 1 s and a report that an enemy
  is hidden expires after 5 s. On a moving deck with the planner working, the unit needs a sighting
  within the last second. An enemy within 1.5 horizontally and 0.6 in height always counts as seen.
- **When.** A fight usually begins within 4.0. The range can extend to 6.5 for 8 s after a hit, for enemies
  seen with a shield of at least 0.3, on a deck or during a hunt. The unit usually runs past enemies
  on a route marked `run` unless one blocks it.
- **The aim.** The harness reads the view from the player's control record and estimates where the enemy
  will be when the shot is fired. It works backward from the turn needed to the push of the look stick,
  using the game's own dead zone, curve, speed and help near an enemy. It allows at least 0.1 s or three estimated
  frame times, whichever is longer, to keep short pushes from swinging the view to and fro.
- **Fire.** For automatic fire it holds the trigger. While tracking it releases it for one read after 1.5 s
  if due to fire at once. While aiming it pulls every 8 ticks for a trigger
  that fires once per pull or tells a press from a hold. Other separate pulls come every 13 ticks. If the
  harness cannot read the trigger type, it uses separate pulls when the most rounds it has seen loaded is
  1 to 40. While tracking it lets go at 60% of the shutdown heat or on shutdown. It can fire again
  at 25% or less once the shutdown clears. It tries to finish an enemy whose shield is down. With an empty gun in hand or no look rule,
  it can throw up to three grenades per fight at a shielded enemy or group, 2.8 to 6.5 away (4.5 to 6.5 on a deck).
- **Distance.** Except on a deck, the unit backs away while firing if it has room and is within 3.5 of an enemy
  it saw with a shield of at least 0.3.
  Within 1.1 it strikes unless backing away or able to shoot after a miss. With every weapon empty
  it walks up to an enemy within 5.0 for that.
- **Retreat.** With a shield under 0.45 the unit can retreat if no visible enemy is within 3.0, or 2.0 with cover
  nearby. It starts no retreat within 2.5 horizontally of the box's center. It follows `cover` or goes back at least
  4.0 along its track to find where its shield was full. It waits up to 40 s there and can go farther
  if hurt or the shield stops rising. A track begins anew
  at a fall and where the unit was carried on; one shorter than 4.0 gives way to earlier route points
  up to the first at least 8.0 back or the last available. With
  nowhere to go back to the fight goes on.
- **Weapons.** The unit changes an empty weapon and reloads when nobody is near. With 40 rounds or fewer in all, or 10
  or fewer in one weapon, it looks for a better one within 6.0. With up to 150 rounds it can plan a detour of up to 14.0
  in direct distance, 6.0 on a `run` route. An enemy within 9.0 or a shield below full cuts that to 4.0.
  Both together rule out the detour. It rejects a route longer than 22.0 (9.0 on a `run` route), or longer than both 4.0 and
  three times the direct distance. A weapon marked as carried is left alone. Otherwise the harness considers loose
  weapons and those held by crates or machines. A full charge counts as 80 rounds. If the charge stays unchanged for at
  least 4 s and 20 firing reads, the harness treats that kind as empty and avoids it except for a `cut` line.
- **Vehicles** that will pass near the unit are stepped aside from.
- **A door held open.** A script may wait for a door to shut behind the player. The harness counts any unit in reach
  that is not marked dead as a possible cause. If the player is in reach, the unit goes on into the volume, to a place out
  of reach. After 20 s inside the volume, if the script is still waiting, the unit hunts enemies holding
  the door open for up to 90 s. Even an enemy with no health or almost none left counts if the game has
  not marked it dead. The unit then returns to the volume.
- **When the walk resumes.** A fight ends when no eligible enemy remains in range. If none is close enough
  to start a fight, the unit moves on once it has gone 8 s without being hit and more than 3 s without
  hurting an enemy. The usual limit is 60 s. While waiting for a script, the unit can fight longer if
  its shots still do damage.

**On a moving deck** (`deck` lines) the unit fights at a post where enemies come singly. It never backs away or
retreats, but hides by the roof or a pillar while its shield fills. It throws one or two grenades or fires a shot
down the slope to draw enemies up. It goes down into the volume only when it is quiet.

**A switch** is marked by `use` for a volume wait or `press` beside the route. The unit faces the switch,
tries to get within 0.7 and holds the action button for 10 reads. For `press` the harness watches nearby
switches and machines other than known doors. It goes on when one moves or after one round of four tries.

**In the air** (`fly` and `board` lines). The unit walks to an empty driver's seat near a `board` point and tries
first from behind. It follows the `fly` line, turning toward the next point by the same rule as the aim.
Near the last place it leaves the seat. Fights and retreats stop in flight. The harness still counts
readings without the volume test.
While the wait that leads to a flight is too early (`after`) the unit stays by the vehicles and goes after nobody.
