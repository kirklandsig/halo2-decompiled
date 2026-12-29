# How far play has got

What the driver has reached in the campaign, what was tried by the gamepad beside its ways, and
what is still open. For the levels' goals see [the campaign, level by level](levels.md).

## How far each level was played

These are the furthest points reached with `--script tutorial --drive` and
runs from kept saves, on easy, with no window. A scene that is skipped sets
the game back a little too. In the log that looks like a life lost, but the unit is unhurt.

| Level | Played to | How surely |
| --- | --- | --- |
| first, second | their ends | every run |
| third | its end | twice with no life lost, one of them from the level's start; in other runs most lives go at volumes 31 and 26, and at the group round the last lift's foot |
| fourth | its end | at best with one life lost, in the vehicle; else some four, most there or on the way to it |
| fifth | its end | once from the level's start with one life lost, in the yard before volume 24, where one shot of the group at its entrance ends a unit; in other runs another there or on the bridge. Both crews of the walking platform are beaten in the first life on board |
| sixth | its end | at best without a life lost, else two or three, by falls and by one blow of a strong enemy |
| seventh | its end | in five runs from its start, with three to six lives lost: on the lift, in the hall under the ledge, round the core, on its top floor, on the last ramp and in the last fight, which took all five of one run |

**Every level of the campaign has been played.** The eighth to the fifteenth were gone
through goal by goal from their starts, with test settings that are not part of the
driver: nothing harmed the unit, the enemies near it were weak, and in a few places the
unit was put on past a long way or back after a fall. All else came by the levels' own
scripts, including the end of each level and the start of the next. Without
those settings the driver alone dies too often in all eight. For runs with
the extra rules for weapons, checkpoints and boarding see
[the Windows results](../../winplay/docs/reached.md).

**One level after another in one program.** All fifteen start from the level
list on Linux and Windows. A Vulkan driver that draws on the processor can
hold more address space after each level. Restarting the program frees it.
See [What holds the addresses](../../longrun/docs/addresses.md).

**The campaign for two on one copy** begins on all thirteen levels that two can choose.
Without any aid a pair has played the third level to its end. With the test settings
above pairs have played all the others: the sixth in good part, the tenth to its last
fight, the other ten from start to end, in the Linux or the Windows program; the end of
a level led into the next one with both there. Three, with the same settings, have gone
through the sixth and the seventh level from start to end, and four through the seventh,
the eighth, the ninth and the tenth, and on into the eleventh. In the last hall of the
ninth and in all of the tenth nothing harmed any of the four, and in both levels a player
who fell behind was put back beside the first. The twelfth to the fifteenth begin with
four too, and four have played the first minutes of each. Two copies on one computer play
the first ticks of a match over the system link; split screen starts a match on one copy.

**What stopped these runs.** The unit died or fell, or the driver waited for
a condition it did not understand. No game fault ended these runs.

## What a player's hands do

Tried once each at the start of the fourth, fifth and sixth level on Linux, by the gamepad
alone, and read in the unit's record:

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

The campaign has fifteen modifiers. A level script turns each one on with a white
flash. All but one also show a message (`src/game_rules/hud_messages.cpp`). Each modifier
stays on until the program ends.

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
| hidden enemies | all enemies wear camouflage, friends do not |
| no HUD | the display and the weapon in the hand are gone |
| double vitality | body and shield of every enemy that comes are twice as much |
| force substitution | only the strongest kind of each squad comes |
| half ammunition | the fallen's weapons hold half of what they did |
| triple impulse | the fallen fly at some three times the speed |
| double fire rate | nearly three times as many shots were counted |
| shields by melee | the shield does not fill by itself; an enemy killed by a blow gives a whole one |
| grenade on lethal hit | a shot at the head that kills sets off a grenade's blast there: another unit 1.1 away lost a third of its body once and nothing another time |
| grenades without pause | the enemies threw 5 grenades in 3,000 ticks and none in 4,500 without it, though they saw the unit about as often |
| rare sounds | a variation that the game skips four times in five comes three times as often |
| no hard reactions | the hardest reaction to a hit that the game chooses for an enemy is the soft one |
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
- **The seventh level's last fight.** The unit often comes with nothing left to fire,
  and a unit that fights on like that loses life after life. So it takes a weapon of the
  room's first. From a save before the fight, with empty guns and a whole enemy, it has
  won three times out of three, with one life lost, and in a run from the level's start
  at once.
- **From volume 63 to 76** of the seventh level the unit passes between two
  sides fighting along a corridor and a narrow ramp.
- **The eighth to the fifteenth level by an ordinary unit**, without `port/winplay`'s
  rules: the driver knows no cover and no weapons there.
- **Harder settings.** The driver's rules were made on easy. On normal it played the
  third level to its end with eight lives lost and the fourth with 18, most of them
  between volumes 17 and 29. The fifth it played to its end in parts, from kept saves;
  in one run from its start it came no farther than the yard before volume 24, where one
  shot of the vehicle takes nine tenths of a full shield. From a save before the
  platform it won the fight there in its first life on board, after some 15,600 ticks
  there. The sixth it played from its start to its end in one run with six lives lost,
  two of them before volume 54 and one at the landing, where some twenty enemies fire at
  the vehicle and at the unit that leaves it. The heroic runs used the test settings of
  the campaign's last eight levels: nothing harms the unit, and the enemies near it are
  weak.
- **Two copies past the first seconds of a match**: no driver plays it.
- **A busy machine.** Under some 10 frames a second a push of the look stick is rough
  and fights go worse ("held still by the sampler" in the report).
