# Two builds compared

A checker names a place where the source breaks a rule. `states.py` looks from the other end: it plays the same thing
on two builds of the game, the usual one and one at another optimization level, and names the first tick at which their
states part. What the language leaves open, a compiler may answer another way when it optimizes more.

    python3 port/checks/states.py --data DIR                             # builds, plays, compares
    python3 port/checks/states.py --play 2 --levels 3000 --data DIR --xbe FILE -- --seconds 1500
    python3 port/checks/states.py --rounded --play 2 --levels 3000 --data DIR --xbe FILE -- --seconds 1500
    python3 port/checks/states.py --windows --play 2 --levels 3000 --data DIR --xbe FILE -- --seconds 1500
    python3 port/checks/states.py --checked --split-screen --levels 900 --data DIR --xbe FILE -- --seconds 1500
    python3 port/checks/states.py --checked --play 4 --levels 900 --tour 20 --data DIR --xbe FILE -- --seconds 2400
    python3 port/checks/states.py --game-opt 0 --flag=-ftrivial-auto-var-init=zero --data DIR
    python3 port/checks/states.py --compare FIRST.tsv OTHER.tsv [AGAIN.tsv]

The first plays the campaign's opening with nothing pressed, up to the second map. In the second two gamepads play, and
the game finishes each level but the last after 3,000 ticks. At that tick in the last level the program exits.
The menus' presses are a script's, each made as its screen comes: `port/play`'s for one player, one put together from
the parts in `host/menus.txt` for several, or the one named after the `--`. `--play 3` or `4` is the port's experiment
with as many players in a campaign; `--difficulty legendary` chooses another difficulty than normal for two and more.

By default `--split-screen` with `--levels` has four gamepads play one game of each of the seven types on one screen,
each on another map.

