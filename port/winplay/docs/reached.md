# What the player reaches

These are the furthest points reached by two automatic players under Wine. `run.py` uses its own rules
and way files. `driven.py` uses [the driver from port/play](../../play/docs/driver.md) with the extra rules
in `driver_rules/`. A *unit* is the character a player controls. A *volume* is a numbered box that a
level's script can test for the player's presence. A *sitting* is one run of the program.

Unless said otherwise the campaign runs below used easy difficulty, the software renderer and one frame drawn in 11.
From the eighth level on the program could start at a chosen level. The runs with `msvcrt` and `ucrtbase`
showed no difference in play. Neither crashed or hung.

| Level | `run.py` | The driver | Where lives go |
| --- | --- | --- | --- |
| first, second | whole | whole | |
| third | whole, from start-up | whole, from start-up | its last fight, and before volume 26 |
| fourth | whole, in the same sitting | whole, in the same sitting | the open ground past volume 53 |
| fifth | whole, in two saved games | whole, in the same sitting | the walk in the open from 70 to 0, and the last fight |
| sixth | whole, in five saved games | whole, in the same sitting; by itself with each C library | for `run.py` over edges: under the roof, the two shafts of the lowest floor, the platforms a vehicle lands on; for the driver the ramp hall at volume 58, and the landing |
| seventh | its start to the core's top | whole, by itself with each C library, with `ucrtbase` in one sitting | the lift of volume 17, which has no rail; the hall under the ledge; the gaps at the core's top; for the driver the last fight |
| eighth | | whole | the terrace of volumes 48 to 53, where one group comes after another and enemies can hold up a checkpoint |
| ninth | | whole | volume 82, the first ship, the last hall |
| tenth | | whole | volume 35's checkpoint, volumes 39 and 40, the hall before volume 51 |
| eleventh | | whole | the curved floor from volume 66 to 72 for a unit that fights there, volume 42 for one that leaves its cover, the ride over the gap |
| twelfth | | whole, in three parts | its round room, its last hall for a unit that stands and fights |
| thirteenth | | whole | volume 20, and the slope past volume 33 for a unit that fights there |
| fourteenth | | whole | the bridge to its first room, the ring behind its first door |
| last | to the ledge over the shore | whole; then its last scenes, the film and the title by themselves | the room at volume 53, the ledge behind it, the hall with seven guards, the last fight |

**With help,** where it is said below, means that the first player's unit was marked invulnerable and that its enemies
fell at once. A fall can still kill a marked unit. Such a run shows what the program does there, and not that the driver
can win. A saved game keeps the unit's mark, so a run from such a save is one with help too. The account from
`driven.py` estimates how many ticks of play the unit bore the mark.

**More than one player on one screen,** by the driver, nobody helped. Two have won the third, fourth and fifth level in
one sitting, and the sixth and seventh in another. Three and four have gone into the third. The others only follow the
first one, on foot or in a vehicle, and never fire. A player who falls can come back beside a teammate after a delay.
A threat to any player can hold up the return. After ten seconds without the first player's unit, a follower on foot
tries to retrace up to 80 points of the first player's trail. An enemy close by can block the return even out of sight.

**Games of a few people.** Both split screen and network play were tried. In one sitting a game ended by
its score, one by its time limit and one from the pause screen. In the network runs, of two programs and of three, all
showed the results in the same second, then returned to the lobby for the next game.

**Changing levels in one sitting.** A test build, which is not in this folder, ended each level after
three minutes with the call a level's own script uses. One player reached the main menu after all
fifteen levels, and runs with two and four players on one screen went from the third level to the end,
in 46 to 54 minutes and with no crash or hang.

**Memory.** In runs of two and a half hours the number of open files and threads stayed steady. With
`--graphics software` the program held 390 to 490 MB across the levels. With `--graphics vulkan` on a
software Vulkan driver, the port [gives back unused pipelines](../../graphics/docs/shapes.md) by default.

**Drawn both ways.** With `--graphics vulkan --env HALO2_PORT_GRAPHICS_CHECK=1` the port compares the Vulkan
images it can read back at presentation with the software renderer's images. All 1,370 frames compared
from the third level to the last matched, as did all 114 frames with two players on one screen.

**On normal** the driver plays the first two levels without a life lost. In the third it lost ten on the way to volume 35,
eight of them from the checkpoint before volume 41. It got past the hall before volume 31, where the game makes a
checkpoint in sight of two enemies that fly, in four of six lives there, and was lost three times on the way from there
to volume 26. Another unit lost eight lives before that hall and every later one within a minute there.

**On heroic** the driver plays the first two levels without a life lost. In the third, three to five enemies behind a
corner on the way from volume 16 to 46 took every life. On legendary the eighth to the last level were played with help,
up to 15 minutes each.

