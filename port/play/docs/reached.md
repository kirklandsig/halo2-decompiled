# How far play has got

This page gives the results of the [driver's campaign runs](driver.md), the
separate gamepad tests and the places where the driver still gets stuck.
For the goals in `drive.log` see [the campaign, level by level](levels.md).

## How far each level was played

These runs used `--script tutorial --drive` or began from kept saves, on
easy, with no window. Skipping a scene can turn the game clock back a little.
In `drive.log` this can look like a return to a checkpoint even though the
unit has lost no life.

| Level | Played to | How surely |
| --- | --- | --- |
| first, second | their ends | every run |
| third | its end | twice with no life lost, one of them from the level's start; in other runs most lives go at volumes 31 and 26, and at the group round the last lift's foot |
| fourth | its end | at best with one life lost, in the vehicle; else some four, most there or on the way to it |
| fifth | its end | once from the level's start with one life lost, in the yard before volume 24, where one shot of the group at its entrance ends a unit; in other runs another there or on the bridge. Both crews of the walking platform are beaten in the first life on board |
| sixth | its end | at best without a life lost, else two or three, by falls and by one blow of a strong enemy |
| seventh | its end | in five runs from its start, with three to six lives lost: on the lift, in the hall under the ledge, round the core, on its top floor, on the last ramp and in the last fight, which took all five of one run |

**The eighth to the fifteenth levels needed help.** Each was played from its
start, goal by goal. The tests used settings outside the driver that made the
unit invulnerable and weakened nearby enemies. In a few places the tests moved
the unit past a long stretch or put it back after a fall. The levels' own
scripts ended each level and started the next. Without help the driver lost
too many lives in all eight. For runs with extra rules for weapons,
checkpoints and boarding see
[the Windows results](../../winplay/docs/reached.md).

**One level after another in one program.** All fifteen start from the level
list on Linux and Windows. A Vulkan driver that draws on the processor can
hold more address space after each level. Restarting the program frees it.
See [What holds the addresses](../../longrun/docs/addresses.md).

**The campaign on one copy** was tried with two, three and four players.

- Two can start all thirteen levels offered to them. A pair finished the
  third without help. With the test settings above, pairs played much of
  the sixth, reached the last fight of the tenth and finished the other
  ten on Linux or Windows. Both players went on to the next level together.
- Three finished the sixth and seventh with the same help.
- Four played from the start of the seventh into the eleventh with the same
  help. In the last hall of the ninth and throughout the tenth all four
  were invulnerable, and in both levels the tests put anyone who fell
  behind beside the first player. The twelfth to the fifteenth also start
  with four, and four played the first minutes of each.

**Matches.** Two copies on one computer played the first ticks of a system
link match. A split screen match started on one copy.

**What stopped these runs.** The unit died or fell, or the driver waited for
a condition it did not understand. No game fault ended these runs.

## What a player's hands do

These tests used only gamepad presses on Linux, at the start of the fourth,
fifth and sixth levels. Each test was made once. The results come from the
unit's record in the running game.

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

## The hidden modifiers

The campaign has fifteen modifiers, also called skulls. A level script turns
each one on with a white flash. All but `same noise` have message text
([hud_messages.cpp](../../../src/game_rules/hud_messages.cpp)). Each stays
on until the program ends. [hud_messages.h](../../../include/game_rules/hud_messages.h)
lists the modifiers and what they change.

Picking up a hidden object activates one of fourteen modifiers. Each level from
the second through the fifteenth has one such object. On the second, third,
fifth and last three levels it appears only on the hardest difficulty. Elsewhere
it appears on every difficulty.

The remaining modifier comes from seven waves of one squad on the fourth level.
In single-player play on the hardest difficulty, the waves have one chance in
seven of appearing.

All fifteen modifiers activate in tests on the hardest difficulty. The tests
place the unit beside each hidden object, or move the object beside the unit
if the unit slides off a ledge. They start the relevant script if the level has
yet to reach it. For the seven waves, the test sets the flag that the script
uses to record their defeat.

The gamepad handles each pickup. An empty hand takes the object immediately.
Otherwise the player holds the action button. The trigger drops the object.
The table gives the effects visible in the units' records or in pictures.

| Modifier | What it did |
| --- | --- |
| camouflage for players | the light's button hides the unit |
| hidden enemies | the game turns on camouflage for enemy actors |
| no HUD | the display and the weapon in the hand are gone |
| double vitality | the game doubles the body and shield limits it gives the unit |
| force substitution | squads use their substitute characters whenever available |
| half ammunition | the game halves the random fractions and round counts for dropped weapons and the round counts set by the level |
| triple impulse | the fallen fly at some three times the speed |
| double fire rate | the game doubles the rate used to time enemies' primary fire. The test counted nearly three times as many shots |
| shields by melee | the shield stops recharging. An ordinary melee kill with a weapon adds one full shield, up to three |
| grenade on lethal hit | a hit on a lethal region sets off a grenade's blast at the unit's position. Another unit 1.1 away lost a third of its body once and nothing another time |
| grenades without pause | the enemies threw 5 grenades in 3,000 ticks and none in 4,500 without it, though they saw the unit about as often |
| rare sounds | the test heard one variation three times as often. Its chance of being skipped fell from four in five to one in five |
| no hard reactions | a hit that leaves an enemy alive causes at most a soft flinch |
| same noise | enemies hear a unit that stands still out of their sight, tried at 2.5, 6 and 11 away. Without it none of them did |
| no cooperative respawn | a partner's fall sets both players back to the checkpoint, as on the hardest difficulty without it |

In the test of grenades without pause each enemy had two in the hand all the time, with and without the modifier.

## Open places

- **The third level before volumes 31 and 26.** The game may make its checkpoint in view
  of two that shoot from 11 away; set back there again and again, the driver fights
  before the first hit (`early` in `driver/set_backs.py`, explained in
  [the driver's rules](driver.md#the-drivers-rules)).
- **The fifth level's platform.** Both crews have to be beaten on one life, and it takes long:
  some 14,000 ticks on board.
- **Bad saves on the seventh level.** At the lift and in the hall under the
  ledge the game can make a checkpoint in a fight with few rounds or a low shield. One on
  the lift with three rounds left took the unit's life again and again.
- **The plate of the core's lift.** The driver avoids fighting on the way there.
  Enemies from squads 60 to 63 can reach the plate first.
- **The top floor of the seventh level's core** (`cut7`) has no cover in which
  to wait for the shield. It was won five times, three of them in the first life there.
- **The seventh level's last fight.** The unit often arrives with both guns
  empty. It first takes a [weapon in the room](levels.md#the-seventh-level).
  From a save with empty guns and the enemy at full strength it won all
  three tries, losing one life in all. In one run from the level's start
  it won the fight on the first try.
- **From volume 63 to 76** of the seventh level the unit passes between two
  sides fighting along a corridor and a narrow ramp.
- **The eighth to the fifteenth levels without help.** The driver has some
  cover there, including the places behind the pillars on the twelfth
  level's bridge. It leaves the search for weapons to `port/winplay`.
- **Harder settings.** The driver's rules were made on easy. On normal it
  finished the third level with eight lives lost and the fourth with 18,
  most of them between volumes 17 and 29. It finished the fifth in parts
  from kept saves. In one run from the start it got as far as the yard
  before volume 24, where one vehicle shot takes nine tenths of a full
  shield. From a save before the platform it won on its first life aboard.
  It finished the sixth in one run with six lives lost, two before volume
  54 and one at the landing. The heroic runs used the same help as the
  [last eight levels on easy](#how-far-each-level-was-played).
- **Two copies past the first seconds of a match.** The [scripts here](scripts.md#system-link-with-two-copies)
  stop pressing buttons once the match starts. For completed matches see the
  [Linux menu scripts](../../menus/docs/paths.md#two-and-three-copies-a-game---part-link-games) and the
  [Windows results](../../winplay/docs/reached.md).
- **A busy machine.** Below about 10 frames a second the view turns in
  rough steps and fights go worse. The line `held still by the sampler`
  in `report.txt` tells how much time the game spent stopped for readings.