`--checked` compares nothing. It plays the same levels or games once on a build with both checkers, and sorts the
reports as `run.py` does: after a change the quick way to have the checkers see every level and every type of game.
`--checked --windows` uses the small undefined-behavior checker and a heap check on the Windows program ([The Windows
program checked](how_it_works.md#the-windows-program-checked)).

Most of what a campaign level's scripts do waits until a player is in one of the level's trigger volumes. With
`--levels`, `--tour 20` tries up to twelve volumes every 20 ticks from tick 300 on if the first player has a unit. It
puts the unit in the first one that fits. One that has no room for the player, or lies in a part of the level that is
not loaded, is passed over until the tour comes round to it again. On Linux each visit has a line in `run.log` or, for
a long log, `run-stderr.txt` in the build's folder under `build/port`. It tells where a finding came up.

The game is built with `host/states.cpp` beside its start-up, which writes a line after each tick in a level: the
map's number, the random seed, for each table of the game's state the number of its records and a sum of their bytes,
a sum of the objects and one of their places, and the places of the cameras that players aim through. The usual build
plays twice: the comparison leaves out any column that differs between those runs, even at just one tick. What differs
between the two builds alone is named with its first tick, and each level gets a line that says whether the seed and
the objects' places stayed the same in it. Each run writes its whole state if it reaches `--whole`. The comparison
shows the first record for up to 60 groups of differing words by table and offset. If a column first differs earlier,
all three runs repeat with the state written at that tick, until none parts before it. Those files hold what the game
made of the player's data and are deleted. The exit status is 1 for a difference between builds alone or if the builds
have no tick in common. The whole state also has addresses of code in it, which are others in any two builds. By
default `build/checks/states/` keeps the lines and `summary.txt`.

What the clock would decide is held still in every run (`host/states.cpp` says how for each):

| What | Why |
| --- | --- |
| a frame is one tick long. After a level's first tick the frames no longer wait for the screen | how many ticks a second there are does not matter to the play, and a run takes less time |
| the random seeds are set until a map's first tick has ended, and with them the number by which several players get their starting places | the game takes them from the clock |
| the second seed, for what is only seen and heard, is set again before each tick, for each object and before a tick's shots; and each of the following has a seed of its own while it draws, because the play depends on it or because it draws as often as there is room: a hit on a player, the shaking of a player's camera, the effects, their particles, the marks on the ground, a sound, a unit's next idle movement, the choice of an animation and of a sound's recording | pictures, particles and sounds draw from it too, as often as the clock lets them, and one draw more moves every later draw. But an actor waits for as long as its line of speech lasts, a shot starts where the drawn movement of its weapon has the muzzle, a hit turns the player's view by a drawn angle, the help with the aim measures from the place of the camera, and an actor sees another by a line to its head |
| a voice moves nobody's face or hands | how far it has played is the sound device's time, and its data comes from the disk when it comes. The head goes with the face, and what an actor sees of another is a line to its head |
| while a frame's gamepads are read, the calling thread's clock stands still and the previous reading is set to 33 ms earlier | a button held for so many milliseconds takes a weapon or a seat |
| with `--play`, what each gamepad holds on a tick is worked out from the tick alone (`host/states_play.h`: walks, turns, fire, grenades, blows, jumps, seats, a new choice every 24 ticks) | a person's or a script's press is read a frame earlier or later |

**The console's roundings.** An optimized build of the game rounds its floats where the console did
(`port/compat/float_unit.py`), by rules that it applies to what the optimizer has left, and an unoptimized one does
not. So the two differ in the last digit of some number from a level's first tick on, and that would hide everything
else. The other build is therefore made without that step (`-DPORT_PLAIN_FLOATS`), unless `--rounded` asks about the
step itself: then both builds are optimized and have it.

**What it shows today**, at normal difficulty; two gamepads play the levels that two can choose, unless a row says
otherwise:

| Compared | Played | The random seed and every object's place |
| --- | --- | --- |
| the unoptimized build and `-O2`, each float rounded as clang does it | all 13 levels, 7,799 ticks | the same |
| the player's Linux program and the player's Windows program under Wine | all 13 levels, 39,000 ticks | the same |
| the same two programs with one player | all 15 levels, 29,156 ticks | the same |
| the same two programs, on the hardest difficulty | all 13 levels, 11,700 ticks | the same |
| the same two programs, the campaign for four | all 13 levels, 11,700 ticks | the same, and the cameras too |
| the same two programs, four players on one screen | one game of each of the seven types, each on another map, 22,260 ticks | the same, and so is every table but those of what is only seen and heard |
| the unoptimized build and `-O2`, as in the first row, four players on one screen | the same games, 7,560 ticks | the same, and so is every table but those |
| `-O1` and `-O2`, both with the console's roundings | the third to the fifth level | apart within 64 to 315 ticks |

The last row says that the rounding step's answer hangs on the level its file is optimized at. Only `-O2`, a player's,
has been held against the console's results.

One place in the game's source came to light this way: a contact block whose distance nobody set, so that crates which
settle on each other lay elsewhere in each build. The console's stack holds 0 there, and
`src/physics_library/compound_contacts/physlib_weld_entry_append.cpp` sets it.

**The Windows program.** `--windows` plays the player's Linux program and the player's Windows program, both at `-O2`
with the console's roundings, the Windows one under Wine, in the prefix that `port/winplay` keeps. The program is
`port/link.py`'s own Windows link made once more with `host/states.cpp` in it. The linker for Windows has nothing that
puts a function in front of a C++ one, so the game's ones get another name in copies of their objects.

**Two versions of the source.** `--compare` also answers whether a rewriting of the game's source changed the play. Keep
`first.tsv` of the older source and give the same play to the newer one, twice. Then name three files: the newer
source's first run, the older source's run, and the newer one's second run:

    python3 port/checks/states.py --compare NEWER.tsv OLDER.tsv NEWER-AGAIN.tsv

The first and the third file must be of the same source. What differs between those two is left out as the clock's or the
machine's doing. In another order that hides what the rewriting changed. Where the play went another way, take back one
change at a time and play again. In comparisons with `--rounded` or `--windows`, a change in the rounding rules
(`port/compat/float_unit.py`) alone can move objects.

The command with `--flag=-ftrivial-auto-var-init=zero` compares the usual build with one in which every variable that a
function makes and does not set is cleared: a difference can point to a read of an unset variable.

Runs can differ in the tables of what is only seen and heard (lights, decals, particles, effects, trails, cloth,
looping sounds, lines of speech): the summary names them in one line, and they never count as a difference between the
builds. An object is summed without what only a picture makes of it: some of a biped's bones are worked out when it is
drawn and not before. The tables of the actors, of what they follow and know (`tracking`, `prop`) and of the firing
points hold copied places, whose last two bytes nobody sets and nothing reads; now and then an object has one for some
ticks. Two runs of one build can also agree by chance where the clock decides, and a late difference is the clock's more
often than the compiler's: play the pair again.