**Films and sound.** With [the film decoder's two files](../../library/docs/movies.md#the-windows-decoder) beside the
Windows executable, the program played all three films through and decoded their sound. Without the libraries it skipped
the films and said so in the log. The Wine setup used here lacked the [music decoder](../../sound/docs/music.md). These
runs had no audible output.

## Open places

1. **The fifth level's road from volume 90 to 24.** A group in a yard and two vehicles see most of the
   road. The two empty vehicles on the shore before 90 are fixed guns. The unit crossed once without
   losing a life when it stopped at both rest points in the way file. Without them it lost up to five lives.
2. **The fifth level's crossing from 70 to 0**, at the game's full pace. A unit that begins it with less than a third of
   its shield is mostly lost. Below 45 percent the harness tries once to retreat before the run.
3. **The fifth level's last fight.** Two crews one after the other with no checkpoint between them. Won, not safely.
4. **The sixth level's edges.** The unit does not see an edge. It has been lost more than once into the pit under the
   roof, down the lowest floor's shaft at (150.7 -7.9), and off the platforms. With an `edges` line it checks its track
   and the marked ways for footing before backing away or dodging a vehicle. A `hole` line helps it steer around a
   known hole. The gallery between 71 and 74 is the level's hardest fight: enemies
   fire along it from both ends, and the shield does not fill there. Before it reaches the gallery the driver takes
   the long ramp and the lift. There it fell once, off the lane at the ramp's foot, where it stood beside a weapon
   while its friends came by. Its worst place is the landing, which some twenty enemies hold: it gets out of its vehicle
   among them and runs for the door, which it reaches about every second time. A unit that comes down with no shield
   left does not.
5. **The harness's own search** did not find the stairs from the third level's platform.
   `ways/level-way.txt` supplies the route up.
6. **The sixth level's route to volume 16** crosses from the roof into another structure. The file checker picks
   one structure for the whole route, so it misses the change. The drops and moving objects need a run too.
7. **The top of the seventh level's core, for `run.py`.** Three things hang there and have to be cut down. The floor is
   an arena with gaps, carried by moving objects and no part of the level's mesh. The unit falls through the gaps, in
   fights and on planned ways too, and enemies come without end; `run.py` has not cut one. The driver has a map of that
   floor and ways over it, and passes. Only the driver has gone on, by its own routes down, through the air
   and along the lower halls.
8. **The last level's ledge over the shore, for `run.py`.** It has held the ledge and gone no further.
   Its way file puts off the flight to volume 64 until global 33 is set or 2,400 seconds have passed. The driver
   waits for a great vehicle to come past. A scene of the game's own then puts the player on it. Later it stops
   until three crews in its way are beaten, which takes a boarding, and a grenade planted from on top. The driver
   does all that and what comes after it.
9. **The last level's hall of guards, for the driver.** Seven guards behind a shut door, and rounds for half of them.
   The unit wins there by blows and by what the beaten ones drop, about one life in eight; once it did so with its
   first.
10. **The ninth level's worst places.** The first ship before it leaves, where three of eight lives went, the pairs with
    blades on the way to the last hall, and the hall itself: one unit won the fight there with its first life in it,
    another needed some twenty lives for the last stretch.
11. **The eleventh level's volume 42**, under guns far out of reach. Units that left the cover beside it too early, or went
    after an enemy from there, lost life after life. The script asks for the checkpoint after volume 45.
    Any projectile can hold it up. A unit that held out until then, 600 to 2,100 ticks (20 to 70 seconds), lost none.
    Later, on **the ride over the gap**, enemies climb aboard and shove the unit off the side, especially when the unit
    is out of ammunition. Short of rounds, the unit looks for a weapon near the car's middle line. Pushed to the side,
    it steps back toward that line.
12. **The twelfth level's last hall**, a bridge five wide with nothing beside it but pairs of pillars. Volume 74 brings
    in up to eleven enemies. Volume 75 brings two armored ones, who lose next to nothing to shots and blows, and up to
    four others, fewer if more than four enemies are still alive. They appear close together, twelve away from the
    unit. Of 68 lives that met them as they came, 26 got past volume 75, four past volume 18 and two through the gate.
    What helps is grenades, which lie there by the half dozen, a step back to the pillars, and a checkpoint at volume 75.
    An ordinary checkpoint takes three safe checks in a row. A projectile, a grenade throw, a blow or a death animation can hold it up.
    Two units with all three won the hall and the level, one with each C library, in their first and second life there.
    The fight behind the gate is between two groups and the player, and need not be won. The level goes on once one
    group is gone, or after ten minutes, which a unit can wait out on the bridge, out of sight of those inside. Two bridges
    before the hall are narrow and have no rail.
13. **The thirteenth level's slope past volume 33.** New enemies come down it until the unit is at its top. It ran up
    the whole of it once, with rounds in hand, and lost no life; units that fought there, or came with nothing left to
    fire, lost one after the other. Before that, volume 20 can take many lives too.
14. **The fourteenth level's ring**, behind its first door: two carriers over a deep room, a dozen enemies, and no
    checkpoint until the second carrier has been left. Its platforms have no rail, and a blow throws the unit up to
    1.6. Units that ignored this risk lost 18 lives between the door and the bridge past the ring, at least 12
    of them in falls. The driver's steps leave floor behind the unit where they can, and lead it in from an edge: of
    14 lives that came there so eleven crossed the ring, three were shot and none fell. One unit with each C library
    has won the whole level in one sitting. After crossing the ring, units lose lives in the room at the end of the
    bridge and in the hall at volume 29, where a group closes in. Once the unit leaves the second carrier, any
    projectile can hold up the checkpoint. Without it, dying in that room means crossing the ring again.
    Under the bridge to the level's first room is a floor that no known way leads up from. A unit can live through that
    fall, and the game makes checkpoints down there too. Five quick reverts can bring back an older checkpoint.

## Never tried

- A real Windows PC. Everything here is Wine's.
- A window, sound that is heard, or a real gamepad. The harness leaves these off by default.
- A Vulkan driver of a real card. On the software Vulkan driver a signal can end a run in one of the
  host driver's threads without a crash report from Wine. Passing the driver's own setting for no drawing
  threads with `--env` can bring the fault onto a game thread, where the program can report it.
  `--graphics software` avoids those driver threads altogether.
- More than three programs over a network, and programs on two computers.
