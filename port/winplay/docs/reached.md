# What the player reaches

On easy, with the software renderer and one frame in 11 drawn. *`run.py`* is the harness by its own rules and way files;
*the driver* is `port/play`'s, steered by `driven.py` with the rules it gets here. From the eighth level on the image
can start at a chosen level and is otherwise the same. **Both C libraries play alike:** no difference between the two
images has been seen, and no run ended in a crash or a hang.

| Level | `run.py` | The driver | Where lives go |
| --- | --- | --- | --- |
| first, second | whole | whole | |
| third | whole, from start-up | whole, from start-up | its last fight, and before volume 26 |
| fourth | whole, in the same sitting | whole, in the same sitting | the open ground past volume 53 |
| fifth | whole, in two saved games | whole, in the same sitting | the walk in the open from 70 to 0, and the last fight |
| sixth | whole, in five saved games | begun | over edges more than in fights: under the roof, the two shafts of the lowest floor, the platforms a vehicle lands on |
| seventh | its start to the core's top | whole, in two parts | the lift of volume 17, which has no rail; the gaps at the core's top |
| eighth | | whole | |
| ninth | | whole | volume 82, the first ship, the last hall |
| tenth | | whole | volume 35's checkpoint, volumes 39 and 40 |
| eleventh | | whole | volume 42 |
| twelfth | | whole only when helped through its last hall | its round room, its last hall |
| thirteenth | | whole, in two saved games | volume 20, and the slope behind volume 33 for a unit that fights there |
| fourteenth | | whole | the bridge to its first room, the ring behind its first door |
| last | | whole; then its last scenes, the film and the title by themselves | the room at volume 53, the ledge behind it, the hall with seven guards, the last fight |

A level that the driver wins from its own start takes it 45 to 90 minutes and one to thirteen lives. "Helped" is a trial
in which nothing harms the unit and its enemies fall at once: it shows what the program does, not that the level can be
won.

**More than one player on one screen,** by the driver, nobody helped. Two have won the third, fourth and fifth level in
one sitting. Three and four have gone into the third. The others only walk after the first one and never fire. A player
who falls comes back beside another while no enemy is near that one, and with nobody to do something about the enemies
that is what ends a sitting.

**Games of two people,** on one screen or by two programs over the network: a game ended by its score, one by its time
limit and one from the pause screen, in one sitting. Each time the results came up in both programs in the same second,
then the lobby, and from it the next game.

**What the program holds does not grow.** In sittings of two and a half hours the open files, the threads and the
largest free piece of its addresses (1,777 MB) stayed the same, and its memory went up and down between 361 and 492 MB
with the level that is loaded. With `--graphics vulkan` on a software Vulkan driver it holds some 1,700 MB, and the
largest free piece is 357 MB.

**Pace:** 30 steps a second on a quiet machine, 15 to 25 on a loaded one.

**On heroic** the driver plays the first two levels without a life lost. In the third, three to five enemies behind a
corner on the way from volume 16 to 46 took every life.

**Films and sound.** With the two files of the films' decoder beside it ([how they are
built](../../library/docs/movies.md)) the program plays its three films whole, with their sound; without them it skips
them with one line. In play there is no gap in the sound. The music is silent under Wine, which has no decoder for it.

## Open places

1. **The fifth level's road from volume 90 to 24.** A yard's group and two vehicles see most of it, and nothing on it
   can be driven: the two empty vehicles on the shore before 90 are fixed guns. With the way's two places to rest at it
   has been walked once, at the first try and with no life lost; without them it cost up to five.
2. **The fifth level's crossing from 70 to 0**, at the game's full pace. A unit that begins it with less than a third of
   its shield is mostly lost, so the harness goes back for the shield first where it can.
3. **The fifth level's last fight.** Two crews one after the other with no checkpoint between them. Won, not safely.
4. **The sixth level's edges.** The unit does not see an edge. It has been lost more than once into the pit under the
   roof, down the lowest floor's shaft at (150.7 -7.9), and off the platforms. An `edges` line stops it from backing
   away and stepping aside there, not from every push that goes too far; the `hole` line turns every push, but knows
   only the holes it is given. The gallery between 71 and 74 is the level's hardest fight: enemies fire along it from
   both ends, and the shield does not fill there.
5. **The harness's own search** does not find the third level's stair from its platform. The way file leads up it, so
   nothing waits for this.
6. **The parts of the sixth level's way that no check without a game can judge:** the roof, whose structure is another
   one, the drops, and what moves.
7. **The top of the seventh level's core, for `run.py`.** Three things hang there and have to be cut down. The floor is
   an arena with gaps, carried by moving objects and no part of the level's mesh. The unit falls through the gaps, in
   fights and on planned ways too, and enemies come without end; `run.py` has not cut one. The driver has a map of that
   floor and ways over it, and passes. What lies behind in the way file (the way down, the flight, the lower halls) only
   the driver has walked.
8. **The last level's ledge over the shore, for `run.py`.** It holds the ledge and goes no further. What is waited for
   there is a great vehicle that comes past; a scene of the game's own then puts the player on it. Later it stops until
   three crews in its way are beaten, which takes a boarding, and a grenade planted from on top. The driver does all
   that and what comes after it.
9. **The last level's hall of guards, for the driver.** Seven guards behind a shut door, and rounds for half of them.
   The unit wins there by blows and by what the beaten ones drop, about one life in eight; once it did so with its
   first.
10. **The ninth level's worst places.** The first ship before it leaves, where three of eight lives went, the pairs with
    blades on the way to the last hall, and the hall itself: one unit won the fight there with its first life in it,
    another needed some twenty lives for the last stretch.
11. **The eleventh level's volume 42**, where guns far out of reach took seven of thirteen lives before the unit ran in
    and back and waited in cover, and the ride over the gap, which took two, one of them with both weapons dry just
    before the landing.
12. **The twelfth level's last hall**, a bridge five wide with nothing beside it. Its volume 74 brings two groups and
    volume 75 two more, however many of the first are left; two of the last lose nothing to shots from the front and end
    most lives. The last fight behind it need not be won: a unit with nobody left behind it stood on the bridge,
    untouched, for the ten minutes its script waits, and ran to the level's end. Two bridges before that are narrow and
    have no rail.
13. **The thirteenth level's slope behind volume 33.** New enemies come down it until the unit is at its top. It ran up
    the whole of it once, with rounds in hand, and lost no life; units that fought there, or came with nothing left to
    fire, lost one after the other. Before that, volume 20 can take many lives too.
14. **The fourteenth level's ring**, behind its first door: two controls, a dozen enemies and no checkpoint between, on
   floors with open sides. A unit steps off them in a fight, as off the bridge to the level's first room.
15. **Two of the driver's ways** were ahead of `port/play` in these runs: a jump onto a block, and a step of a fight
    that is stopped in time. Without them more units fall there.

## Never tried

- A real Windows PC. Everything here is Wine's.
- A window, sound that is heard, or a real gamepad: the runs have none, by the harness's own rule.
- A Vulkan driver of a real card. On this one a run can end by a signal in a thread of the host's graphics driver, which
  Wine cannot report; the software renderer makes no such thread. The driver's own setting for no drawing threads, given
  with `--env`, puts such a fault on the game's thread, where the crash report catches it.
- More than two players over a network, and two programs on two computers.
