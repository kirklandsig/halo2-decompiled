<!-- port/winplay: the run harness that plays the whole game's Windows image
     under Wine, from start-up through the menus toward the first campaign
     level, how to use it, and how far a run gets with each C library. -->

# Playing the Windows image (`port/winplay/`)

Most players will run the port's Windows build. This folder runs the whole
game's Windows image (port/link.py `--windows`, lane 7's link) under Wine
the way port/play runs the Linux build: on the user's own copy of the
game's data, with port/play's scripted gamepad, from start-up through the
menus to the first campaign level. It drives the image from outside,
through its settings; it adds no code to the port and changes no game
file.

| File | What it is for |
| --- | --- |
| `run.py` | the run harness: builds the Windows image with port/link.py (or uses one built before with the same settings), runs it under Wine in a prefix of its own with no display, keeps the frames asked for, and writes a short run report under `build/winplay/NAME/` |
| `test.py` | checks the harness with no game data, no Windows image and no Wine |
| `plan.py` | plans ways through a going run's level for `--plan-ways`, in a process beside the harness (round 346) |
| `starts/resume.txt` | the menus' presses from start-up into the campaign's saved game, for a run begun from kept saves (`--saves-from`, round 346) |
| `ways/level-way.txt` | the kept ways through the level after the second (`--level-way`) |
| `ways/level-way-2.txt` | the kept ways through the level after that one, given beside it (round 349) |
| `ways/level-way-3.txt` | the fifth level's order of volumes, and its ways where the planner's do not lead through (round 352) |
| `ways/level-way-4.txt` | the sixth level's first two ways: from the roof the unit is set down on to its first wait, in what hangs under it, and on to the lift there and its switch (round 353) |
| `scripts/look-walk.txt` | walk.txt's steps in a round of 20 s (the view up 3 s, down 3 s, forward 8 s) |
| `scripts/walk.txt` | a second gamepad script for `--then`: what the pad does once a campaign level has given the player the controls (the view up and down, then forward, a turn, forward); sticks only |

It reads and calls port/play's files and never changes them: the gamepad
scripts by path, and `port/play/run.py`'s script reader, frame keeper,
frame counts and map letters. Map files are named by port/play's letters
(map A is the menus' map, map B the common resources the menus open next,
map C the first campaign level, map D the campaign's common resources);
the key stays under `build/`.

## Running it

From the worktree root, with Python 3, the port's compilers (clang,
lld-link) and Wine:

    python3 port/winplay/run.py --script campaign --seconds 450 --every 10 \
        --stand-in g_484b38 --name first          # the menus to the first level
    python3 port/winplay/run.py --library both --script campaign --seconds 450 \
        --every 10 --stand-in g_484b38            # one run for each C library, then their frames compared
    python3 port/winplay/run.py --script campaign --script-hold 8 --seconds 900 --every 10 \
        --stand-in g_484b38 --xbe FILE --name level   # on a busy machine: every press held 8 s; and the
                                                  # player's own executable named, for the physics
                                                  # library's start-up values (port/library)
    python3 port/winplay/run.py --script campaign --script-hold 8 --then walk --then-repeat \
        --seconds 1500 --every 5 --stand-in g_484b38 --xbe FILE --name walk   # the menus, then the
                                                  # pad at work in the level: the view and the player move
    python3 port/winplay/run.py --script campaign --seconds 450 --every 10 --stand-in g_484b38 \
        --xbe FILE --xbe-beside --name beside     # the executable beside the data, not named: the
                                                  # loader's own search
    python3 port/winplay/run.py --script campaign --script-hold 8 --then walk --then-repeat \
        --seconds 1200 --xbe FILE --watch camera --name where   # the render camera read every second:
                                                  # where the player is and which way the view points
    python3 port/winplay/run.py --pad follow --answer-view --script campaign --script-hold 8 \
        --seconds 1500 --stand-in g_484b38 --xbe FILE --name answer   # the runtime's own script
                                                  # reader follows the run's copy, and the harness
                                                  # adds the level's look tests' answers to it
    python3 port/winplay/run.py --pad follow --answer-view --answer-device --script campaign \
        --script-hold 8 --seconds 1500 --stand-in g_484b38 --xbe FILE --name device   # and then the
                                                  # tutorial's place and device tests: to the control,
                                                  # the view on it, the action button
    python3 port/winplay/run.py --pad follow --answer-view --answer-device --answer-volume \
        --volume-next --scripts 2 --answer-level --level-way port/winplay/ways/level-way.txt \
        --script campaign --script-hold 8 --seconds 3000 --xbe FILE --name way   # on into the level
                                                  # after the second: its scripts' waits answered,
                                                  # by the kept way's places first, then the search
    python3 port/winplay/run.py ... --plan-ways --save-at 45,2 --keep-saves first --name long   # the same,
                                                  # ways planned over the level's collision mesh where the
                                                  # file has none; the game saved and gone on from before
                                                  # volumes 45 and 2, its profile kept
    python3 port/winplay/run.py ... --plan-ways --saves-from first-2 --seconds 1800 --name short   # begun
                                                  # from the save before volume 2 (no --script, no --difficulty)
    python3 port/winplay/run.py ... --level-way port/winplay/ways/level-way.txt \
        --level-way port/winplay/ways/level-way-2.txt \
        --level-way port/winplay/ways/level-way-3.txt \
        --level-way port/winplay/ways/level-way-4.txt --name two   # and on through the levels after it
                                                  # (from a save there: that level's file first)
    python3 port/winplay/run.py --no-data --seconds 20   # start-up and the frame loop only
    python3 port/winplay/run.py --script campaign --dry-run   # the commands and settings, no run
    python3 port/winplay/run.py --compare first build/play/first/report.json   # against a Linux run
    python3 port/winplay/run.py --clean           # delete every kept frame and scratch folder
    python3 port/winplay/run.py --delete-prefix   # delete the harness's Wine prefix (outside the checkout)
    python3 port/winplay/test.py                  # the checks (no data, no image, no Wine)

**The image.** `run.py` calls `port/link.py --compiler clang --reuse
--port-opt 3 --windows` with the tag `--tag` names (default `winplay`),
and `--stand-in`, `--define` and `--link-arg` passed on as they are. One
build makes an image for each C library DLL (`msvcrt`, the older system
library, and `ucrtbase`, today's); `--library` chooses which one runs,
`both` runs one after the other. link.py empties the tag's `windows`
folder before each build, so the harness leaves a note of the build's
settings beside the images and builds again only when the settings asked
for differ (or with `--rebuild`). `--image FILE` runs an image built
elsewhere (its map beside it).

**Wine.** Every Wine command the harness starts has `DISPLAY` and
`WAYLAND_DISPLAY` taken out of its environment, so Wine has no display
driver and no window can open. Wine runs in a prefix of the harness's own,
and that prefix is **outside the checkout**: `halo2-port-winplay/prefix`
in the user's cache folder (`$XDG_CACHE_HOME`, else `.cache` in the home
folder), or the folder `HALO2_PORT_WINPLAY_PREFIX` or `--prefix` names. A
prefix links a drive to the whole disk, and anything that searches the
checkout's files would follow that link (a prefix under `build/` made a
review's file search run out of time), so a folder inside the checkout,
or inside the main checkout of a linked work tree, is refused. So are
Wine's default prefix, the home folder itself, and any folder with
things in it that the harness did not make: the harness writes
`winplay-prefix.txt` into the prefix it makes and uses no other, so a
user's own prefix is never touched. The first run makes the prefix: Wine
sets a new one up by itself when a program first runs in it (the harness
starts a command that does nothing, then waits for the registry files
Wine's server writes as it ends; it never starts `wineboot` or stops a
Wine server by name, and Wine's first-run downloads and menu entries are
switched off). `--delete-prefix` deletes the harness's prefix (about
1.4 GB) once no Wine server runs in it: it waits up to a minute for the
server of the last run to end by itself and never stops one; the next
run makes the prefix again in about half a minute. `WINEDEBUG` is `-all`
unless `--wine-debug` or `--trace-files` asks for a channel.

**The run's settings** are the ones port/play gives the Linux build,
with each host path spelled for Wine's `Z:` drive (the host's root):
`HALO2_PORT_DRIVE_D` the data folder (`--data`, or `HALO2_PORT_DRIVE_D`
from the environment; only read: the harness counts the folder's files,
bytes and newest change time before and after and says whether they are
the same), `HALO2_PORT_ROOT` a fresh scratch folder for the writable
drives (`build/winplay/NAME/root`), `HALO2_PORT_GAMEPAD_SCRIPT` the
script, `HALO2_PORT_GRAPHICS=vulkan` (`--graphics software` leaves it
off), `HALO2_PORT_FRAME_FILE` when frames are asked for, and
`HALO2_PORT_WINDOWS_SECONDS`, the time limit, and `HALO2_PORT_XBE` when
`--xbe FILE` (or `HALO2_PORT_XBE` in the caller's environment) names the
player's own executable, from which port/library's loader takes the
physics library's start-up values. The executable is only read: the
harness notes its size and change time before and after, says whether
they are the same, and never names the file or anything it holds in a
report (a line of the run that names it is shown with the name taken
out). With `--xbe FILE --xbe-beside` the file is not named to the run:
the run's `d:` is then a folder of two links made in the run's folder,
the data's maps folder and the executable under its own name, and
`HALO2_PORT_XBE` is left out, so the loader has to find the executable
beside the data by itself, as it would for a player who keeps the two
together. Nothing is copied and the data folder is not written to; the
links are unlinked when the run ends. No other `HALO2_PORT_` setting of
the caller's reaches the run (so no window and no sound output), unless
`--env NAME=VALUE` names it.

**The time limit** is the Windows start-up's own: the program ends itself
(exit status 5). The harness stops only what it started, by its process
group, and only when the program is still there `--grace` seconds (180)
after its limit, or when the harness itself is stopped (SIGTERM, Ctrl-C);
the scratch folders go either way.

**Presses the game can take (`--script-delay`, `--script-hold`).** A
script's presses come at fixed run seconds and are held a fixed time
(3 s in `campaign.txt`). The game reads the gamepad once for each frame
it draws and takes a press as it goes down: at the first frame drawn
while the button is down, by the screen that is up then. So a press is
lost when no frame is drawn while it is down, and the first press is lost
when it goes down before the title screen is ready, however long it is
held (below: 24 of 24 runs fit this, press by press). Both happen on a
busy machine: the title screen comes late (its first frame between 10.8
and 21.4 s of the run, where the script's first press goes down at 8 s),
and the menus draw a frame every 1.5 to 8 s. So the run can read a copy
of the script, in the run's folder, with every step later and every
press held longer (lines and comments as they were); port/play's file is
not changed.

- `--script-delay auto`, the default, takes the delay from **title times
  measured on this machine**. A run that keeps frames shows when its
  title screen came: the start's frames come many a second, then a few
  slowly (1 to 2 s apart on the busy machine), then the menus' map loads
  (a pause of 2.5 s or more with at most 3 new frames; it took 3.6 to
  6.6 s in 39 runs), and the first frame after the pause is the title
  screen's first. Each run writes that second to
  `build/winplay/title-times.tsv` (the run, its library, graphics backend
  and trace setting, the title's second and frame, when the first press
  began, the delay used, the machine's load). The delay is the whole
  number of seconds that puts the script's first press `--title-margin`
  seconds (5) after the latest title time among the 12 newest runs with
  the same graphics backend and trace setting; with nothing measured
  yet, after 21.4 s, the latest seen in rounds 328 and 329 on the busy
  machine the harness was written on. It is never negative: on a quiet
  machine the script runs as it is.
- With `auto`, **a run whose first press the title screen cannot have
  taken is stopped there and started again** (twice at most) with the
  delay its own title time gives: the press is over, and no frame was
  drawn while it was down, or its first frame came before the title
  screen was ready. The title screen is taken to be ready from the frame
  before its pause: in the one run whose press had that frame alone, the
  title took it. So an unattended run does not spend its whole time
  limit on a lost first press. This needs the frame notes: ask for a
  frame (`--every 10`). Only a pause that begins before the script's
  second press went down is taken for the title's: the menus took that
  press, so a later pause is a load's. (Round 333: with the port pull
  request's images the start's pause lasted 2.5 to 5.0 s where it was
  seen (17 runs), close to the rule's 2.5 s, and in three runs of the
  first batch none was seen: those were started again 200 s on, from a
  pause in the first level's load, after the menus had taken every
  press. Such a run is now not started again, and its title time is not
  noted; 4 later runs with `auto` found the title at 9.1 to 10.3 s and
  were not started again.)
- `--script-delay SECONDS` is used as it is, and such a run is never
  started again; `0` runs port/play's own times.
- `--script-hold SECONDS` holds every press that long or longer (default
  0: the script's own holds). When the menus draw a frame every 4 to 8 s
  (a load average near 100 on the 32 processors here), a 3 s press falls
  between two reads one time in six (13 of 80 presses in 10 runs), and no
  delay helps; 8 s spans them. A longer hold does not save a first press that went down
  too early, and a press still down when the next screen comes is not
  taken a second time (8 runs with 8 s holds: the level's load came on
  the seventh press in each).

**A second script for the level (`--then`).** port/play's scripts end in
the menus. `--then SCRIPT` puts a second script's steps after the first's
in the run's copy: a name in `port/winplay/scripts` or a path, in the
same format, its times counted from its own start. It starts at
`--then-at SECONDS`, or 10 s after the first script's last step is over;
the script delay moves it as it moves the first script's steps, and
`--script-hold` does not touch its presses. A level comes up at no fixed
second (the load and the scene before it take 100 s more on a busy
machine than on a quiet one), so `--then-repeat` runs the second script
round after round to the time limit, each round beginning at the last
step's second of the one before: whenever the level gives the player the
controls, the pad is at work. port/play's file and the second script are
only read; the first script's lines keep their numbers in the copy, and
the report lists the second script's first round step by step and counts
the steps of the later rounds. The second script's presses are not
counted among the presses the menus can have taken. `scripts/walk.txt` is
one 60 s round of sticks alone (no button, so it does no harm on a menu,
a loading screen or a scene): the view up 10 s and down 10 s, back toward
level, forward 14 s, a turn, forward 14 s; `scripts/look-walk.txt` has
the same steps in a round of 20 s (the view up 3 s, down 3 s, forward
8 s). Whether the pad moved the player is read best with `--watch camera`
(below); from the kept frames, only by the counts of pixels that differ
and of colour values far apart from the kept frame before (below,
**Frames**), laid on the round's steps and against a run without the
second script. What rounds 330 and 331's runs showed is under **How far a run
gets**.

**Reading the game's own values (`--watch`).** Frames say little in a
level whose first-person view is drawn as a few flat colour fields, so
`--watch SPEC` reads a global of the game from the run while it goes,
from outside, as port/link.py's `--watch` reads a Linux run: the Wine
process that holds the image is one of the run's own processes, so the
harness finds it (the one whose memory has the image's header at the
image's base, among the processes of the run's session) and reads
`/proc/<pid>/mem` at the address the image's map gives, every
`--watch-every` seconds (default 1). Nothing is written to the game and
nothing is stopped. A spec is the global's name in the game's source,
then steps (`+OFFSET` adds to the address, `->OFFSET` reads the pointer
there and adds OFFSET), then `:KIND` (`u8`, `u16`, `u32`, `i32`, `u64`,
`f32`, `f32x3` for three floats, or `unit`: an object's handle, read
as that object's centre; default `u32`). `player` is one spec, the first
player's unit's centre (round 338). `camera` is two specs: the render camera's point and first vector
(`g_render_view_storage`, `include/camera_storage.h`), which in a level
are where the player's view is and which way it points. Every read goes
to `watch.tsv`; the report counts each spec's reads, changes and distinct
values, takes three floats as a direction when every read is one unit
long and as a point otherwise (its path, leaving out a step of 10 or
more between two reads, which is a cut, and how far it got from its first
read), and leaves out the idle reads: the camera holds a point of zeros
and the first axis between two views (a menu's, the title's), and the
reads alternate with it there. With `--then`, the report also gives each
step of the second script its spans (from the step to the next, numbered
within a round from the run's own script copy): how far the point went
inside each and how the direction turned (up-down and to the side, in
degrees, the third float being up), with how many spans moved or turned.
`--report-only` sums `watch.tsv` up again: each read's run second is kept
to the millisecond, in the watcher as in the table, so a read taken just
after a step falls in the same span both times (round 333: with tenths of
a second in the table, the coordinator's busy-machine run of the test
summed one read into the step before; the report's own numbers were
right).

**The harness at the pad (`--pad live`, `--pad follow`, `--answer-view`).**
On main the runtime reads a script once, at the game's start, so a
script cannot wait for the game. With `--pad live` the harness plays the gamepad itself, from
outside, the way `--watch` reads the game. The Windows gamepad backend
(`port/runtime/gamepad_windows.c`) loads the library that
`HALO2_PORT_GAMEPAD_LIBRARY` names in place of the system's, and
port/runtime's own test has a stand-in for that library
(`gamepad_windows_test.cpp` built with its library define): its four
gamepads are records in the library's own memory that nothing but a
test sets. The harness builds that stand-in as `port/runtime/test.py`
builds it for its test (the source file, the define and the export list
come from test.py's `WINDOWS_TEST_LIBRARIES`, read without running
test.py), once, into `build/winplay/pad-library/` (again when the source
or the table changes; `--pad-library FILE` uses a file built elsewhere).
The run gets the library and no script. The harness finds the library
in the run's process (a mapping whose PE header has an export table
naming the records), notes the record's address, plugs the first
gamepad in, and writes its buttons, triggers and sticks through
`/proc/<pid>/mem` as the steps of the run's script copy come due: the
same steps, at the same seconds counted from the moment it found the
library (the game's `XInitDevices` loads it), each time's steps as one
state, a press as a down and an up. The record's layout (the fields and
their types, so their offsets) and the button bits are read from the
stand-in's source; the game's button names map to the library's as
`gamepad_windows.c` maps them back (the white button is the left bumper,
the black the right; the triggers are bytes). Each step goes into the
run's lines as the runtime's script reader writes it, so the report's
gamepad list, presses and frames-while-down read the same. Nothing of
the game is written: only the stand-in library's gamepad record, as a
gamepad's own driver would. The report says when the library was found,
how many of the script's steps were made and how many writes there were.
Linux hosts only (`/proc`), and only a process the harness started.

A gamepad step's run second in the report is the step's own (round 352):
the runtime writes its own second in the note of each step, and the
harness reads the note later (in a run of two hours 0.03 s in the middle, 0.1 s
for most, 4.0 s at the worst). The note read soonest after its step, of those
within 300 s, tells where the runtime's clock began, and each step's second
is counted from there; not from one start for the whole run, since the two
clocks went 0.085 s apart in those two hours. The entry keeps the second its
note was read at beside it ("read second"), and the text says how late the
notes were read.

`--pad follow` uses the runtime's own script reader instead, once it can
follow its file (port/runtime's round 280: with
`HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1` it reads the file again every 50 ms
from the end of its last whole line, each line added becomes a step, and
a `+TIME` on it counts from the moment it was read). The run reads a copy
of the first script (`gamepad-script.txt` in the run's folder, never
port/play's own file) with that setting, and the harness adds lines to
the copy as the run goes: the second script (`--then`) a round at a
time, the first round once the runtime has noted the first script's last
step, each next round once it has noted the round before's last step,
each under its heading. A round's times are on the runtime's own clock
(the script's seconds, which the runtime's notes give): the first round
starts as far after the second the runtime made the first script's last
step at as `--then-at` (or the 10 s gap) puts it, and each next one a
script length after the one before, so the rounds keep their length and
do not drift, and no round is written ahead (a round's first step whose
time has just passed when it is read is made at once). Rounds timed
from each read instead (`+TIME` from the read) drifted 0.25 s a round in
round 333's first runs (3.1 and 3.3 s over 20 rounds); on the runtime's
clock 13 rounds came 59.8 to 60.2 s apart, 0.03 and 0.18 s off over 12
rounds, with both C libraries. The view answer's steps (`--answer-view`) are added as it
chooses them, each a line made at once (`+0 stick right 0 -1  # look test
1: the view down`). The runtime makes and notes every step itself, on
the game's own gamepad path, so nothing is written into the run's
process, no stand-in library is built, and the same runs would work on
a Windows host; only the camera is still read through `/proc` for the
answer. The harness reads port/runtime's `gamepad_script.c` for the
setting's name and refuses `--pad follow` when it is not there (main's
runtime until the port pull request that carries round 280 lands); it
waits for the runtime's line that it reads the copy and says whether
that line said it follows it. The report says when the runtime read the
copy, how many lines and steps the harness added (and rounds of the
second script), and how many steps the runtime noted. Where the live pad
writes a record the game reads at its next frame, a followed line is
read within 50 ms; both move the same steps, so the answer below works
with either.

`--answer-view` (with `--pad follow` or `--pad live`, in place of `--then`) answers the
second campaign level's look tests from the camera once the first script
is over (10 s after its last step), then walks. The level opens with
three look tests (port/play's README, round 393: the view down, then up,
then down again; a push of the look stick held 2 s passes each), and it
takes the view going the wrong way while a test waits as a wish for the
other way round: in round 331's runs the view went from normal to
inverted and back in the middle of one push, and a script of fixed
seconds met the tests at a bad moment again and again. Between the tests
the view is held still. So the answer pushes for one view direction at a
time and goes on to the next only once the view has gone the way asked
and got there: a push held 2 s, judged 1.5 s after it ends, the next 4 s
later; when frames come slowly each is longer (the push 2.5 frame times
at least, its judging 2, the stillness before it 2, the frame time taken
from the run's newest frame notes: in a busy level the game draws under a
frame a second and reads the stick and moves the camera late). A push
moved the view when the camera's up-down angle changed by 30 degrees or
more (a 2 s push moved it 70 to 171 in the level; a scene's camera tilted
6 to 22 in a push) while its point stayed within 0.6 (the eyes move up to
0.25 as the view tilts; a scene's camera flies), the view turned less
than 5 degrees to the side, and the camera was still before the push
(under 1 degree and 0.05 between reads) and still again at its end. A
push that moved the view the way asked and left it 20 degrees or more
that way answered its test; one that moved it that way but less far is
made again (a test still waiting when the next push comes the other way
takes it as a wish for inverted look: round 332's first runs; one test
waited on with the view at -15 degrees, one was met at +21). A push that
moved the view the other way shows that the stick is inverted, and the
next push for the same direction takes the stick's other way. A view
that does not move and already points 60 degrees or more the way asked,
twice, has its test met. A view held 60 degrees the other way, twice,
before any push has shown the stick's way, gets the stick's other way
next. Both only once a push has tilted the view 30 degrees with its
point still (the player's view): before that, a menu's camera held
steep and still was taken as the first test met, in 6 of 8 runs of
round 332's second batch. After the three it pushes the move stick forward 4 s; once the
camera's point moves 0.5 or more, the player walks, and the harness
walks a square spiral (4, 4, 8, 8, ... 24 s, a full turn right of 0.5 s
after each, as port/play's tutorial script) to the time limit; until
then it pushes the look stick once more, the view's way in turn, between
two tries. With the live pad its steps are noted in the run's lines
from line 100001 on, and with a followed script they are the copy's own
lines after the first script's, each with what it was for; the report has a table of every push (the
stick's way, whether it was the view's answer and which way the view
went, the up-down change, how far the point moved) and `answer.tsv` the
same. The camera is watched and found among the watched values by its
name, whatever else is watched (`--watch camera` is added, read every
0.5 s unless `--watch-every` says); a frame is kept every 60 s when no
frame is asked for, for the frame notes.

**The look tests by the level's counts (`--look-by counts`, round 335;
the default with `--pad follow`).** The camera alone misjudged pushes
the game had counted (round 334: 3 runs of 24 on the other branch), and
since main's start-up values (the threshold `g_54e880` at 15 degrees) the
first test no longer passes by itself. The level's script (port/play's
reading, round 395) runs four tests, the view up, down, up and down, each
passing once the unit's pitch is 15 degrees or more past level the asked
way (`function_2a9400` and `function_2a9430`, `src/unknown_29f5b0.cpp`).
Global 17 counts the answers that fit the normal look and global 18 the
inverted ones, each setting the other back to 0; after the fourth, global
17 at 2 or more is the normal path, global 18 at 2 or more sets the look
inverted, and anything else takes the other branch. A push still held as
its test passes, or held against the test that waits, counts as
inverted. So this form:

- watches both globals (`g_4f9380->0x44->0x2174` and `0x217c`, added to
  the watches; the count is the slot's low 16 bits, signed) and takes
  each change of either as one test passed, the normal way or the
  inverted way;
- answers the test that waits by taps of the look stick at three
  quarters, each a few of the game's reads long (`+Nr`): up to 3 reads
  while the view is short of 8 degrees the asked way, then 1 read at a
  time, so no tap runs on more than a read past the threshold; the
  degrees a read moves are learnt from the camera;
- holds still, with no tap, once the view is 30 degrees or more the
  asked way: the test passes as it begins;
- takes the stick's way as normal (a fresh profile's) and turns it over
  only after two taps in a row that each tilted the view 3 degrees or
  more against it, with the camera's point still, the view not turned
  and the camera still for 1 s before the tap; never once a test has
  passed the normal way; after the four, the way is the look the level
  set (round 335's first batch, stopped: a scene's camera tilting 1
  degree in a tap in the first level's opening turned the way over, and
  the taps for the first test went down);
- then tries the move stick for 12 reads at a time, with a turn right of
  about 90 degrees between two tries that did not move the camera's
  point 0.5; once one does, the spiral and the device answer go on as
  before.

The report gives each pass (its second, the way it fitted, the way
asked) and the branch; `answer.tsv` has every tap.

`--skip-scenes` (with the counted form) also presses the A button for
one of the game's reads every 5 s until a tap has moved the player's own
view cleanly or a test has passed: a scene the game lets the player skip
ends at it. On a busy machine (round 335, a load of about 150) the first
level's opening alone took about 1,500 s; port/play's round 394 saw one A
press end it at its game tick 532. The report counts the presses. The
level's own look tests come after its opening as before; the presses
stop before them, once the view answers (A then jumps). An image whose map
has no `g_4f9380` (a stand-in's) is judged by the camera, as before
(`--look-by camera`, also the default with `--pad live`, whose steps
cannot be timed in reads).

**The render view's second view.** From about the second level's
controls on, `g_render_view_storage` holds a second view about 57 from
the player on many reads (round 334). The answers now drop a camera read
whose point is 10 or more from the last read kept, unless 4 such reads
in a row agree on one place (a cut, kept from then on); the report
counts the reads dropped.

`--answer-device` (with `--answer-view` and `--pad follow`, round 334)
answers the tutorial's next two tests. After the walk test, the tutorial
waits for the player within 2.5 of the level's cutscene flag 1 (the place
test), then for device group 6 to read 1.0 (the device test). Port/play's
round 394 found the group set by the level's only control, object 79,
with flag 1 0.49 from it. The game takes a control as the action
button's target (`function_1516c0`, `src/unknown_1502e0.cpp`) when three
things hold:
- a segment one unit long from the player's eyes along its aim meets
  the control's bounding sphere (`function_11e5e0`; the centre is at
  +0x30 of the object, the radius at +0x3c);
- the player is in front of the control (`function_1078f0`,
  `src/devices.cpp`);
- the control can be used (`function_107870`): its position group (its
  handle at +0x130) reads 1.0. Its power group (+0x13c) is the group it
  sets, group 6.

So once the walk test is passed and the camera is within 6 of flag 1
(`--device-near`), the device answer takes over: the flag is about 5.4
from the player's start, so it does at the walk's first read, and the
place test passes on the way to the control. (Round 336 made 6 the
default: with it 5 runs of 5 set the group, rounds 335 and 336; with
round 335's 2.0 the spiral took 1 to 54 walks to come near, and once
never did.) Then the harness steers the player from the camera's reads. It walks to a
stand point in front of the control, 0.75 from its centre along the
control's forward vector (+0x70 of the object) laid flat. Without a
forward read the stand point is on the line toward the flag. It turns the
view onto the centre, tilts it up or down, and presses the action button
(`x-button`). It does that until the group reads 1.0.
- **Waiting.** While the control's position group does not read 1.0,
  the player waits at the stand point, facing the control, and makes no
  press. The harness reads that group through the handle the control
  holds. After 60 s of waiting it goes on to the next stand point,
  nearer (round 334: the game switched the control on only with the
  player within 0.72 of its centre, on its front; three runs that waited
  0.82 to 0.93 from it for 720 to 800 s saw it stay off). A read that
  fails, as at the run's end, keeps the last value, so it is never taken
  for a usable control.
- **Timing.** Each push is two lines in the followed copy, the push
  and its end `+Nr` later: N of the game's reads, port/runtime's own
  clock. So a push lasts the same number of frames at any pace.
- **Judging.** A push is judged from the camera once the runtime has
  noted its end, after 0.6 s or two frame times.
- **Learning.** The size of a read's turn, tilt and walk is learnt from
  each push, and so is the way the turn stick turns. The tilt's way
  follows the look answer's inversion.
- **Blocked.** A walk that moves the player less than 0.03 twice was
  blocked: a step to the side follows (4, 6, 8 reads, each side in
  turn). Blocked within 1.1 of the centre counts as there, but only
  within 45 degrees (about the centre) of the stand point's side.
- **Round the control.** When the way to the stand point passes within
  0.6 of the centre, the player goes round the control instead, 1.0 from
  its centre, at most 60 degrees at a time.
- **Misses.** After three presses that did not set the group, or 60 s
  of waiting, the stand point comes nearer (0.6, then 0.45). After those, it turns about the
  centre by 25 degrees each way, then 90 each way, then 180.
- **Giving up.** With no 0.2 gained toward the stand point in 90 s, the
  spiral goes on again for 60 s at least, then the next try.

The control, the group and the flag are options (`--device-object`,
`--device-group`, `--device-flag`; the defaults are round 394's), and the
harness adds their watches by itself (lane 3's chains):
- the flag's place;
- the control's header type, which must be a control's 8: otherwise the
  answer stops and the spiral goes on;
- the control's bounding centre, radius, place and forward vector;
- its flags, control flags, and position and power group handles;
- the group's flags and value.

The report gives the position group's index, its values as they changed,
and when the control was first usable. Its table lists every push: what
it was for, how far the view turned or tilted or the player moved, and
the distances to the stand point, the control and the flag. It also gives
the view against the control's forward, and the two groups' values.
`device.tsv` has the same rows. port/winplay's test drives the answer
against a stand-in level of its own (`device_answer`).

`--answer-follow` (with `--answer-device`, round 336) goes on once the
device group is set. Round 335 saw the level switch two machines on in
the read that set the group and then, with the player standing still,
ask nothing more to the limit; port/play's round 396 reading of the
level's scripts sends the guide (an AI, object 168: its header at
+0x7e8 of the object headers) to one of the level's trigger volumes once
the device test is passed. So the harness walks the player after the
guide:
- **After it.** While the guide is farther than 1.5 (flat;
  `--follow-near`), the player turns toward it (within 20 degrees) and
  walks, at most 8 reads a push. Once near, it walks again only when the
  guide is 0.5 farther than that.
- **Near it.** The view is turned onto the guide (within 15 degrees of
  turn, 20 up or down), and the player stands. With `--follow-press` the
  action button is pressed (4 reads) every 10 s while the player stands
  near it, facing it.
- **Blocked.** Two walks that moved less than 0.03 make a step aside of
  6 reads: three to the right, six to the left, nine to the right, from
  the start again once a walk moves.
- **The pushes** are the device answer's: lines in the followed copy
  timed in reads, judged once their end is noted, the turn's and walk's
  sizes and the turn stick's way learnt from each.
- **Not read.** A guide whose place reads at the world's origin (no
  object there yet) is not followed. A fault of the answer's own ends the
  follow, not the run, and the report gives it.

The guide (`--follow-object`, default 168; any object index, such as
the two machines the level switches on after the device test, 55 and
68) is watched by its place and its header's type. The report gives when the follow began, the walks,
turns and steps aside, how often and how long the player was near, the
guide's nearest and farthest, its path and the seconds it moved, and the
player's path; its table lists every push with the distance to the guide
and how far the guide moved during a walk. `follow.tsv` has the same
rows; the test's stand-in is `follow_answer`.

`--answer-volume [INDEX]` (with `--answer-device`, not with
`--answer-follow`, round 337) also goes on once the device group is set.
port/play's round 396 reading of the second level's scripts: after the
device test a script sends the second character into trigger volume 0,
waits for it to be wholly inside, then waits for the players in volume 0,
with a reminder script. Round 336 saw that wait's hint countdown (script
global 43) begin 160 to 405 s after group 6. So the harness:
- **Reads the box.** A trigger volume (`src/unknown_11c380.cpp`'s
  `s_trigger_volume`, 0x44 bytes each at +0x10c of the scenario, their
  count at +0x108) is a box from its position along its forward, its left
  (up across forward, as `function_1420f0` makes it) and its up vector to
  its three extents. The game tests the unit's centre (+0x30 of the
  object, `function_11c5b0`): inside when each of its three coordinates
  in the box's frame is above 0 and below the extent (`function_11c470`).
  The harness watches the volume's fields, the volume count and the
  player's unit's centre (`--volume-player`, default 166) and makes the
  same test. A box placed on an object's node (its object name not NONE)
  moves with the object and is left alone, as is an index the level does
  not have.
- **Waits** until script global `--volume-global` (default 43) changes
  from its value when the device test was answered: the level's next
  wait has begun, and the second character is in the box. `-1` begins at
  once; `--volume-wait` (default 600 s) begins it all the same.
- **Walks back along the player's own path.** The camera's kept reads
  since the walk test, a point every 0.5 (begun again after a jump of 1.5
  or more), lead from where the player stands back to the path's point
  nearest the box's centre, then to the centre. The player has walked
  that way once, so it passes what stood in the way. A later point within
  0.4 cuts out a loop of the path; a point within 0.3 is passed. The
  pushes are the device answer's (a turn to within 15 degrees, then up to
  8 reads forward); two blocked walks make a step aside as in the follow
  answer, and 60 s without coming 0.1 nearer passes the point.
- **Stands still once inside**, and walks again if a push of its own
  took the player out (a push under way, or ended under 5 s before).
  Carried up out of the box's top with its footprint still under the
  player (round 337: the level lifts the player once it is in volume 0),
  it stands too: that is the level's doing. So it does when the player
  leaves the box any other way with no push of its own under way or just
  ended (round 337: the second level's volume 3 begins a ride along the
  floor).
- **`--volume-next`** (round 337): once carried up and the height has
  been still for 10 s, the player walks into the nearest volume not yet
  walked into whose box spans the player's height (within 1.0), placed
  in the world, by the flat distance to its footprint; straight to its
  middle, as there is no path of the player's there. The first 16
  volumes are watched for it.

The report gives the volume's size and its centre's distance from the
player and from flag 1, why and when the walk began, the way's points,
walks, turns and steps aside, when the player was first inside and for
how long, and the global's values as they changed. Its table lists every
push with the distance to the way point and to the centre. `volume.tsv`
has the same rows; the test's stand-in is `volume_answer`.

**The level's script threads (`--scripts [SECONDS]`, round 338).** A
level's waits are its scripts' threads, each testing something every
tick until it holds. `--scripts` reads them from the run's Wine process
every SECONDS (default 2), from outside and without stopping it, with
port/link.py's own reader (lane 7's `WindowsSampler`, loaded as a module;
nothing of it is copied here): the game time, and for each thread its
script, its sleep and what each frame evaluates, with the innermost
frame's expression, which is what a waiting thread tests (each call by
its evaluator's name in the image's map and its function index, its
arguments in brackets, globals by index and constants by value).
`--script-bodies` reads every script's body too, once a level. The rows
go to the run's folder as link.py writes them (`scripts.tsv`,
`samples.tsv`, `script-bodies.txt`), and while the run goes to
`scripts-live.tsv` (a row when a thread first shows, changes or goes),
beside it `level-live.tsv` with the level answer's rows as they come (the
unit's body and shield and its weapons' rounds with each; round 348);
the report gives each script thread's span, every thread at the last
read, and each read whose game time fell 50 ticks or more below the one
before (a level's start, the end of a scene that sets the time again, or
a revert to a checkpoint after the player's death). The reader needs the image's map to have the script runtime's
globals (main's images do); a fault of its own ends the reading, not the
run.

**The next level's waits (`--answer-level`, round 338).** With
`--answer-volume` and `--scripts`, once the volume answer has seen
another level (its volume count changed), the level answer reads that
level's waits from its script threads at each read: a thread with the
scripts' sleep until (script function 21, src/unknown_209520.cpp) among
its frames whose innermost frame's expression calls a volume test
(`--level-tests`, by default script functions 32, 33 and 34, which test
one object, any object of a list and every object of a list against a
trigger volume given first, src/unknown_29f5b0.cpp; port/play read 34 in
the second level's waits) on a constant volume index. A thread in a plain
sleep stops in its block, whose expression holds the block's later tests
too, so it is no wait. The answer waits
for the player's own view (the camera within 1.0, flat, of the first
player's unit; an opening scene's camera is elsewhere), takes the waited
volume whose box's middle is nearest the unit (flat; the next level's
first waits are two at once, one a way on), reads that
volume's box once through the run's memory, walks straight to its middle
(the turn and walk sizes are the volume answer's, as learnt; a walk that
gains nothing begins the search for a way round, below, and with
`--level-cell 0` two blocked walks make a step aside instead), and stands
inside until no thread has
tested that volume for three reads in a row: the wait passed. Then the
next such wait. A volume placed on an object is gone for while the object
stands (round 352, below); one the level lacks is left alone. The report lists every distinct wait read (the script, the
innermost function and its expression), answered or not, and each
volume's wait with when it was read, when the player's view came, when
the player was inside (or, never inside, the nearest the unit came to the
box's middle) and when the wait passed; `level.tsv` has the
pushes. The level's player is another object in each level (object 166
is the player in the second level, not the next), so the answer follows
the watch `player`: the first player's unit (the players' data,
`g_4e8c24`, its unit's handle at +0x2c, include/player_queries.h), read
through the object headers by the watch kind `unit` (an object's handle
at the address; the watch gives that object's centre, +0x30).

**Standing for a thread (round 339).** The game updates an object only
while it is in an active cluster (one the players see, an actor's, or
the focus cluster): a device a script waits on stands still once the
player walks off. So when a volume's wait passes and the thread that
waited still runs with no volume test of its own (it goes on to a wait
on something else, such as a device), the level answer stands where the
wait passed, makes no push, and lists the waits that thread has meanwhile.
It walks again when that thread waits for a volume (that volume first,
before other scripts' waits), when the thread ends or has run to its
end (round 343: such a thread stays in the list, finished; after the
structure change script 337's did, and the answer stood 602 s beside
volume 0), or after `LEVEL_STAND_MOST` (600 s). Since round 343 the
answer does not go for a structure change back to a structure its own
change left (a script waits on the index in a loop and asks for the
old one again), until (round 344) every script first seen at a volume's
wait after that change has ended or waits on the index itself: then the
way back is the level's next step. Since round 344 the stand's clock
starts again each time the thread stood for goes on to something else
(1,800 s in all at most). The report gives each stand: the script,
when, what its thread did meanwhile and why the stand ended. From 75 s
of a stand on, the view is turned 40 degrees to the right every 20 s (a
look round, round 340: the clusters the players see are the active ones,
and in one run of round 340 a device waited on did not move in 600 s of
standing with the view held still); the report counts the turns. A
thread that waits on which of the level's structures is the current one
(script function 510, `function_2a95c0` in src/unknown_29f5b0.cpp, gives
its index) is not stood for: that changes where the player goes, so the
other scripts' volume waits come next (round 340: script 337's last
wait).

**A search for a way round (`--level-cell SIZE`, round 340).** The
straight walk to a waited box stops at the first wall between (round
339: 10.2 from the next level's volume 12's middle, 5 runs of 5, and the
steps aside did not get round it). So once the straight walk gains
nothing (three walks in a row that brought the unit under 0.1 nearer the
box's middle, or two blocked ones), the level answer searches:
- **The grid.** Cells SIZE wide (default 1.0; `0`: no search, the
  steps aside only), the first with its middle where the unit stands, 48
  each way, on floors 1.0 high counted from the height the unit has
  there (`LEVEL_FLOOR`). A place is a cell on a floor. Every cell counts
  as open until a step into it fails.
- **The plan.** The cheapest way over the steps not found shut, from the
  unit's place to the nearest place inside the box: a cell whose middle
  is inside the box's footprint (by 0.5, or a quarter of the box's extent
  if that is less), on a floor whose heights meet the box's. A straight
  step costs 1, a diagonal one 1.41, and a place 2 more for each failed
  step into it. A step that worked leads where it led (down a stair, off
  a drop: a drop is not planned back up). A step into a cell the unit
  has stood in leads to that cell's floor if it is the same or the next;
  a step into any other cell may come out on the same floor or on the
  one above or below (1 dearer): stairs not yet found. So a box on
  another floor is looked for by walking where the unit has not been.
  The way is planned again after every push.
- **A step** is one push of the move stick toward the next cell's
  middle, 2 to 12 reads by the distance and the largest walk a read has
  made. The view is not turned: the stick's direction is the cell's
  bearing from the view's (forward is the view's way, so a cell 90
  degrees to the view's left is the stick full left).
- **Judged** by the unit's centre once the push has ended: in the next
  cell, the step worked. It failed when it brought the unit less than
  0.3 of what a free walk would (and under 0.1 always), when the unit
  slid into a third cell with less than 0.75 of a free walk's gain, or
  when the unit is still not there after 4 pushes. A failed step is shut
  both ways; a cell that no step got into from 3 cells is taken as
  solid (until the unit stands in it).
- **The box above or below.** A cell of the footprint on a floor that
  does not meet the box's heights is not a place to get to; one on a
  floor that does, stood in but not inside by the game's test, is none
  any more.
- **No way.** With no way left within the grid, what was found shut is
  forgotten (something that moved may have stood there), twice; then,
  or after 1,500 s of search, the wait is left alone and the other
  scripts' waits come next.

The report gives each search: the volume and script, when and how far
from the box's middle it began, the cell, the floors the box is on
(counted from the search's first), the steps and how many failed,
the places stood in and on which floors, how far below and above its
first height the unit came, the steps found shut, the cells taken as
solid, and how it ended (inside the box and the wait passed; no way; the
level set back; still going). `level.tsv` has each step with its cell (counted
from the search's first) and, for a failed one, why. The grid is the
run's own and is not kept. (Since round 342 one kept file does hold
places of a level: the way file below, whose lines are unit centres
that runs measured, as numbers in the player's start frame, with no
name or text of the level.)

**A finer search near a box on another floor (`--level-fine SIZE`, round
341).** Round 340's searches for a box 2.0 above the floor walked the
whole room under it and came up the stair beside the box in 1 run of 18.
The records of those runs (the unit's centre in the box's own frame)
show a stair of two flights about 1.0 wide, the lower one rising away
from the box to a landing, the upper one coming back beside it, and a
platform half as high as the landing elsewhere in the room. A step of a
grid 1.0 to 2.0 wide lands on such a flight only where a cell's middle
happens to lie on it, and a floor 1.0 high does not tell the landing
from the platform. So for a box on another floor:
- **A second grid near the box.** Once the search has brought the unit
  within 2.5 of the box's footprint (flat), a finer grid is laid there:
  cells SIZE wide (default 0.5; `0`: none), so a passage 1.0 wide always
  holds a cell's middle well away from its sides; floors 0.5 high,
  counted from the height the wide search began at; only the cells
  whose middles are within 4.5 of the footprint. Every place the unit
  was read at since the search began counts as stood in, in both grids
  (a push passes through cells between the reads that judge it).
- **High places first.** In the finer grid a step into a cell not yet
  stood in costs 3 more when it is planned to lead a floor up or down,
  so the cells beside the highest places stood in are tried before the
  ones beside lower places.
- **Every side before a cell is given up.** A stair's first cell is
  entered from one side only. In the finer grid a cell is taken as solid
  only once a step into it has failed from every cell beside it that the
  unit has stood in; a failed step makes only the steps across a corner
  into that cell dearer, and a straight step from a side not yet tried a
  little cheaper than a step into a fresh cell as near, so a cell is
  settled (a wall, or a way in from this side) while the unit is by it.
- **On up.** A step that raised the unit 0.1 or more, with the box
  still above, is followed by a step the same way before anything is
  planned (in either grid): a flight touched once is climbed to its top.
- **Its steps** are pushed and judged as the wide grid's (`a fine step
  to cell ...` in `level.tsv`). While the unit is outside the finer
  grid's cells the wide grid's steps bring it back; with no way left in
  the finer grid after its two forgettings, or after 1,200 s of it, the
  wide search goes on alone.

The report gives the finer search under its search: when and how far
from the box's middle it began, its steps and how many failed, the
places and floors stood in, the heights, and how it ended. In the
tests' stand-in level of that shape the finer search climbs the stair
from every place of the search's first cell tried (18 of 18, 40 to 134
fine steps); round 340's search alone passes 2 of 8.

**Where the level changes its structure (round 341).** A level's script
may wait for the index of the level's current structure (script function
510, which reads `g_4686c4`), as the next level's script 337 does after
its volume 8 and script 387 from the level's start. No stand passes
that wait and no script thread tests a volume for it: the game changes
the structure by itself. The scenario holds a table of structure changes
(their count at +0x130, the rows at +0x134, 14 bytes a row: a trigger
volume's index at +0, the structure the row is for at +2, the structure
it changes to at +4), and the players' update
(src/unknown_14b560.cpp) tests each player's unit against the volume of
every row whose structure is the current one and asks for the row's
other structure. So while a thread waits on the structure index, the
level answer reads the index and that table through the run's watches
(`g_4686c4:u16` and `g_4e0350->0x130:i32` are added to them; the rows
are read as they are needed), takes the rows of the current structure,
those that lead toward the index the wait compares with before the
others, and walks to a row's volume as to a waited one, with the same
search. The change is done when the index reads another; the script is
then stood for as after any wait, and if it still waits on the index
the rows of the new structure come next. A row whose volume the unit
has stood in for 30 s with no change is left alone. The rows come
before the other scripts' volume waits when the stand ended for a script
that waits on the index (it has to go on), and after every volume wait
otherwise. The report lists the table as read (volume, from, to: indices
only), and each change gone for with its row and how it ended.

**A level set back (round 340).** The script reads give the game time
too. When it falls 50 ticks or more below the highest read while the
level answer has a wait passed, left alone or under way, the level was
set back (a revert to a checkpoint after the player's death, or the
level's start again), and its scripts wait again for what they waited
for then. The level answer lets the sticks go, ends its search and its
stand, forgets the waits it passed and left alone, and reads the waits
anew; the report lists each time (when, the game time before and after,
how many waits had passed). The size of a free walk is learnt again too:
the walk that carried the unit across a set back had doubled it, and
every later step was then sized too short to move the unit at all
(every step failed after 7 of the 12 set backs of round 340's batches A
and B).
A walk that moves the unit more than twice what any walk has is no
longer learnt from; since round 349 that holds for the first walks after a set
back or a save too, by the size known before: the jump back to a save's
place, 45 away, was one run's first walk after it, and for the next 100 s each
of its pushes was a fifth as long as its place needed. Nor is it the largest
ever seen any more but the second largest of the last 12 walks: a blast that
threw the unit on once left the size at three times a run's to the end, and
a read takes more of the game's ticks where frames come slowly. And a unit found out of a box within 30 s of a set
back was moved by it, not carried by the level: the walk begins again
(the unit is not read while the level loads, so the newest read after a
set back is an old one; one run of round 340 took the move for a ride
and stood to its end).

**Another level (round 348).** The game time falls as well when a level
ends and the next begins. The answer now reads the level's count of trigger
volumes with the game time: another count, with the time's fall or at two
script reads in a row, is another level. It is told as that and not as a
set back or a death, and what was kept of the level before is forgotten: the
structures left, the scripts seen at a volume, the way file's being for
another level, and that the run began from a save. The first run past the
third campaign level's end had counted its two changes of level as deaths
and would not go to the next level's first change of structure, by the rule
for a run from a save (below). A new level's clock starts once more when its
opening scene is over (from about 2,200 ticks to under 50 in the level after
the third): back to 150 ticks or less with no wait passed, once a level, is
told as the start of its play.

**An exit status lost at the end (lane 12's round 294).** Under Wine a
thread that is still ending while the main thread leaves can cost the
program its exit status: the process then ends by signal 11 with no
crash line, or with another status than the one the game asked for.
Lane 12's start-up test keeps its status since; for this harness such
an end, right at a run's time limit with the exit's own line already
written, is the start-up's exit and not a fault in the run (none came
in round 343's twelve runs: every one ended with its status 5).

**The host's record of a fault (`--fault-record`, round 340).** A run
can end by a signal of the host's with no crash line from the start-up:
the fault was on a thread the program's own handler is never told of, or
the faulting thread's stack was gone (2 runs of 6 in round 340's batch
B, exit status -11). The stop line then says so and names the signal.
With `--fault-record` the harness lets the host write its own record of
such an end and reads it into the stop: the signal and its code, the
address at fault, the faulting thread's instruction and stack pointer,
each given as a place of the image (by its map), a mapped file by its
own name with the offset into it, memory no file backs, or no mapped
range (with how far the nearest ranges are: an address a few bytes under
a range's start is a stack run out), and a count of where the other
threads were. The rules it keeps:
- the record holds none of the process's memory. Before the host may
  write one, the harness sets the image's process's filter of what a
  record holds to nothing and reads it back; the host then writes each
  thread's registers, the list of mapped ranges and the mapped files'
  names, and only its own few pages (the page a program's calls into the
  host go through and those under it). A record that held anything else
  would be deleted unread;
- it is written only into the run's own folder: the host writes it where
  the process works, so the record is on only while that folder is
  inside the run's, and is taken off again (checked every second) should
  the process move elsewhere;
- a file of the user's data or of the run's folders is never named in
  it; the record is deleted once read.
Nothing is read where the host hands its fault records to a program of
its own, or allows none.

Since round 342 the stop also says of such a record:
- which thread faulted: its number among the process's threads by the
  host's thread ids (the lowest is the first made);
- the faulting thread's six segment registers, and the other threads'
  `fs` and `gs` as counts by value. Wine's threads on this host all hold
  one `fs` and one `gs` (0x6b and 0x63 in every thread-register line
  Wine wrote in round 342's runs), so a faulting thread whose `gs` is
  another value, or none at all, is said in a line of its own;
- its general registers, each by where it points: a value under 64 KB
  as it is, an address as a place of the image, of a mapped file or of
  memory no file backs, anything else as no address of the process.
  Never the memory there;
- for a place in one of the host's own libraries, the function it is
  in: `NAME+0xOFFSET`, read from the library file's own table of names
  (its full table when the file has one, else the names it gives other
  files, and the report says which). A file of the user's data or of
  the run's folders is never opened for names.
- whose thread it was. While the process runs the harness reads each
  thread's host name and the signals it blocks (every 10 s). A thread
  Wine made leaves open the signal Wine stops its own threads with; a
  thread a host library made for itself blocks it. The stop names the
  faulting thread, says which kind it is and how many of the process's
  threads are of that kind.

**What an end by signal 11 with no crash line is (round 342).** With the
Vulkan backend the host's software graphics driver makes 65 threads of
its own in the image's process (on this machine of 32 processors: 32
that draw, 32 more and one for its cache), each on a stack the host gave
it (8 MB) and with every signal blocked but a fault's. Wine's fault
handler is the whole process's, so a fault on one of those threads runs
it there. It looks for the thread's block where a thread of Wine's keeps
it, loads the two segment registers from what it finds (both come out
0), and faults again at its first read through one: in the host C
library's function that reads a thread's own value for a key, 0x1a into
it. The host then ends the process by signal 11; the start-up writes no
crash line and Wine no exception line. Shown on scratch runs without
data: a fault's signal sent to a drawing thread of the driver's (thread
4 of 73) and to one of its other threads (thread 40 of 73), each in the
run's own process, gave round 341's record to the instruction: the same
place in the C library, code 128, address 0, an 8 MB stack (7.5 KB of
it in use, against 8.4 KB then), with `fs` and `gs` both 0 on that
thread and 0x6b and 0x63 on the other 72. The same signal sent to a
thread Wine made gave Wine's own lines and the program's exit of status
3 instead. So each of rounds 340 and 341's four such ends was a fault
on a thread of the graphics driver's while it worked; the record is of
the second fault, and what the first one read is not in it. The stop
says so when the faulting thread is of that kind and its segment
registers are gone. With the software backend the process has 24
threads, all Wine's, and no such end can come.

**The program's threads (`--new-threads`, round 343).** Lane 12's round
295 start-up writes, with `HALO2_PORT_WINDOWS_NEW_THREADS=1`, a line for
each thread of the program as it begins (its id and its stack's range,
the main thread marked; the threads that began before it read the
setting come when it does) and one as it ends. `--new-threads` gives the
run that setting; the report counts the lines apart from the layers'
other lines (how many began and ended, the most at once, those still
running at the end, the main thread, the stacks' sizes, and the first 24
lines), and report.json keeps 80. Only the program's threads have lines,
so a host's record of a fault tells them from a host library's threads;
every game or port thread has an 8 MB stack (the link's /STACK), as many
host library threads do, so the size alone does not.

**The threads' places at each script read (`--script-places`, round
343).** With `--scripts`, each read of the script threads also asks the
Windows start-up for every thread's place (lane 7's round 337: link.py's
`WindowsPlaceRequests` through a request file in the run folder, named
to the program by `HALO2_PORT_WINDOWS_PLACES_FILE`); the answer is
taken between reads, so no read waits for it, and `samples.tsv` then has
a row a thread for each answered read. The report says how many were
asked and answered. The start-up only reads the other threads'
registers for it (lane 12's round 295).

**A link that fails (round 343).** Lane 7's link fails its Windows step
for a port file that does not compile (`windows link: failed, not
linked`, `--allow-left-out` lets it go on) and, since its round 338, for
names an image lacks (`windows link: failed, names missing`, with a line
`missing from image-LIB.exe: NAME (GROUP), referred to by ...` for each;
`--allow-missing` lets it go on). The harness stops before Wine runs and
names the link's line, the flag for that kind, and the names the run's
image lacks; `--allow-missing` passes the flag on, for a scratch run
only.

**A kept way (`--level-way FILE`, round 342).** The search finds the way
to volumes 12 and 13 of the level after the second and not the stair to
volume 7 (1 run of 18 in round 340, 1 of 12 in round 341): the stair's
side toward the platform is shut, and its foot is reached only through
the door beyond the platform and back through the room behind it, along
a strip of floor under the landing. That way round leaves the finer
grid's reach, and the wide grid walks the nearer floor for most of a
run before it comes there. One run of round 341 walked all of it, and
its reads of the unit's centre are the way. A way file keeps such a way
as places, and `--level-way FILE` (with `--answer-level`) has the level
answer walk them before it searches. The file is plain text, `#` begins
a comment, and each line is one of:
- `level N`: the file is for the level with N trigger volumes. In
  another level its ways are not used, and the report says so;
- `start X Y Z DEGREES`: the player's start in the world, the unit's
  centre and the facing. Every place of the file is in that start's
  frame: x forward along the facing, y to its left, z up, from the
  unit's centre at the start (the frame port/play's notes use). The
  level answer waits up to 10 s for a settled read of the player before
  its first push (two reads in a row within 0.5 and 0.5 degrees) and
  reports it in the line's frame; without a `start` line that read is
  the frame. (In round 342's runs the read's place was within 0.01 of
  the line's and the view 32.5 to 34.4 degrees off the start's facing
  by then, 12 runs of 12 in batches A and B: the view has turned by the
  time the player has it, so the kept file has the line.);
- `way V  x y z  x y z ...`: the places to walk, in order, when a script
  waits for volume V. Several lines for one volume follow each other;
- `hold V  global G is|not N ...  [most S]`: the walk to volume V does
  not begin until every named script global reads as asked (its low
  byte: the level's flags are one byte), or S seconds have passed (900
  when the line gives none). The player stands meanwhile, and no other
  script's wait is gone for, however near;
- `after V  global G is|not N ...  [most S]`: the wait for volume V is not
  gone for until the globals read as asked, or for S seconds (900 when
  the line gives none); every other wait is meanwhile, which a hold would
  stop (round 345, below);
- `onward V W [S]`: a stand for V's script that has lasted S seconds (40
  when the line gives none) walks the way to volume W, once (round 345,
  below); with S 0 that way is begun in V's box, as soon as the unit is in
  it (round 346, below);
- `stand V  x y z`: once the wait for volume V has passed and its script
  goes on, the player stands at this place: up to 6 pushes straight at
  it while the unit is more than 0.35 from it (a place more than 4.0
  away or 0.6 off in height is not walked to);
- `avoid V X Y R`: the cells whose middle lies within R of (X, Y), flat,
  are no cells of the search for volume V;
- `run V`: the way to volume V is run, not walked (round 345, below); a
  volume with no way in the file has a planned one (round 346) run;
- `dash V`: the way to volume V is run with the stick kept over from push to
  push (round 350, below);
- `rest V  X Y Z`: on the run or dashed way to volume V the unit stands at this
  place of it until its shield is whole (round 350, below);
- `jump V  X Y Z`: the leg to this place of the way to volume V is a jump
  from the place before it, crouched in the air (round 347, below);
- `leap V  X Y Z  [RUN]`: the leg to this place of the way to volume V is a run
  from the place before it with a plain jump after RUN of it, 1.2 when left out
  (round 352, below);
- `deck V X0 Y0 Z0 X1 Y1 Z1` and `deck V post|down|call|roof|off|face|foot  X Y Z ...`:
  the box and the places of the fight on board of the object that carries
  volume V, in the frame of the node it is on (round 353, below);
- `cover V X0 X1 Y0 Y1 [Z0 Z1]  X Y Z ...`: a retreat from inside the box
  goes by these places to the last, out of the enemies' sight (round 348,
  below);
- `goals V V/W sN ...`: the volumes the level's story leads through, in
  order (round 349, below);
- `stay V  X Y Z`: on the way to volume V the unit goes no further than this
  place of it while a door across the rest of the way is shut (round 349,
  below);
- `look V  X Y Z`: while an `after` line keeps the wait for V back, a
  standing unit's view rests on this place (round 349, below);
- `use V  X Y Z`: a switch that sets going what carries the unit on toward
  volume V (round 353, below).

A way file that changes while a run goes on is read again before the next
wait is gone for (round 345), so a way learnt from one run can be given to
another that is still on its way there. A file that is no way file any
more leaves the ways as they were; the report says both.

A way is joined at its place nearest the unit, within 6.0 flat (4.0
until batch D of round 344, where two walks found theirs 4.04 and 4.29
away and searched to the runs' ends) and 0.6 in height, or at the place after it when the unit is past it already.
The file's ways that lead to the way's first place go before it (a last
place within 2.0 of the next way's first), so a unit that a set back
put at an earlier place of the level walks the whole way from there:
the way's own nearest place may lie behind a wall. Each push is the
move stick straight at the next place, as long as a free walk needs for
the distance; a place counts as reached within 0.35 of it, or once the
unit is past it along the leg to the next. A push that gains less than
0.3 of a free walk's gain has failed; after 3 in a row the way steps
back one place, and after 3 steps back it is left: the straight walk
and the search go on from there as without a file. Eight pushes at one
place without reaching it count as 3 failed ones. A leg may be a drop:
when the unit's height is more than 0.6 outside the heights of the
leg's two places (it fell past a place read in mid fall), or it is more
than 0.6 off the place's height and stands under or over it or its
pushes have failed, the walk goes on at the nearest place ahead whose
height fits the unit's, within 4.0. A set back ends the
way and the hold, and the walk after it joins anew. The report gives the
file as read (its ways, holds, stand places and avoided places by
volume), the first read, each way walked (where joined, places reached,
pushes, failed ones, steps back, how it ended), each hold (its tests,
what the globals read, how long, why it ended) and each stand place
(how far it was, the pushes, how near the unit came).

The kept file, `ways/level-way.txt`, is for that level (52 trigger
volumes): since round 348, 341 places in 29 ways, to volumes 12,
13, 7, 8, 9, 10 and 0, then, once the structure has changed, 45, 16, 46
and 2, past the change back 43, 42, 17, 41, 40, 39, 18, 24, 19, 20, 32,
34, 35 and 4, and in the structure after that 29, 21 and 31, in the
order the level asks for them, and 26, the lift after 31. Each leg to 29
was walked by a real run with each C library (43 and 42 first in round
345's batch B; 17, 41 and 40 in round 346; the rest in round 347), 31 by both in
the same round, and 21 by `msvcrt` there and by `ucrtbase` in round 348; the places of 17's stair are
port/play's round 405's. The ways from 39 on are the walked track of
port/play's round 406, thinned to a place every 0.6 to 3.3, those to 29,
21 and 31 by the places its round 407 kept of it (the
ways to 9, 10 and 0 are port/play's round 403 places: after volume 8 the
other script waits for volume 9, then 10, and only then lets the
structure change; volume 0 is reached round the low room's south end,
not across its west wall, where round 342's runs died; the ways past the
change are the walked tracks of port/play's round 404). Round 344 mended
four places of it from round 343's traces: the wall's corner before the
lowest room and the end of the wall between the stair's two flights are
walked round, not cut (every push from the lower flight's middle met
that wall's end; the walks that passed went 0.3 to 0.7 further out); and
the way to volume 45 goes round the end of the second ramp's rail before
it turns up it (5 walks of 5 had turned too soon and stood at the ramp's
side), climbs to the door's landing, and goes through the door and off
the ramp's far side to the floor beyond, outside volume 45, since the
script waits for the player to be out of it (below); a stand place after
volume 28's wait (the script then waits for a machine, which moves only
while the player stands in part of that box: port/play's round 401 found
it at one place and not 0.33 further on, and this harness's runs agree,
1 run of 12 in round 341 and 1 of 6 in round 342's first batch having
stood 600 s outside that part); a hold before volume 13 (a squad comes
through that volume's door after script global 21 is set, and a player
who comes soon after is shot: port/play's round 401) until global 21 is
set and, since round 343, global 19 too (the squads' script sets it once
its waves are over: port/play's round 403; global 37, round 342's test,
is only the reminders' flag), 900 s at most; and one avoided place on
the way to volume 0 (a rise there drains the shield: port/play's round
401). The way to volume 0 is led to by the ways to 10, 9, 8, 7, 13 and
12, so a unit set back anywhere on them joins it, and so are the ways
past it (17 by those to 42, 43, 2, 46, 16, 45 and 0).

A unit that falls off a way's side (its height off the leg's, no place
ahead at its height) goes on from the way's nearest place behind it at
its own height, at most 4 times a way (round 344), and so it does when
the nearest place ahead at that height is further than 2.0 and than the one
behind (round 347: beside the ramp to volume 45's door a unit took a
place 4.0 away beyond the wall for the next one, and the way was left); a leg counts as
passed only within 0.45 of it (0.6 until then, which took a unit beside
the second ramp for one on it). Once two pushes in a row toward a place
more than 0.5 away moved the unit less than 0.12, or less than 0.15 of
the free walk's length, every other push jumps (the jump button held 2
reads with the stick): a low sill at the upper floor's edge can stop a
walk for good. (A jump after every push that gained nothing, tried
first, overshot places the unit was already near: 42 pushes and 4 steps
back over 8 places in one run of batch B, and the way left.) A wait left
alone after its way and the search failed is gone for again, 3 times at
most, once no other wait is within 20 of the unit.

**A wait to be out of a volume (round 344).** After the structure change
one script waits until neither the player nor a group is in volume 45,
another the same for volume 46: each test of the volume stands under a
"not" (script function 25). Until round 344 the answer walked into any
volume a script tested. For a wait whose every test of the volume is
under an odd number of nots it now walks the way file's way, which ends
outside the box, to its end (also when the wait passes meanwhile: the
way leads on), and stands there; a unit found in the box walks out by
its nearest side; with no way it goes no nearer than 2.0. The wait is
left alone after 900 s. This is port/play's reading of the same scripts
(its round 404): the group comes out through a door that opens only for
a unit beside it.

**A wait with a way first (round 343).** When the level's scripts wait
for several volumes, a wait the way file has a way for, with a place of
that way's own within 4.0 of the unit at a height that fits, goes before
any other, however near (the ways linked before it do not count: in
round 343's batch A they did, and as the chain reaches back to the
level's first rooms, the structure row for volume 0 went first as soon
as volume 27's wait passed in 3 runs of 6); among such waits, and among
the others, the order is as before (a structure change a stand ended
for, then the volume waits, nearest first). In round 342's batch C every
run set back near volume 0 then went for script 338's volume 9, nearer
and with no way kept, behind a wall, and searched for it to the run's
end while the way to volume 8 began beside the unit. The answer says
once when such a wait went first. Of two waits with a way near, the one
whose way leads to the other's goes first (round 345): volume 42's
landing before volume 17 above it, whose box is nearer.

**The player's unit and what kills it (round 343).** With
`--answer-level` the level answer reads, every second, the player's
unit's body and shield vitality and every other unit the object headers
hold (a biped or a vehicle with a body above 0; the fields as
src/damage.cpp's view of an object reads them: the four vitality floats
from +0xe4 and a unit's team at +0x138; the headers' type byte as
include/object_dispatch.h has it). Each read gives how many units of
another team stand within 5, 10 and 20 of the player (flat), how many of
its own, and the nearest six of another team within 25: distance,
height, place in the player's start frame, body and shield. A read
whose shield fell 0.1 or more, or whose body fell, is a hit; a set back
after the unit's reads is a death, kept with the newest read of the
lowest body before it. The report gives the last read, each death
(where, the units near, the hits in the 30 s before) and the first hits;
report.json keeps every read that changed. Counts, distances and places
only: no name. Since round 351 a death also says who struck the unit last: the
game keeps the last four that hurt a unit in the unit itself (when, how much,
which object), and the harness reads that once more after the player has no unit
left. An object is told by its number and its definition's, a number too.

**The retreat (round 343).** While the level answer walks (a way or the
search), a shield under 0.45 sends the unit back along its own track
(its places 0.5 apart, the newest 240) to the latest place it stood at
with a full shield 4.0 or more back; there it stands until the shield is
0.95 again or 40 s have gone, and walks on (a kept way joined again at
its nearest place). A place of the track not reached in 2 pushes is
passed over; a body that falls 0.2 more while it stands sends it further
back; within 2.5 of the box's middle there is no retreat (the unit goes
in); after a retreat that stood its 40 s without the shield coming back
there is none for 40 s. port/play's driver (lane 3's round 403) has the
same rule. `--no-retreat` leaves it out (the reads go on). Since round
344 a retreat does not begin with an enemy within 3.0 (it follows; the
fight below goes on), the walk after one goes forward again by the
places it went back by (round 343's walk had joined the way at a place
behind a wall), and the track is dropped where the unit fell more than
0.6: nothing before a drop can be walked back to.

**The fight (round 344).** Rounds 340 to 343 only walked. Now, with an
enemy within 4.0 of the unit (or within 6.5, 9.0 before round 348, when it
was hit in the last 8 s), the level answer stops the walk, turns the view at the nearest one
a push at a time, up or down where needed, and holds the right trigger
for 6 of the game's reads once the view is within 6 degrees of it (more
for a near one: the angle 0.3 makes at its distance; a turn takes up to
14 reads, the walk's 6). An enemy is a
biped with a body, no more than 1.6 higher or lower (or, since round 349,
up to 5 and up to 1.5 times its distance while the planner says the unit
can see it), whose team is not
at peace with the unit's by the game's own table (16 bits a team,
`function_1df560` in src/unknown_1c9830.cpp; round 343 counted every
unit of another team, so the squads the level's scripts ally with the
player were among its counts). An enemy with a unit at peace nearer in
the same line is let be for 8 s, before any turn at it; one whose body
and shield 4 bursts in a row left as they were (a wall between) for 25 s.
A fight ends with no enemy left to fight, with none within 4.0 and no hit
for 8 s, after 60 s, or when the shield is low and
no enemy within 3.0 (the retreat's turn); then the walk has 8 s before
the next, 25 s when the fight told on nobody, cut short by a new hit.
Since round 348 the trigger is held from one push to the next while the
view stays near the enemy (below); before, each burst was a push of its
own (0.9 s of the game's frames in rounds 346 and 347).
There is no fight before the level's first wait is gone for: units stand
at touching distance in its opening scene, their teams not yet set. The
report gives each fight (when, where, the enemies in range, bursts, look
pushes, enemies gone, vitality taken, how it ended). `--no-fight` leaves
it out. port/play's driver has fought since its round 404.

**The weapons the unit holds (round 345).** Round 344's bursts told less
and less as a run went on: in batch D's first run the last 72 took
nothing from enemies 3 to 5 away in plain view. With the unit's vitality
the answer now reads the weapon slot in hand and the four weapons the
unit holds (include/unknown_1e1f20.h) and each one's rounds, loaded and
not (the first magazine of src/weapons.cpp's weapon). A weapon that had
rounds and has none is empty; one that never had any needs none, and is
taken for empty once 10 bursts of it in a row told on nobody. An empty
weapon in hand is changed for the other (the Y button, at most every
4 s); an enemy within 1.1 is struck (the B button), with a burst after
the blow in the same push while the weapon has rounds; with
every weapon empty the fight walks up to an enemy within 5.0 and strikes
it, at most 8 pushes each. Between fights, with 8 rounds or fewer in
all, the unit goes to a weapon with more that lies free within 6.0 on
its floor and holds the action button over it for 10 reads; one it does
not get in 8 pushes or 2 holds is let be for 300 s. The report gives the
weapons as they changed (slots and rounds in numbers), the changes, the
blows and each weapon gone to. (The 8 rounds are 40 since round 348, below,
and the unit also goes to a weapon when one of the two it holds has 10
rounds or fewer: in the last fight the one with rounds was taken up only
once both were empty. A firing push pulls the trigger twice, for a weapon
that fires a burst a pull.)
`--no-fight` leaves the using of it out;
the reads go on.

**A way that is run (`run V`, round 345).** 14 of round 344's 31 set
backs came on the way to volume 16 and 9 just past volume 2, most while
the unit stood in the open, in a fight or for its shield, though on the
easiest difficulty a hit takes only 0.01 to 0.05 of the body. On a run
way each push goes on over the next places at about the same height (0.35
a leg, 20 reads in all) with the stick turned at each, the walk's place
then the furthest one the unit has come to; a push that failed is
followed by plain ones until one gains. No retreat begins there, and a
fight only while the walk is stuck with an enemy within 2.0. The run
begins with a full shield: the unit stands at its first place until then,
30 s at most, unless an enemy is within 6.5 (9.0 before round 348). Found
there with less than 0.45 it goes back for its shield first, once a way
(round 353): run U's fights ended for the retreat's turn in the same moment
as volume 70's wait passed and the way to 0 began, and it ran with 0.17 to
0.24 and was lost three times. A place to rest at is no such start. No real
run has gone back by this rule yet: run X began the same way with 0.21, had
less than 4.0 of its track behind it, ran, and came through. Since
round 348 the ways to 34 and 35 are walked, not run: 34 is a lock that
shuts, and an enemy with a shield in it kills with one stroke (runs X and Y
from full health, run M of round 347 with it 0.3 away), and past it the way
steps off an edge onto a floor that ends just beyond.

**A dash (`dash V`, round 350).** A run way's pushes end with the stick let
go, and the next is made once the game has read the end and the answer has
judged it: 0.6 to 0.8 s of standing after each. In the fourth level's open
ground run VV's unit so came 1.0 a second where a held stick makes 2.2, under
fire all the while. On a dash way the move stick stays over between the pushes
(1.0 s at the most, should no next push come), a push is 14 reads long at the
most, and the next is made as soon as the one before is judged, from the
unit's newest place. All else is as on a run way. No size of a step is learnt
from its pushes: the unit still moves while they are judged.

**A rest on a run way (`rest V`, round 350).** A run way begins with a full
shield and has no stand after that, though the worst may lie at its far end.
At a `rest` line's place (a place of the way within 1.0 of it) the push ends,
and the unit stands as at the way's first place: until its shield is whole, 30
s at most, and no longer once an enemy is within 6.5. A weapon with rounds to
spare is loaded meanwhile. Then the run, or the dash, goes on. Since round 351 it
goes on at once when the unit is struck where it stands, its shield 0.05 down:
run P's stood 20 s at the open ground's second rest while somebody shot at it, went
on with 0.57 instead of 0.90, and was lost 30 places before the way's end.

**No round left (round 350).** Run NN's unit came to its last ground with
every weapon empty, gave 20 blows for one enemy down and was lost at it. A
unit on its way to a volume whose weapons were all seen with rounds and are
all empty now goes on as on a run way, whatever the file says of that way: no
fight and no retreat begins, several places go into one push. It still goes to
a weapon that lies near.

**Vehicles, and those who ride them (round 350).** 173 of the 214 hits that
round 349's runs took on the way to volume 53 came with a vehicle of another
team within 16 of the unit. The units' reads have the vehicles in them. Each
one's way and speed now come from its last two places, and while a fast one
(3.0 a second or more) is within 30 the units are read four times a second.
One that will pass within 1.8 of the unit in 2.0 s or less is stepped aside
from, by a push across its way to the side the unit is on already; with the
unit right before it, to the side its own way goes on. An ally's vehicle too:
it runs a unit over as well. The step waits for the push in hand to end, and run
X's unit was run down in the middle of one of 2 s; so while a fast one is
within 16, a run way is dashed over as well, by pushes of 8 reads. The report
counts the steps. And a biped that another object holds, a rider, is
fought only within 5.0: five bursts at one 10.9 away took nothing from it.

**Vehicles on a dash way (round 351).** On the last road of the fourth level
vehicles follow the unit all the way. Run P stepped aside from them every second
or two, got 20 along in 25 s and was shot down where it stepped about: the steps
cost more than the vehicles did. A step aside takes the unit as standing, though
on a dash way it runs. There its own speed counts now, from its last places
read; only a vehicle that will pass within 1.1 of it in 1.3 s is stepped aside from;
and the step goes on along the way, half to the side. Run T with it came to the
group at the road's end with its shield at 0.96, where P's had been at nothing.

**Back to a held way (round 351).** When a loose thing held the unit on a way
of the file, or it was pushed off it, the harness planned a way to the
volume itself, and the file's was never taken up again. Round 350's run H was
held at (9.9 532) and lost four lives at the next loose things, which the
file's way goes round. Now a way is asked for to one of the file's next places,
the first that lies 3.0 along it or more and clear of all that is known to
stand there, then one 8, 16 and 30 along, and the file's own places go on from
it with its runs, dashes and rests. Only where none of the four can be come to
is the volume itself asked for, as before. A volume has 8 such detours. The
report gives each: when, how long, and where it came back.

**What holds the unit (round 351).** The row of three pushes that gained nothing
says what stands there: the units within 1.8 on the walk to the place, vehicles and
those who ride them named as such, each with its distance, height, body and shield,
then the things. It told at once what had held run T: two vehicles at 0.2 to 0.4,
one of them 2.35 about.

**Back to the level's own checkpoint (round 352).** Two of round 351's eight crossings of
the gun's arm before volume 26 of the third level ended on the hall's floor, 9.7 below,
where no way leads up, and the unit stood there to the run's end. The game's save and
quit (below) goes back to its newest checkpoint. The harness uses it now when the unit
is stuck: it has dropped 2.0 or more off a way, and none was planned up again in 12 s;
or it has not got on for 240 s, with a wait to go for or a script to stand for. Getting on
is a new place, a wait passed, a script that goes on, a fight, a weapon fetched, a retreat,
a hold of the way file or a wait it says is too early. New places count 60 times between two of the others, so that a unit
that wanders does not go on for ever; the places of a way it walks count beside them since round 353, each once, by how many are left.
Before that a unit that had walked 208 places of the fourth level's way to volume 84, which has no wait on it, was sent back
from 38 places before its end: its 60 were used up 75 places on, 240 s before. Three times in a row from one checkpoint at
most; then the unit is let be, as before. No copy of the save is kept, no life counts as lost, and
the report gives each: when, why, and when the unit went on. `--no-go-back` leaves it out.
A drop with a wait passed after it led on, and is forgotten: the third level's own way ends in one,
from volume 22 to the floor of its last fight, and a run went back 100 s for it. A fall while the unit
stands for a script counts too: one unit stepped off the arm there, after the wait before it had passed, and
was let be until it was sent back by hand. The 240 s know nothing of a unit that waits at a door for a
group to be fought down; that has cost a run 100 s.

**A fight with no way back goes on (round 352).** A fight ends for the retreat's turn when the shield is under 0.45
and no enemy is within 3.0. Where no retreat can begin (after a leap there is no track behind the
unit), the next fight ended in the same moment, and so on each second: on the fifth level's object a unit stood 17 s
with 15 rounds in its weapon, and fired none, until it was dead. Now a retreat that finds no place to go back to
leaves the fight alone for 10 s (`LEVEL_RETREAT_NONE`).

**A planned way is walked at once (round 352).** A way the planner had just given was not
begun until after one straight push at the volume's middle. Where the pushes before it had
gained nothing (those at a weapon that could not be come to, say) the search for a way round began
in the same moment instead, and held the wait until it gave up: in the fifth level one unit searched
1,500 s, and before that 240 s three times over, beside a whole way of 12 places. Two things that
pulled at that unit are gone too. While a planned way to one weapon is walked no push goes to
another that lies nearer (the two had taken turns, and the unit stood between them); and the
pushes at a weapon that cannot be come to are counted over all the times it is gone for, not anew
each time.

**A search ends on the file's own way (round 352).** A unit that stands more than 6.0 from
every place of the way file's way cannot join it, and searches. The search went on to
its own end even when it led the unit across that way. Now, once it comes within 1.5 of one of
the way's places (and no more than 0.6 above or below it), the search ends and the way is walked:
8 s after the search began at the soonest, and twice for one wait at most, for a way that itself
leads into something. A way that was left at a shut door is not joined so; it is walked again when
the door opens. The way file is also read again while a search goes on, not only between two waits.
The planner is then asked anew, and a volume that is no goal of the changed file is given up
for the next one: a run that searched under volume 21, a box in the air over the road, could not be
told to go to 90. A stand that has no way kept reads the file again too.

**A box carried by an object (round 352).** A trigger volume may be placed on a node of an
object, and then goes wherever that object goes; until round 352 such a wait was left alone.
The harness works out the box's place now as the game does: the object by its name's index, the
node by its name among those of the object's model, the node's matrix out of the object. The box
is a wait like any other while its middle has moved less than 1.0 in 2 s (it sways), and none while
it moves; a row tells each change of the two, with where the middle is, how far from the
unit and how much higher or lower. During the walk to it the box is read anew, and the walk ends when it has moved
2.5 from where the walk began. One whose object is not in the level, or that cannot be read, is left alone as
before. The level's own mesh has no moving object, so a box over nothing but the object itself has no planned way
from outside it.

**The planner sees the object that carries a box (round 353).** The rounds of round 352's fights on the fifth level's object
went into its walls: the planner judges by the level's mesh whether a line to an enemy is free, and the object is not in it. The
harness now sends the object's and its definition's place in memory with a question (`on`), and the planner reads the
collision surfaces of each of the object's nodes out of the game as it reads the level's: the region, the variant the object has now,
the mesh for each node. A line is tried in every node's own frame, so nothing has to be laid out anew while the object moves or
turns; the floors one can stand on are laid out in the level's frame where the object is then, and once more when it has
moved by more than 0.1. A way from one of its floors to another is found so as well.

**The fight on board (`deck V ...`, round 353).** A way file can give the places of an object that carries volume V, in the frame of
the node that carries it, so they hold wherever it stands: `deck V x0 y0 z0 x1 y1 z1` is the box of what counts as on board, and
`deck V post|down|call|roof|off|hide|face|foot x y z ...` are places of the unit's centre. A deck needs its box, `post` and `down`. The harness reads
where the object is five times a second. Once the unit is in the box and its height there has stood still for 0.3 s, the walk is
over and this has the unit:

- it goes to the *post* (the last of its places), a place that the enemies can come to only one at a time, and fights
  from there: an enemy counts only when the planner says that the line to it is free, or when it is very near. There is no
  retreat on board, no backing away, no rest, and no weapon that bursts in hand while the other one has rounds
  (three units had gone off an edge by such steps). A grenade goes no nearer than 4.5;
- pushed more than 1.1 off the post it goes back to it; with the shield low and just hit it goes up to the *roof* on the side with
  fewer enemies, waits there for the shield, and comes down by `off`. When that way leads within 2.5 of one of the crew and
  the unit is at the post, it goes by `hide` behind one of the two pillars at the head of the floor instead: of 32 places an enemy
  can stand on up there one or two see a unit there (read from the object's own surfaces). Run K went up between the last two
  of the crew, 0.9 and 1.2 from it, with its body whole and its shield at 0.44, and was gone at once. A place of a line more than 0.9 under the unit is
  stepped down to by a push of at least 6 reads and no jump: run G stood 70 s at the roof's front lip, 0.3 from the
  place under it, with pushes of 1 and 2 reads and jumps that came down where they began;
- after 9 s with no enemy, when some of the crew are left on the lower floor, it goes to the places of `call` and throws
  a grenade (or fires a shot) at `foot`, three times at most when nobody comes up, and only then goes `down`. With a wait
  for the volume open it goes down in any case, no further than into the volume, and up again to the post as soon as the wait has
  passed;
- with the shield low and just hit on the slope or below, it goes up to the post at once, with no fight on the way;
- when nobody is left on board and no wait is there, the walk has the unit again after 40 s;
- a weapon is loaded at the post when it is under 0.7 of its most, and changed for one that lies near when rounds are short: it is
  walked to until it is taken, let be after 8 pushes, or the unit is hit, and only then the post is gone back to. K and L had
  gone to and fro between the two, a push toward the weapon and three or four back, for the better part of a minute a weapon.
- a line is joined at its nearest place that is no more than 0.75 over the unit, and at the one after that only by a unit within
  0.6 of the leg between them. Run S, hurt under the roof, joined the way there at its last place, 1.3 over it, and jumped
  at that for 7 s in the sight of three.

For the first seconds after a set back no unit counts as on board: the first read can be one of before it. K and M, just lost
there, were taken to be on board still, and a push to the post walked them off the gallery beside the checkpoint, a second life each.

A unit that is still on a `rest` place beside the object fights from there. Each time on board is a line of the report: when, the crew
at the start, how often at the post, on the roof, down, up again hurt, calls and throws, and how it ended. The post, the call and the
roof are taken from port/play's fight on the same object (lane 3's rounds 411 and 412).

The places were checked against the object's own surfaces (34 meshes, 4,126 surfaces, read in place from the user's own copy of
the level): each has its floor 0.35 under it. The same surfaces say what can be seen from where. The lower floor makes 123 cells
of half a unit. From none of the stands on the upper floor, on the roof over it, or on the ledge beside the object can one of them be seen; only
the slope's head sees the slope's foot, 12 cells. So nobody below can be fought from above, and nobody below sees a unit
up there. Volume 85 begins on the slope, 0.6 above its foot, where 14 cells see the unit; on the open floor 1.1 further in it is 24.

**A switch on the way (`use V`, round 353).** The sixth level's second wait is for volume 17, a shaft under a lift. Run V stood on the
lift's platform for 170 s and looked for a way round, with the game's own line on the screen telling it which button to hold.
A `use` line gives the switch's place. With the way to the volume at its end and the switch within 1.6 (and 1.0 in height)
the unit turns to it, steps up to 0.7 of it, holds the action button for 10 reads and stands 5 s for what comes; after four presses
the next switch in reach is tried, and after the last one the wait's other steps have 60 s. In the game (run Y) the
first press did it: pressed at 166.5 s, in the shaft at 168.8, the wait passed at 172.6.

**A stand in which nobody is found has an end (round 353).** A script that waits for a squad's end holds the walk, and the clock that sends
a stuck unit back to the checkpoint did not run then, since a story may ask for a long fight. One run stood 230 s so with nobody it could go for. Now the time in
which no enemy is seen, gone for or hit is counted while such a wait is open. After 60 s the search for enemies reaches three times
as far, and after 150 s the unit goes back to the checkpoint, with the script that waits in the report's row.

**The clock at a door that a group keeps shut (round 353).** The 240 s clock went off beside a shut door while the group that keeps it
shut was still being fought. It stands still now while the way is held at a shut door and either enemies are within reach there or a script
waits for the living, each time 45 s from the last sign of it, and 900 s at one door at most.

**A way file checked without a game (round 353).** `python3 port/winplay/plan.py --check port/winplay/ways/level-way-3.txt --data
FOLDER` reads the user's own copy of the level in place (by port/play's reader of a level's file) and prints numbers only: which legs of each
way cannot be walked on the level's own floors, and which of the weapons that the level lays out lie within 3.0 of a way,
with how near the way passes. It takes 11 to 40 s for a file. A jump, a leap, and a leg over a machine or an object are told as legs that cannot be walked, and
should be. It also names each place with no floor under it, and each with none 0.25 to one of its sides: at the gallery's
corner before the fifth level's great object a place lay 0.1 past the edge, and units fell there three times (runs G and I); last
round's had cut the same corner and come round it. The way turns inside the corner now. The game gives a unit the rounds of a lying weapon of a kind it holds when the two middles are
within the unit's radius and 0.3 (`function_150e30`, `src/unknown_1502e0.cpp`), 0.66 for the player's. The fifth level's
ways had passed nine such weapons 1.1 to 2.2 off, and units came to its last fight with next to nothing; they lead within 0.36 to 0.54 of them now.

**The largest free piece of addresses (round 353).** Lane 8's port/longrun found that a long game can run out of 32-bit addresses
before it runs out of memory. Once a minute the harness reads the list of the game process's mapped pieces from the host, and writes to the run folder's
`room.tsv` how much is held below 4 GB and how large the largest free piece is; the report has a line with
the first, the last and the lowest. It counts as port/longrun does.

**Vehicles near the way (round 353).** The report lists each vehicle that came within 40 of the unit, once: where it stood, its kind as a number,
who sits in it, whether it is a wreck, closed to the player, carried, or turned over, its speed, and the last volume passed. That is
to know where a vehicle could be had at all.

**A wait it is too early for (`after V`, round 345).** From the structure
change on script 344 waits for volume 16, while script 341 still has its
squads to place on the way there; as it ends, script 341 takes away the
wall at the way's 15th place, with a blast that kills a unit beside it.
As long as the answer stood for script 341 it walked at the right time.
After a set back, or a stand given up after 602 s, it went for script
344's wait at once: 3 walks of round 344 and 3 of round 345 stood at the
wall, and 3 set backs (2 in round 344, 1 in 345) came beside it as
script 341 reached that step, the unit at full body and shield in round
344's last reads.
The kept file now has `after 16 global 31 not 0`, the global script 341
sets just before the blast. While nothing but such a wait is left the
unit stands, and walks to an enemy in reach as in a stand for a squad's
end (below). Nor is a row of the structure table gone for then whose way
leads on through that wait's box (round 346: a run from a save before
volume 45 set off for volume 2 at once, past the waits for 45 and 16),
nor one for a value the structure index has already, nor any within 30 s
of a passed wait, when the next script may not have asked yet (two runs
past volume 2 set off for volume 4, the last row, by mistake). A set back begins the line anew.
A volume passed since the last set back is early for no script (round 347:
past 46 a run stood 6 minutes for a second script that asked for 16
only then); nor, since round 349, is one passed before the checkpoint the
level went back to (another such run went back to a save past 16 and stood for
the same script again); nor is one a run from a save must have passed, its
unit beside a way that leads on from there. The report gives
each wait that was too early, from when to when.

**On to the door the squad is behind (`onward V W`, round 345).** After
volume 15 script 341 waits for a group's count; the stand for it lasted 8
to 31 s in 12 runs of round 344 and all of 602 s in 2 more, and in one of
round 345 the unit had made 104 pushes at enemies it could not reach when
it was stopped. The group is behind the door on the way to volume 45,
which opens for a unit beside it. `onward 15 45 40` walks that way once
the stand has lasted 40 s.

**On from inside a box (`onward V W 0`, round 346).** A wait counts as
passed once three reads of the scripts no longer show its test, about 5 s
after the unit came into the box. In volume 17's box up to 8 enemies stand
within 9, and its script comes to its end with that wait, so no stand
began either: 4 units that passed it were killed 8 to 31 s later where
they stood. With 0 seconds the way on is begun in the box itself, once for
each time the volume is gone for, and is walked to its end whatever the
scripts do meanwhile, unless a wait with somewhere to go is read first. A
wait still tested at that way's end is gone for again, and the unit then
stands in the box as before. At that way's end the next volume's line, if
it has 0 seconds too, leads on at once, so the kept file's lines take the
unit from volume 2 by 43, 42, 17, 41, 40, 39, 18, 24, 19, 20, 32, 34 and 35
to 4 in one go (past 18 since round 347). No fight
begins between such a box and the next way with an enemy further than 2.0,
for 20 s at most, and the reads that show a wait gone are counted while a
push is under way too: a fight of 51 s had kept 43's wait, long gone, from
being noticed, and the unit stood in it on the stair until it was dead.
A wait can also pass before any read shows the unit in its box, and its script end with
it: then the way on is begun as the wait is seen gone (round 353: a run stood 80 s beside
the road past volume 104 where its file says to go back).

**A jump on a way (`jump V`, round 347).** The ways to 39 and 24 each
have a step up of 0.9 to 1.2 onto a landing. A plain jump of the player's
unit lifts it 1.08, one crouched in the air 1.3 (port/play's round 406).
On such a leg the push goes straight at the place, the jump button is held
for its first 2 reads and the crouch button for the 8 after them. A leg
like this is never part of a run way's longer push. Its run-up decides
it: before 39 port/play's unit was up from 1.39 and 1.45 before the landing
and never in eight tries from 1.55 to 2.3 (its round 407), and two tries of
run B from its foot (0.41 and 0.70) gained nothing. So the jump begins only
once the unit is as far from the landing as the place before it, 0.15 less
or 0.1 more, come to by up to 8 short pushes with the stick less far over;
and a jump that was not up is made again from there, not from where the
unit fell, 8 times at most.

**A leap over a gap (`leap V`, round 352).** The crouched jump begins from standing, for
a step up; over a gap it carried the unit 0.9, no further. On a `leap` line's leg the unit
comes to the place before it as before a jump, runs the line's distance, jumps with the
stick held, and keeps the stick held as long as the rest of the leg takes. One that did not reach is made
again from the same place, 8 times at most. Nearer the landing than 0.6 of the leg, at its height and not
falling (0.15 in 0.4 s) the leap is over: the rest is walked, and no failed push leads back to the place it
began from. RUN is the stick's, not the unit's: the unit gathers way first, and of a RUN of 0.7 it had made 0.1 to
0.9 when it jumped. Of 13 such leaps at the fifth level's object 7 landed; of seven with 1.4 all did.

**At the end of such a chain (round 347).** The ways on from 40 to 34 are
walked in one go, by boxes several scripts wait for. Run G came so to the
lock at volume 34 and stood there for the script whose wait it had last seen
pass, far back on its way, while another script asked for volume 35 beside
it. So once a chain of ways on has ended, the stand ends as
soon as any script waits for a volume the file has a way to with one of its
places near the unit (`WAY_JOIN`, 4.0); and the first way of the chain is
not begun a second time from its end, which would walk the unit back. The stand ends so, too, when the file
names goals and no wait passed is known, as after a set back or from a save (round 352): one unit stood
for a squad beside the way to a goal whose box had come to rest 2 s after its stand began.

**A better wait turns up (round 347).** Back from a save in volume 32, run
G found one wait at its first read, a side script's for volume 24, 20
behind the unit; the script that asks for volume 34 slept for 33 ticks more.
The answer took 24, had a way planned back to it and was killed on it,
twice. Now a wait gone for with no place of its way near the unit is
dropped as soon as another shows that has one, once for each such pair
between two set backs, though not from a way on begun in a box, a retreat
or a hold.

**A squad down to a part of its strength, and a step back from a stand
(round 347).** A stand hunts its squad when the script waits for a count of
the living (function 326). Past volume 29 script 373 waits for a group's
strength, function 328, to be 0.35 or less, which is such a wait too. And in
a stand the unit now steps back as it does on a way, once its shield is
under 0.45 with no enemy within 3.0: run M's stood at the door before 21, 3.5
to 5.5 from four enemies, its shield at nothing for 36 s, until it was
dead, because only a walk could begin a retreat.

**The squad before a wait left behind (round 347).** Run P's unit was set
back in the level's last fight. The answer forgets the waits it has passed
then, and the only volume a script still asked for was one of a room far
behind, 64 away through the walls: the unit pushed at a wall, while the
group whose end the level waits for stood 11 from it. So when no wait has a
way near or lies within 20, and a script waits for a count or a strength
of the living, the unit stands for that script first and hunts its squad.
That happens once until the next set back, and the stand ends as soon as a
wait with a way near shows. A fight begins in such a stand too, though no
wait has been gone for yet.

**A floor that moves (round 347).** The arm of the big gun before the lift
goes 2.7 to 4.7 down and up again in 22 to 37 s, with the unit on it.
Every place of a way has a height, and one more than 0.6 off the unit's was
no place to join at or to have reached: as volume 31 passed, run R's unit
was 2.7 down, had "no place of the way within reach", and stood on the arm
for three minutes until it was dead. Now a way on that begins in the box
the unit stands in is joined by the flat distance alone when no place
fits its height (its own places and those of the way before it), and while
the floor is seen to move (two reads in a row that carry the unit up or
down by 0.2 or more and twice as far as it moves flat; then for 45 s,
within 8 of there) a place counts as reached by its flat distance.

**A loose thing on a place of the way (round 348).** A place counted as
reached within 0.6 up or down. On the way to volume 21 two units (runs Y and
AA) stood right at a place, 0.03 to 0.14 from it, but 0.88 over it, on
something that lay there and is not in the level's mesh. The way was given up
after three pushes, no other could be planned ("no floor under the unit"), and both
were killed as they searched. Now up to 1.0 over a place is at it, and
on the leg; down it is 0.6 as before, so a jump that was not up is still
seen.

**A wait the save has passed already (round 347).** A run from a save
stands where the game's checkpoint is, which can lie past a volume's wait.
That wait is then never read, so nothing counted as passed and no line
that begins there (`onward 15 45 40`) was followed: run U of round 346
stood 686 s for a squad behind a door it never set off for. Now, when no
wait has passed yet, a script waits for a count of the living, and the
unit stands in the box of a volume that has an `onward` line and that no
script waits for, that volume counts as passed and the stand begins. Such
a run also fights from its start: a fight used to need one wait gone for
first, and run U's unit fired nothing in all its time.

**The doors (round 347).** A door is a machine, an object the collision
mesh leaves out, so a plan can lead through a shut one and a push can stop
at one. The answer now reads the level's machines every 0.5 s and keeps
those whose definition is of the door type. What opens a door by itself is
in src/unknown_0b9fc0.cpp (`function_1152e0`): on every fourth tick a
living biped or vehicle within the door's radius opens it, unless the
machine's flag 1 is set. With flag 4 a shut door does not open for a unit
on its front side; with flag 8 that holds only for units a player drives;
with flag 2 it stays open. The report has a line for each door of the
level the unit came within 6 of: where it is, its radius and flags, and
each change of its state with the unit's distance, the side it stood on
and how many other units were within the radius.

A way whose next push would cross a shut door is walked up to within 0.9
of the door's middle (0.7 of its radius, if that is less), and the unit
stands there, 25 s at most for each door. No push that failed at the door
counts against the way meanwhile, and on a run way too the unit may fight
there. Before, three failed pushes took it a place back, out of the door's
reach. Nor does a run way's longer push go over a leg a shut door lies
across: held at the door, its later turns swung run J's unit away, and
the door shut again, for 99 s (this last rule is checked with the stand-in
only: no run has been at that door since).

A way left at a door that stayed shut is remembered with that door. Once
the door reads open, whatever opened it, the wait at the way's end is gone
for again, and a stand for another script ends for it. The door before
volume 21 opens only when the group round 29 is down to 0.35 of its
strength: run P's unit had walked to it, waited, given the way up, and
fought there until it opened, and then stood on for the script that had
opened it.

What these reads settled: past volume 17 there is no door. Round 346 took
the place at x 21.4, where units stood up to 63 s or for good, for one, and
so did port/play's round 407. No machine of the door type stands there (the
nearest, 1.6 west of it, stands open; the next are 2.9 and more away), and
the units' tracks, port/play's round 406 with them, show an opening in a
wall: of 86 crossings 84 lie between y -44.24 and -44.81 (the other two are
one unit against the wall's far side), and the units that stood did so at x
21.1, nearly all of them south of -44.8. The file's leg crossed it at -44.92, behind
the opening's south side, and a unit came through once a push had
happened to swing it north. The way now goes through the middle and turns
south past it. The other stop of round 346, (17.5, -52.85) at the end of the
west walkway, is a real door (object 317): its flag 1 is set, so only a
script opens it.

**The trigger held (round 348).** A burst of 0.9 s came every 2 to 5 s in
round 347's last fights: the trigger was up while the view turned and while
each push was judged. Now it stays down from one push to the next while the
view is within 15 degrees of the enemy, the view being brought the last
degrees meanwhile with the stick less far over the less is left, and a
push of the fight is judged 0.1 s after its end (a frame at the least). A
weapon whose magazine holds 40 rounds or fewer fires a few rounds a pull,
so for it the trigger is pulled for 4 of the game's ticks in every 13. What
the fire does is judged once a second of it; the report has it for each
weapon and distance (seconds of fire, rounds, vitality taken). A grenade is
no longer thrown with none held. In a stand a fight that tells goes on
past its 60 s, since no walk waits for it.

The view was allowed 6 degrees off when the trigger went down and was not
corrected under 3, where a unit 5 away is some 3 wide: run J's 63 rounds at
one 5.6 away took 0.57 of its vitality. It is corrected from 1 degree now,
and a weapon fired pull by pull fires after no turn of more than 10; each
burst's line says how far off the view was. The fight takes on enemies
within 6.5 (9.0 before: in runs E and F 1.0 of vitality took 59 rounds from 6
to 9 away and 38 from nearer). In a stand for a squad's end it begins from
that whole range, and does not break off at 4.0: run D's unit stood 4.1
from the last of volume 16's squad for minutes and fired nothing.

**What the fire does to the view (round 349).** A weapon whose trigger is held
lifts the view: from one push to the next by 4 to 6 degrees at the median of
round 349's 292 bursts, by up to 27. Rounds 344 to 348 brought it down by 6
reads at most and with the trigger still held, and, worse, learnt from those
pushes how far the stick turns the view: the fire's own lift made that look
small, or the wrong way round. In the room of 29 a unit so fired 20 bursts at
one enemy 3.7 away, its view 14 to 28 degrees too high before nearly each, took
1.2 of vitality and died. Now no push that fires teaches a rate, the view is
brought down with the trigger up and by as many reads as it needs (14 at
most), and the aim is lower by half of what the bursts before lifted it, kept
for each weapon. In the check's level 68 of 85 reads of fire tell; by the
rules before 16 of 638 did and the enemy was never gone. The last degrees
were not taken away either: the turn grows with the square of the stick's way
past its dead zone, not with the way itself, so an error of 1 to 2 degrees
stayed as it was from pull to pull; the stick goes over by the root of the
part now.
A turn of 40 degrees or more has the stick right over, 2.3 times the turn of
the usual push by the same square, with a rate learnt apart: a unit had
turned four times 14 reads after an enemy that walked round it, 5.6 s, and
fired nothing.

**A turn that goes past half a circle (round 350).** With the stick right over
the first five reads of a turn make some 10 degrees each and the later ones 21
(the turns of three runs), so 14 reads turn 240. The harness took every read
for the same, and read the part past 180 as a turn the other way round: the
rate it learnt was half the real one, and the next turn went as far past the
enemy again. Run C's unit made 11 such turns in 14 s at an enemy that stood 1.4
away, fired nothing, and was dead. Now the reads after the fifth count 2.1
times, and a turn that ends on the other side than it was made for is taken for
the long way round (unless that would be more than twice what the rate says).
By run C's own numbers an enemy 138 degrees off is in view after two turns; by
the rule before not after 11.

**The view by the game's own rule (round 351, from port/play's round 409).** The
harness aimed by pushes: a turn, a wait for its end, a tilt, a burst, each 0.5 to
1.3 s. In the third level's last fight that left 2 or 3 bursts for the 5 to 7 s a
shield lasts. port/play read in the game's source how the look stick turns
the view: a dead zone of 9,000 of 32,767 on each axis, the stick's round
stretched to a square, a curve, a speed in degrees a second for each axis, a
gain for an axis held far over, and less of all of it near an enemy. The curve,
the speeds and the gains are the running game's own numbers; the harness reads
them, and how long each axis has been held, and works the rule backward: which
way of the stick turns the view by so much in the time to the next read. So in a
fight the view is kept on the enemy from read to read (ten a second with
`--watch-every 0.1`), led by the enemy's own way, while the unit steps back or
stands, and the trigger is down while the view is within the enemy's width. A
weapon of few rounds (40 or fewer in a magazine) is still fired pull by pull. A
push has the unit alone, as before, for a blow, a grenade and a walk up to an
enemy with no round left. A game whose settings cannot be read is aimed at in
the old way. The report says how many reads the view was on its enemy. Grenades
are thrown only with nothing to fire since then: 37 of the first runs' cost 2.2 s
without a shot each, and six took anything from the enemy they were thrown at.

Where the view is comes from the player's own control record, not from the camera.
The camera's direction, which everything else here goes by, follows only with a frame
that is drawn, and these runs draw one in 11: with the stick over it read the same for
0.3 s and more 39 times in run Q and 66 times in run P, 1.75 s at the longest. By
such a read the harness turned on past the enemy, then back past it, for as long as
the fight lasted: in 4% of P's reads in fights, 9% of B's and 36% of T's the view swung so
and was on the enemy at almost none. The control record moves with each of the
game's steps. In runs W and X (4,080 reads at rest) the two are the same to the side, 0.17 degrees
apart or less in nine of ten, and the camera looks 5.0 degrees higher than the record:
an aim by the camera was also that much too low. In the stand-in a camera 0.4 to 1.0 s old leaves the view on the
enemy at 0 to 8 of some 1,400 to 2,100 reads and the enemy alive; by the record it is on
it at 209 of 222 and the enemy is gone in 11.0 s, however old the camera is. In the
game, the third level's last fight: 0.38 and 0.59 of vitality taken a second of fighting by the
record (W, Z), 0.08 and 0.09 by the camera (B, V), 0.04 by the pushes of round 350 (A).

**The walk by the same record (round 352).** A push on a way was judged, and the next
one chosen, only once two more pictures had been drawn, because the camera's direction is
as old as the last picture. In round 351's 13 runs a push of 0.3 to 0.4 s of walking came each
1.1 to 1.7 s, so the unit walked for 23 to 27% of the time a way took. The unit's place is
read from its own record and the way it faces from the player's control record, and both move with
every step of the game. So a push, or a turn, is judged 0.12 s after its end now, the
stick is turned by the control record, and the camera only says whether the view is the player's
own: it is at the unit, or where the unit was in the last 3 s. With nobody of another
team within 14.0 several places of any way go into one push, as on one that is run.
`--camera-walk` walks as before.

**The weapons loaded between fights (round 348).** The first slot's weapon
held no rounds loaded and 108 to spare in all of round 347's lives in the
last fight: the fight changed weapons only once the one in hand had none
at all, and nothing ever loaded one. Now, with no enemy within 4.0 and no
hit for 2 s, a weapon with rounds to spare and less than half of the most
it was read with is taken in hand (the Y button) and loaded (a tap of the X
button, 45 ticks for each of 3 tries, then left alone for 60 s). On a way that
is run nothing is loaded while either weapon has a round in it (round 349:
until then not at all there, and a unit came to an enemy with both empty).
In a fight
a weapon in hand with nothing loaded is changed for one that has rounds.
The unit goes to a weapon that lies near once it has 40 rounds or fewer in
all (8 before), when that one has 8 more than the held one with least, which
it takes in hand first, since the weapon in hand is the one given up.

**No rest in an enemy's fire (round 351).** Two rests waited for a full shield
wherever the unit stood. A stand of the retreat that works fills it in 5.1 s in the
middle of 16 and in 6.3 s or less in 15 of them; one of W's lasted 24 s and another 27 s
with the shield never up, and both ended in the unit's death. Now a shield that has not risen
for 9.0 s sends the unit further back, or on where there is no further. And after a set
back the unit rests 6 s for each one in a row, then until its shield is full: the
checkpoint before the third level's volume 31 lies in the enemies' fire, so there it
stood until it was dead, each time 1,012 to 1,023 ticks after the checkpoint and before a
step was made. Five of round 350's run A's lives and two of W's ended so. A hit ends that
rest now.

**A script that waits for a script global only (round 351).** After a passed wait the unit
stands while that script goes on, up to 600 s. What the script waits for may be a script
global, and only another script sets one. In a level without a way file the stand now ends
after 45 s of such a wait when another script waits for a volume, and that volume is
walked to: in the fifth level script 415 waits so past volume 9 (T stood there 320 s,
to its end), and script 410 for volume 11 (N was in it 84 s after volume 9 passed).

**A wait that never ends (round 352).** A script may look after something for ever: it
waits for a block whose last value is false, and what it does stands in the block before
that. The fifth level's script 198 does so for volume 100, a box 151 by 107 wide, which run N of
round 351 took for the level's next stage and stood in to its end. Such a wait passes
nothing, so it is not gone for; the report names it.

**A weapon with a charge (round 352).** The harness knew a weapon by its rounds, and a weapon
with a charge has none, so it never took one up: run N walked half of the fifth level with
nothing to fire among them. What is used of the charge stands in the weapon as a part of 1,
and its definition has no magazine. What is left counts as rounds now, 80 when whole, for
the weapon in hand and for one that lies about.
One of a kind the unit holds already is another matter. The game (`function_cd7b0`) gives
none beside it: it changes the lying one for the held one of its kind, only while that one is
in hand and only when more of its charge is used. A definition can also name another weapon's
that counts as its kind. So such a weapon is left now, unless the held one of its kind is the one
with least. Run C had held the button 18 times for two weapons taken up. Some weapons are never a
player's, however many rounds they have (`function_cd6a0`, a flag of the definition): they are
left too, and the report counts them. For each press at a fetched weapon it gives how far that was
and whether one of its kind was held.

**A weapon fetched from further off (round 351).** Each of the 12 lives that round
350's run A lost in the third level's last fight began with 144 rounds and an
empty second weapon, and weapons with 180 to 240 lie in that room and before the
way to it. With a planner (`--plan-ways`), 150 rounds or fewer in all, the shield
whole and no enemy within 9.0, the unit now goes for one within 14.0 that has 60
more than the held one with least, by a planned way no longer than 22.0 (from a
way that is run: within 6.0 and 9.0 long). What lies where, and with how many
rounds, is read from the running game, so no place is written down. Then the
way it broke off goes on from the place it was left at, back by the fetch's own.
One of a kind the unit carries gives its rounds as the unit walks over it, and
is not changed for. Each is gone for once in a life. One within 4.0 is gone for with
the shield low too (round 353): a unit with 43 rounds left had gone by a rifle with
60 beside its way, its shield at 0.52, and met the next enemies with those. And it needs
16 more than the held one with least, not 60: the next unit, with 26 and 18, went by the
same rifle. An enemy within 9.0 that the fight has not begun with keeps a unit
with a whole shield from the weapons further off only: five units stood with 18 and 48 rounds 0.4
from two rifles with 36 each, and leapt to the last fight without them, its crew 8 to 11 away below. The
two lie beside each other, so whoever takes the one has the other's rounds as well. One that the way
itself passes within 1.0 in its next 8 places is gone for from there: run R set off for those two from 3.4 away, by
a way that cut the corner between the gallery and the ledge, and fell.

**What lies free (round 353).** The answer took a weapon for one that lies about when
no object held it. The game lets a player take one that a machine or a crate holds as well
(object types 7 and 11, `function_150e30`, `src/unknown_1502e0.cpp`), and so does the answer now. An item a unit keeps but has not in its hand is held by no object
either: the game hides it, and marks it by the first of the item's own flags, and its
pick-up leaves such an item out. So the answer also counted every second weapon other units
carry, whose place moves with its keeper, walked after them, and pressed the action
button over them for nothing (four presses at one with 108 rounds, 0.26 over the unit's
centre, in run G). It reads the flag now and leaves those be. Round 352 left the question
open why the game refused 24 of the 29 weapons its run F fetched and 7 of run I's 11:
this rule can be the answer for many of them. The flag was not kept then, but the height was
for seven fetches of rounds 352 and 353: the three at a weapon on the floor (0.18 to 0.35
under the unit's centre) took it, the four at one higher up did not.

**A weapon that heats (round 353).** A weapon with a charge heats as it fires, and at its definition's
most the game shuts it until it has cooled (`src/weapons.cpp`). With the trigger held on, one gave
12 rounds in a second and then none for 3 to 8 s: 95 rounds in 35 s with an enemy in view
in run M, 69 in 41 s in O, 273 in 79 s in C, and an enemy whose shield 12 rounds had taken was gone again
before the next. The answer reads the heat with each push of the aim now: at 0.6 of the most, or shut,
the trigger is let go, and it is held again at 0.25.

**An enemy whose shield is down (round 348)** goes first, whatever is
nearer (but one within 1.1), when it is within 6.0; and it is finished
before the step back, for 6 s a fight, while the unit's body is over 0.6:
after a retreat's 40 s its shield would be whole again.

**A blow that takes nothing (round 348).** An enemy within 1.1 is struck,
with a burst after the blow in the same push. A blow that lands kills most:
3 of them took 2 enemies in two fights. But at the foot of the jump before
39 small enemies with no shield crowd round the unit, under its view, and
run N gave 14 such pushes in two lives there: each took a second or more,
the burst fired in one of them, and the unit was set back both times. Now
after one blow that left the enemy as it was the rest of the fight fires at
touching distance too, as long as the weapon in hand has rounds. There the
view has to be right as well: run R fired 50 rounds at such an enemy 0.7
away with the view 13 to 22 degrees over its middle and took nothing. The
height the view may be off is now what 0.12 makes at the enemy's distance
(8 degrees at the least), the side what 0.2 makes for one never seen with a
shield, and the view is brought nearer for up to 3 reads of a firing push,
not one. On a way that is run a fight begins only after two pushes in a row
that failed, the second with a jump, over those that stand in the way.

**A place out of sight (`cover V`, round 348).** A line `cover V X0 X1 Y0
Y1 [Z0 Z1]  X Y Z ...` names a box and the places by which a retreat from
inside it goes, in the start's frame, to the last of them, which the
enemies of V's room do not see. Without heights the box reaches 1.5 over
and under its first place. Such a retreat also begins with an enemy as near
as 2.0 (3.0 for one back along the track), and each of its places has as
many pushes as its distance takes and 2 more, but is left after 2 in a row
that brought it no nearer. Any retreat ends on its way once the shield is
whole and no enemy is within 6.5. In a stand the unit comes out
again by the same places. On a way that is run a retreat begins from inside
such a box only, and the unit fights and loads there as in a stand (the
rule's first form left it no fight, and run V's unit stood there and fired
at nobody until it was dead, 26 s later). The file has 5 such lines, for 21,
31 and the last fight, port/play's round 407's, found on the level's
collision mesh from the places the enemies had stood at. Its seven for 17
and 39 were tried and left out: the enemies of the room before see 17's
place, so runs V and X, which went there with the shield low, were shot at
there and died, while run R's unit ran on from 17 and came through 40 three
times.

**Which enemies the unit can see (round 348).** An enemy counted as one to
fight by its distance and height alone. Run D's unit fired some 80 bursts at
five enemies 3.9 to 5.8 away, past volume 16's wait, and took nothing: they
stood in the room before, a wall between, and it stood for that squad's end
until it was stopped. With `--plan-ways` the answer now asks `plan.py`, every
0.4 s, which of the 8 nearest enemies within 12 the straight line from the
view's point reaches with no surface of the level's mesh in it, at the
enemy's middle or 0.25 over it. One that is hidden is not fought, does not
hold a retreat, a loading or a way up, and in a stand for a squad's end is
walked to by a planned way at once and not by straight pushes first. An enemy
within 1.5 and no more than 0.6 higher or lower, one seen in the last second,
one not asked about yet and one whose answer is 5 s old count as seen (the
enemy of run R's 50 rounds, above, stood 1.0 under the landing the unit was
on); so does everything without the option.
Doors and machines are no part of the mesh, so an enemy behind a shut door
counts as seen. The report counts the questions and both answers.

**Higher and lower, when seen (round 349).** One limit of the fight was from
before such an answer could be asked for: no enemy more than 1.6 higher or
lower. In the fourth level's open ground and from the ramp of the third level's
room of 29 units were shot down from above and from below with "no enemy left
to fight" in their rows. An enemy that the planner said within the last second
is seen is now fought up to 5 higher or lower (and no steeper than 1.5 times
its distance). Without the planner's answer the limit stays as it was.
The other limit, 6.5 away, stays. Units are shot from 7 to 22 away there too, and
a burst of a weapon fired pull by pull took no less from 6 to 6.5 (0.29, 9
bursts) than from 2 to 4 (0.20, 40 bursts), so five runs (NN, P, Q, U, VV)
fired it up to 12 away while the unit was being hit. It was no use: their 10
fights from over 6.5 only spent 39 bursts, took 0.67 in all and nobody down,
and NN's unit was out of rounds before 51. The rule is taken out again.

**A retreat leaves its loops out (round 349).** A retreat goes back along the
unit's own track. A unit that had gone back and on again twice had a track that
led back, on and back once more, so its third retreat walked it at the enemies
it was going back from (run L, 943 to 951 s, its body from 0.56 to 0.09, and the
level was set back). From each place the retreat now goes on to the place before
the first time the unit was there (within 0.7, in the flat and in height).

**Pushed off the way (round 349).** A vehicle pushed run Q's unit 23 along the
ground within 5 s, up to some 10 a second, in the fourth level's open ground: it was
1.3 to 2.5 from the unit at every read of those seconds. Its next retreats
went over that stretch, its walks on led back to where it had been pushed to, and
from there it pushed straight at the way's next place, 24 away behind a wall, and
back at the one before it, over and over. Now the track begins anew where two
reads of the unit lie more than 6 apart; the places a retreat went back by are walked again only when it began
within 6 of the way's next place; and with a planner a unit more than 8 from
both the way's next place and the one before it joins the way where it is
within 4 of it, or gives it up for a way planned from where it stands.

**The retreat before a weapon on the floor (round 349).** Run O's fight ended
with its shield at 0.40 for the retreat's turn, but a weapon lay 2.9 away and the
walk to it came first: its unit stood by it under fire until it was dead. With
the shield that low and any rounds left, the retreat goes first now, except for
the 40 s after one that did not bring the shield back.

**A push's length in ticks (round 348).** The answers count a push or a
press in the game's reads of the gamepad, one a frame. With every frame
drawn a frame is 2 of the game's ticks or more; with one in eleven drawn it
is about one. The second level's control was then pressed for 4 ticks at a
time, too short for the game: two such runs pressed it 69 and 33 times and
never set the device, where a run with every frame drawn set it at its
first press. So while frames come faster than 2 ticks each, a push's reads
are given to the script reader as 2 ticks a read.

**A stand for the other script (round 346).** Two scripts wait for volume
16. The answer goes for the wait of one, and once it has passed stood for
that script alone. That one then asked for the structure the level had
just left, which no stand gives, so the stand ended; the other waited for
a squad's end. The unit stood there with no look round and no hunt, 11
minutes in one run. With no wait to go for, the answer now stands for a
script that waits for a count of the living, one seen at a passed volume's
wait first, and hunts its squad.

**Less waiting between pushes (round 345).** A cycle of the walk (a push
of 2 reads, its reading, the next) took 1.6 s in round 344's runs, about
1.3 s of it waiting. A push of the level answer is now judged 0.3 s
after its end, or two frames' time if that is longer (0.6 s before;
the device and the volume answers keep theirs). In a fight a turn, or a
move of the view up or down, of 30 degrees or less fires its burst in
the same push, once the stick is let go. The view was not read before
such a burst, so one that told on nobody is not counted against the
enemy or the weapon.

**Units that cannot die yet (round 345).** In volume 43's room script 346
marks its squads (script function 293) until the doors past volume 42 have
opened. Their bodies stay just above 0 and their shields fill again: 74 of
one run's 138 bursts went into them (batch A) and, after the doors too,
89 of another's 204 bursts and blows (batch B), whose last read has two of
them on the walkway 1.4 above the unit, a floor between. A unit with less
than 0.005 of its body left is not fought.

**Away from an enemy with a shield (round 345).** 11 of 36 set backs
(round 344's runs and round 345's first batch) came from a full body and
shield with no hit in the 25 s before. In 8 of them the last read has an
enemy within 1.1, most with a full shield: such a unit kills with one
stroke, on the easiest difficulty too. A unit once seen with 0.3 of its
shield or more therefore begins a fight from 7.0 away (4.0 for others).
Within 3.5 of it the unit walks away as it turns and fires, the move
stick turned as the view does, and it is struck only once the weapon in
hand is empty. One that 4 bursts left as it was (a wall between) begins
no more fights from that far. The report counts those pushes, and each
one's line ends "backing away".

**Grenades (round 346).** port/play's fights throw them, and its runs on
easy were not set back once up to volume 2 (its round 405). The fight now
does too: at an enemy the view is on, 2.8 to 7.5 away, that has 0.3 of its
shield or more or another enemy within 2.0 of it, when no unit at peace is
within 3.0 of it; three in a fight at most, 5 s apart. The report counts
them with each fight.

**Planned ways (`--plan-ways [FILE]`, round 346).** Where the way file
has no way near the unit, or its way has failed, the answer used to walk
straight at the volume's box and then to search by trying cells, which
never found this level's stairs. With this option it asks for a way first.
`plan.py`, a process beside the harness, reads the loaded structure's
collision mesh from the run's memory with port/online's `Mesh` and `Ways`
classes (lane 14's `menu_fight.py`, called by path; FILE names another
copy) and finds the cheapest way to a place inside the box: steps, drops
and jumps, keeping off edges and off the way file's avoided places. The
host lets only a process's parent open its memory, so the harness opens
it, for reading, and hands the open file down; nothing is written to it.

Only the part of the level round the unit and the goal is laid out on the
classes' grid, 10 beyond them, then 28 when that has no way; each surface
is cut to it first. (Laid out whole, as a multiplayer map is, the level
took 10 GB in one of the class's four processes and gave no answer in 150
s: one far surface covers millions of the 0.2 wide columns. Cut, a plan
takes 0.1 to 10.4 s and 80 to 93 MB on the real level at a load of 165.)

A planned way is walked as a kept one is; a leg the plan jumps is pushed
with a jump at once. When it fails, the place that held the unit costs
more and another is asked for, 4 in all; then come the straight walk and
the search. A way that cannot get all the way there is walked when it
ends 2.0 or more nearer than the unit stands. Where the way file has a way
to that volume the plan may end on any place of it instead, and the rest
of the file's places follow: the stair up to volume 17 has a flight the
plan finds no steps on, which the file's way has. In a stand for a squad's
end, an enemy the straight pushes do not reach is walked to by a planned
way, on any floor, 45 away at most and 70 long, twice for each (since round
349 also by a way that ends within 4.5 of it: an enemy on a loose thing, or in
the air, has no floor of the mesh under it, and then the way to the place
nearest to it is asked for). The mesh
is read anew when the structure changes. Doors and machines are no part
of it, so a way may lead through a shut door. The report gives each plan
(what for, places, length, seconds, whether it gets there); `report.json`
has its places.

**What stands on a leg that holds the unit (round 349).** Loose containers
stand on the fourth level's way that the level's mesh does not have. Each
place that held the unit only cost the planner a little, so it took six ways
and 150 s to come round one. Now, when pushes gain nothing, the vehicles,
scenery, controls and crates whose own radius covers that leg are read from
the object headers, told in a row and in the report (the object, its type,
radius and place), and given to the planner as places to keep clear of until
the level is set back.

**Goals, and a way file for each level (`goals`, round 349).** The level
answer goes for the volumes the level's scripts wait for, the nearest
first. In the level after the third that is no guide: some 20 volumes are
asked for at a time from its first tick on, and the nearest is a box over a
wall's top that no way leads to; round 348's runs pushed at the wall under
it to their end. A way file's `goals` lines name the volumes the story leads
through, in order: only their scripts' waits are gone for, by that order and
not by the distance, any one volume of `V/W` will do, and once one has
passed the unit goes on as soon as the next is asked for; while the next is
asked for but an `after` line says it is too early, no later one is gone for
either: the unit goes for the enemies there, by planned ways where no straight
push leads to them, and goes back when its shield is low, as in a stand for a
squad's end. (An enemy that two planned ways did not come to is asked for again
each 60 s, in any such stand: one of round 349's runs stood 340 s for the last
of a squad, the ways to it used up.) `sN` among them is
the level's structure N: come to by the row of the level's own table that
leads there. The order is read from the level's scripts: each stage has one
that begins with a wait for the player in its first volume and then ends the
stage before it. `--level-way` may be given more than once, a file for each
level (each with its `level` line, no two for the same one); the file whose
count of trigger volumes is the level's is taken up as the level begins,
with its own start frame, and the report's rows say so. The rows also tell
where each goal's box is, in the file's frame. A goal whose box holds the unit, that no
script asks for while one asks for a later goal, counts as done (round 353: a unit had come into
89 after an enemy before the scripts asked for it; that wait passed between two reads,
and the unit stood there with 85, the goal after it, asked for).

**Ways asked for before a unit walks them (round 349).** With `--plan-ways`
a file `plan-now` in the run's folder asks the planner of the going run for
ways: a line each, `FROM TO`, either end a volume's number or `X,Y,Z` in the
way file's frame, FROM also `here`. The answers are lines of `plan-now.txt`
there: whether the way is whole, its length, and its places in the frame a
way file wants. A run that only stands at a level's start so plans the
level's whole way, as far as the loaded structure reaches.

**Back from a shut door (`stay V`, round 349).** A unit at a shut door has
whatever comes out of it within a step. A `stay` line names a place of the
way to volume V: while a door across the way after it is shut the unit comes
no nearer than that place, pushes at nothing, keeps its view on the door, and
fights what comes within 6.5, but goes after none. Once no shut door is left
across the rest of the way it goes on, and after 300 s it does so in any case.

**A gate that opens for a look (`look V`, round 349).** The fourth level's
first gate is broken open by a script that waits until the player has it
within 30 degrees of the view. While an `after` line says it is too early for
volume V (there: until that script has set its global), a unit with no enemy
to go for looks round in steps; with a `look` line it turns to the line's
place and keeps its view there.

**A run from a kept save (`--save-at`, `--keep-saves`, `--saves-from`,
round 346).** A run from start-up needs 4,000 to 5,000 s to volume 2 on
this machine. port/play's round 405 found the way round that, and this is
the same for the Windows image. Before it goes for the wait of a volume
`--save-at` names, the answer saves and quits through the pause screen;
the game writes its newest checkpoint to the player's profile, and the
menus lead back to it. `--keep-saves NAME` copies the profile's two drives
to `build/winplay/saves/NAME-VOLUME` meanwhile. `--saves-from NAME-VOLUME`
begins a run from such a copy: `starts/resume.txt` presses the menus, and
the level answer begins as soon as the way file's level is there (or, since
round 348, once another level than the menus' own has been there 5 s: a
save of the level after it), its
places' frame from the file's `start` line. A file named `save-now` in a
going run's folder asks for a save at once (kept as NAME-asked). A quit
that does not leave the level in 120 s (a scene opens no pause) is tried
once more, then left. The step back to the checkpoint is no set back in
the report's counts. Such a run has seen no change of the structure of its
own, so a row of the table that leads back is left alone, as after a
change it made itself, unless the unit is by the own places of the way to
that row's volume already. A save asked for goes back to the game's
newest checkpoint, which may lie far behind: from volume 17 to 18 there is
none, and run R (round 348) lost its walk past 39 to a save before 18. After
the load the answer waits until the game time has run for 3 s: run Q's first
read of the unit was one of before it, 12 from where the unit stood, and the
way chosen from there was the wrong one. A save the Linux build's run made (port/play's
`--keep-saves`, the same main) loads in the Windows image too: copy its
two folders to `build/winplay/saves/NAME-VOLUME`. `--clean` deletes the
kept saves.

**A stand until a squad's end (round 344).** After the structure change
the level's scripts wait, between their volumes, until none of a squad is
left (script function 326, `function_2a5940` in src/unknown_29f5b0.cpp,
counts the living). Often the allied squads see to it; in one run of the
round's batch A they did not, and the answer stood 600 s. From 20 s of
such a stand on the unit now walks to the nearest enemy within 15 on its
floor, no further than 9 from where the stand began, until the fight
takes over at 3 to 4; a push that moved it less than 0.15 is followed by
a jump, then by a step to the side, and after 6 such pushes in a row that
enemy is let be for 40 s. Since round 345 so is one that 8 pushes in a
row brought the unit no 0.3 nearer to, whatever they moved it (182
pushes in 602 s at an enemy 7.5 away behind a wall in round 344's batch
F, each step to the side taken for a gain), and each time for twice as
long as before, 320 s at most. The report gives each such walk; `--no-fight`
leaves it out too.

**An enemy behind something (round 351).** In a stand for a squad's end the unit
goes to a hidden enemy by a planned way, and that way led right up to it. Six of the
eleven lives round 348 looked at ended in one stroke from full health, by an
enemy 0.4 to 0.9 away; run B's third in the third level's last fight ended so, a moment
after such a way was walked to its end. Now the way stops with an enemy on the unit's
floor (1.5 in height) within 4.5 that the planner says cannot be seen: the view is
turned to it and kept there for 6 s. If it comes out the fight begins at that distance;
if not, the way ends there. After two such waits for one enemy it is walked to as
before.

**After a set back (round 344).** The unit stands until its shield is
full, and 6 s more for each set back in a row to the same game time (45
at most), before it walks on, the fight going on meanwhile. A structure
change made before the save the level goes back to is kept in mind.

**The way back to a structure (round 344).** A row of the level's table
that leads back to a structure the answer's own change left is gone for
once every script seen at a volume's wait since that change has come to
its end or waits on the structure index itself (volume 2, back to 0,
after script 344's waves). Only scripts seen at such a wait since the
change count: until the round's end any script ever seen at one did, and
in one run of batch D a script of the level before, read as that level
ended, kept the row shut and the answer standing for its last 1,285 s.

**The campaign's difficulty (`--difficulty`, round 343).** `--difficulty
easy|normal|heroic|legendary` adds taps of the direction pad to the
run's copy of the script, 8 s before the press whose comment names the
difficulty screen, one a second: one up for easy, one down for heroic,
two for legendary (the screen opens on its second entry); normal adds
nothing. The taps go after the script's own lines, so every line keeps
its number for the report's notes. port/play's round 403 chose so too:
its five runs on easy all came through the next level's low room into
trigger volume 0.

**Record steps (round 339).** Besides `+OFFSET` and `->OFFSET`, a
watch's steps can follow a handle or an index held at the address (its
low 16 bits the record; -1 reads nothing) to the record it names, then
add OFFSET: `@OFFSET` an object's data (through the object headers,
`g_4e0300`), `#OFFSET` that object's header itself (its flags at +2, its
type at +3, its cluster at +4; include/object_dispatch.h), `%OFFSET` a
device group (`g_4e0328`'s records of 12 bytes: flags at +2, value at
+4, desired value at +8; src/devices.cpp) and `!OFFSET` a tag's data from
a tag index (`g_4e3b44`, 16 bytes a tag, the data's address at +8;
include/globals.h), such as an object's definition at its +0. So a
device named by the level's object-name table (`g_4de2d0`, 640 handles)
can be read whole while the run goes: `g_4de2d0->0x74c@0x140:f32` is
object name 467's float at +0x140, `g_4de2d0->0x74c@0x13c%4:f32` the
value of the device group whose index it holds at +0x13c,
`g_4de2d0->0x74c#2:u8` its header's flags and `g_4de2d0->0x74c@0!0xc8:f32`
a float of its definition.

**A revert (`--answer-revert`, round 339).** A player's death sets the
level back to its start, and the level asks its look tests again (round
338: the game time from tick 1,092 to 7). With `--answer-revert` (and
`--look-by counts`) the view answer also reads the game time
(`g_510c54`, its `game_time` at +8, include/globals.h) and the level's
trigger volume count. Once a look test has passed in a level, a read of
the game time 50 ticks or more below the highest since is a step back;
it is judged once the game time runs on again (a level's load holds
it): with the same volume count it is a revert in the tests' level, and
the harness lets the sticks go, answers the four look tests again from
the first, and begins the device, follow and volume answers again (their
rows kept, with a row that says so). A step back before any test passed
(a level's start, a scene's end), one with another volume count (another
level), and any once the volume answer has seen another level are no
revert. The report lists each revert (when, the game time, what the
answers were doing) or says none came; at most 8 are answered.

`--watch sound-work` reads `port_link_work_calls`, the count of the game's
sound work calls that lane 7's link (round 326) puts in its Windows
images. An image without it shows the name as missing.

The report says which delay and hold were used and why, when the title
screen's first frame came and the frame before its pause, how long after
it (or before it) the first press began and whether the title screen can
have taken it, and beside each press how many frames were drawn while it
was down, with the presses the game cannot have taken and the longest
wait for a frame among the presses. `--report-only` reads all of this
again from a finished run's frame notes.

**Frames** work as in port/play: `--frames`, `--at`, `--every`, `--png`
and `--exact-frame`, kept in `build/winplay/NAME/frames/` with each
frame's number, run second, size, pixels not black, distinct colours and
checksum in the report, and two counts against the kept frame before:
how many of its pixels differ at all, and how many colour values (three
a pixel) are far apart (16 levels or more always count, 8 or fewer
never). Both are 0 on a still screen. They say different things (round
330's runs in the level, whose first-person view is dark and close): a
blinking mark on a still picture changes 1,000 to 4,000 of either; a
picture that slides changes nearly all 307,200 pixels and only a few
thousand values by much; a view swung from one limit to the other
changes 600,000 or more of the 921,600 values by much. So the first
count says whether the picture moved and the second whether it is
another picture, and both want a run without the pad's steps beside
them. Frames come from the user's data: look at
them, describe them in words, and delete them (`--clean`).

**The file trace (`--trace-files`)** asks Wine for its `file` channel,
which writes a line for each file a program asks the system to open and
one for the answer (names, access and results; nothing a file holds). The
report lists the files in a console drive's folder by game path, map
files by letter. The channel's lines are taken out of the kept
`stderr.txt`. A traced run is slower (about half the frames in the same
time), so use `campaign-slow.txt`.

**The report** (`build/winplay/NAME/report.txt`, and the same in
`report.json`):

- the settings, the image's size and Wine's version;
- what the run reached: the newest frame the device wrote (it writes one
  a second at most) and its run second, and how long Wine and the
  start-up took before the game's main (`progress.tsv` has every frame
  number seen, with its second). The number comes from the device's
  frame file, so a run that asks for no frame counts none;
- where it stopped: at a crash, the start-up's own report read by the
  image's map: the exception, the function, offset and source file, the
  address read or written, and the callers on the faulting thread's stack
  (of the stack's words that point into the image, only those in a
  section of code that follow a call instruction in the image's own
  bytes); at the time limit, that;
  at a missing function (an image built with the link's stand-ins), the
  function and its caller;
- the names the link left with no definition in the image, when its list
  beside the image has any for the run's C library (round 341): the link
  makes the image all the same, with each reference to such a name left
  as address 0, so the first code that reads through one faults there.
  The report names them with the files that refer to them, and under a
  crash in one of those files (or with one among its callers) says so as
  the likely cause;
- each gamepad step with the run second it came and the comment of its
  script line;
- the title screen's time and the first press's (above); with `--xbe`,
  whether port/library's loader said it found no start-up values (it says
  nothing when it has them, and nothing when the image has no loader);
- what the port's layers said on the way (the graphics backend, the
  stand-ins);
- the kept frames; with `--trace-files` the files; the writable drives'
  file counts and bytes before they are deleted; whether the data folder
  is unchanged.

`--compare RUN OTHER` puts two runs' kept frames side by side (a run's
name under `build/winplay`, or a `report.json`, port/play's too): the
frames both kept under one number, the pictures both kept under any
number, and the screens both showed, put together by their count of
pixels not black (a screen's panels light the same pixels each time),
with whether a picture of the same checksum is in both. Counts and
checksums only. `--report-only` writes a finished run's report again from
its folder.

## Tests

`python3 port/winplay/test.py` (Python 3, standard library). It needs no
game data, no Windows image and no Wine, and clears every `HALO2_PORT_`
setting first. Stand-ins for port/link.py and for Wine, written into a
scratch folder, write what a build and a run write:

- the harness's copies of the Windows start-up's lines and exit statuses
  are what `port/runtime/windows/start.c` writes (an exit status as its
  number or as a name the file defines to it), and its crash and
  missing-function patterns and the options it passes are port/link.py's
  (each skipped when the file is not there);
- the dry run's commands and environment: no display, the harness's own
  prefix, the data only when asked, host paths spelled for `Z:`, no
  window or sound setting of the caller's passed on;
- the prefix rules: a folder inside the checkout (and inside a linked
  work tree's main checkout), Wine's default prefix, the home folder and
  a folder the harness did not mark are refused before anything runs,
  and the refused folder is not written to; a new, an empty and a marked
  folder are taken; the default is the setting's folder or one in the
  user's cache folder; `--delete-prefix` deletes a marked prefix, keeps
  a folder that is not the harness's, and keeps the prefix while a Wine
  server runs in it. (The stand-in Wine's prefix, a few empty entries,
  is made in the system's temporary folder and deleted with the check.)
- a whole run to the time limit: the image built once and used again (and
  built anew for other settings), the prefix made and marked, the frames
  kept with each one's counts of pixels changed and colour values far
  apart since the one before (the fourth byte of a pixel never counts), the
  gamepad's steps with their screens, the drives' counts, the scratch
  folders deleted, the data folder found unchanged, no map name and no
  local path in the report, `--clean`;
- `--script-delay`: every step later, line numbers and comments kept,
  port/play's script untouched;
- `--script-hold`: every press held that long or longer, a longer hold
  and every other step left as they were;
- the title screen's time read from a run's frame notes (a few slow
  frames before the pause are not the pause), the table of measured
  times (only runs with the same graphics backend and trace setting
  count, the newest 12), the delay `auto` makes of them, a run's presses
  and the frames drawn while each was down, and whether the title screen
  can have taken a first press (after its first frame, in its pause, at
  the frame before the pause, over within the pause, down too early);
- `--script-delay auto` against a stand-in whose title screen comes late:
  the run whose first press was over before it is stopped and started
  again with the delay its own title time gives, and so is the run whose
  press went down among the start's frames and was held across the
  title's first; a press that goes down in the pause and is still down
  at the title's first frame is not; a delay given as a number is run as
  it is, and the report says the press came before its screen and was
  not taken, and why; and a run started again with a followed script
  reads the new copy and still follows it (both runs' settings);
- `--xbe`: the player's executable reaches the run spelled for `Z:`,
  is found unchanged, and is not named in the report or the dry run, a
  line of the run that names it included; the loader's line when it
  found no start-up values (compared with port/library's own when that
  file is there);
- `--then`: the second script's steps after the first's in the run's
  copy (the first script's lines under their own numbers, times moved to
  the second script's start and by the delay, a time counted from the
  step before left as it is, comment lines once), `--then-repeat`'s
  rounds to the time limit, the default start a gap after the first
  script's last step, a second script with no first one, the report's
  first round listed and later rounds counted, the second script's
  presses left out of the menus' count, a script by name from
  `port/winplay/scripts`, the refusals (no such script, a line the
  runtime would not read, `--then-at` without `--then`); and every script
  in `port/winplay/scripts` reads clean, starts with its own header,
  names no map file and presses no button;
- `--xbe-beside`: the run's `d:` is a folder of exactly two links (the
  data's maps folder and the executable), the loader's setting is not
  passed, the folder is gone after the run and after `--clean`, what the
  links point at is untouched, and the executable is not named in the
  report, the dry run or a traced run's file table;
- `--watch`: its specs (the `camera` name for two, `sound-work` for
  one, `player` for one, a bad kind or form refused before anything
  runs), a unit's centre read from its handle through the object headers
  (none for no unit or an object not there), a global's address in the map by its
  C++ or C name and never a longer name's, an image's header read from
  its file, the second script's steps found in a run's script copy
  (numbered in each round; of steps at the same second only the last has
  a span), and the summary: a point's path inside a span, a direction's
  turn up, idle reads counted apart, a jump left out, `watch.tsv` read
  back; and a whole run whose stand-in Wine maps the image's file as a
  program would and writes the camera's values at the map's address as
  the second script's sticks play: the harness finds the process by the
  header, the forward step has a path and the view-up step a turn up, a
  global the map lacks is named, and `--report-only` gives the same, its
  spans to the read (passes 12 of 12 run at once on a busy machine);
- `--pad live`: port/runtime/test.py's table entry for the stand-in
  library read without running the file (another file's table, and one
  with no entry), the gamepad record's offsets and the button bits read
  from the stand-in's source (a record without its buttons refused), a
  script's steps in the runtime's order (a press as a down and an up),
  each step on the record as `gamepad_script.c` makes it, with the
  runtime's note, and a library's records found through its PE export
  table in memory (no image where there is none); skipped when
  port/runtime's files are not there;
- `--pad live --answer-view`: two whole runs whose stand-in Wine maps the
  image's file and a file laid out as the stand-in library is in memory,
  and plays a level with three look tests (the view down, up, down; held
  still a second after each), the second with the look stick inverted:
  the run gets the library and no script, the harness finds the library
  and plays the first script's press on the record (the stand-in sees
  its button and the gamepad plugged in), answers the three tests in
  order (in the inverted level after a push that moved the view the
  other way, and one at the far end that did not move it), tries the
  move stick and walks; the report has the steps with their notes and
  the answer's table, and `answer.tsv` its rows; `--answer-view` without
  `--pad follow` or `--pad live`, or with `--then`, is refused;
- `--pad follow`: port/runtime's source read for the setting (refused
  without it), a second script's round moved to its start on the
  script's clock with its heading (comments in the first round only, a
  `+TIME` line kept), the answer's steps added as lines made at once with
  their notes and their lines given back, the pad ready once the
  runtime's line says it reads the copy and a runtime that does not say
  it follows it named; and two whole runs against a stand-in Wine whose
  script reader follows the run's copy as port/runtime's does (the lines
  added since its last read, `+TIME` from that read): the first with the
  first script's press and the view answer, the same level as
  `--pad live`'s (the copy has the answer's lines, the report the
  steps with their notes and the reader's own count), the second with a
  repeated second script added a round at a time (the rounds about a
  second apart, as the script's length, with no drift over the run, the
  first at `--then-at`, each under its heading);
- the view answer's rule for a view already there, without a run: a
  camera held still and steep is not the first test met before a push
  has tilted the view, and is after;
- `--answer-device` against a stand-in level (`device_answer`): its
  player's sticks act once a read, its control has a bounding sphere and
  a front, and its action button sets the group as the game's two tests
  would. The answer stops the spiral near the flag, walks to the front,
  faces the control and sets the group in six cases: as it is, with the
  turn stick turning the other way, with the look inverted, with a slow
  walk begun facing away, with the flag 128 degrees off the front, and
  with no forward read; a hand-over distance of `--device-near` is
  kept. With no forward read and the flag off the front,
  it goes round the control until a stand point is in front. A control
  whose position group is not 1.0 gets no press: the player waits in
  front of it, then tries the next stand point, nearer. When the group
  is switched on later, or only nearer, the first press sets it. A read
  that fails at the end is not taken for usable. An object that is not a control is left to the spiral. Every
  push is in reads, each noted made. The watches are lane 3's chains;
- `--answer-follow` against a stand-in level with a guide (`follow_answer`):
  the device answer done, the player walks after the guide and stands
  near it, facing it, in six cases: the guide 4 away to the right,
  behind, with the turn stick turning the other way, walking off along
  two legs, with a slow walk, and with a block on the way (steps aside).
  A guide read at the origin is not followed; a larger `--follow-near`
  stops sooner; `--follow-press` presses every 10 s once near, never on
  the way; a fault of the answer's own ends only the follow; the guide's
  watches, the option's settings (another object's index among them)
  and its refusals (without `--answer-device`, a distance under 0.5,
  `--follow-press` without `--answer-follow`);
- `--answer-volume` against a stand-in level with a trigger volume
  (`volume_answer`): the box test on a box turned 45 degrees (its middle
  and a point along its forward inside, a point past its side and one
  above it not). With the device answer done, the player walks back along
  its own path into the box and stands there in seven cases: an L round
  a block (the straight way blocked) with the wait's global changing 40 s
  later; the turn stick turning the other way; a slow walk; a loop in the
  path (left out); `--volume-global -1` (at once); the global never
  changing (the walk at `--volume-wait`); and no path read (straight to
  the box). Also: no push before the global changes; the floor under the
  box lifting the player 4.0 (it stands, no push after); the floor
  carrying the player 20.0 out along it (it stands, no push after), and
  a push of its own taking the player out (it walks back); `--volume-next`
  after the lift into the nearest box on the new floor (a nearer box on
  the old floor and one on an object left out), and no such box (it
  stands); a box on an object and a volume the level does not have left
  alone; a fault of the answer's own ends only it; the watches, the
  settings and the refusals (without `--answer-device`, with
  `--answer-follow`, a global under -1, a negative wait, `--volume-next`
  without `--answer-volume`);
- `--scripts` (`script_reader`, skipped when port/link.py lacks its
  Windows run's reader): a made-up image map and process memory laid
  out as the script runtime's headers and link.py's reader say; the
  globals moved to where the image is; a waiting thread's script, sleep
  and innermost call read by its evaluator's name and index with its
  arguments; the reads paced; a thread's change and its span;
  `scripts-live.tsv`'s rows (an earlier attempt's dropped), `scripts.tsv`,
  `samples.tsv` and both scripts' bodies written; the report's lines,
  with a step back of the game time; a map without the globals named; the reader's own faults counted and its
  reading stopped; the option's refusals;
- `--answer-level` against a stand-in level (`level_answer`): an
  opening scene (the camera 30 from the player) and a script that waits
  on two volumes in turn (function 34 on each volume's index, inside
  another call), each passed 2 s after the unit is inside, beside another
  script's sleeping thread and a far wait of a third script. No push
  comes before the player's view; the nearest waited box is taken first;
  the player walks into each box and the waits pass in turn, the nearest
  reach to each box's middle kept (and given for one never entered); a box on an
  object and a volume the level lacks are left alone; no wait, no push; a
  fault of the answer's own ends it, not the run; the watch `player` and
  the settings; the refusals (without `--answer-volume` or `--scripts`,
  without `--answer-view`, a bad `--level-tests`);
- the level answer's stand (`level_stand`): a wait that passes while its
  thread goes on to a wait on a stand-in machine, which moves only while
  the player stays near where the wait passed. The player stands, the
  machine's wait passes, and the walk goes on to the thread's next volume
  before another script's nearer one; a thread that ends at once makes
  no stand; one that waits for a script global only, set by the other script in
  its volume, is stood for 45 s and then that volume walked to (round 351);
  with the stand's limit at 0 the player walks off and the
  machine's wait never passes; a machine that moves only while the view
  points back the way the player came: the stand looks round (two turns
  or more) and the wait passes; a thread that goes on to a wait on the
  level's structure index is not stood for, and the other script's
  volume is answered next;
- the level answer's search (`level_search`): the grid by itself (the
  cells to get to in a turned box's footprint, a way planned round steps
  found shut, a cell solid after three sides and open again once stood
  in, the forgetting, a footprint cell that is not inside, a box out of
  reach, a box smaller than a cell); then a stand-in level with walls
  (segments a move cannot cross; a move across one slides along it): a
  closed room whose only way to the waited box is over the lid of a
  pocket behind the player. The straight walk stops at the wall, the
  search finds the way (back, round and in), the wait passes and the
  report says so, with no turn once the search began; with
  `--level-cell 0` the steps aside never get there; a box walled in all
  round is left alone after the search's time and the next script's
  wait is answered; a step's judging (a slide, a free walk through a
  third cell, not there in 4 pushes, no gain); the option's settings and
  its refusal;
- the search over floors (`level_floors`): a stand-in level with a deck
  2.4 up, a ramp up to it off to one side, and the waited box on the
  deck. The straight walk ends under the box (not inside); the search
  tries the cells round about, comes on the ramp, climbs it and walks
  along the deck into the box; the report gives the floors and heights;
- the finer search (`level_stair`): a stand-in level with ground at
  several heights (a move goes to the highest ground no more than 0.35
  above the player, and falls any distance), in the shape round 340's
  records give: an upper floor 2.0 up with the waited box on its edge, a
  stair of two flights 1.1 wide beside it with a landing between, a
  second lower flight from the far side, and a platform 0.5 high between
  the player and the box. From three places of the search's first cell,
  with wide cells of 1.0, 1.5 and 2.0, the finer search finds the
  stair's foot, climbs both flights and the wait passes; the report says
  so. Round 340's search alone (`--level-fine 0`) does not pass the same
  level. Then the finer grid's rules by themselves: its cells near the
  box only, a cell given up only once every side stood in has failed
  (and open again when another side is stood in), and what a straight
  step and a step across a corner cost after a failure;
- a kept way (`level_way`, round 342): a way file read (each kind of
  line, a way over several lines, a line that is none refused with its
  number) and the frame's two conversions. The stand-in stair walked by
  a way's places in less time than the search takes; with a `start`
  line and the run's own settled read; with the frame turned; a way
  whose places lie over each other on two floors, joined by height; a
  way through a wall left after its steps back, the search going on to
  the box; a way no place of which is near not joined, and joined
  through another of the file's ways that leads to its first place; a
  way with a low sill across it that only a jump passes, and a way shut
  by a door that opens after the search gave up (gone for again: round
  344); a
  way whose second place hangs over a drop (the unit lands under it and
  the walk goes on at the place ahead whose height fits); a
  stand place walked to once its volume's wait has passed (a machine
  that moves only while the unit stands there: passed with the line,
  not without; a place out of reach not walked to); a
  file for another level not used; a hold that keeps the walk until the
  level's script globals read as asked, one with another script's wait
  nearer the unit all the while (nothing gone for until the hold ends,
  then the held wait first), and one ended at its most; avoided places
  no cells of the search and on no plan; the kept file of the folder
  (29 ways since round 347, 16 of them run, two places jumped to, 5
  `cover` lines since round 348, 19
  `onward` lines, one hold on globals 21 and 19, one stand place, one avoided place, no leg longer than 3.5, the way to volume 0
  led to by the ways to 10, 9, 8, 7, 13 and 12, the way to volume 42 by
  those to 43, 2, 46, 16, 45 and 0, the way to volume 31 by those to 21, 29, 4, 35,
  34, 32, 20, 19, 24, 18, 39, 40, 41, 17 and 42); a place of a `jump` line
  pushed at by crouched jumps alone, over a sill, and no such push at the
  places before and after it (round 347). And
  the stand-in level rebuilt from round 341's reads, in the start's
  frame: the stair shut toward the platform, its foot reached only
  through the door, the room beyond and a strip under the landing. Its
  way is walked and the wait passes; the search alone does not pass it
  (the note says how far it came), as in the real level; a finer search
  that gave up goes on from another side only when that is switched on
  (off by default: it did not pass this level either);
- a wait with a way first (`level_way_first`, round 343): a stand-in
  level whose script waits for a volume the way file has a way to while
  another script's wait, nearer, has none: the way's wait goes first and
  passes, and the answer says so once; without the rule the nearer wait
  goes first, and so it does when only a way linked before the wait's
  own way is near the unit (round 343's batch A); of two waits with ways,
  the one whose way leads to the other's first, though farther (round 345);
  and a wait gone for with no way near it is left once another with a way
  near it shows (round 347: without it the unit walks on to the first);
- the player's unit and what kills it (`level_vitality`, round 343): a
  stand-in level with a unit of another team beside the middle of the
  way between two volumes, whose shield and then body fall while the
  player stands within its reach, and one of the player's team beside
  it, read through stand-in object headers at the offsets the harness
  reads: without the retreat the unit dies, the death is kept with the
  newest read of its lowest body (the unit of another team within reach,
  its place in the start frame, the counts within 5, 10 and 20) and the
  hits before it; with the retreat the unit goes back along its track,
  stands until its shield is full, walks on, is not killed, and both
  waits pass; the report's lines for both; along a kept way (round 344)
  the walk goes forward again by the places the retreat went back by, on
  a way with a jump too (round 347: the jump's list grew out of step
  there and the answer stopped); and out of a stand, where the unit dies
  without the step back (round 347);
- who struck the unit (`level_struck`, round 351): the last four that hurt it, by
  the game's own record in the unit, read once more after its death and told with
  it; an empty record told as none;
- the fight (`level_fight`, round 344): the same level with a unit that
  can be shot: turned at, fired at in bursts until it is gone, no death
  where the answer that only walks has three; a unit of another team at
  peace with the player's by the table is not fought; one behind a wall
  is let be and the walk goes on; nothing is fired past a unit at peace
  in the line; and no fight before the first wait is gone for; and a burst
  as long in seconds at a slow frame as at a fast one (round 346);
- a turn with the stick right over (`level_spin`, round 350): a stand-in whose
  turn quickens from its sixth read on, an enemy behind the unit fired at after
  two turns; the long way round told from the short; run C's turns by the rule
  before (never in view) and by this one;
- no rest in fire (`level_rest_in_fire`, round 351): a checkpoint in an enemy's
  reach is left with the first hit and no life is lost there, five by the rule
  before; a retreat whose shield does not rise goes on, and the unit is there at
  145 s, not 178;
- the view by the game's look rule (`level_look_rule`, round 351): a stand-in
  that turns the view by the rule, with settings of its own: the rule worked
  backward gives the turn asked for on each axis; an enemy that walks to and fro
  is kept in view while the unit backs away, 99% of the fire tells (3% by the
  pushes), and it is gone; settings that cannot be read leave the old aim; with a
  camera 0.7 s old the enemy is gone as soon by the control record, and never by the
  camera;
- the walk by the look's record (`level_look_walk`, round 352): with a picture each 0.8 s and
  the view turned by 90 degrees between two of them both volumes are passed in 44 s, 54 s by
  the camera or with no such record; with nobody near several places go into one push;
- a wait that never ends (`level_endless`, round 352): eleven conditions told apart; a
  volume beside the start that a script looks after for ever is not gone for;
- back to the checkpoint (`level_go_back`, round 352): a unit that fell 9.0 off its way is
  back at the checkpoint and passes the volume; one in a hole 1.7 deep is found by the
  clock; three times at most for a way it falls off each time; never when it is told not to;
  a drop with a wait passed after it is forgotten;
- the lift of the view by the fire (`level_climb`, round 349): a weapon that
  lifts it 1.2 degrees each read its trigger is held, a look stick whose turn
  grows with the square of its way: more than 0.7 of the fire tells and the
  enemy is gone; by the rules before under half of it does; a push that fires
  teaches no rate, one that does not still does, and a big turn's rate is learnt
  apart from the usual one's;
- a stand until a squad's end (`level_hunt`, round 344): the script waits
  after the first volume until none of a squad lives, the squad 8.5
  away: the unit walks to it after 20 s, the fight ends it, and the next
  volume is walked to; with the fight off it stands to the end; an enemy
  beyond the leash is let be; one that keeps its distance whatever the
  unit does is let be after 8 pushes, though each of them moved the unit
  (round 345); and with two scripts at the first volume, the squad the
  second one waits for is hunted while the first asks for nothing a stand
  gives (round 346); and a wait for the squad's strength is hunted for as
  well, and a squad's end goes before a wait 60 away with no way to it
  (round 347);
- the weapons (`level_arms`, round 345): the fight's level with two
  weapons and their rounds, read through the stand-in object headers:
  the one in hand empty after 3 rounds and changed for the other; both
  empty, the unit walks up to the enemy and strikes it; one that a blow
  takes nothing from is struck once and then fired at (round 348); no enemy near, a
  weapon that lies 4.9 away gone to and taken; one that no hold takes let
  be after 2, and the walk goes on; one in another unit's keeping neither gone to nor pressed
  over, one a machine or a crate holds counted as lying free, and the trigger let go and held again by the
  weapon's heat (round 353);
- a weapon with a charge (`level_charge`, round 352): one with three quarters left counts
  as 60 rounds and is taken; one with a magazine and no round, one used up, and one of a
  kind held already (its own, or one its definition names) are not, nor one no player may take;
- a search that ends on the file's way (`level_search_to_way`, round 352): 313 s of search, then
  two places of the way and in the box; a way that leads into a wall is joined twice, no more; a
  goal taken out of the file during a search is given up within 3 s;
- a leap (`level_leap_run`, round 352): a gap of 0.9 that only a plain jump with a run before it
  crosses is crossed at the first try; with a `jump` line in its place the unit falls in each time;
  a landing short of its place is walked on from, not leapt again; a slow fall past the landing's height is no
  landing, and is taken for one with the rule left out; the line is read with its distance and without;
- a box carried by an object (`level_carried`, round 352): its place, turned and scaled
  as the object's node is, comes out as reckoned by hand; it is not gone for while the
  object moves, is gone for from 41 s, left when the object goes on at 55 s, and passed at 85 s once it
  stands again; one whose object is not in the level is left alone;
- the surfaces of an object that moves (`plan_carried`, round 353): a wall of it lies between two places while it stands there and
  not once it has gone on, nor for a question that does not name it; its floor is laid out where it stands and again
  once it has moved; an object with no collision model has none;
- the check of a way file (`way_file_check`, round 353), with no level read: the legs a planner finds no way for or one much longer,
  the weapons near a way with the leg that passes nearest, the places at or past a floor's edge, and a file's own frame turned
  to the world's;
- the fight on board (`level_on_board`, round 353): a stand-in object turned round, with one enemy below. The unit goes to the
  post and not down; an enemy no line reaches is not fired at; a shot down the slope brings it up and it is beaten; then down until
  the wait has passed, up again, and on with the walk. Hurt, it goes to the roof until it is whole; without the lines
  it goes straight down; a weapon that bursts is changed for the other; a place under an edge close by is
  stepped down to by a long push with no jump, one on the unit's own floor by a short one; a weapon gone for there comes
  before the walk back to the post, unless the unit is hit; hurt with one of the crew beside the way to the roof it goes
  behind the wall; the way to the roof is joined at a place the unit can come up to;
- a switch (`level_use`, round 353): a stand-in lift whose switch the unit steps up to, looks at from a view turned up, and holds the button
  at; it is carried down and the wait passes. Without the `use` line it is not down in 120 s; of two switches the first does
  nothing and the second is used after four presses; one out of reach is left alone;
- a stand in which nobody is found, and a shut door with a group at it (`level_nobody`, round 353): the search three times as
  far after 60 s, the checkpoint after 150 s, three times at most; a fight, a hit or a way to an enemy begins the count
  again; a script that waits for anything else has none; the clock stands still at the door while the group is there, for
  900 s, and not at a door with nobody at it; a way of 150 places with no wait on it is walked to its end in 600 s, one of them round
  a thing in its way, and the clock goes off 240 s after that (before the change at 476 s, on the way);
- the addresses (`address_room`, round 353): this process's own list read, a row a minute, the lowest in the report, no row
  for a process that is gone;
- vehicles near the way (`level_vehicles`, round 353): each once, as first read, with who sits in it, a wreck and a closed one
  told apart, and none that is further off;
- a weapon fetched (`level_fetch`, round 351): one 9.2 away with 180 rounds gone
  for by a planned way with 100 left, and taken; from a way file's way too,
  which is then walked to its end; one of the unit's own kind emptied by walking
  over it and not changed for; none with rounds enough, for one with few, or
  with no way to it; no push at a nearer weapon while the way to one is walked, and
  8 pushes at one that is never come to, however often it is gone for (round 352);
  with the shield low one 3.8 away, and none 4.5 away, and one 3.0 away with 16 more
  than the least but none with 15, and none that the way passes close by further on (round 353);
- away from an enemy with a shield (`level_backing`, round 345): an enemy
  with a full shield that walks at the unit and kills it with one stroke
  at 0.6: the unit backs away, fires and lives, the enemy never nearer
  than 2; with round 344's distances the same enemy kills it 6 times; one
  behind a wall is fired at once and then walked to;
- a wait it is too early for (`level_after`, round 345): the nearer of two
  volumes asked for has an `after` line: the other is walked to first,
  this one once its global is set, or once the line's most seconds are
  over; without the line it goes first; a set back begins the line anew;
  a row of the structure table whose way leads by it is not gone for in
  its place (round 346); a `look` line keeps the view on its place
  meanwhile (round 349); and the line holds nothing back once the line's own
  volume has passed, or once a run from a save stands past it (round 347), nor
  after a set back to a checkpoint behind that volume (round 349);
- a way file that changes during a run (`level_reread`, round 345): a way
  added once the first wait has passed is read and walked for the next; a
  file spoilt meanwhile is not used, and the report says so;
- the way on during a stand (`level_onward`, round 345): a script that
  goes on only once the unit is at the end of the way to another volume:
  the way is walked 40 s into the stand and the next wait passes; without
  the line the unit stands to the end; with 0 seconds (round 346) the way
  is begun in the box, before the wait is seen gone, and walked to its end
  though the script ends there; a wait not passed by then is gone for
  again; past the end of such a chain the stand ends once another script
  waits for a volume whose way is near, and the first way is not walked
  again from there (round 347); and with the box on a floor that is 2.0
  down as the unit comes onto it and up 15 s later, with a wall at its end
  until then, the way on is joined there and walked off it (without the
  flat join, or with the heights still compared, the unit stays on it); begun too when the wait
  passes with the unit never seen in the box and the script ends with it (round 353);
- a way that is run (`level_run`, round 345): the fight's level with an
  enemy nothing reaches beside the way: several places in one push, no
  fight and no retreat on it, every place reached; the same way walked
  is not at its end in 300 s; and with a place out of sight beside it
  (round 348) the unit goes there with its shield low, fights from there
  and runs on once the shield is whole;
- a dash (`level_dash`, round 350): the stick kept over from push to push,
  every place reached and in less time than by the same way only run, the
  stick let go at its end; the way file's line read; and a rest on it: hit on
  the way there, the unit stands at the place until its shield is whole, and goes
  on at once when it is struck there (round 351);
- a vehicle that comes (`level_aside`, round 350): 13 passes at the unit from
  26 away, stepped aside from (struck once, 11 times without the rule); a slow
  one, one that passes wide and one on another floor let go by; on a run way with
  one near, short pushes with the stick kept over; and on a dash way (round 351)
  the unit's own speed counted: one that follows no faster than it runs never comes,
  one 1.4 to the side goes by, and both volumes are passed sooner than on the run way;
- a unit with no round left (`level_no_round`, round 350) goes on past an
  enemy with no blow, several places a push (without the rule it strikes at
  it and does not get there); a rider far off is not fired at, a unit on foot
  there is;
- grenades (`level_throw`, round 346): thrown at an enemy with a shield in
  reach, not at a lone one without, none beside a unit at peace; the fight
  is over sooner by them;
- planned ways (`level_plan`, round 346): `plan.py` against a small
  stand-in for port/online's classes (round a wall into a box, to a place,
  round a place that held the unit, no floor there, no level loaded); then
  a level with a wall and a planner behind the answer: the way asked for
  before any straight walk, asked for again with what held the unit, one
  question only where there is none, a way to an enemy a stand waits for
  beyond the straight pushes' leash, only the part of a level round the
  unit and the goal laid out, and a plan that ends on a kept way followed
  by the rest of it; and what `plan.py` says can be seen through a floor,
  over it, through its gap and from an eye far from the last one; and the
  ways a `plan-now` file asks for, answered in the way file's frame, and the
  way to a place with no floor, ended at the nearest place that has one, and
  a crate on the leg that held the unit told and kept clear of, one elsewhere
  not (round 349); a way that comes after pushes that gained nothing walked at
  once, with no search and no straight push before it (round 352);
- an enemy behind something (`level_ambush`, round 351): the planned way to it stops
  4.3 off, it comes out and is fought from there; one that stays hidden is waited for
  twice, 6 s each, and only then walked up to;
- back to a held way (`level_detour`, round 351): a thing on the way's second
  leg: the way asked for leads to the file's fourth place, 3.0 on and clear of it,
  and the file's places are walked from there, through a gap in a wall that a
  straight walk misses; held again, a second detour; no way there, one to a place
  further on; none at all, the volume itself, as without the rule, where the
  wait never passes; and each row of pushes that gained nothing names the thing;
- the story's order (`level_goals`, round 349): without `goals` the nearest
  of three waits is gone for, and it never passes; with them only the goals'
  own, in their order, any one of a group, a structure among them by its row;
  the file whose level it is taken up as the level begins, with its frame;
  no stand, and no later goal, while the next one is too early; a line that is no goals line and two files for one level refused;
  a goal no script asks for passed over for a later one where its box holds the unit, and
  waited for where it does not (round 353);
- enemies hunted while a wait is too early (`level_early_hunt`, round 349): one
  out of the straight pushes' reach is gone for by a planned way, walked to
  its end, and again each 60 s;
- back from a shut door (`level_stay`, round 349): the unit no nearer than the
  line's place until the door opens, with no push at it, then on to the
  volume; without the line it stands at the door; one that never opens keeps
  it back for the line's most seconds only;
- an enemy behind a wall (`level_sight`, round 348): not fired at while the
  planner says it is hidden, walked to by a planned way in a squad's stand,
  fought once it is seen, and the wait passes; with no such planner it is
  fired at from the start; one three higher fought when it is seen and only
  then (round 349);
- the game's own save (`level_saves`, round 346): saved before a volume's
  wait, the profile copied, gone on from with no set back counted; a quit
  that does nothing tried twice, then left; a save asked for by a file; a
  run begun from one, and (round 348) one of another level than the way
  file's, begun once that level has been there 5 s, where the menus alone
  begin nothing;
- a wait the save has passed (`level_saved_wait`, round 347): a run begun
  in the box of a volume no script waits for any more, while one waits for
  a count of the living: the volume counts as passed, the way of its
  `onward` line is walked to the door the squad is behind, the squad is
  fought there and the next volume passes; without the rule the unit
  stands to the end;
- the level's last fight (`level_last_fight`, round 348): a weapon with
  nothing loaded taken in hand and loaded between fights, one that no tap
  loads left after its tries, and on a way that is run loaded only when
  neither weapon has a round (round 349); a small magazine fired pull by pull and no
  trigger held once the fight is over; a retreat by a `cover` line's places
  to the last, and out again by them, with no death where the unit dies
  without the line; an enemy whose shield is down finished before the step
  back, for 6 s and not with the unit's body low; no grenade with none held;
  one 10 away that hits the unit not fired at, seen or not; a retreat without
  the loops of the track;
  the retreat before a weapon on the floor; a unit pushed off its way not walked
  back to where it was left, and its way given up when it is far (round 349);
  a unit with its shield low and no place to go back to fights on, and stands still with
  that rule left out (round 352); a run that is to begin with the shield low goes back first, once, and one that has
  begun does not (round 353);
- a push's length (`steps_in_ticks`, round 348): reads given as 2 ticks each
  while frames come faster than that, and left as they are else;
- the run-up of a jump on a way (`level_leap`, round 347): a landing only
  a crouched jump begun within 0.2 of one place reaches: up from there at
  the first try; from a place 0.45 off every jump fails, each begun again
  at the run-up, and after 8 the way is left;
- a loose thing on a place of the way (`level_thing`, round 348): the unit
  0.88 over the place is at it and goes on with no failed push; by the
  rule before, the way is given up there;
- a shut door across a way (`level_door_wait`, round 347): one that opens
  only for a unit that stays beside it: waited for with no failed push
  and no longer push across it, and the way walked on; without the rule
  pushes fail and a step back follows; one that never opens is waited for
  25 s, then the way goes on as before; one that opens later for a cause of
  its own: the way left there is gone for again, and a stand for another
  script ends for it;
- the doors (`level_doors`, round 347): machines read through stand-in
  object headers: the doors among them, their flags in words, which side
  of each the unit stands on, who else is within the radius, rows only
  while the unit is near, the report's lines, and the doors read in a run
  that watches no table of its own;
- a wait to be out of a volume (`level_out`, round 344): which volumes
  of an expression are asked to be empty; a stand-in level whose group
  leaves the box only while the player stands beside its door: the way
  is walked to its end and the wait passes, the player never in the box;
  a wait that passes while the way is walked (walked on to its end, where
  the next machine moves); no way (it stands 2.0 off); a player who
  begins in the box (walks out). And a structure row back, left alone
  while a new script waits for its volume and taken once that script
  waits on the index; and a fall off a way's side, joined again behind,
  with a place further ahead, beyond a wall, not taken (round 347);
- where the level changes its structure (`level_structure`): a stand-in
  level with a structure index and a table of four structure changes.
  The script's volume wait passes, then it waits for the index at 2 or
  more: the answer takes the row from 0 to 1 (not the nearer row that
  leads away, nor a row of another structure), sees the index change,
  takes the row from 1 to 2, and the wait ends; the report gives the
  table and both changes. A row whose volume changes nothing is left
  alone after 30 s and the other row of that structure taken; a script
  that waits on the index from the level's start does not keep the
  answer from the volume waits; with no table nothing is gone for.
  Round 343: once the index is 2 the script's thread stays in the list,
  finished, and another script waits for the index to be 0 again: no
  stand for the finished thread, and the row back is not gone for;
- a level set back (`level_set_back`): a stand-in level whose game time
  falls back once, the player put back at the start and the script
  waiting again from its first volume: the passed wait is forgotten and
  both volumes are answered again; a game time that only runs on sets
  nothing back; a set back whose reads of the unit come 8 s late (found
  inside the box by an old read, then at the start: moved by the set
  back, not carried, and the walk goes on); a walk across a set back not
  learnt from, nor is the jump of the set back when it is the first walk after
  it (round 349), and the free walk's size learnt again after one, a size seen
  once in the last 12 walks being none; the
  stands after set backs in a row to one save, longer each time up to
  their most, and a structure change made before the save kept (round
  344);
- another level (`level_next`, round 348): the game time falls and the
  count of trigger volumes is another's: told as another level, no set
  back and no death, what was kept of the level before forgotten and the
  new level's wait answered; the same when the new count is read before
  the time's fall; the same count is a set back as before;
- the campaign's difficulty (`difficulty_taps`, round 343): the run's
  copy of the campaign script keeps every line under its number, with
  easy's tap of the direction pad after them, 8 s before the difficulty
  screen's press (moved by the script's delay); heroic's and legendary's
  taps; a script with no such screen refused before Wine runs; normal
  adds nothing, and the settings name the difficulty;
- the threads' places at each script read (`script_places`, round 343):
  link.py's request file in the run's folder named to the program as
  Wine sees it, a read making the request, the start-up's answer taken
  at the next poll before the next read (two threads' rows), a request
  still out at the end dropped with its file, the report's line; no
  request without the option;
- the program's threads (`program_threads`, round 343): the run given
  the setting, the stand-in start-up's thread lines counted apart from
  the layers' other lines (two began, one ended, the main thread, 8 MB
  stacks), none without the option, and the lines' pieces are what
  port/runtime/windows/start.c writes;
- a link that fails for names an image lacks (`left_out_images`, round
  343 too): the harness stops before Wine runs with the link's line, the
  flag for that kind (`--allow-missing`) and the names the image lacks,
  and passes the flag on when asked;
- the host's record of a fault (`fault_record`): four made-up records
  (a fault in a host library's code with the stack run out, one in the
  image's code reading a mapped data file, an image copied to another
  base, a signal a process sent) read as counts and places, the data
  file and the folders never named; a file that is no record; a record
  with some of the process's memory in it deleted unread; a real small
  process of the host's ended by a signal in the run's folder (its
  record read and deleted, none of its memory in it) and one working
  outside the run's folder (no record let on); the stop's lines with a
  record, without one, and for an exit of the program's own; the option
  in the settings. Round 342: the made-up records carry thread ids and
  named registers; the faulting thread's number, its segment registers
  beside the other threads', a `gs` of none where the others hold one,
  the general registers by where each points, and a made-up host
  library whose function the faulting instruction and a register are
  placed in by its own table of names (a library in the user's data
  folder is not opened); the host's name of the faulting thread and the
  signals it blocks, read while the process ran (a thread that blocks
  the signal Wine stops its own threads with is a host library's own:
  with the segment registers gone and signal 11 the stop says the
  record is of a second fault; a thread that leaves it open is Wine's);
  and a real process's thread named that way;
- `--answer-revert` against the stand-in look level with a game time
  and a volume count (`revert_answer`): a step back of the game time
  before any test (a level's start) is no revert; one after the four
  tests, in the walk, with the same count is one: the sticks let go, the
  four tests answered again and the walk begun again (eight passes); one
  whose game time is held a while (a load) is judged once it runs on;
  one with another count (another level) is none, and none is looked
  for after it; without a step back the answers are as before. The
  device and volume answers' restart (as made, their rows, watcher and
  view keeper kept); the watches and the settings; the refusals (without
  `--answer-view`, with `--look-by camera`);
- the record steps (`watch_pieces`): an object's data and header, a
  device group's record and a tag's data read from a made-up memory
  through a name table's handle; a handle of -1, an object whose header
  holds nothing and a map without the tag table read nothing; an unknown
  step or one with no offset refused;
- the runtime's step notes in each form the harness reads
  (`pad_step_forms`): timed in seconds, in reads, and the two forms of a
  step timed in the level's ticks (lane 12's relay, round 336);
- `--look-by counts` against a stand-in level with four look tests
  (`look_counts`): globals 17 and 18 as the level keeps them (other bits
  above the count), a push held against the waiting test counted as
  inverted. The answer passes the four the normal way and walks in eight
  cases: as it is; a fast view with the next test 1 read after a pass; a
  slow view; the view already up as the tests begin; the tests 60 s
  late (the view held up for the count); a second view on every third
  camera read (dropped); a wall ahead (a turn between two tries); an
  inverted stick (the four fit the inverted look, and the level sets it);
  a scene's camera tilting on its own while the taps come (the stick's
  way is not turned over); and, with `--skip-scenes`, a 250 s scene that
  an A press ends from 20 s on (ended by 26 s, the presses stopping once
  a tap moves the view).
  No tap is longer than 3 reads. Also the count's low 16 bits, a count
  set back and counted again, the keeper's cut rule, the watches added
  with `--pad follow`, the refusal with `--pad live`, and `--skip-scenes`
  refused without the counted form;
- a crash read by the image's map (function, offset, source file, the
  access; of the stack's words only those in the image's code that follow
  a call), the report written again, a crash before the game's main, a
  missing function;
- names the link left with no definition (`names_missing`): the link's
  list beside the stand-in image, read for the run's C library only; the
  report says how many names and which files refer to them; a crash in
  such a file, or with such a file among the callers on its stack, is
  tied to them; a crash elsewhere and a run that ends at its time limit
  are not; an image with no list says nothing;
- both C libraries in one go and their comparison;
- a program that outlives its limit stopped by the harness, and the
  harness stopped from outside: the program and the scratch folders gone;
- the file trace's reader (drive links, an open and its answer with
  another thread's lines between, failed opens, opens for writing) and a
  traced run's table, with the channel's lines out of the kept output;
- the comparison of two runs' frames, a port/play report among them,
  and a run's stop line at the time limit (its own end, or a signal's
  after the runtime's lines).

## How far a run gets (rounds 328 to 353, 2026-12-15 to 23)

Wine 10.0 with no display, the Vulkan backend (through Wine to the host's
software Vulkan driver), the image of `port/link.py --port-opt 3
--windows` on main as it was (1,828 objects, no name missing with either
C library; 8.3 MB each), port/play's `campaign.txt`. The machine was busy
with other work in every round (load 55 to 178 on 32 processors), so
every time below moves by tens of seconds from run to run.

**On main, both C libraries' images reach the furthest point the Linux
build reaches, and stop at the same two places for the same causes.** No
stop was found that belongs to the Windows start-up, the Windows runtime,
a Windows-only path of a port folder, or Wine.

| Run | Furthest point | Where it stops |
| --- | --- | --- |
| Windows, `msvcrt`, `--stand-in g_484b38` (round 329's last run: the delay `auto` chose, 19 s, and `--script-hold 8`; load 115) | the title, the profile screens, the main menu, the campaign's screens, the first level's load to its end: frame 735, 297.8 s; a frame was drawn during each of the 9 presses, and the load began on the seventh | stop 9: a null read in the physics solver (`function_31c7d0`+0x63, called from `solve_operations_31c940`) |
| Windows, `ucrtbase`, the same, run after it (load 109) | the same: frame 735, 280.2 s; 9 of 9 presses, the load on the seventh | stop 9, at the same place |
| Linux (port/play), round 328, side by side with two Windows runs (frames 734 and 735, at 294.4 and 267.6 s) | the same: frame 734, 275.4 s | stop 9, at the same place (signal 11) |

Without `--stand-in g_484b38` both images stop one step earlier, at stop
8, as the Linux build does: an access violation writing address 0x10 at
`function_31c100`+0x80 (`src/unknown_31c100.cpp`), frame 734, at 266.4 s
(`msvcrt`) and 308.7 s (`ucrtbase`) in round 328. Both stops are described
in port/play/README.md and port/link/README.md, with their owners (stop 8
the game source, stop 9 the physics library's start-up values).

**Past stop 9, with the physics library's start-up values (round 329; a
test ahead of main, in a scratch copy of the tree only).** port/library's
loader was not on main yet; its lane's commit was tried as it was written,
with nothing of it copied into this folder.

- *It does not build for Windows yet.* `port/link.py --windows` lists the
  loader's file under "no Windows build yet" (its first error: `O_NONBLOCK`
  is not declared) and links an image without it, with no name missing.
  Such an image stops at stop 9 whatever `--xbe` names, and nothing in the
  link's summary says the start-up values will be missing. Over the
  Windows runtime's stand-in headers the file lacks six names:
  `O_NONBLOCK`, `O_DIRECTORY`, `openat`, `pread`, `S_ISREG`, `memchr`.
- *With those six names given in the scratch copy* (two flags that are 0,
  a file-kind test, a read at an offset made of a seek and a read, a
  byte search, and a folder-relative open that fails) the loader builds,
  runs before the game's main under the port's Windows start-up, says its
  one line when no executable is named, and says nothing when `--xbe`
  names the player's executable.
- *Then both C libraries' images pass stop 9, play the first level's
  opening and stand in the second level at the time limit, as the Linux
  build of the same tree does.* Three runs side by side (every press held
  8 s, a 780 s limit, a frame kept every 10 s, so each time below is
  within 10 s; the Linux run began about 50 s after the other two, since
  it links first):

| | Windows, `msvcrt` | Windows, `ucrtbase` | Linux (port/play) |
| --- | --- | --- | --- |
| the load's last frame | frame 745, 261.1 s | frame 747, 261.0 s | frame 740, 251.6 s |
| the first level's opening (a scene in a letterbox, about 230,400 pixels lit; 0.1 to 0.5 frames a second) | 271 to 492 s, frames 750 to 817 | 271 to 490 s, frames 749 to 813 | 262 to 452 s, frames 756 to 843 |
| a still screen (307,200 pixels lit, 29 colours; the same picture in all three, to the byte; about 15 frames a second) | 502 to 552 s, frames 842 to 1558 | 500 to 540 s, frames 888 to 1468 | 462 to 493 s, frames 1016 to 1549 |
| the second level (its most kept picture the same in all three, to the byte: 307,200 pixels lit, 1,668 colours) | 562 s on, frames 1659 to 2011; 1.4 to 2.1 frames a second | 550 s on, frames 1590 to 2000 | 503 s on, frames 1685 to 2259 |
| at the 780 s limit | still going, frame 2023; no fault | still going, frame 2018; no fault | still going, 2,261 frames |

  The levels are told apart here by the pictures (the still screen is of
  the load's kind); no file trace ran in these runs. The player's
  executable was found unchanged after each run, and nothing of it is in a
  report.

**Round 330: main alone again, then 1,500 s in the levels.** The loader
was still not on main: main's images (8,282,624 and 8,283,136 bytes, no
name missing) stop at stop 9 as before, side by side at frame 734 and
284.5 s (`msvcrt`) and frame 735 and 288.9 s (`ucrtbase`), an access
violation reading address 0 at `function_31c7d0`+0x63.

The rest is a scratch tree with the loader again, built for Windows with
the six names above and with the executable's name joined to the drive
folder's (the loader's own search opens the folder first, which the
Windows runtime's stand-ins cannot do). 19 runs of 900 to 1,500 s, 15 of
them Windows and 4 Linux, side by side in four batches; none faulted, and
every one was still going at its limit (Windows frames 2,001 to 4,389,
Linux 3,807 to 4,719).

- *The executable beside the data (`--xbe-beside`).* With no file named,
  both libraries' images find the executable in the folder they are given
  as the data's (a folder of two links here) and pass stop 9: two runs of
  1,500 s, and short runs with both libraries where the loader's one
  line comes with no executable and not with one. The Linux build does
  the same with such a folder.
- *The first level is a scene and no button shortens it.* Six runs with
  a different pad each (A every 20 s, start every 40 s, each other
  button, each stick): the load's end at about 296 s, the scene to about
  508 s, the still screen from 509 to 563 s, in all six.
- *The second level* is in a letterbox for its first 70 to 100 s, and
  gives the player the controls 150 to 180 s after it begins (Windows:
  from about 726 s of the run; Linux, 15 to 35 s ahead through all of
  it, from about 665 s). It opens by asking for the view up and down: the
  right stick's up and down are taken, and until then the left stick and
  a turn of the right stick change nothing. Start opens a screen of five
  entries at any time, and start again closes it.
- *With `--then walk --then-repeat`* the view answers the right stick in
  every run from the first round after the controls come, with both
  libraries as on Linux; in a run without the second script no pair of
  kept frames differs in more than 5,000 pixels from 800 s to the limit.
- *The left stick.* In the menus it moves the selection, with both
  libraries as on Linux (a 200 s run each with one stick step and one
  d-pad step: the same screens by their counts). In the level, the spans
  with the left stick forward changed the whole picture in 4 of 6 runs
  (the middle pair of kept frames differing in 293,000 to 307,200
  pixels: two Windows runs, one with each library, and two Linux runs)
  and left it still in 2 (both Windows, one with each library, in an
  earlier batch: 16 to 22 of 20 to 22 pairs under 5,000 pixels). The
  same spans with the stick back or to the right were still in 2 runs of
  2, and with no left stick still in one run and changing over a sixth
  of the picture in the other. The runs fall into two view states that
  mirror each other: in one the picture moves while the right stick is
  up and is still while it is down, and the forward spans are still
  whatever the left stick does; in the other it is the reverse, and the
  forward spans move. All four runs in the first state were Windows
  runs (4 of 6 Windows runs with such a script, 0 of 4 Linux runs).
  The cause is not known, and whether that count is chance is not
  known either; both states play on to the limit, and both libraries
  have been seen in each. **Whether the player walks is not settled by
  frames**: the level's first-person view is drawn very close
  (port/graphics's known limit), a kept frame is a few flat colour
  fields (5 to 600 colours) with no scene to read a place from, and it
  takes the player's position, not a picture, to say more.
- *A time-based script cannot follow the level.* What the level asks
  for comes at no fixed second and depends on what was done before; the
  repeated round gets the view test done in every run, and no further.

**Round 331: the player's position, read from the run.** The loader is
on main since round 330 but its file still has no Windows build there:
main's images (8,832,512 and 8,833,024 bytes, no name missing; the link's
list says the loader's file "does not compile") stop at stop 9, frame 735
at 272.4 s (`msvcrt`) and 736 at 276.7 s (`ucrtbase`). Images with a
Windows form of that file in its place (`port/link.py --windows-source`,
a scratch build; no file of this folder) pass it with both libraries,
with the executable named or beside the data. Every level run below read
the render camera every second (`--watch camera`).

- *The player walks, with both C libraries, as on Linux.* In the level the
  camera's point is where the player's eyes are. In the runs where the
  forward steps move it, it goes 0.5 to 8.9 units in a 14 s step, and the
  player stops at the same place in both builds, 9.87 to 9.96 units from
  where the level put them. In the runs where they do not, it stays
  within 0.25 units of that place to the limit (the eyes moving as the
  view tilts), while the view still answers the right stick and the turn
  in every round.
- *Whether a run walks is the level's doing, and no library difference
  is shown.* The level opens with a view test, and what it makes of a
  time-based script depends on where the script's round is when it asks;
  the level gives the controls 640 to 830 s into a run (by the machine's
  load), so moving the second script by 10, 20 or 30 s does not move it to
  a known point of the round. The test also sets whether the view is
  inverted, and the runs that walked are the runs it left normal (6 of 7;
  12 of the 13 that did not walk ended inverted). Of 20 Windows runs in
  the level 5 walked: `msvcrt` 1 of 12, `ucrtbase` 4 of 8; but side by
  side the libraries went alike (one batch walked in 4 of 5 runs, its
  `msvcrt` run among them, the next in none of 8, two of them
  `ucrtbase`), and the `msvcrt` run walked as the others did, to the same
  place. Both Linux runs walked.
- *An optimised game build with function_16eff0's change from the
  coordinator* (src/unknown_03d380.cpp's commit ahead of main, in a
  scratch tree; 5.0 MB each) goes through the load with both libraries,
  where main's optimised image faults, and plays the level to a 1,200 s
  limit with no fault.

**Round 332: the harness at the pad.** Main's images (8,832,512 and
8,833,024 bytes, no name missing; the link's list again says the
loader's file "does not compile") stop at stop 9: frame 736 at 280.4 s
(`msvcrt`) and 734 at 272.7 s (`ucrtbase`). Images with the loader's
Windows form built in its place (lane 7's, as their round 324 has it;
a scratch build, no file of this folder) pass it with both libraries in
every run, and in the level the harness played the gamepad itself and
answered the look tests from the camera (`--pad live --answer-view`;
1,500 s each, the executable named, a frame every 10 s):

- *Where the answer keeps up, the player walks, with both libraries and
  optimised.* In the first batch (load 70 to 90) 5 of 6 runs walked
  (`msvcrt` 3 of 3, `ucrtbase` 2 of 3, the optimised pair among them).
  In the four that took nothing for a test before the level, the three
  tests were answered 15 s after the level gave the controls (651 to
  726 s into the run) and the player walked 57 to 74 s after them, the
  spiral taking them 5.2 to 9.9 units from the level's start along 121
  to 148 units of path.
- *Where it does not, the level waits.* What failed in this round's runs
  was mostly the harness's count of the tests parting from the level's,
  each time for a cause now fixed (port/play also found a second branch
  after the third look test, where the player never moves, so some runs
  may have been in that): a scene's camera tilting 6 to 22 degrees
  taken as a test (then 5 degrees were enough), a menu's camera held
  steep and still taken as the first test met (6 of 8 runs of the second
  batch, at load up to 178), pushes too short when the level draws under
  a frame a second (the second batch: 2,146 to 2,423 frames at 1,500 s
  against 3,794 to 4,797 in the first; 1 of 8 walked), and the camera
  read from the wrong watched value when more were watched (a third
  batch).
- *With every fix, every run walked.* The last batch (load 115 to 135,
  two runs of each library, port/play's watch chains read as well) took
  nothing for a test before the level: the controls came 686 to 738 s
  into the runs, the three tests were answered 15 to 61 s later (one
  run's level took the first push as a wish for inverted look, and the
  harness took the stick's other way from the next), the walk came 42
  to 76 s after the third, and the spiral took the player 5.0 to 8.7
  units from the start along 80 to 132 units of path (2,927 to 4,059
  frames at 1,500 s). In 3 of the 4 it came within 2.5 units of the
  level's flag 1 (port/play's place test; for up to 121 s at a time),
  and device group 6 stayed at 0 to the end in all 4: the runs reach
  the tutorial's device group test, where port/play's Linux runs wait
  too (port/play/README.md, round 393).
- *The optimised build on main's source* (`--game-opt 2`, 5.0 MB each,
  `function_16eff0`'s change now on main) goes through the load with
  both libraries and walks in the level (from 746 and 800 s), with no
  scratch tree.
- *port/play's watch chains* (round 393) read the level as port/play
  gives it for Linux: the player's unit 5.36 to 5.40 units from the
  level's flag 1 at the start in every run, its place within 0.19 of the
  camera's point, device group 6 at 0 in the level.

**Round 333: the port pull request's images, and the runtime's followed
script.** Main's port folders are as they were in round 332, and main's
images (8,833,024 and 8,834,048 bytes, no name missing; the link's list
again says the loader's file "does not compile") stop at stop 9 with both
libraries: frame 734 at 254.4 s (`msvcrt`) and 737 at 248.1 s
(`ucrtbase`), side by side, 0 of 9 presses lost. The coordinator's
pending port pull request has lane 7's Windows form of the loader's file
and port/runtime's followed script (round 280). Its images were built in a
scratch tree of that branch with this folder in it and main's game source:
8,912,896 and 8,913,408 bytes (optimised, `--game-opt 2`: 5,110,784 and
5,111,296), no name missing, and the loader's file built "over the
runtime's stand-in headers". They pass stop 9 with both libraries in
every run: 17 runs of 1,000 to 1,500 s, at a load of 40 to 170 on 32
processors (130 to 160 most of the time), and none faulted. The executable was named and every press
was held 8 s, a frame kept every 10 s, and port/play's watch chains read
every second. They also get further sooner than round 332's images: the
title's first frame at 6.5 to 13.3 s (frame 138 to 143), the second
level's controls at 476 to 528 s (round 332's images: 651 to 738 s at a
load of 70 to 135), and 4.7 to 7.2 frames a second in the level. At
1,500 s they had drawn 6,538 to 8,983 frames (round 332: 2,146 to
4,797).

- *The followed script answers the level as the live pad does.* With
  `--pad follow --answer-view` 8 of 8 runs walked: four of the plain
  build, two optimised and two with the `auto` delay, `msvcrt` 4 of 4
  and `ucrtbase` 4 of 4. With `--pad live --answer-view` 4 of 5 walked.
  In the 13 runs the three look tests were answered 15 to 46 s after the
  controls, and none took a camera for a test before the level. The
  walk came 7 to 25 s after the third answer, and the spiral took the
  player 9.8 to 10.0 units from the start in 11 of the 12 that walked
  (5.0 in the other). In the one that did not walk (`ucrtbase`,
  optimised, live pad), 58 tries of the move stick after the third answer
  left the unit 5.32 to 5.53 from flag 1. This is port/play's second
  branch after the third look test, where the player never moves.
- *The tutorial's place test, then its device group test, with both
  libraries.* In 11 of the 13 the player's unit came within 2.5 of flag 1
  (first at 580 to 1,287 s; nearest 0.27 to 1.24). Device group 6 stayed
  at 0 from the controls to the limit in every run. This is where
  port/play's Linux runs wait too.
- *A time-based second script on the runtime's clock.* With `--then walk
  --then-repeat` and no answer, rounds timed from each read (the first
  form) drifted 0.25 s a round, and neither run of that batch walked (the
  unit 5.40 from flag 1 to the end). Rounds on the runtime's own clock
  came 59.8 to 60.2 s apart. Both runs of that batch walked from the same
  second, 558.6 s, and came within 2.5 of flag 1 at 618 s. Whether a
  time-based run walks is still the level's timing against the round's
  (round 331); the two batches do not show the clock deciding it.
- *The same pictures as the Linux build.* A Linux run of the same tree
  (port/play, `campaign.txt`, 1,500 s, 6,215 frames, still going at its
  limit) shares 3 to 5 kept pictures, to the byte, with each of the 9
  Windows runs compared:
  the black start, the still screen between the levels (307,200 pixels
  lit, 29 colours), the second level's most kept picture (1,668 colours;
  8 of 9 runs compared) or another view of it, and a picture of the
  level's letterbox in 4.
- *Both C libraries alike.* In each batch the two libraries' runs passed
  the same points within the run-to-run spread (the two followed runs on
  the runtime's clock walked from the same second).

**Round 334: main's own images, and the tutorial's device test.** Main
now has the port pull request (#2163). Its images link with no name
missing and 72 of 73 port files built for Windows, the loader's file
among them; only the Linux gamepad backend has no Windows build. Sizes:
8,912,896 (`msvcrt`) and 8,913,408 bytes (`ucrtbase`); optimised
5,110,784 and 5,111,296. All four ran side by side for 1,500 s at a load
of 120 to 220, with `--pad follow --answer-view`. Every run:
- passed stop 9;
- reached the second level's controls at 530 or 531 s;
- answered its look tests and walked from 570 or 571 s;
- passed the place test (first within 2.5 of flag 1 at 590 to 1,067 s);
- waited at the device test until the limit, with no fault and no
  press lost (0 of 10 each).

A Linux run of main (port/play, `campaign.txt`) drew 5,816 frames in the
same time. Each Windows run shares 6 to 8 kept pictures with it to the
byte: the black start, the still screen between the levels, the second
level's letterbox and its view.

Then the device test, with `--answer-device`, in six batches of 2 to 4
runs (20 in all, both libraries, optimised and not):
- *From the flag's side the control is never usable.* The first form
  stood on the line from the control toward the flag, which is 128
  degrees from the control's forward vector. Two runs pressed 88 and 113
  times there, within 0.22 to 0.85 of the control's centre, and the
  group stayed 0. Three runs of 2,000 s waited there, facing the
  control, for 1,299 to 1,335 s each. The control's position group (151
  in every run) never left 0.
- *From its front and near it is switched on, and one press sets the
  group.* The control's position group went to 1.0 only while the player
  stood within 19 degrees of the control's forward side, 0.23 to 0.78
  from its centre, and looked at it. In the four runs of the last form
  it came on during the tilt onto the control, with the view against the
  forward at -0.98 to -1.0. The next press set group 6 to 1.0 within 3 to
  17 s. That happened in 7 runs, both C libraries, optimised and not:
  - three that found the front by turning the stand point about the
    control: switched on 332 to 540 s after the place test, the group
    set at 967 to 1,313 s;
  - four with stand points along the forward vector: switched on 24 to
    56 s after the place test, the group set at 592 to 722 s with a
    single press each.
- *Not near enough.* In one batch three runs stood on the front but 0.82
  to 0.93 from the centre, aimed at it, and waited 720 to 800 s: the
  control never came on. The answer now goes on to a nearer stand point
  after 60 s of waiting. In the batch after that change, no run needed
  it.
- *The look tests' other branch* took 3 runs of the 20 (`ucrtbase`
  twice, one of them optimised, and `msvcrt` once). Global 17 counts the
  game's normal answers and global 18 its inverted ones (port/play's
  globals). In the runs that watched them, the game counted pushes that
  the harness judged unanswered or "short". One run shows how it
  happens: global 17 counted 2, then the harness pushed again the same
  way and the view went down. The harness took that for inverted look
  and pushed the stick the other way. Global 17 went back to 0 and 18
  counted, and the player never walked. The game's own counts would
  judge these pushes better than the camera does.
- *Two runs counted their looks but never walked* (both optimised
  `msvcrt`). Global 17 counted 3 or 4, as in the runs that walked. But
  their walk tries (81 and 54) moved the camera's point 0.42 and 0.47 at
  most, and the harness wants 0.5. The cause is not found: a wall ahead,
  or a slow first step.
- *The camera's second view.* From about 540 s on, in every run that
  reached the level, the render view the harness reads holds a second
  view, about 57 units away, on many reads: 360 to 1,530 changes a run.
  The answers have still worked, but a reading of the camera should drop
  such reads (one far from the player's unit).

**An optimised game build** (`--link-arg=--game-opt --link-arg=2`, 4.5 MB
each).

- *On main it faults at the level's load, with both C libraries* (round
  329, side by side: frame 734 at 250.1 s with `msvcrt`, frame 733 at
  246.8 s with `ucrtbase`): an access violation in a system library,
  writing 0xfffd0000, with a crash report that names no function. Under
  Wine's debugger (round 328) the cause is the one port/link/README.md
  gives for the Linux build, the 6-byte `result` of `function_16eff0`
  (`src/unknown_03d380.cpp`) that `function_11bed0` writes 8 bytes of.
  The image's own code shows it: the function keeps 8 bytes below its
  return address and hands the callee the address 2 bytes into them, so
  the callee's last 2 bytes are the low half of the return address; the
  return lands inside another function's last instructions, and those
  leave through the frame of Wine's thread start.
- *With the variable given its 8 bytes* (one `short` more, after `value`
  in the local structure; a scratch copy of the source only) the callee
  gets the start of the 8 bytes, and side by side with the two runs above
  both libraries' images go through the load and stop where the
  unoptimised image stops, at stop 9: frame 735 at 247.8 s (`msvcrt`) and
  251.3 s (`ucrtbase`), `function_31c7d0`+0x41 from
  `solve_operations_31c940`+0x17.
- *With that and the loader above* (a third scratch tree; 4.5 MB each,
  no name missing) both libraries' optimised images pass stop 9 as well
  and go the same way: the load's last frame at 281 s (frames 748 and
  747), the first level's opening from 291 to 502 s (`msvcrt`) and 292 to
  493 s (`ucrtbase`), the same still screen, the second level from 553 s
  (frame 1719) and 543 s (frame 1604) with the same most kept picture,
  and still going at the 780 s limit at frames 2191 and 2230, with no
  fault.

**What a run does on the way** (the same for both libraries): Wine and
the start-up take 0.5 to 3 s before the game's main, by what else starts
beside it; the title screen's first frame, number 136 to 138, comes
between 10.8 and 21.4 s of the run (39 Windows runs in the two rounds;
the Linux build's between 12.3 and 17.2 s in 4 runs of round 328); seven
presses take the run through the title, the profile choice, the profile
name, the main menu and three campaign screens; the load of the first
level starts on the seventh press the game takes and reaches its end 70
to 121 s later (102 s on Linux in round 328's side-by-side runs). The game opens the
files the Linux build opens, in the same order (`--trace-files` against
port/play's file trace, round 328): the settings file, the font table
and 8 fonts copied to the cache drive, 6 cache files and 2 save files
made on the writable drives (1.5 GB in all), map A, map B, 3 profile
files, map C and map D; the data folder's 66 files are unchanged after
every run.

**Presses, press by press (round 329).** For each press the report
counts the frames drawn while it was down. In 24 runs the count says
which presses the game took: the level's load began on the seventh press
that had a frame (the first press: a frame from when the title screen
was ready), and never began in the runs with fewer than seven.

- 4 runs side by side, every step 18 s later, 3 s presses, load 55 to 85:
  the title's first frame at 10.8 to 11.1 s, 1 to 3 frames drawn during
  every press, the load on the seventh press in all four.
- 10 runs, five at a time, delays of 0 to 13 s, 3 s presses, load 80 to
  125: the title's first frame at 17.3 to 21.4 s. The first press was
  lost in 5 runs (in 3 no frame was drawn while it was down; in 2 it
  went down 2 to 4 s before the title screen was ready, and frames were
  drawn while it was down). Of the 80 later presses 13 had no frame
  (the menus drew one every 3.5 to 8 s), 12 of them among the second to
  fifth.
  The load came on the seventh press in 1 run, the eighth or ninth in 6,
  and never in 3. No delay answers this: the run with the latest first
  press lost three later ones.
- *The game takes a press as it goes down.* In one run the first press
  went down 2.0 s before the title screen was ready (7.0 s before its
  first frame) and was held 8 s, across that frame; the title screen
  stayed up until the second press. In another the press's only frame was the
  one before the title's pause, 6 s before the title's first frame, and
  the title took it: the title screen is ready from that frame.
- With `--script-hold 8` (8 runs, load 70 to 130): no press without a
  frame, and the load on the seventh press in every run, so no press was
  taken twice either.
- `--script-delay auto` started a run again in the one case made for it
  (a table seeded with a title time of 1 s, load 124): the first press
  was over 5 s before the title's first frame at 17.1 s; the second
  attempt's delay of 15 s put the press 6.0 s after the title's first
  frame, with a frame drawn while it was down.

**The C libraries.** No difference was found between the `msvcrt` and
`ucrtbase` images, on main, with the loader, or optimised: the same
screens in the same order, the same file calls on the profile drive in
the same order, the same stops at the same function and offset, and
frame rates and times inside the run-to-run spread (without data, side by
side, 54.6 and 53.9 frames a second with a frame file kept each second).

**Frames against the Linux build's.** Without data the pictures are the
Linux build's, to the byte, at every frame number compared (100, 500 and
1000: 2,798 pixels not black, 3 colours, one checksum). With the data, a
screen that stands still is the same picture to the byte in all three
builds: the black start (frames 1 and 136), the profile choice at two
moments (58,444 pixels not black and 1,585 colours; 51,756 and 1,312),
the profile name screen (258,424 and 4,060), a campaign screen (48,747
and 2,157), a screen of 194,754 pixels and 5,994 colours, the load's
last frame (11 pixels, 3 colours), and past stop 9 the still screen
between the levels and a view of the second level (the table above).
(Round 328's list here called the second of the profile choice's
pictures the name screen, and the name screen a campaign screen; this
round's look at the pictures corrects it.) A screen with a moving
scene behind it has the same count of pixels not black in both builds and
other colours. The same frame number does not show the same moment in two
runs, of one image or of two: the title's scene follows the clock (frames
140 and 150 of two runs of one image differ), so frames are compared by
screen, not by number.

**Speed.** Without data the frame loop runs at the Linux build's rate
when no frame file is asked for (frame 1100 by 18.8 s of the run, 58.5
frames a second or more; 58.7 on Linux). With a frame file kept each
second, side by side: 54.6 (`msvcrt`) and 53.9 (`ucrtbase`) against 57.7
on Linux: writing the file costs 1 to 4 frames each time under Wine and 1
on Linux. With the data the menus draw a frame every 1.5 to 8 s on this
machine's software driver in both builds, by the machine's load, and side
by side neither build is the faster one in the menus and the load. Past
the load, in the one side-by-side batch, the Linux run was 10 to 60 s
ahead at each step and had drawn 240 frames more at its limit; one batch
on a busy machine does not say which build is faster there.

**Round 335: the look tests by the level's counts, on main's start-up
values.** Main now starts the look threshold `g_54e880` at 15 degrees
(the coordinator's start-up values), so the second level asks four look
tests, the first one up. Main's four images were linked again (136 and
196 s; 0 names missing; 8,930,816 and 8,931,840 bytes, optimised
5,128,704 and 5,129,216) and run at a machine load of 95 to 155, each
with `--pad follow --answer-view --answer-device` (the look by the
counts, the default), `campaign.txt` held 8 s, the executable named, a
frame every 10 s, lane 3's chains and the device groups watched:

| Run | Look tests passed (s) | Walk | Place test | Group 6 set | Frames at the end |
| --- | --- | --- | --- | --- | --- |
| unoptimised `msvcrt` (B) | 656, 670, 683, 694, all normal | 742 s | 755 s | 880 s, 1 press | 4,125 at 1,800 s |
| unoptimised `ucrtbase` (C, `--skip-scenes`) | 662, 675, 690, 702, all normal | 746 s | 1,039 s | 1,171 s, 1 press | 6,975 at 2,700 s |
| optimised `msvcrt` (C, `--skip-scenes`) | 696, 712, 727, 747, all normal | 805 s | 884 s | 931 s, 1 press | 5,890 at 2,700 s |
| optimised `ucrtbase` (C, `--skip-scenes`) | 662, 683, 700, 718, all normal | 767 s | 817 s | 876 s, 1 press | 6,406 at 2,700 s |
| unoptimised `msvcrt` (D, groups 96 to 159 watched) | 616, 638, 654, 666, all normal | 697 s | 1,472 s | 1,515 s, 1 press | 6,345 at 1,700 s |
| optimised `ucrtbase` (E, groups 96 to 159) | 631, 642, 655, 667, all normal | 702 s | not passed (55 spiral walks) | not reached | 6,859 at 1,500 s |
| unoptimised `ucrtbase` (E, `--device-near 6`, groups 96 to 159) | 616, 632, 649, 664, all normal | 696 s | 833 s | 931 s, 1 press | 4,909 at 1,500 s |

- *The look tests:* in all 7 runs every test passed the normal way
  (globals 17 and 18 at 4 and 0), with no inverted answer and no other
  branch. A tap of one read at 0.75 moved the view 11 to 17 degrees at
  this pace, so each test took 1 to 4 taps. About 60 taps of one read
  each went to the first level's opening before it, moving nothing.
- *The walk tries:* in every run the first three tries moved nothing.
  The walk test had not begun, and nothing stood in the way: the fourth
  or fifth try, after a turn, walked 1.47 to 1.79. The turns came out at
  77 to 168 degrees (10 to 20 degrees a read).
- *The spiral* then took 1 to 54 walks to come within 2.0 of the flag,
  because the turns had left the player facing another way each time
  (D: 775 s of spiral), and in one run (E, optimised `ucrtbase`) 55
  walks in 800 s never did. With `--device-near 6` the device answer
  took over after 9 walks and walked the player to the control's front
  (the place test on the way at 833 s).
- *The device test:* the control's position group (151) went to 1.0 2 to
  11 s before the press that set group 6, with the player standing on
  its front. In two runs it did so after 60 s of waiting, once the answer
  had stepped nearer. 6 of the 7 runs set group 6, each with one press.
- *After group 6* (D and E with `--device-near 6`): in the same read,
  the two machines lane 3 names (objects 55 and 68) were switched on.
  Their position groups (103 and 129) went to 1.0, and machine 55's
  power group (104) ran from 0 to 1.0 over about 4 to 7 s and began
  again (113 and 147 changes). Machine 68's power group (130) had gone
  to 1.0 5 to 10 s after the place test. Both position groups went back
  to 0 59 and 103 s after group 6; the player stood still to the limit,
  and no other group from 96 to 159 changed. Groups 0 to 47 (B and C)
  did not change after group 6.
- *`--skip-scenes`* (C) did not shorten anything: 71, 71 and 23 presses
  of one read during the first level's opening, and the tests came at
  the same time as without them. In one run the presses stopped early
  (a tap the harness took for the player's view).
- *The second view:* 15 to 76 camera reads dropped a run.
- *Batch A* (the first form, all four images, stopped at about 650 s,
  as the tests began): a scene's camera tilting 1 degree in a tap in the
  first level's opening turned the stick's way over, and the taps for
  the first test went down; the rule now needs two clean taps and never
  turns the way once a test has passed the normal way. Three of batch
  B's four runs were stopped at about 680 s to make room for C.

No run faulted; each run not stopped went to its time limit. Main's Linux image
(port/play, `campaign.txt`, 1,500 s) drew 4,341 frames; it shares only
the black start with the Windows runs this round (by checksum). They
draw 11 to 14 screens with the same count of lit pixels, none alike.

**Round 336: past the device test.** The same four images (main's
source has not changed since round 335), at a machine load of 140 to
205, each with `--pad follow --answer-view --answer-device`,
`campaign.txt` held 8 s, the executable named, a frame every 10 s, and
every device group from 0 to 159, the script globals 0 to 63, the two
machines' group handles and the guide's place watched:

| Run | Look tests passed (s) | Walk | Group 6 set | After group 6 | Frames at the end |
| --- | --- | --- | --- | --- | --- |
| unoptimised `msvcrt` (F) | 612, 626, 648, 670, all normal | 713 s | 818 s, 1 press | stands still | 8,606 at 3,000 s |
| unoptimised `ucrtbase` (F) | 623, 654, 672, 684, all normal | 731 s | 845 s, 1 press | stands still | 5,706 at 3,000 s |
| optimised `msvcrt` (F) | 631, 646, 657, 672, all normal | 726 s | 844 s, 1 press | stands still | 7,633 at 3,000 s |
| optimised `ucrtbase` (F) | 623, 640, 652, 668, all normal | 722 s | 1,067 s, 1 press | stands still | 6,042 at 3,000 s |
| unoptimised `ucrtbase` (G) | 608, 627, 645, 666, all normal | 723 s | 856 s, 1 press | follows the guide | 5,394 at 2,700 s |
| optimised `msvcrt` (G) | 601, 617, 636, 650, all normal | 709 s | 863 s, 1 press | follows the guide | 5,192 at 2,700 s |
| unoptimised `msvcrt` (H) | 611, 637, 652, 667, all normal | 719 s | 853 s, 1 press | machine 68, action presses | 9,215 at 2,700 s |
| optimised `ucrtbase` (H) | 618, 634, 648, 658, all normal | 714 s | 918 s, 1 press | machine 55 | 8,843 at 2,700 s |
| unoptimised `ucrtbase` (I) | 586, 606, 616, 629, all normal | 669 s | 832 s, 1 press | beside the guide, 14 buttons in turn | 8,966 at 2,700 s |
| optimised `msvcrt` (I) | 592, 607, 626, 637, all normal | 676 s | 774 s, 1 press | beside the guide, 11 buttons in turn | 8,939 at 2,700 s |

- *`--device-near 6`* (F and G, then the default for H and I): the
  device answer took over after 0 to 9 walks of the spiral, and every
  run set group 6 with one press, 98 to 345 s after the walk began (10
  of 10; with round 335's one run, 11 of 11). It is the default now.
- *What the level does after group 6* (the same in all 10 runs):
  - in the same read, the machines' position groups (103 and 129) go to
    1.0, and machine 55's power group (104) runs from 0 to 1.0 and begins
    again;
  - group 86 (not watched before) goes to 1.0 32 to 81 s after group 6;
  - the two position groups go back to 0 55 to 152 s after group 6;
  - 160 to 405 s after group 6 the guide walks about 2 away from the
    control (it stays 2.47 to 2.49 from flag 1 to the limit), and as it
    stops the level begins a new wait. Script global 43 is a countdown in
    the level's ticks: 240, then 300, about 1,620 twice, about 2,240
    twice, about 2,580. Each time it runs out, global 27 counts one more
    (36 to 660 s apart; after 7 it begins again from 1, and global 44's
    low bit goes to 1 at the seventh). That is a test with a hint on a
    growing timer, as the place test had: the hints come, and the test
    is not passed.
  - Script global 26 goes to 1 in the read that the control's position
    group (151) goes to 1.0, 1 to 20 s before the press that sets group
    6.
- *Standing still* (F): the hint count went on to the limit (3,000 s).
- *Following the guide* (G, `--answer-follow`): the player walked after
  it and stood within 0.97 and 1.31 of it, facing it, from 1,093 and
  1,184 s to the limit. The hint count went on all the same.
- *Machines 55 and 68* (H, `--answer-follow --follow-object 55 or 68
  --follow-press`): both machines' places lie under the control's front,
  0.01 to 0.4 from where the player stands, and do not move. 112 action
  presses beside machine 68 changed nothing. Beside machine 55 the
  answer only turned back and forth (its bearing means nothing from 0.03
  away; now no turn within 0.3). The hint count went on.
- *Buttons beside the guide* (I, `--follow-press --follow-press-every 20
  --follow-buttons ...`): from group 6 to the limit, standing within 0.5
  to 1.1 of the guide and facing it, the player pressed each button in
  turn for 4 reads every 20 s: all 14 the harness takes in one run (93
  presses, each button 6 or 7 times), all but melee, fire and grenade in
  the other (96 presses, 8 or 9 times each). Nothing changed that the
  level does not change anyway: every change after a press was the hint
  count, at a countdown that had run out. The player's height did not
  change either, so the machines under the control's front are no lift.
- No run faulted; each went to its time limit.

Main's Linux image (port/play, `campaign.txt`, 1,500 s, run beside
batch F) drew 3,631 frames. It shares two pictures with each of F's
Windows runs, both black: the start and one at the first level's load
(Windows frame 1,576 to 1,579, Linux frame 741). Each pair draws 11 or
12 screens with the same count of lit pixels, none alike by checksum.

**Round 337: the wait after the device test passed.** Main's source
changed (main b6d012372), so the four images were linked again: the same
sizes, 0 names missing. The machine's load was 90 to 140. Each run had
`--pad follow --answer-view --answer-device --answer-volume`,
`campaign.txt` held 8 s, the executable named and a frame every 10 s.
Each also watched groups 0 to 15 and 80 to 95, the script globals 0 to
63, the guide's place and volume 5's box (batch A):

| Run | Look tests passed (s) | Walk | Group 6 set | Volume walk from | Inside volume 0 | Countdown (global 43) | Group 86 to 0 | Carried up from | Frames at the end |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| unoptimised `msvcrt` | 505, 513, 522, 536, normal | 572 s | 990 s, 1 press | 1,230 s | 1,273 s | stopped at 64 | 1,321 s | 1,332 s | 10,296 at 3,000 s |
| unoptimised `ucrtbase` | 505, 516, 528, 549, normal | 584 s | 1,206 s, 1 press | 1,467 s | 1,577 s | stopped at 1,585 | 1,613 s | 1,620 s | 10,084 at 3,000 s |
| optimised `msvcrt` | 503, 521, 538, 548, normal | 584 s | 817 s, 1 press | 1,036 s | 1,115 s | stopped at 100 | 1,168 s | 1,177 s | 9,850 at 3,000 s |
| optimised `ucrtbase` | 501, 520, 533, 543, normal | 580 s | 960 s, 1 press | 1,194 s | 1,265 s | stopped at 184 | 1,299 s | 1,305 s | 10,112 at 3,000 s |

- *The box.* Volume 0 is one of the level's 7 volumes, placed in the
  world: 1.89 by 3.83 by 1.86, its up the world's up, its centre 4.63
  from flag 1 (flat) and 5.4 to 5.5 from the player as the device test
  passed. Volume 5 reads 0.72 by 0.72 by 1.25, as port/play's reading
  gives it: the layout is right.
- *The walk* began as global 43 first changed (0 to 240), 219 to 261 s
  after group 6, in every run. Back along the player's path (2 to 14 way
  points, 4.95 to 10.3 long), it took 5 to 14 walks and 5 to 20 turns,
  with no step aside, and the unit's centre was inside the box 44 to
  110 s after the walk began.
- *What the level did then* (the same in all four): in the read that
  the unit's centre entered, the countdown (global 43) stopped for good
  and global 33's low bit went to 1; the hint count (global 27) stopped
  at 1 to 3. 34 to 53 s later group 86 went from 1.0 to 0. 6 to 11 s
  after that, the player, standing still, rose 4.0 in about 19 s (the
  unit's centre from 0.5 to 4.5 above the box's floor, its footprint
  still under it) while the guide stayed below: a lift under the box.
  **So the wait after the device test is the players in volume 0**, as
  port/play's reading says, and it passes on both C libraries,
  optimised and not.
- *After the lift* the answer took the rise for the player leaving the
  box and walked about above it (472 to 655 pushes) to the limit. It
  now stands still once carried up out of the box's top. No watched
  global or group changed after the lift.
- No run faulted; each went to its time limit.

Batch B (2,700 s; the same settings, with globals 0 to 127 and every
volume's box watched) tried the stand after the lift on two images and
`--volume-next` on the other two:

| Run | Group 6 set | Inside volume 0 | Carried up from | After the lift | The next level | Frames at the end |
| --- | --- | --- | --- | --- | --- | --- |
| unoptimised `msvcrt` (stands) | 864 s | 1,086 s | 1,127 s | stands: no push, nothing changes to the limit | no | 14,738 at 2,700 s |
| optimised `ucrtbase` (stands) | 798 s | 1,013 s | 1,050 s | stands: no push, nothing changes to the limit | no | 14,013 at 2,700 s |
| unoptimised `ucrtbase` (`--volume-next`) | 776 s | 1,000 s | 1,033 s | volume 3, 2.14 away: inside at 1,079 s (2 walks) | from 1,326 s | 20,789 at 2,700 s |
| optimised `msvcrt` (`--volume-next`) | 715 s | 1,083 s | 1,123 s | volume 3, 2.72 away: inside at 1,176 s (3 walks) | from 1,413 s | 19,775 at 2,700 s |

- *Standing* on the lift's top, nothing watched changed to the limit (no
  hint count either): the level waits for the player somewhere on the
  new floor.
- *`--volume-next`* chose volume 3 in both runs: of the level's 7
  volumes, the nearest whose box spans the player's new height (1.71 by
  3.43 by 1.0, placed in the world, 2.14 and 2.72 from the player as the
  lift stopped). The player's centre entered its near end. 237 and 247
  s later the level's scenario changed: its volume count went from 7 to
  52, and every watched group and script global took new values in one
  read. **The second level ended and the next level loaded.** A
  letterboxed scene with characters played for about 223 s (frames of
  640 by 360 lit pixels, one looked at), then the player's own view came
  (the motion tracker's circle at the lower left, one frame looked at).
  As the scene ended (223 and 220 s after the change) the new level
  began counting: global 46 from 1 to 6 (one every 30 to 69 s, the
  sixth 240 and 229 s later), global 37's low bit set until the sixth,
  global 22 a countdown (from 623 and 577) to 0. Nothing changed after
  that to the limit, with the answer walking (below).
- *After volume 3* the answer walked again (500 to 520 pushes in all).
  54 s after the player entered volume 3, with no push down, the level
  began carrying it out along the box: 43 along the floor in about 160
  s, the height unchanged, speeding up and slowing down, at the same
  pace while a push was down and while none was (a ride). The answer
  took it for the player leaving and walked against it, then on in the
  next level. It now stands when the player leaves the box with no push
  of its own under way or just ended, and stops when the volume count
  changes.
- No run faulted; each went to its time limit.

Batch C (1,800 s; the same settings, `--volume-next`, with the stop at
another level) ran the other two images, on a less loaded machine:

| Run | Group 6 set | Inside volume 0 | Carried up from | Volume 3 | Out of it again | The next level | Its scene ends | Global 46 at 6 | Frames at the end |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| unoptimised `msvcrt` | 506 s | 620 s | 646 s | 2.33 away: inside at 679 s | 703 s | from 810 s | 1,026 s | 1,299 s | 11,785 at 1,800 s |
| optimised `ucrtbase` | 579 s | 695 s | 723 s | 2.03 away: inside at 755 s | 781 s | from 880 s | 1,097 s | 1,369 s | 11,649 at 1,800 s |

- Both images went the way of batch B's two: the next level loaded 130
  and 125 s after the player entered volume 3, its scene ended 217 s
  after that, global 46 counted 1 to 6, global 22 counted down (from 512
  and 586) and global 37's low bit was set until the sixth hint. Groups
  9 and 91 went on and off as the scene ended. Nothing watched changed
  after global 22's end (1,338 and 1,433 s) to the limit.
- The ride began 23 and 26 s after the player entered volume 3, and the
  answer again walked against it (43 and 41 pushes) until the volume
  count changed; there it stopped (the fix of batch B). Since batch C,
  the answer stands once the player leaves a box with no push of its own
  (batch D).
- So all four images, both C libraries, optimised and not, reach the
  next level (4 runs of 4 with `--volume-next`).
- No run faulted; each went to its time limit.

Batch D (1,200 s; batch C's settings with the stand when carried) ran
the images of batch B's `--volume-next` pair once more:

| Run | Group 6 set | Inside volume 0 | Volume 3 | Carried out of it | Pushes after | The next level | Frames at the end |
| --- | --- | --- | --- | --- | --- | --- | --- |
| unoptimised `ucrtbase` | 515 s | 622 s | 2.21 away: inside at 680 s | 706 s, 25 s after the last push; 44.1 away at most | 0 | from 813 s | 7,826 at 1,200 s |
| optimised `msvcrt` | 586 s | 749 s | 2.71 away: inside at 816 s | 839 s, 22 s after the last push; 44.3 away at most | 0 | from 922 s | 8,055 at 1,200 s |

- The answer stood through the ride (no push from leaving volume 3 to
  the limit), and the next level loaded 133 and 106 s after the player
  entered volume 3, as with the walking; its scene ended and its hint
  count began (global 46 at 1 from 1,029 and 1,139 s). The answer made
  21 and 38 pushes in all, against 63 to 67 in batch C.
- No run faulted; each went to its time limit.

Main's Linux image (port/play, `campaign.txt`, 1,500 s, beside batch A)
drew 4,244 frames. It shares only the black start with each Windows run
(one Windows run also drew that picture at its frame 144); each pair
draws 11 or 12 screens with the same count of lit pixels, none alike by
checksum.

**Round 338: the next level's first waits answered.** Main's source
changed (main b8c5da81a), so the four images were linked again from
round 335's objects: 9,003,520 and 9,004,032 bytes (unoptimised,
`msvcrt` and `ucrtbase`), 5,200,896 and 5,201,920 (optimised), 0 names
missing. The machine's load was 40 to 120. Each run had `--pad follow
--answer-view --answer-device --answer-volume --volume-next`,
`campaign.txt` held 8 s, the executable named, a frame every 10 s,
`--scripts 2 --script-bodies` (the script threads read every 2 s), and
watched groups 0 to 15 and 80 to 95, the guide's place, volume 5's box
and the script globals 0 to 127.

Batches A and A2 (2,400 s, two images each, the script threads read, no
level answer):

| Run | Group 6 set | Inside volume 0 | Volume 3 | The next level | Frames at the end |
| --- | --- | --- | --- | --- | --- |
| unoptimised `msvcrt` | 518 s | 668 s | 2.24 away: inside at 740 s | from 891 s | 14,329 at 2,400 s |
| optimised `ucrtbase` | 509 s | 628 s | 2.36 away: inside at 712 s | from 857 s | 14,082 at 2,400 s |
| unoptimised `ucrtbase` | 516 s | 655 s | 2.10 away: inside at 724 s | from 843 s | 12,921 at 2,400 s |
| optimised `msvcrt` | 518 s | 635 s | 2.51 away: inside at 698 s | from 809 s | 12,974 at 2,400 s |

- *The next level's waits, read from its threads.* The next level has
  418 scripts and 52 volumes. Its opening scene runs about 215 s; as it
  ends the game time starts again from about 0, and four threads wait
  at once: scripts 337 and 338 each on any player (script function 33
  on function 28, the players' units) in a volume, 27 and 7; script 387
  on a comparison (function 13) of function 510's value; script 327 on
  global 24. A thread in a plain sleep holds its block's later tests in
  its expression, so a wait is read only under the scripts' sleep until
  (function 21).
- The threads' game time went back three times in each run: at 379 to
  382 s (the first level's opening, 5,650 to 5,730 ticks, ends and the
  second level begins), at 809 to 892 s (the next level) and 214 to 215
  s after that (the next level's scene, 6,260 to 6,340 ticks, ends).
- No run faulted; each went to its time limit.

Batch B (3,000 s, the four images, the same settings with
`--answer-level`):

| Run | Group 6 set | Inside volume 0 | Volume 3 | The next level | Volume 27 (script 337) | Volume 28 (script 337) | Volume 7 (script 338) | Frames at the end |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| unoptimised `msvcrt` | - (the level went back to its start at 640 s, below) | - | - | - | - | - | - | 12,455 at 3,000 s |
| unoptimised `ucrtbase` | 701 s | 966 s | 2.22 away: inside at 1,054 s | from 1,236 s | 9.43 away at 1,455 s; inside 1,493 s; passed 1,498 s | 9.07 away; inside 1,549 s; passed 1,553 s | 7.48 away at 1,554 s; never inside | 16,636 at 3,000 s |
| optimised `msvcrt` | 726 s | 918 s | 2.04 away: inside at 1,015 s | from 1,226 s | 9.43 away at 1,447 s; inside 1,465 s; passed 1,471 s | 9.10 away; inside 1,500 s; passed 1,506 s | 7.87 away at 1,506 s; never inside | 16,972 at 3,000 s |
| optimised `ucrtbase` | 668 s | 900 s | 2.78 away: inside at 975 s | from 1,175 s | 9.43 away at 1,395 s; inside 1,433 s; passed 1,438 s | 9.15 away; inside 1,496 s; passed 1,501 s | 7.43 away at 1,502 s; never inside | 16,609 at 3,000 s |

- *Volume 27* (a box 9.05 by 4.21 by 4.28, placed in the world, 9.43
  from the player as the view came): the answer took it first (volume 7's
  middle was 17.58 away), the player was inside 18 to 38 s after the
  view came, and 5 s later no thread tested it: **the next level's first
  wait passed** in 3 runs of 3 that reached the level. Script 337 then
  set two devices and waited for any player in volume 28 (8.47 by 5.62
  by 1.56, 9.1 away): inside 28 to 58 s later, passed 5 s after.
- *What script 337 waits for next* (read from its body and its thread):
  it calls script 334, which makes a device (object name 467), sets its
  power to 1, and after its lines waits until that device's power is 0.1
  or under (script function 18, at most, on function 257, a device's
  power). Nothing in the runs lowered it: no thread changed from 1,530 s
  to the limit. After it script 337 waits for any player in volume 12.
- *Volume 7* (script 338; 2.02 by 3.18 by 1.42): the walk stopped 4.21
  from its middle in all three runs (the frames show the player against
  a dark wall) and stalled to the limit (22 or 23 stalls, 46 to 79 steps
  aside). It is not the next step: script 337's device is.
- *The unoptimised `msvcrt` run* lost its player at 622 s, on the
  spiral's walk toward the device test: the players' unit went to none
  and the camera sank 0.5 (the unit's centre fell 0.25, no fall). At
  640 s the game time went from 1,092 to 7 and the level began again
  (the revert to its first checkpoint), with its look tests (one frame
  looked at). The harness does not know a revert: its device answer
  turned toward its stand point with no turn seen (the look test holds
  the view) and gave up every 90 s, to the limit. What killed the player
  was not found.
- No run faulted; each went to its time limit.

Batch C (2,400 s, the four images again, batch B's settings with the
nearest reach kept):

| Run | Group 6 set | Inside volume 0 | Volume 3 | The next level | Volume 27 (script 337) | Volume 28 (script 337) | Volume 7 (script 338) | Frames at the end |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| unoptimised `msvcrt` | 570 s | 870 s | 2.20 away: inside at 961 s | from 1,140 s | 9.43 away at 1,361 s; inside 1,386 s; passed 1,392 s | 8.72 away at 1,392 s; inside 1,430 s; passed 1,435 s | 7.00 away at 1,435 s; never inside (4.21 at the nearest) | 13,580 at 2,400 s |
| unoptimised `ucrtbase` | 632 s | 788 s | 2.29 away: inside at 866 s | from 1,038 s | 9.43 away at 1,258 s; inside 1,281 s; passed 1,285 s | 9.33 away at 1,286 s; inside 1,308 s; passed 1,314 s | 7.29 away at 1,314 s; never inside (4.22 at the nearest) | 14,025 at 2,399 s |
| optimised `msvcrt` | 586 s | 756 s | 2.53 away: inside at 817 s | from 997 s | 9.43 away at 1,216 s; inside 1,232 s; passed 1,238 s | 9.49 away at 1,239 s; inside 1,257 s; passed 1,263 s | 7.64 away at 1,263 s; never inside (4.22 at the nearest) | 18,679 at 2,400 s |
| optimised `ucrtbase` | 571 s | 746 s | 2.36 away: inside at 808 s | from 966 s | 9.43 away at 1,184 s; inside 1,215 s; passed 1,220 s | 9.15 away at 1,220 s; inside 1,284 s; passed 1,289 s | 7.45 away at 1,290 s; never inside (4.17 at the nearest) | 13,965 at 2,400 s |

- **All four images, both C libraries, optimised and not, passed the
  next level's first two waits** (with batch B, 7 runs of 7 that reached
  the level): the player was inside volume 27 16 to 38 s after the view
  came and the wait passed 4 to 6 s later; inside volume 28 18 to 64 s
  after that, passed 5 or 6 s later. 10 to 28 s after volume 28 script
  337 was in script 334's device wait, and no thread changed from then
  to the limit.
- Volume 7: the nearest the player came was 4.17 to 4.22 from its
  middle (a wall), and the walk stalled to the limit.
- The unoptimised `msvcrt` run's process was ended by signal 9 at the
  limit, after the runtime's time-limit lines (the same lines as the
  other three's): the first such end in the kept records of rounds
  328 to 338 (66 others ended themselves). Not
  looked into; the report now words such an end so.
- No run faulted.

Batch D (1,700 s, the optimised `ucrtbase` image, batch C's settings
with three more watches: the objects of object names 464, 465 and 467,
each read through the object-name table `g_4de2d0`, src/
unknown_0bb760.cpp's `function_bb760`, with the watch kind `unit`):

| Run | Group 6 set | Inside volume 0 | Volume 3 | The next level | Volume 27 (script 337) | Volume 28 (script 337) | Volume 7 (script 338) | Frames at the end |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| optimised `ucrtbase` | 657 s | 910 s | 2.14 away: inside at 991 s | from 1,130 s | 9.43 away at 1,348 s; inside 1,377 s; passed 1,383 s | 9.11 away at 1,383 s; inside 1,430 s; passed 1,436 s | 7.37 away at 1,436 s; never inside (4.22 at the nearest) | 11,289 at 1,699 s |

- The next level's first two waits passed again (8 runs of 8 that
  reached the level with `--answer-level`).
- *Script 334's device* (object name 467) came at 1,438 s, 316 from the
  player (flat), moved 85 nearer in 4 s and then stood 231 away to the
  limit, while script 337 waited for its power from 1,450 s. Script 334
  sets its power to 1 at once (script function 258) and its power
  group's value to 0 (function 256: src/devices.cpp's `function_107140`
  sets the group's value), so the level's own device update should bring
  the power down; it did not reach 0.1 in 250 s. Whether that update
  runs for a device so far from the player, or fails in the port, is the
  next question: its power (`s_device` +0x140) and its power group are
  the watches to read.
- Devices 464 and 465 (set by script 337 after volume 27) stand 1.7 and
  2.5 from the player at volume 28.
- The report's new line gave the game time's steps back: at 223, 416,
  1,131 (the next level) and 1,346 s (its scene's end).
- No fault; the run went to its time limit.

**Round 339: script 334's device wait answered, by standing still.**
Main's source changed (main 9b70049ee), so the four images were linked
again from round 338's objects: 9,020,928 and 9,021,440 bytes
(unoptimised, `msvcrt` and `ucrtbase`), 5,219,328 and 5,219,840
(optimised), 0 names missing. The machine's load was 2 at the start and
50 to 90 after. Each run had round 338's settings (`--pad follow
--answer-view --answer-device --answer-volume --volume-next
--answer-level`, `campaign.txt` held 8 s, a frame every 10 s, `--scripts
2 --script-bodies`, groups 0 to 15 and 80 to 95, the guide, volume 5's
box, the script globals) and, through the new record steps, object name
467's device: its header's flags, type and cluster, its fields from
+0x12c to +0x148, its two groups' records and its definition's speeds.

- *What the device's fields are.* src/devices.cpp's names for
  `s_device` +0x130 to +0x144 are the other way round from what the code
  does with them. Script functions 254 (set the power now) and 255 (get
  the power) work on +0x134, with +0x130 its group; 256 (set the
  position through its group), 257 (get the position) and 258 (set the
  position now) on +0x140, with +0x13c its group. So script 334 waits for
  the device's *position* to come down to 0.1, not its power: it sets the
  position to 1 at once and the position group's value to 0, and the
  device then moves toward 0 at its definition's speeds weighed by its
  power (+0x134, 1 from the device's placement): 0.1 a second for this
  device. src/unknown_0b9fc0.cpp's machine view has the same two names
  swapped. Round 338's "power" above is this position.
- *Why the position stood still in round 338.* An object is updated only
  while its header's flags hold 0x1 (it is in an active cluster: one the
  players see, an actor's, or the focus cluster) and 0x2. In batch A the
  device came with flags 0x47 and its position began to fall 0.1 a
  second; 1 or 2 s later, within a second of the level answer's first
  push toward script 338's volume 7, its flags went to 0x42 and the
  position stood at 0.82 to 0.95 to the limit, in 4 runs of 4. The port
  updates the device as the game does: the walk took the device's
  cluster out of the active ones.
- *The answer* (`--answer-level`, since this round): when a wait passes
  and the thread that waited still runs with no volume test of its own,
  the player stands where the wait passed until that thread waits for a
  volume, ends, or 600 s go by (`LEVEL_STAND_MOST`).

Batch A (2,400 s, the four images, no stand):

| Run | Group 6 set | Inside volume 0 | Volume 3 | The next level | Volume 27 (script 337) | Volume 28 (script 337) | Volume 7 (script 338) | Device 467 | Frames at the end |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| unoptimised `msvcrt` | 646 s | 779 s | 2.30 away: inside at 845 s | from 944 s | 9.43 away at 1,162 s; inside 1,187 s; passed 1,193 s | 9.16 away at 1,193 s; inside 1,248 s; passed 1,254 s | 7.28 away at 1,254 s; never inside (4.22 at the nearest) | made 1,257 s; inactive from 1,259 s; position down to 0.91 | 24,545 at 2,399 s |
| unoptimised `ucrtbase` | 573 s | 705 s | 2.40 away: inside at 781 s | from 896 s | 9.43 away at 1,114 s; inside 1,139 s; passed 1,145 s | 9.09 away at 1,145 s; inside 1,196 s; passed 1,201 s | 7.26 away at 1,202 s; never inside (4.22 at the nearest) | made 1,204 s; inactive from 1,205 s; position down to 0.90 | 26,188 at 2,400 s |
| optimised `msvcrt` | 810 s | 923 s | 2.19 away: inside at 995 s | from 1,100 s | 9.43 away at 1,318 s; inside 1,345 s; passed 1,349 s | 9.07 away at 1,350 s; inside 1,414 s; passed 1,418 s | 7.04 away at 1,419 s; never inside (4.22 at the nearest) | made 1,422 s; inactive from 1,423 s; position down to 0.95 | 24,953 at 2,399 s |
| optimised `ucrtbase` | 515 s | 635 s | 2.12 away: inside at 710 s | from 830 s | 9.43 away at 1,048 s; inside 1,080 s; passed 1,086 s | 9.09 away at 1,087 s; inside 1,133 s; passed 1,139 s | 7.07 away at 1,140 s; never inside (4.22 at the nearest) | made 1,142 s; inactive from 1,144 s; position down to 0.82 | 26,165 at 2,399 s |

- No run faulted; each went to its time limit (the image ended itself
  at the limit, exit status 5). The game time stepped back only where
  round 338's runs did (the first level's opening's end, the second
  level, the next level, its scene's end).
- A Linux run (port/play, `campaign.txt` only, 1,500 s) beside the batch
  went to its limit with no fault (frame 12,015); against the optimised
  `ucrtbase` run only the black first frame is the same picture, and of
  10 screens with the same count of lit pixels none is alike.

Batch B (2,700 s, the four images, with the stand and
`--answer-revert`):

| Run | Group 6 set | Inside volume 0 | Volume 3 | The next level | Volume 27 (script 337) | Volume 28 (script 337) | Volume 12 (script 337) | Device 467 | Frames at the end |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| unoptimised `msvcrt` | 528 s | 670 s | 2.31 away: inside at 767 s | from 940 s | 9.43 away at 1,159 s; inside 1,186 s; passed 1,192 s | 9.15 away at 1,192 s; never inside (7.06 at the nearest) | - | - | 13,741 at 2,699 s |
| unoptimised `ucrtbase` | 554 s | 757 s | 2.33 away: inside at 838 s | from 1,009 s | 9.43 away at 1,228 s; inside 1,254 s; passed 1,258 s | 9.18 away at 1,259 s; inside 1,278 s; passed 1,283 s | 14.01 away at 1,328 s; never inside (10.18 at the nearest) | made 1,291 s; inactive from 1,353 s; position down to 0.00 | 18,205 at 2,700 s |
| optimised `msvcrt` | 553 s | 717 s | 2.75 away: inside at 779 s | from 963 s | 9.43 away at 1,183 s; inside 1,202 s; passed 1,208 s | 8.72 away at 1,208 s; inside 1,280 s; passed 1,286 s | 13.80 away at 1,339 s; never inside (10.18 at the nearest) | made 1,296 s; inactive from 1,342 s; position down to 0.00 | 17,918 at 2,700 s |
| optimised `ucrtbase` | 617 s | 797 s | 2.75 away: inside at 860 s | from 1,032 s | 9.43 away at 1,251 s; inside 1,283 s; passed 1,288 s | 9.37 away at 1,288 s; inside 1,344 s; passed 1,350 s | 13.68 away at 1,399 s; never inside (10.19 at the nearest) | made 1,359 s; inactive from 1,403 s; position down to 0.00 | 18,124 at 2,700 s |

- **Script 334's device wait passed in 3 runs of 3 that reached it.**
  The player stood where volume 28's wait passed; the device came 8 to
  10 s later and stayed active, its position ran from 1 to 0 in about 22
  s, and 45 to 53 s after the stand began script 337 waited for any player
  in volume 12 (script function 33 again) and the stand ended. The device
  went inactive only after that, once the walk had begun.
- *Volume 12* (a box 16.53 by 9.41 by 4.24, flat, 13.7 to 14.0 from the
  player): the walk stopped 10.18 or 10.19 from its middle in all three
  runs, against a dark wall straight ahead (one frame looked at), and
  stalled to the limit; the steps aside (to the right only) did not get
  round it.
- *The unoptimised `msvcrt` run* stopped 7.06 to 7.47 from volume 28's
  middle against something on its straight way there, where 15 other
  runs of rounds 338 and 339 walked in; it stalled to the limit. Not
  looked into.
- `--answer-revert` saw no revert (none came) and turned itself off at
  the next level. No run faulted.

Batch C (1,800 s, the two optimised images, batch B's settings with the
device's place, centre and bounding radius and volume 12's box watched):

| Run | Group 6 set | Inside volume 0 | Volume 3 | The next level | Volume 27 (script 337) | Volume 28 (script 337) | Volume 12 (script 337) | Device 467 | Frames at the end |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| optimised `msvcrt` | 524 s | 643 s | 2.14 away: inside at 725 s | from 889 s | 9.43 away at 1,106 s; inside 1,139 s; passed 1,145 s | 9.42 away at 1,145 s; inside 1,192 s; passed 1,198 s | 13.48 away at 1,224 s; never inside (10.19 at the nearest) | made 1,200 s; inactive from 1,228 s; position down to 0.00 | 16,631 at 1,800 s |
| optimised `ucrtbase` | 594 s | 734 s | 2.40 away: inside at 814 s | from 934 s | 9.43 away at 1,150 s; inside 1,178 s; passed 1,184 s | 9.12 away at 1,184 s; inside 1,236 s; passed 1,243 s | 13.71 away at 1,269 s; never inside (10.19 at the nearest) | made 1,244 s; inactive from 1,273 s; position down to 0.00 | 16,211 at 1,800 s |

- The device wait passed again by standing (5 runs of 5 over batches B
  and C): the stand lasted 26 s in both.
- *The device* is a machine with a bounding radius of 14. It comes about
  316 from the player and, as its position runs from 1 to 0 (16 or 17
  s), its centre travels about 280 and stops 32.6 from the player (flat,
  0.6 above the unit's centre), 1.6 from the object's own place. Its
  header's flags went 0x47 (moving), 0x41 at rest (0x2 off), then 0x40
  as the walk to volume 12 began (0x1 off too).
- *Volume 12* lies toward where the machine stops: its box's corner is
  15.4 (flat) from the machine's resting centre and 18.5 from the player,
  14 or 15 degrees off the line to the machine, and 2.6 below the
  player's centre. The walk stops at a wall 10.19 from the box's middle,
  as in batch B. The way down to it is not known.

**Round 340: a search for a way round; volumes 12 and 13 passed; volume
7 and 8 once; two ends by a signal.** Main's source changed (main fc9768e36), so the four
images were linked again from round 339's objects: the same sizes as in
round 339 (9,020,928 and 9,021,440 bytes unoptimised, 5,219,328 and
5,219,840 optimised), 0 names missing. The machine's load was 2 at the
start and 35 to 77 with the runs. No answer on the way to volume 12 had
come from port/play, so the harness looks for it itself.

- *What round 339's records already showed.* Laid out from the player's
  first place in the next level (the unit's centre, read every half
  second), the path goes down 2.0 over four cells (stairs), runs 12 or so
  along that floor through volumes 27 and 28, and stops at a wall;
  volume 12's box spans the heights from 4.6 to 0.3 below the first
  place, so the player stood at a height the box holds. The wait was
  held up by the wall alone, not by a floor.
- *The search* (`--level-cell`, above): a flat grid laid where the
  straight walk stops, every cell open until a step into it fails, the
  cheapest way planned again after each push, each step one push of the
  move stick with no turn of the view.
- *A level set back* (above): the script reads' game time 50 ticks or
  more below the highest read forgets the waits passed, and they are
  read again.

Batch A (2,700 s, six runs: the four images with cells 1.0, the
optimised `msvcrt` image with cells 0.75 and the optimised `ucrtbase`
one with cells 1.5; the search flat, without floors):

| Run (cells) | The next level | Volume 12 | Volume 13 | Volume 7 | Set back | Frames at the end |
| --- | --- | --- | --- | --- | --- | --- |
| unoptimised `msvcrt` (1) | from 925 s | search from 1,226 s: 32 steps, 19 failed; inside at 1,294 s, passed 1,300 s | search from 1,358 s: 28 steps, 20 failed; inside at 1,422 s, passed 1,428 s | search from 1,450 s: 296 steps, 148 failed, 83 cells; under the box at 2,059 s, never inside | none | 19,576 at 2,700 s |
| unoptimised `ucrtbase` (1) | from 962 s | the device wait before it did not pass in the 600 s stand | passed once at 2,413 s, after two set backs | (script 338's, from 1,846 s) 156 steps, 80 failed; 2.45 from its middle at the nearest | 4, from 2,307 s | 18,990 at 2,700 s |
| optimised `msvcrt` (1) | from 1,002 s | search from 1,341 s: 15 steps, 9 failed; inside at 1,382 s, passed 1,388 s | search from 1,433 s: 39 steps, 23 failed; inside at 1,552 s, passed 1,558 s | search from 1,594 s: 204 steps, 95 failed, 63 cells; under the box at 2,012 s, never inside | none | 19,771 at 2,699 s |
| optimised `ucrtbase` (1) | from 958 s | search from 1,266 s: 16 steps, 7 failed; inside at 1,305 s, passed 1,311 s | search from 1,370 s: 27 steps, 14 failed; inside at 1,435 s, passed 1,439 s | search from 1,480 s: 220 steps, 122 failed, 70 cells; under the box at 1,960 s, never inside | none | 19,956 at 2,700 s |
| optimised `msvcrt` (0.75) | from 861 s | search from 1,215 s: 33 steps, 18 failed; inside at 1,290 s, passed 1,296 s | walked in: inside at 1,364 s, passed 1,369 s; again after the set back, 2,008 s | after the set back, search from 2,032 s: 364 steps, 213 failed, 105 cells; under the box at 2,669 s, never inside | 1,388 s (game time 3,830 to 3,180) | 22,001 at 2,699 s |
| optimised `ucrtbase` (1.5) | from 996 s | search from 1,354 s: 15 steps, 7 failed; inside at 1,400 s, passed 1,406 s | search from 1,466 s: 22 steps, 10 failed; inside at 1,531 s, passed 1,537 s | search from 1,568 s: 127 steps, 64 failed, 45 cells; under the box at 1,902 s, never inside | none | 19,187 at 2,699 s |

- **Volume 12's wait passed in 5 runs of 5 that reached it.** The
  straight walk stopped 10.19 or 10.20 from the box's middle as before;
  the search then took 15 to 33 steps (7 to 19 of them failed) and 39 to
  75 s to bring the unit inside, and the wait passed 4 to 6 s later.
- **Volume 13, the wait after it, passed too (5 runs of 5).** After
  volume 12 script 337 sleeps, plays its lines and wakes other scripts
  (the player stood 20 to 39 s), then waits for global 21 or any player
  in volume 13 (script function 5 on function 33; a box 4.55 by 4.65 by
  1.54, 13.2 to 14.5 away). The straight walk stopped 5.8 or 9.6 from its
  middle in 4 runs and walked in in 1; the search took 22 to 39 steps.
- **Volume 7 is the next wait, and it is a floor up.** Script 337 then
  sets four globals, places two groups of actors and waits for any
  player in volume 7 (a box 2.02 by 3.18 by 1.42), the volume script 338
  has waited for since the level began; after it come volume 8 and a
  wait for script function 510 to read 2 or more, then the script ends.
  The flat search brought the unit into the box's footprint in 5 runs of
  5 (127 to 364 steps, 334 to 637 s): not inside, the unit's centre 1.63
  under the box's floor each time. By the unit's heights along the run,
  the player came down 2.0 from its first place by stairs, went along
  that floor through volumes 27 and 28, then down 2.0 more in one cell
  (a drop) to the floor of volumes 12 and 13. Volume 7's heights are the
  middle floor's: the way back up from the lowest floor is what is left.
- *A set back* came in 2 runs. In the 0.75 run the game time fell from
  3,830 to 3,180 ticks 19 s after volume 13's wait passed (a revert to a
  checkpoint); the answer forgot its 4 passed waits, read volume 13's
  wait again and passed it again at 2,008 s. In the unoptimised
  `ucrtbase` run the level went back to tick 12,99x four times from
  2,307 s on, 113 to 145 s apart: the unit did not move at all in the
  24 steps after each (every one failed). Batch B showed why: the steps
  were sized too short after a set back (below). What kills the unit
  there is not looked into.
- *The device wait did not pass in 1 run of 6* (unoptimised `ucrtbase`):
  the player stood 600 s where volume 28's wait passed, at the place and
  with the view the other five runs had (within 1.0 and 4 degrees), and
  script 334's wait stayed. It passed later, while the search for volume
  7 moved the player about. Since then a stand of 75 s or more turns the
  view 40 degrees every 20 s (`LEVEL_STAND_LOOK`).
- No run faulted; each ended itself at its limit (exit status 5).
- A Linux run (port/play, `campaign.txt` only, 1,500 s) beside the batch
  went to its limit with no fault (9,849 frames; the second level's
  start, its look tests unanswered). Against two of the batch's runs
  only the black first frame is the same picture, and of the 12 and 10
  screens with the same count of lit pixels none is alike.

Batch B (3,000 s, six runs: the search with floors, cells 1.0 to 2.0;
still without the look round and the fault record):

| Run (cells) | The next level | Volume 12 | Volume 13 | Volume 7 | Set back | The end |
| --- | --- | --- | --- | --- | --- | --- |
| unoptimised `msvcrt` (1) | from 885 s | search from 1,230 s: 36 steps, 23 failed; inside at 1,324 s, passed 1,329 s | search from 1,369 s: 31 steps, 19 failed; not inside before the first set back, nor after | (script 338's, after a set back) 24 steps of 24 failed, twice | 1,463 s, 1,585 s and 1,710 s (game time 4,367, 4,814 and 4,549 back to 3,249 to 3,260) | 20,036 frames at 3,000 s |
| unoptimised `ucrtbase` (1.5) | from 872 s | search from 1,210 s: 24 steps, 17 failed; inside at 1,274 s, passed 1,280 s | search from 1,332 s: 16 steps, 7 failed; inside at 1,377 s, passed 1,382 s | after the set back, search from 1,414 s: 500 steps, 239 failed, 108 places, the unit up to 0.56 higher; never inside | 1,396 s (4,056 to 3,023) | **ended by the host's signal 11** at 2,638 s, frame 19,447 |
| optimised `msvcrt` (1.5) | from 902 s | search from 1,255 s: 32 steps, 17 failed; inside at 1,339 s, passed 1,345 s | search from 1,397 s: 61 steps, 33 failed; inside at 1,584 s, passed 1,590 s | search from 1,623 s: 525 steps, 248 failed, 116 places, the unit up to 1.00 higher; never inside | none | 23,090 frames at 2,999 s |
| optimised `ucrtbase` (1) | from 1,016 s | search from 1,311 s: 56 steps, 30 failed; inside at 1,412 s, passed 1,417 s | walked in: inside at 1,487 s, passed 1,493 s | search from 1,510 s: 734 steps, 349 failed, 185 places, the unit up to 0.50 higher; never inside | none | 26,804 frames at 3,000 s |
| optimised `msvcrt` (2) | from 893 s | search from 1,243 s: 22 steps, 13 failed; inside at 1,302 s, passed 1,307 s | search from 1,341 s: 19 steps, 6 failed; inside at 1,413 s, passed 1,417 s | after the set back, search from 1,468 s: 169 steps, 77 failed, 33 places; never inside | 1,444 s (4,160 to 3,090) | **ended by the host's signal 11** at 2,041 s, frame 13,238 |
| optimised `ucrtbase` (2) | from 832 s | search from 1,154 s: 19 steps, 13 failed; inside at 1,204 s, passed 1,209 s | search from 1,259 s: 17 steps, 7 failed; inside at 1,306 s, passed 1,311 s; again after the second set back, 1,852 s | after the first set back, search from 1,378 s: 166 steps, 74 failed, 44 places; never inside | 1,338 s (3,941 to 2,708) and 1,828 s (8,997 to 5,025) | 27,838 frames at 3,000 s |

- **Volume 12's wait passed in 6 runs of 6** (19 to 56 steps), 11 of 11
  over both batches; **volume 13's in 5 of 6** (the sixth was set back
  three times before it got in).
- **Volume 7 was not reached with floors either.** The searches gave the
  box as two or three floors above the lowest floor and walked 166 to
  734 steps; the unit never came more than 1.0 above where the search
  began. In the longest (734 steps, 349 failed) it stood in 181 cells of
  1.0, the whole lowest room (a diamond about 14 across, its middle
  raised 0.5), and 79 cells all round it refused a step.
- *Where volume 7 is*, by the unit's places in both batches: at the
  middle floor's height; 2 cells behind the side wall of that floor's
  passage (6 cells in a row along the wall refused a step from the
  passage); 3 cells along from the ledge off which the player drops to
  the lowest room; and its footprint reaches over that room's edge, 2.0
  above its floor. Steps toward it failed from the passage (round 339,
  and batch A's unoptimised `ucrtbase` run: 156 steps, 2.45 from its
  middle at the nearest), from the ledge and from below. Six pictures of
  the lowest room (looked at, then deleted) show a room with a level
  above and no stair in view. Batch B alone read as a box shut in;
  batch C found the stair (below).
- *Set backs* came in 4 runs of 6, seven in all, each to a checkpoint
  (the game time back by 1,033 to 3,972 ticks; the same checkpoint three
  times in one run): the player's unit dies, and the answer never
  fights. After three of them every step of the searches that followed
  failed (24 or 25 of as many, four searches): the walk that carried the
  unit to the checkpoint's place had doubled the learnt size of a free
  walk, so each later push was 2 or 3 reads, too short to move the unit.
  Put right since (above); real runs with it are still to come.
- **Two runs ended by the host's signal 11 with no crash line from the
  start-up** (exit status -11): unoptimised `ucrtbase` at 2,638 s (frame
  19,447) and optimised `msvcrt` at 2,041 s (frame 13,238), both in the
  search for volume 7, their frames coming as before up to the end. No
  run of rounds 328 to 339 or of batch A ended so.

Batch C (2,800 s, six runs, with `--fault-record` and Wine's exception
lines on: the two images that ended by the signal in batch B twice each,
the other two once; the search with floors and the look round; the set
back's fixes and the structure rule came after it began):

| Run (cells) | The next level | Volume 12 | Volume 13 | Volume 7 | After it | Frames at 2,800 s |
| --- | --- | --- | --- | --- | --- | --- |
| unoptimised `msvcrt` (1) | from 851 s | 40 steps, 19 failed; inside at 1,260 s, passed 1,266 s | 27 steps, 14 failed; inside at 1,373 s, passed 1,378 s | search from 1,413 s: 631 steps, 298 failed, 128 places, the unit up to 0.61 higher; never inside | - | 23,108 |
| unoptimised `ucrtbase` (1.5), run a | from 929 s | 22 steps, 11 failed; inside at 1,298 s, passed 1,303 s | 22 steps, 10 failed; inside at 1,409 s, passed 1,415 s | search from 1,443 s: 555 steps, 265 failed, 122 places, up to 1.00 higher; never inside | - | 22,790 |
| unoptimised `ucrtbase` (1.5), run b | from 920 s | 26 steps, 14 failed; inside at 1,325 s, passed 1,330 s | 105 steps, 56 failed; inside at 1,654 s, passed 1,660 s | search from 1,685 s: 317 steps, 157 failed, 68 places, **the unit 2.00 higher; inside at 2,459 s, passed 2,465 s** | **volume 8: inside at 2,493 s, passed 2,498 s**; script 337's last wait from 2,498 s; set back at 2,524 s (game time 19,679 to 18,876) | 22,660 |
| optimised `msvcrt` (2), run a | from 928 s | 21 steps, 11 failed; inside at 1,296 s, passed 1,302 s | walked in: inside at 1,371 s, passed 1,377 s | search from 1,402 s: 503 steps, 215 failed, 74 places, up to 0.67 higher; never inside | - | 21,787 |
| optimised `msvcrt` (2), run b | from 845 s | 25 steps, 13 failed; inside at 1,253 s, passed 1,258 s | 17 steps, 7 failed; inside at 1,353 s, passed 1,359 s | search from 1,391 s: 499 steps, 238 failed, 74 places, up to 0.50 higher; never inside | - | 21,934 |
| optimised `ucrtbase` (1) | from 908 s | 16 steps, 9 failed; inside at 1,273 s, passed 1,278 s | walked in: inside at 1,340 s, passed 1,345 s | search from 1,372 s: 678 steps, 311 failed, 167 places, up to 1.00 higher; never inside | - | 23,067 |

- **Volume 12's wait passed in 6 runs of 6 and volume 13's in 6 of 6**:
  17 of 17 and 17 of 18 over the round's three batches (one run of
  batch A went past volume 12 before the answer read its wait).
- **Volume 7 was reached once (1 run of 6), and volume 8 after it.** In
  the unoptimised `ucrtbase` run b the search, after 317 steps (157
  failed, its shut steps forgotten once), came up 2.0 by a stair 3 cells
  of 1.5 long at the lowest room's edge, right beside the box and
  entered from the room's corner through a gap one cell wide, and stood
  inside volume 7 at 2,459 s (774 s after the search began); the wait
  passed 6 s later. So the box is not shut in: the other searches (17
  runs of 18 that looked for it) did not get into that gap. Script 337 then
  waited for volume 8 (a box 2.00 by 0.80 by 1.33, 9.37 away on the
  upper floor): the straight walk went in, and the wait passed at
  2,498 s.
- **Script 337's last wait** is for the index of the level's current
  structure to be 2 or more (script function 510; script 387 has waited
  for the same since the level began). The answer stood for it 26 s (it
  stands for a thread that goes on without a volume test), then the
  level was set back (game time 19,679 to 18,876) and the answer stood
  to the run's end: the read that found the unit after the set back was
  an old one, inside volume 8, and the next one, at the checkpoint's
  place, looked like a ride. Both are put right since (above: no stand
  for the structure's wait; a set back's move is no ride), on the
  stand-in levels only.
- **No run ended by the signal** (0 of 6; 2 of 18 over the round). The
  fault record was on in all six to the end (the game's process stays in
  the run's own folder) and nothing was written. Wine's exception lines
  were 18 to 24 a run, every one a read of a thread's registers: no
  exception was raised in 16,800 s of play. The place of batch B's two
  ends is still not known.
- The device wait passed in 6 of 6 after 28 to 34 s of standing, so no
  stand was long enough for a look round; one set back came in the
  batch (the one above), where batch B had seven.

**Round 341: a finer search near a box above, the level's table of
structure changes, and the place of the end by a signal.** Main's source
changed (main fe77423b9), so the four images were linked again from
round 340's objects: 9,030,656 and 9,031,680 bytes unoptimised,
5,250,560 and 5,251,072 optimised. The machine's load was 30 to 67 with
the runs.

- *Two names missing at the link, and a fault on the software backend.*
  That main's link leaves 2 names with no definition in each image: the
  two a thread's own variables need, which three variables of
  port/graphics' pixel and raster files use and the Windows start-up of
  that main does not give. The link makes the images all the same. With
  the software backend both C libraries' images then stop 0.3 s into a
  run with the game's data, at frame 1: an access violation reading
  address 0 in the first function of the pixel file that reads such a
  variable (the fog colour held for a queued draw), called from the
  raster file's draw. The Vulkan backend (the harness's default) never
  runs that code: its runs go through the menus into the first level's
  opening as before (2,798 to 2,915 frames in 300 s on the four images,
  0 of 10 presses lost). A run's report now names such names and ties a
  fault in a file that refers to one to them. With scratch forms of the
  two files (the three variables as plain variables: a measurement, not
  a fix) the link has 0 names missing and the software backend plays
  through the menus too (2,999 and 3,028 frames in 400 s, 0 of 10 presses
  lost, no stop). Main took the start-up's support for such variables in
  during the round (main e4d295fde, lane 12's round 293): that main's
  tree, linked in a scratch folder from the same objects, has 0 names
  missing in both images (9,053,696 bytes each), and its software
  backend runs through the menus with both C libraries (2,537 and 2,581
  frames in 300 s, 0 of 10 presses lost, going at the limit).
- *Batch A: round 340's search once more* (six runs of 2,800 s, the
  host's record of a fault and Wine's exception lines on). The next
  level began at 825 to 937 s; volumes 27, 28, 12 and 13 passed in 6 runs
  of 6 (volume 13 by 1,346 to 1,492 s). The search for the stair to
  volume 7 then ran 1,280 to 1,430 s in each (461 to 627 steps, 203 to
  299 failed) and found it in none. No level was set back, no run ended
  by a signal, and Wine's exception lines (18 to 24 a run) were all the
  start-up's own reads of the threads' registers at the time limit.
- *Batch B: the finer search and the structure table* (six runs of 3,000
  s, the same settings):

| image (wide cells) | next level | 27, 28, 12, 13 passed | volume 7 | after it | set backs | the end |
|---|---|---|---|---|---|---|
| unoptimised `msvcrt` (1) | from 948 s | 1,191, 1,220, 1,366, 1,460 s | wide search from 1,486 s: 468 steps; finer from 1,549 s: 339 steps, 165 failed, no way left near the box; never inside | - | none | the time limit, 25,524 frames |
| unoptimised `ucrtbase` (1.5), run a | from 896 s | 1,149, 1,188 s; the device wait did not pass in 600 s; 13 passed 7 times after set backs | script 338's wait for it gone for from 1,788 s: 124 steps, to the set back | - | 10, from 2,240 s, 51 to 81 s apart | the host's signal 11 at 2,843 s, 19,236 frames |
| unoptimised `ucrtbase` (1.5), run b | from 906 s | 1,148, 1,171, 1,275, 1,565 s | finer from 1,628 s: 632 steps, 281 failed, none found in 1,200 s; never inside | - | 1, at 1,604 s | the time limit, 27,849 frames |
| optimised `msvcrt` (2), run a | from 933 s | 1,176, 1,205, 1,315, 1,504 s | finer from 1,580 s: 335 steps, 229 failed, no way left near the box; then the wide search (353 steps in all): inside at 2,898 s, passed 2,903 s | volume 8 passed 2,939 s; then the structure change in volume 0 gone for, 13.32 away at the limit | none | the time limit, 26,227 frames |
| optimised `msvcrt` (2), run b | from 920 s | 1,162, 1,185, 1,295, 1,437 s | wide search from 1,462 s: 356 steps; finer from 1,513 s: 305 steps, 147 failed, no way left near the box; never inside | - | none | the time limit, 24,149 frames |
| optimised `ucrtbase` (1) | from 907 s | 1,149, 1,179, 1,322, 1,420 s | after the set back the wide search from the checkpoint's floor: 523 steps, under the box 2.0 below; never inside | - | 1, at 1,448 s | the host's signal 11 at 2,728 s, 20,631 frames |

- **The level's table of structure changes read in 6 runs of 6**: the
  structure index is 0, and the table has 3 rows (volume, from, to): 0,
  0, 2; then 2, 2, 0; then 4, 0, 3. Script 337's last wait compares the
  index with 2, so the row that passes it is the first: **trigger volume
  0 changes the level's structure from 0 to 2** (a box 4.38 by 2.43 by
  3.61). In the one run that came to that wait (volume 8 passed at 2,939
  s) the answer took that row and walked for the box, 20.76 away; it was
  13.32 away when the run's time ran out 60 s later. Whether the walk
  gets in, and what the game does then, is the next step.
- **The finer search did not find the stair** (0 of the 4 runs that
  began one; the stand-in level's stair is found every time). One run
  got up, by the wide search with cells of 2 after the finer one had
  given up (1 run of 6; batch A 0 of 6; round 340 1 of 18). That run's
  reads show the stair as it is, in the box's own frame (its footprint
  from 0 to 2.02 one way and 0 to 3.18 the other): the lower flight
  begins under the box, 1.3 from its middle, and rises 1.0 over 1.9
  going away from it; a landing; the upper flight comes back beside it,
  1.6 further along the box's long side, up to the box's floor. The
  lowest floor reaches the flight's foot only as a strip under the box,
  entered from its far end. On the other side of the box the floor is
  0.5 higher (the platform), and from there the flight's side is shut.
  All four finer searches began on that platform, stayed on it (no read
  more than 0.03 above it) and never came nearer than 1.4 to the
  flight's foot: the stand-in level's stair is open toward the platform,
  the real one is not. The finer search has to go down off the platform
  at its far end and come back along the strip; its reach (4.5 from the
  box) covers that, its rules did not lead there.
- **Two runs ended by the host's signal 11** (2 of 6; with round 340, 4
  of 30; none in batch A), and this time the host's record was read:
  both the same. Signal 11 with code 128 (a protection fault, not a
  missing page), fault address 0; 72 threads; the faulting thread's
  instruction is in the host's C library, at the same place in both runs
  (0x8e94a into the file): by that file's own symbol table, 0x1a into its
  function that reads a thread's own value for a key, at the instruction
  that reads the thread's block through the segment register the host's
  threads keep it in. So that register did not hold the host thread's
  selector when host code ran on that thread. The thread's stack is a
  range of 8 MB with 8.4 KB in use, the same stack pointer in both runs;
  the other 71 threads were in memory no file backs. No crash line came
  from the start-up and Wine wrote no exception line: the fault never
  reached the program's own handler. Both runs had been set back before
  (10 times and once); the third run that was set back ran to its limit.
  The record keeps none of the process's memory, so the caller is not
  known yet: the faulting thread's registers and whether the thread is
  one the program made or one a host library made are the next reads.
- **Set backs: 12 in 3 runs of 6.** In two runs once, 28 and 39 s after
  volume 13's wait passed. In one run ten times, 51 to 81 s apart: after
  each the wait for volume 13 came again, passed, and the unit died
  again (the answer walked on after every one: 7 of the 10 waits passed
  again, as on the stand-in level). In that run the device wait had not
  passed in 600 s of standing, and script 337 never asked for volume 12.
- *Against the Linux build.* The Linux run (port/play, 1,500 s) drew
  10,122 frames and was going at its limit. Of the frames kept every 10
  s (276 and 151) one is the same picture in both (the first, black); 10
  or 11 screens light the same count of pixels in both, none with the
  same checksum, as in round 340.

**Round 342: a kept way through the level after the second, and what
an end by signal 11 is.** Main's source changed again (main 1af50723c),
so the four images were linked anew: 9,054,208 bytes each unoptimised,
5,273,600 and 5,274,112 optimised, no name missing with either C
library; the link now leaves the stand-in for stop 8 out by itself (the
game's source fills that variable), so the runs name none. The
machine's load was 35 to 110 with the runs.

- *Both backends on the four images* (eight runs of 300 s with the
  game's data, the host's record of a fault and Wine's exception lines
  on): all eight ran to the limit through the menus into the first
  level's opening, 0 of 10 presses lost in each. The software backend
  drew 2,300 to 2,352 frames, the Vulkan backend 1,758 to 1,808. Wine's
  exception lines (31 to 70 a run with the software backend, 14 to 20
  with Vulkan) were all the start-up's own reads of the threads'
  registers at the limit. Round 341's stop of the software backend is
  gone on this main.
- *Batch A: the kept way to volume 12* (six runs of 3,000 s, four
  Vulkan and two software, all four images, the way file, the host's
  record of a fault and Wine's exception lines on). The next level began
  at 658 to 1,212 s. Volume 12's wait was passed by the kept way in the 5
  runs that came to it, 27 to 54 s after the walk began (round 341's
  search: 57 to 106 s in 11 runs). In the sixth the device wait after
  volume 28 did not pass in 600 s of standing (the unit stood at 10.71,
  4.97 in the start's frame; the five that passed stood at 10.03 to
  10.63, 4.10 to 5.24): the way file's stand place answers that from
  batch C on. The hold before volume 13 then showed a fault of its own:
  it stood for one read, and the next read took another script's nearer
  wait (volume 7) for the answer, so no run walked to volume 13 (0 of 5);
  the searches for volume 7 from the balcony found nothing, as in round
  341. Fixed before batch B (a held wait is now the only one gone for).
  The runs did show that global 37 reads 0 again by itself, 1,676 to
  2,235 ticks after global 21 is set, with the player nowhere near the
  door. No run ended by a signal; 7 set backs in 3 runs.
- *Batch B: the whole way* (six runs of 3,000 s, four software and two
  Vulkan, the hold fixed and the file's ways linked):

| image (wide cells, backend) | next level | 27, 28, 12 passed | the hold | 13 | 7 (the stair) | 8 | toward volume 0 | set backs | frames |
|---|---|---|---|---|---|---|---|---|---|
| unoptimised `msvcrt` (1, software) | from 1,076 s | 1,315, 1,335, 1,409 s | 244 s, to the globals' read | 1,731 s, by the way | **1,866 s, by the way** | 1,905 s | the way walked to its end by 1,942 s; the search came 4.5 from the box's middle; set back at 2,214 s | 1 | 20,730 |
| unoptimised `ucrtbase` (1.5, software) | from 990 s | 1,229, 1,264, 1,357 s | 200 s | 1,657 s, by the search (the way left at the drop off the balcony) | the way joined in the room, left at its 11th place; the finer search: 733 steps, none found | - | - | none | 21,117 |
| optimised `msvcrt` (2, software) | from 933 s | 1,171, 1,189, 1,263 s | 235 s | 1,714 s, by the search (the way left at the drop) | **1,828 s, by the way** | 1,873 s | the way walked to its end by 1,909 s; 6.5 from the middle; set back at 1,975 s | 1 | 20,808 |
| optimised `ucrtbase` (1, software) | from 949 s | 1,188, 1,219, 1,291 s | 177 s; 40 to 62 s after each set back | 1,578 s and 7 times more | begun 8 times, each ended by a set back 20 to 55 s after volume 13 | - | - | 8 | 22,805 |
| unoptimised `ucrtbase` (1.5, Vulkan) | from 1,410 s | 1,661, 1,693, 1,800 s | 506 s | 2,528 s and once more | begun twice, each ended by a set back | - | - | 2 | 10,667 |
| optimised `msvcrt` (2, Vulkan) | from 1,391 s | 1,641, 1,706, 1,817 s | 505 s | 2,447 s and once more, by the way | set back once; then **2,958 s, by the way** | begun | - | 1 | 10,990 |

- **The stair to volume 7 was climbed in 3 runs of 6, each time by the
  kept way** (rounds 340 and 341: 2 runs of 30, by the search), 114 to
  139 s after volume 13's wait passed; volume 8 followed in the two that
  had time left. Both of those then took the row of the level's table
  (trigger volume 0 changes the structure from 0 to 2), walked the way
  toward it to its end, and searched on: 4.5 and 6.5 from the box's
  middle at the nearest, then the unit died (about 270 and 66 s after
  the way ended) and the level was set back to the stair's top. The unit has not
  stood in volume 0 yet, so what the level does when its structure
  changes is still not seen. The stretch those two runs walked beyond
  the way's end is in the kept file since (its way to volume 0 now ends
  4.7 from the box's middle).
- **Volume 12 by the way: 11 runs of 11** (batches A and B), and the
  hold held: 6 of 6 in batch B stood on the ramp until both globals read
  as asked (177 to 506 s; the longest two on the slower Vulkan backend,
  under the hold's longest of 600 s).
- **The drop off the balcony.** The way to volume 13 was left at its
  first leg in 4 walks of 8: the leg from the ramp's mouth is a drop of
  2 in height, the place on it was read in mid fall by the run that
  first walked it, and a unit that landed under that place could never
  reach it. The search then found the door each time. Since batch C the
  walk goes on at the next place ahead whose height fits the unit's.
- **The room beyond the door kills the unit:** 11 set backs in 15 entries
  after volume 13's wait, each 20 to 55 s after it (one at 100 s), on
  the first places of the way to volume 7; 4 entries came through. The
  hold does not help there (global 37 read 0 before every entry). The
  answer neither fights nor takes cover.
- **No run of batches A and B ended by a signal** (12 runs, 6 on each
  backend), so the stop's new lines were not met in a real end; they
  were on the scratch runs above (the driver's threads). Wine's
  exception lines (18 to 137 a run) were all the start-up's reads of the
  threads' registers at the limit; every run ended at its time limit, 0
  of 10 presses lost in each.
- *Batch C: the stand place, the drop and the longer way* (six runs of
  3,000 s, four software and two Vulkan, one of the Vulkan runs with the
  driver's own setting for no drawing threads; the harness as it is now):

| image (wide cells, backend) | next level | 27, 28, 12 passed | the device wait | the hold | 13 | 7 (the stair) | 8 | toward volume 0 | set backs | frames |
|---|---|---|---|---|---|---|---|---|---|---|
| unoptimised `msvcrt` (1, software) | from 911 s | 1,145, 1,168, 1,219 s | 18 s | 147 s; 38 to 43 s after each set back | 1,438 s and 5 times more, by the way | begun 6 times, 5 ended by a set back 31 to 72 s after volume 13; then **2,313 s, by the way** | 2,360 s | the way walked to its end by 2,475 s, 4.6 from the box's middle; set back 9 s later | 6 | 23,432 |
| unoptimised `ucrtbase` (1.5, software) | from 813 s | 1,051, 1,074, 1,129 s | 18 s | 133 s | 1,337 s, by the way | **1,511 s, by the way** | 1,570 s | the way to its 7th place, 9.3 from the middle; set back at 1,631 s | 1 | 24,947 |
| optimised `msvcrt` (2, software) | from 889 s | 1,123, 1,140, 1,199 s | 20 s | 148 s | 1,415 s, by the way | the way left on the upper flight (its 28th place); **1,923 s, by the finer search** from under the box | 1,968 s | the way left at its 9th place; the search came 4.6 from the middle; set back at 2,155 s | 1 | 25,630 |
| optimised `ucrtbase` (1, software) | from 881 s | 1,119, 1,151, 1,200 s | 18 s | 136 s; 45 s after the set back | 1,415 s and once more, by the way | set back once, 24 s after volume 13; then the way left at its 28th place; **2,932 s, by the wide search** | 2,968 s | begun at 2,969 s; 13.0 from the middle at the limit | 1 | 26,524 |
| unoptimised `msvcrt` (1, Vulkan) | from 1,074 s | 1,316, 1,336, 1,445 s | 49 s | 405 s | 1,985 s, by the way | **2,155 s, by the way** | 2,214 s | the way left at its 9th place; the search came 4.5 from the middle; set back at 2,480 s | 1 | 14,006 |
| optimised `ucrtbase` (1, Vulkan, no drawing threads) | from 1,991 s | 2,248, 2,330, 2,530 s | 118 s | from 2,575 s to the limit | - | - | - | - | none | 7,574 |

- **The stair was climbed in 5 runs of 5 that came to it** (every run
  but the slow sixth): 3 by the kept way from end to end, 147 to 174 s
  after volume 13's wait passed, and 2 by the search after the way was
  left on the upper flight (three pushes that did not gain on a place
  0.9 away, after three steps back): the unit then stood under the box,
  and from there the finer search found the stair once (206 steps, 351
  s) and the wide search once, after the finer one had given up at its
  1,200 s. Volume 8 followed in all 5, by the way, 37 to 59 s later.
  With batch B: the stair in 8 runs of 11 that reached the room.
- **The device wait passed in 6 runs of 6** with the stand place (18 to
  20 s with the software backend, 49 and 118 s with Vulkan); the unit
  was 0.33 to 0.88 from the place when volume 28's wait passed and one
  push put it there (none in the run that stood within 0.35 already).
- **The drop is passed:** the way to volume 13 was walked to its end in
  11 walks of 11 (batch B: 4 of 8), in 9 of them going on once or twice
  at a place ahead whose height fitted. Volume 12 by the way in 6 of 6
  (17 runs of 17 in the round's three batches, 27 to 81 s after the
  walk began), and the hold held in every run.
- **The room beyond the door:** 6 set backs in 11 entries (24 to 72 s
  after volume 13's wait), 5 of them in one run; with batch B, 17 set
  backs in 26 entries.
- **Volume 0 is not entered yet, and the place kills the unit.** Four
  runs walked for it with time left. One walked the way to its end, 4.6
  from the box's middle, and the level was set back 9 s later; one was
  thrown 8.3 during one push while it walked for the way's 8th place,
  9.3 from the middle, and the level was set back 9 s after that; two
  left the way at its 9th place (a place 1.7 away that three pushes did
  not gain on, three times over; the first run and batch B's two had
  walked that leg), searched on to 4.5 and 4.6 from the middle and were
  set back 90 and 140 s after the search began. The index of the
  level's structure stayed 0 in all four, so what the level does when
  it changes is still unseen.
- **After a set back near volume 0 the answer loses the way.** The
  level goes back to where volume 7's wait had just passed: script 337
  waits for volume 8 again and script 338 for volume 8 or volume 9 (4
  runs of 4). The answer takes the nearer wait, volume 9 (7.3 to 9.6
  away, no way kept, behind a wall), and searches for it to the run's
  end (162 to 524 steps, not found) where the kept way to volume 8
  began beside the unit. A wait
  the file has a way for must go first: the next round's first step.
- **No drawing threads** (the sixth run): the run drew 7,574 frames
  where the other Vulkan run drew 14,006 and the software runs 23,432
  to 26,524, reached the next level at 1,991 s and was in the hold at
  the limit. It ran to the limit like the others; the setting is a way
  to catch a fault of the driver's on the game's thread, at half the
  speed.
- **No run of batch C ended by a signal** (18 runs in the round's three
  batches, 8 of them on the Vulkan backend, none). Wine's exception
  lines (113 to 143 a run with the software backend, 21 and 18 with
  Vulkan) were all the start-up's reads of the threads' registers at
  the limit; 0 of 10 presses lost in each run.
- *Against the Linux build.* The Linux run (port/play, 1,500 s) drew
  5,562 frames and was going at its limit. Of the frames kept every 10
  s (296 and 150) one is the same picture in both (the first, black); 9
  to 11 screens light the same count of pixels in both, none with the
  same checksum, as in rounds 340 and 341.

**Round 343: volume 0 entered and the structure changed, on the
campaign's easiest difficulty; what kills the unit.** Main's source
changed again (main b16a1870b), so the four images were linked anew:
9,120,768 bytes each unoptimised, 5,340,672 and 5,341,184 optimised, no
name missing with either C library. The machine's load was 80 to 105
with the runs. Every run had `--level-way` with the kept file (its ways
to volumes 9, 10 and 0 and the hold on global 19 now port/play's round
403 reading), the host's record of a fault, Wine's exception lines,
`--new-threads`, and (one run a batch) `--script-places`.

- *Batch A* (six runs of 3,600 s: four software runs and one Vulkan run
  with the driver's own setting for no drawing threads, all four images
  and `--difficulty easy`; a sixth software run on the campaign's
  default difficulty):

| image (wide cells, backend, difficulty) | next level | 27, 28, 12 passed | 13 | 7 (the stair) | 8 | volume 0 | set backs | frames |
|---|---|---|---|---|---|---|---|---|
| unoptimised `msvcrt` (1, software, easy) | from 869 s | 27 at 1,127 s; then the way-first fault (below): 1,501 s of search for volume 0 from the first rooms, while the level's own waits for 28, 12 and 13 passed | (passed during the search) | **3,140 s**, by the search after the way was left at its landing (place 55 of 60) | 3,177 s | **the structure index went from 0 to 2 at 3,338 s**, by the way from volume 8 to its end | none | 25,995 |
| unoptimised `ucrtbase` (1.5, software, easy) | from 954 s | 27 at 1,201 s; the same fault | (passed during the search) | **2,898 s**, by the way | 2,929 s | **0 to 2 at 3,050 s**; the unit died there 166 s later while the answer stood; after the set back (the level back to where volume 7's wait passed) a retreat, then **0 to 2 again at 3,409 s** | 1 | 26,938 |
| optimised `msvcrt` (2, software, easy) | from 926 s | 1,168, 1,199, 1,265 s | 1,504 s; set back once 54 s later; again at 1,689 s | **2,123 s**, by the search after the way was left at its landing | 2,169 s | **0 to 2 at 2,395 s** (one retreat on the way, 41 s); then 602 s stood beside the box (below), and volume 15 (script 341's wait) passed at 3,016 s | 1 | 29,097 |
| optimised `ucrtbase` (1, software, easy) | from 945 s | 1,182, 1,201, 1,271 s | 1,476 s | **1,626 s**, by the way | 1,661 s | the way to volume 0 left at its 73rd place (the drop off the upper floor: the unit 1.5 above the place, 3.1 from it); the search for 1,500 s | none | 27,161 |
| optimised `ucrtbase` (1, Vulkan, no drawing threads, easy) | from 2,201 s | 2,464, 2,499, 2,693 s | 3,310 s; set back once 155 s later; again at 3,541 s | begun twice | - | - | 1 | 7,807 |
| unoptimised `msvcrt` (1, software, the default difficulty) | from 929 s | 27 at 1,168 s; the same fault | (passed during the search) | 23 tries, each ended by a set back in the room beyond the door | - | - | 23 | 23,544 |

- **Volume 0 is entered and the level's structure changes** (rounds 340
  to 342: never; the nearest 4.5 from the box's middle). Three runs of
  the four on the easiest difficulty that reached volume 8 walked the
  linked way (volumes 9, 10, then 0: port/play's round 403 route round
  the room's south side) to its end and stood in the box 121 to 226 s
  after volume 8's wait passed; each time the structure index went from
  0 to 2 within 2 s, scripts 337 and 338 ran to their end (338's waits
  for volumes 9 and 10 passed on the way), and three other scripts began
  to wait: for volume 15, for volume 16, and on the structure index
  (back to 0; the same script had waited for 2 before, in a loop). One run passed volume 15 at
  3,016 s. The fourth run left the way at the drop off the upper floor
  (it stood 1.5 above the place below the drop, 3.1 from it, and three
  pushes gained nothing, three times) and searched to its limit.
- **What kills the unit** (`--answer-level` reads the player's unit and
  the other units every second: body and shield, and the units of
  another team within 5, 10 and 20, flat; counts and distances only).
  On the default difficulty the unit died 23 times in the room beyond
  volume 13's door (the run never came through it): 292 hits, a median
  drop of 0.10 of the shield or body a read; at each hit the nearest
  unit of another team was 1.03 away at the median (203 hits of 292
  within 1.5, 254 within 3, none beyond 10), and the three nearest were
  bipeds at every hit. At the last read before each death (9 to 18 s
  before the level reloaded: the game shows the death that long) 3 to
  11 such units stood within 5, the nearest 0.31 to 3.13 away, and none
  of the player's team within 20; in 18 deaths the body was down to
  0.00 to 0.59 with the shield gone, in 5 it was still full (the shield
  0.01 to 1.00) and the unit was dead by the next read. On the easiest
  difficulty the same room set the level back 5 times in 16 entries
  (batches A and B; 4 to 9 units within 5 at the last reads, the
  nearest 0.45 to 1.73 away). After the structure change, beside volume
  0 and on the way to volumes 45 and 16, 15 more deaths in 4 runs: 0 to
  6 units within 5 at the last read, the nearest within 3.4 in 13 (0.26
  to 3.34 away) and 4.54 and 5.27 away in the other two.
  The retreat (back along the unit's own track when the shield falls
  under 0.45) began 21 times on the default difficulty and saved the
  unit once (18 ended by a set back, 2 with no place further back): the
  units follow it at touching distance. On the easiest it began 2 times
  in batch A (both near volume 0, the shield full again after 31 and 41
  s, the unit then walked into the box) and 22 in batch B.
  *A fault of the death's record, found reading these:* the record took
  the newest read with the lowest body, and when the body had not fallen
  in the reads that could be a read made after the level reloaded (the
  checkpoint's own place and units, the same numbers each time). The
  numbers above leave such reads out; since the round's end only reads
  up to the last script read before the set back count.
- **The way-first rule's fault** (found in batch A, fixed before batch
  B): the rule counted the ways linked before a wait's own way, and
  that chain reaches back to the level's first rooms, where a place of
  the upper floor lies 7.7 away behind a wall. So in 3 runs of 6 the
  structure row for volume 0 (another script's wait on the structure
  index) went first as soon as volume 27's wait passed, the way failed
  at once and the search ran its 1,501 s from there. Since batch B only
  the wait's own way counts. Two more faults of the answer after the
  change, fixed with it: it stood 602 s beside volume 0 (script 337's
  thread stays in the list, finished, after its last wait; such a
  thread now ends the stand), and once it went for the row back to
  structure 0 by volume 2, 25.5 away (a row back to a structure the
  answer's own change left is no longer gone for; a set back clears
  that).
- **The campaign's difficulty** (`--difficulty`): one tap up on the
  difficulty screen, 8 s before the script's press there, in each of the
  five runs that asked for it; the reader noted the tap read by the
  game every time. The level's damage shows it: 0 to 39 hits a run on
  the easiest difficulty and 23 set backs in the room on the default.
- **The program's threads** (`--new-threads`): 56 began in each
  software run (57 in the one with `--script-places`), 1 ended, 55 still
  running at the limit; 8 in the Vulkan run with no drawing threads.
  Every stack 8 MB, as port/runtime's round 295 says.
- **The threads' places at each script read** (`--script-places`): 1,683
  requests in the run, 1,682 answered (the last dropped at the end);
  every answered read has the threads' rows. With Wine's exception
  channel on, the start-up's register reads for them give 191 lines a
  request (321,502 in the run, the standard error 193 MB); the other runs
  had 21 to 213 such lines, all the start-up's reads of the threads'
  registers at the limit.
- *Batch B* (six runs of 3,600 s, all `--difficulty easy`: five
  software runs on the four images and one Vulkan run with the driver's
  drawing threads; the way-first rule, the stand and the row back fixed):

| image (wide cells, backend) | next level | 27, 28, 12 passed | 13 | 7 (the stair) | 8 | 9, 10 | volume 0 | after the change | set backs | frames |
|---|---|---|---|---|---|---|---|---|---|---|
| unoptimised `msvcrt` (1, software) | from 915 s | 1,153, 1,171, 1,245 s | 1,490 s | 1,658 s, by the way | 1,707 s | 1,742 s; 10 on the way | **0 to 2 at 1,861 s** | 15 at 1,871 s; the way to 45 left at its 6th place; then 10 set backs on the way to volume 16 | 10 | 22,599 |
| unoptimised `ucrtbase` (1.5, software) | from 895 s | 1,133, 1,150, 1,209 s | 1,420 s and 3 times more (3 set backs in the room) | 2,354 s, by the search after the landing | 2,398 s | 2,438 s; 10 on the way | **0 to 2 at 2,854 s** (the way left at its 75th place, then the search) | 15 at 2,871 s; the way to 45 left at its 6th place | 3 | 23,251 |
| optimised `msvcrt` (2, software, `--script-places`) | from 912 s | 1,163, 1,197, 1,260 s | 1,484 s | script 337's wait not passed (the way left at its 38th place, then 1,540 s of search); script 338's at 3,285 s | 3,335 s | 3,499 and 3,551 s | 7.0 from the middle at the limit | - | none | 22,758 |
| optimised `ucrtbase` (1, software) | from 927 s | 1,164, 1,202, 1,278 s | 1,467 s | 1,878 s, by the search after the way's 39th place | 1,925 s | 1,958 and 2,055 s | **0 to 2 at 2,224 s** | 15 at 2,234 s; the way to 45 left at its 6th place | none | 25,328 |
| unoptimised `msvcrt` (1, Vulkan) | from 1,339 s | 1,589, 1,626, 1,729 s | 2,159 s | 2,624 s, by the search after the way's 38th place | 2,675 s | 2,740 s; 10 on the way | **0 to 2 at 2,950 s**; set back beside the box at 3,113 s; **again at 3,373 s** | 15 at 2,965 and 3,388 s | 2 | 14,753 |
| optimised `msvcrt` (1.5, software) | from 827 s | 1,064, 1,097, 1,156 s | 1,344 s | 1,727 s, by the search after the landing | 1,754 s | 1,785 and 1,866 s | **0 to 2 at 1,945 s**; set back on the way to 45 at 2,522 s (to volume 8's wait); **again at 2,852 s** | 15 at 1,958 and 2,860 s; the way to 45 left at its 6th place | 2 | 25,562 |

- **The structure changed in 5 runs of 6** (154 to 456 s after volume
  8's wait passed; twice more after a set back); with batch A, in 8
  runs of the 10 on the easiest difficulty that reached volume 8, and
  no run went for volume 0 from the first rooms again. Volume 15 passed
  in every run after the change, 8 to 17 s later. The answer stood for
  no finished thread and went for no row back to structure 0.
- **The next stop: the way to volume 45.** After volume 15 script 341
  waits on two reads of the script function 326 and then on volume 45 (port/play's round
  403: until neither the player nor a group is in it, behind a door
  that opens beside a raised landing). The kept way to it was left at
  its 6th place in 5 walks of 5: the unit stood 0.81 to 0.88 below the
  place, 0.9 from it, and three pushes gained nothing, three times (the
  place is on the second ramp up to the landing). After it
  one run went for script 344's volume 16 (12.6 away, no way kept) and
  was set back 10 times on the way (2 to 4 units of another team
  within 5 at 9 of the 10 last reads).
- **The stair's landing** (place 55 of the way to volume 7, or 38 and 39
  when joined further on) still sends 5 of 6 runs to the search, which
  finds the stair in 262 to 376 s (once only after 1,729 s).
- **No run ended by a signal** (12 runs, 2 on the Vulkan backend); every
  run ran to its time limit, exit status 5, 0 of 10 presses lost in each.

**Round 344: past volumes 45, 16 and 46 into volume 2, with both C
libraries; the answer fights.** Main's source changed again (main
3e077b11d), so the four images were linked anew: 9,120,768 bytes each
unoptimised, 5,340,672 (`msvcrt`) and 5,341,184 (`ucrtbase`) optimised,
no name missing with either. The machine's load was 58 to 118 with the
runs. Every run had `--level-way` with the kept file, `--new-threads`,
the host's record of a fault and Wine's exception lines; the harness was
changed between the batches, so each says what it had. Sixteen runs in
all: fourteen software runs on easy or on the default difficulty as
named below, one more that crashed, and one Vulkan run.

- *Batch A* (3,600 s, five software runs and the Vulkan one, all easy;
  the ways past the change, the fight and the wait to be out, new):

| image | volume 7 (the stair) | 0 (the structure 0 to 2) | 45 | 16 | 46 | set backs | frames |
|---|---|---|---|---|---|---|---|
| unoptimised `msvcrt` | 1,603 s | 2,562 s | not asked for: stood 602 s on a squad's count, then for 16 | left at the 41st place, a wall not open yet | - | none | 23,996 |
| unoptimised `ucrtbase` | 1,672 s | 2,418 s | **2,632 s** | **3,014 s** | **3,596 s** | none | 24,772 |
| optimised `msvcrt` (`--script-places`) | 1,619 s | 2,601 s | left at its 8th place, the ramp's rail | - | - | none | 23,876 |
| optimised `msvcrt`, a second run | 1,583 s | 2,189 s | **2,393 s** | **2,799 s** | **3,239 s** | none | 23,633 |
| optimised `ucrtbase` | 1,557 s | 2,083 s | left at its 16th place after 4 falls off the ramp | - | - | none | 26,747 |
| optimised `ucrtbase` (Vulkan, no drawing threads) | - (volume 12 at 3,224 s) | - | - | - | - | none | 6,053 |

- *Batches B, D, E and F* (3,500 to 5,400 s; a jump at a push that
  gained nothing in B, only once stuck since D; the walk to a squad's
  last enemy and the mended ways to 9 and 45 since D; a wait gone for
  again since E):

| image, difficulty | 7 | 0 (the structure 0 to 2) | 45 | 16 | 46 | 2 (the structure 2 to 0) | set backs | frames |
|---|---|---|---|---|---|---|---|---|
| B: unoptimised `ucrtbase`, easy | 2,304 s | the way left at its 87th place | - | - | - | - | none | 35,941 |
| B: optimised `msvcrt`, easy | - | - | - | - | - | - | **a crash at 1,929 s** (below) | 10,999 |
| B: optimised `ucrtbase`, easy | 2,062 s | 2,663 s | 2,787 s, twice more after set backs | 4,002 s | 4,220 s | **5,139 s** | 6 | 33,057 |
| D: unoptimised `msvcrt`, easy | 1,645 s | 1,958 s | 2,167 s | 2,432 s | 3,064 s | **3,936 s**, 8 times more after set backs | none until volume 2, then 9 | 30,451 |
| D: optimised `ucrtbase`, easy | 1,726 s | the sill on the way to 9 not passed (the jump's first limit) | - | - | - | - | none | 32,411 |
| D: optimised `msvcrt`, easy | 1,776 s | 2,336 s | 2,425 s | 2,816 s | 3,432 s | stood from 3,715 s (a fault of the answer, below) | none | 31,539 |
| D: optimised `msvcrt`, default | 1,697 s | 2,129 s | 2,278 s | 3,190 s | **3,510 s** | no place of the way within 4 of the unit (4.29) | 4 | 32,467 |
| E: unoptimised `ucrtbase`, easy | 2,078 s | 2,584 s | 2,775 s | 3 set backs on the way | - | - | 4 | 23,292 |
| F: optimised `ucrtbase`, easy | 1,630 s | 2,104 s | stood 602 s on a squad's count, then for 16 | 3 set backs on the way | - | - | 3 | 21,515 |
| F: optimised `msvcrt`, default | 1,800 s | 2,696 s | 2,813 s | 3 set backs on the way | - | - | 5 | 21,017 |

- **The furthest point: past volume 2, with both C libraries.** The
  index goes back to 0 there, scripts 341 and 344 end, and four new
  scripts wait for volumes 43, 17, 18 and 32 (the start-up script for
  the structure 3). The unoptimised `msvcrt` run came there with no set
  back at all, 2,774 s after its first wait passed, and was then killed
  9 times in a row in the room beyond, 54 to 143 s after each entry. The
  optimised `ucrtbase` run lived 261 s there to its limit, through a
  fight of 10 bursts that left it a body of 0.26, and its search came to
  the east edge of volume 43's box (22.16, -44.49, the floor 7.0 below
  the start; the other run was there once too). The answer had gone for volume 17, whose middle
  is nearer but whose box is 2.5 above: port/play's round 404 reads the
  scripts' order as 43, 42, a door, then 17. The kept file now has that
  walk as a way to volume 43, which puts it first; no run has used it.
- **The way to volume 45** (left in 5 walks of 5 in round 343): 5 walks
  of 5 on the mended way to its end (batches D, E and F). A wait to be
  out of it passed in 8 runs of the 12 whose structure changed.
- **The way to volume 16**: passed in 6 runs. Of its 18 walks in batches
  D, E and F 3 came through, 12 ended in a set back, 1 was left and 2
  were going at the limit. **The deaths** (31 set backs in 6 runs of the
  16): 14 on that way, at x 30 to 38, y -24 to -20, 9 in
  the room past volume 2, 3 at volume 45's door, 3 in the room beyond
  volume 13's door, 1 each on the ways to 10 and 0. The default
  difficulty is no longer stopped at volume 13's door (23 deaths in 23
  tries in round 343): 2 runs of 2 came through it at the first try.
- **The stair's landing and the sill.** The stair to volume 7 was
  climbed by the way in 14 of the 18 walks (3 ended in a set back, 1 was
  left, in batch B). The way off the upper floor to
  volume 9 has a low sill at its edge: all 5 walks of batch A stood
  there (the way had been moved to one side of it), 7 of 8 passed in
  batches D, E and F with the way back where round 343 had it and the
  jump.
- **A crash of the game's own code** (batch B, optimised `msvcrt`, at
  1,929 s, frame 10,999): an access violation reading 0x840b5d8c at
  `function_1bed40`+0x33 (src/unknown_1be9e0.cpp), called from
  `joint_deactivate` (src/unknown_26e370.cpp) in an actor's update. The
  address is record 0xffff of the array it reads: the actor's
  `prop_index` was "none". Once in 16 runs. The harness did not cause
  it and cannot step round it.
- **No fault with the driver's drawing threads off** (`LP_NUM_THREADS=0`,
  the port/graphics lane's question): the Vulkan run went to its limit
  with no crash line, 6,053 frames.
- *A fault of the answer, found in batch D and fixed after the last
  batch began*: once script 344 waited for the structure to go back, one
  run stood its last 1,285 s, since a script of the level before had been
  noted at a volume's wait (above, the way back to a structure). So were
  the 4.0 within which a way was joined (two walks found theirs 4.04 and
  4.29 away). Both are checked on the stand-in level only.
- **Side by side with the Linux build** (port/play's run, 1,500 s, frame
  6,405): 8 to 10 screens light the same count of pixels in both, none
  with the same checksum; the first, black frame is the same picture.

**Round 345: volumes 43 and 42 passed and the doors past them open, with
both C libraries.** Main's source changed again (main 54e1c3cf8), so the
four images were linked anew: 9,179,136 (`msvcrt`) and 9,180,160 bytes
(`ucrtbase`) unoptimised, 5,399,552 each optimised, no name missing with
either. The machine's load was 93 to 250 with the runs. Every run was a
software run on easy with `--level-way` and the kept file,
`--new-threads`, the host's record of a fault and Wine's exception lines;
the harness was changed between the batches, so each says what it had.

- *Batch A* (5,000 s, unoptimised): round 344's last form, its late fixes
  run for the first time. *Batch B* (5,400 s, optimised): the weapons, the
  run ways, the hunt judged by distance, the ways to 43 and 42 new.
  *Batch C* (5,400 s): the shorter settle. *Batch D* (5,400 s): `after 16`
  and `onward 15 45`, the units read 4 times as often. *Batch E* (4,700 s):
  the way file read again when it changes, a blow with a burst after it.
  *Batch G* (3,300 s): away from an enemy with a shield, the last form.

| image | 12 | 0 (the structure 0 to 2) | 45 | 16 | 46 | 2 (the structure 2 to 0) | 43 | 42 | set backs | frames |
|---|---|---|---|---|---|---|---|---|---|---|
| A: unoptimised `msvcrt` | 1,416 | 2,486 | 2,618 | 4,606 | - | - | - | - | 4 | 22,903 |
| A: unoptimised `ucrtbase` | 1,311 | 2,208 | 2,339 | 2,916 | 3,154 | 3,732 | 4,037 | 4,126 | 1 | 28,187 |
| B: optimised `msvcrt` | 1,613 | 2,669 | 2,902 | 3,337 | 3,712 | 4,390 | 4,419 | 4,518 | 1 | 22,203 |
| B: optimised `ucrtbase` | 1,550 | 2,556 | 2,685 | 3,045 | 3,261 | 4,697 | 4,836 | 5,082 | 3 | 22,315 |
| C: optimised `msvcrt` | 1,684 | 2,623 | - | 5,274 | - | - | - | - | 0 | 21,478 |
| D: optimised `msvcrt` | 1,653 | 2,704 | 2,923 | 3,737 | 4,559 | - | - | - | 1 | 16,386 |
| D: optimised `ucrtbase` | 1,748 | 3,168 | 3,336 | 4,069 | 5,268 | - | - | - | 0 | 16,395 |
| E: optimised `msvcrt` | 1,958 | - | - | - | - | - | - | - | 1 | 9,508 |
| E: optimised `ucrtbase` | 1,918 | 4,326 | - | - | - | - | - | - | 0 | 9,910 |
| G: optimised `msvcrt` | - | - | - | - | - | - | - | - | 0 | 6,836 |
| G: optimised `ucrtbase` | 2,948 | - | - | - | - | - | - | - | 0 | 6,591 |

- **The furthest point: volume 42 passed and the doors past it open, with
  both C libraries.** Batch A's `ucrtbase` run came to volume 43 by the
  search (the old way's last place, a face 0.5 high, does not let a jump
  over it either) and to 42. Both runs of batch B came by the new ways, at
  a run: 43 in 12 to 29 s from volume 2 (4 walks of 5, one ended in a set
  back), 42 in 28 and 40 s. Script 346 then opens two doors and waits for
  volume 17, which nobody reached.
- **The way to volume 16** (12 set backs in 18 walks in round 344's last
  batches): 5 walks of 7 came through in batches B to D, where it is run,
  1 was set back and 1 went too early and stood at the wall. With
  `after 16` (batch D) both walks came through at the first try, with
  neither wall nor blast.
- **After volume 15** (`onward 15 45`): the stand ended 6, 9 and 25 s
  after the walk to the squad's door began (batches D and E), against
  603 s in batch C. The walk had passed only 2 to 5 places by then, so the
  squad may have come to its end by itself.
- **The set backs**: 11 in 11 runs (31 in 16 in round 344), 3 of them at
  volume 45's door, 3 in the room past volume 2 (6 entries, 3 runs; the
  other two runs lived 1,270 and 1,011 s there to their limits). In 7 of
  the 11 the last read has a full body and an enemy within 1.1.
- *The last form has no fight behind it.* Batch G began at a load of 249:
  its games drew 6,836 and 6,591 frames in 3,300 s, one came to volume 12,
  and neither met an enemy it fought. So the walk away from an enemy with
  a shield is checked on the stand-in level only, and so are the way to
  volume 17 and the order of two ways, made after it began.
- *The load sets the pace.* Volume 12 came at 1,311 to 1,748 s in batches
  A to D, 1,918 and 1,958 s in E and 2,948 s in G. The shorter settle
  shows no gain: less 0.15 s a read, two pushes of a way are 1.75 to
  1.90 s apart with it (batches C and D) and 1.65 to 1.95 s without it.
- **Side by side with the Linux build** (port/play's run, 1,500 s, frame
  4,617, against batch A): 10 and 9 screens light the same count of pixels
  in both, none with the same checksum; the first, black frame is the same
  picture.
- No crash and no end by a signal in the 11 runs; round 344's crash did
  not come again.

**Round 346: volumes 17 and 41 passed with both C libraries and 40 with
one, runs begun from a kept save, and what stops the unit there.** Main's
source is round 345's (main 54e1c3cf8), so the optimised images are that
round's, 5,399,552 bytes each, no name missing. Every run was a software
run on easy with `--level-way`, `--new-threads`, the host's record of a
fault and Wine's exception lines. The load was 184 to 233 as the first
runs began, 119 to 138 for most of the later ones and 60 to 100 at the end.

A third image, for scratch use only, draws on every tenth presented frame
and leaves the rest of the game as it is (one file of port/graphics in a
scratch form, `--windows-source`; the report says so at its top). The game's
own thread takes about 26 ms a frame; the 16 drawing threads take 8 to 10 s
of processor time. So this image shows 10 to 15 frames a second in the
level where main's shows about 1.2 at that load, and a way that takes half
an hour with main's image is tried every 100 s.

| run, image | begun from | 45 | 16 | 2 (the structure 2 to 0) | 43 | 42 | 17 | 41 | set backs | frames, seconds |
|---|---|---|---|---|---|---|---|---|---|---|
| B: main's `msvcrt` | start-up | 4,911 | 5,574 | - | - | - | - | - | 0 | 15,293, 6,251 |
| E: main's `msvcrt` | before 2 | | | 1,797 | 1,941 | - | **2,280** | - | 2 | 5,534, 2,507 |
| G: scratch `ucrtbase` | before 2 | | | 371 | 461 | 483 | **784** | - | 2 | 12,361, 1,173 |
| H: scratch `ucrtbase` | before 2 | | | 459 | 476 | 761 | **841** | - | 6 | 16,327, 1,375 |
| I: scratch `msvcrt` | past 2 | | | 230 | 481 | 504 | **583**, 810 | - | 6 | 14,602, 1,118 |
| M: scratch `msvcrt` | past 2 | | | 589 | 360 | - | - | - | 3 | 10,584, 803 |
| N: scratch `ucrtbase` | before 45 | 353 | 518 | - | - | - | - | - | 1 | 12,197, 706 |
| O: scratch `msvcrt` | past 2 | | | 237 | 326 | 397 | - | - | 6 | 12,497, 769 |
| P: scratch `ucrtbase` | before 45 | 272 | 504 | - | - | - | - | - | 0 | 6,114, 586 (a crash) |
| T: scratch `msvcrt` | past 2 | | | 263 | 320 | 374 | **399**, 672, 775 | **806** | 8 | 21,650, 1,201 |
| U: scratch `ucrtbase` | before 45 | - | - | - | - | - | - | - | 0 | 12,179, 686 |
| W: main's `ucrtbase` | past 2 | | | 291 | 301 | 467 | **341**, 515, 820 | - | 3 | 5,237, 961 |
| X: scratch `ucrtbase` | past 2 | | | 272 | 442 | 460 | **341**, 491 | **510**, and 40 at **528** | 1 | 6,042, 540 |
| Y: scratch `msvcrt` | past 2 | | | 251 | 264 | 272 | **305**, 450 | - | 3 | 9,363, 540 |

Twelve more runs were ended by hand after 3 s to 59 min, to make room or to
go on with newer code. Two of them (Q and S, main's `ucrtbase`) passed volume 2
at 365 and 407 s and then set off for volume 4 by mistake, the reason for
the rule above that no structure row is gone for just after a wait.

- **Volume 17** passed 15 times in 8 runs, with main's own image and
  both C libraries (E and W) and with the scratch image and both. **41 and
  40** are walked with the scratch image only so far: 41 with both
  libraries (T and X), 40 with `ucrtbase` (X, which was at the 5th place of
  the way to 39 when its time ended). The
  stair is the one at the landing's south end, whose places port/play's
  round 405 had walked.
- **After 17 the unit stood, and died.** Its script ends with that wait, so
  no stand opened and no way was walked; 4 units were killed 8 to 31 s
  later, up to 8 enemies within 9 of them. The way on is now begun in the
  box (`onward 17 41 0`, above).
- **Two doors past 17** are not in the collision mesh: one across the way
  east at x 21.4, one at the end of the west walkway, at about (17.5,
  -53.4). The first let run T's units through 11 and 6 s after the wait
  and run W's after 63 s, nearly dead by then; it held run Y's until it
  was dead, 13 s, and stood open to run X's at once. What opens it is not
  known. The first of T's two was killed just behind it; the second, and
  X's, walked on into volume 41, the shield gone or nearly.
- **Two other ways to 41** were tried in the last runs (W, X, Y): down the
  west walkway, held at (17.50, -52.85), and from there east, held at (20.3,
  -50.5) twice. The mesh has a whole way down that walkway into the box, so
  something not in it stands there. A unit on that walkway got its whole shield back in 7 s.
- **A corner cost the rest.** In these walks the unit stood 5 to 12 s, or
  for good, 0.6 short of one place of the way up: the place lay behind the
  corner of a wall. The walked tracks show it, and the file's places go
  round it now, and round the foot of 42's slope, which stopped a unit too.
- **From volume 2 to 17 without a stop**: 2, 43, 42 and 17 at 350, 359, 374
  and 399 s in run T, and 2 to 17 in 50 s in run W with main's image, once
  each box's way on is begun in it. Before, a fight of up to 60 s began in each
  box, though the room's squads cannot die then.
- **The stand after 16** is the other script's now: in run P the answer
  stood for script 344, hunted its squad by a planned way, and met round
  344's crash 80 s later. Run U stood for script 341's squad to its end,
  686 s: it was begun from a save before 45, had not seen volume 15 pass,
  and so never set off for the door the squad is behind.
- **Round 344's crash came again**, once in this round's runs: run P, 586
  s, an access violation reading 0x8427e18c at `function_1bed40`+0x33
  (src/unknown_1be9e0.cpp), called from `joint_deactivate` and
  `actor_behavior_current_update48`; the same place, callers and part of
  the level (the squads past volume 16).
- **The planner** has a whole way from 17 to every volume after it, in the
  order the level asks for them: 41 (9.2 long), 40 (8.7), 39 (11.3), 18
  (11.4), 24 (4.2), 19 (6.6), 20 (6.6), 32 (12.4), 34 (10.7), 35 (6.3) and
  4 (26.4). It does not know the doors.
- **Saves** cross between the images, the libraries and the two builds: a
  save of the Linux build's run loads in the Windows image. `--save-at`
  takes a run back to its last checkpoint, here to just before volume 2
  (T lost its places past 17 and past 41 by it).
- **The set backs**: 0 in run B, whose unit backs away from an enemy with a
  shield (round 345's last form) and came by volume 45's door and to 16
  alive; 40 in the 10 runs past it, most of them by one stroke of an enemy
  within 0.9 or by the fire of two in 43's room.
- **Side by side with the Linux build** (port/play's run, 1,500 s, frame
  8,090, against runs B and W): 9 screens light the same count of pixels in
  B and in it, none with the same checksum; the first, black frame is the
  same picture. Run W's 96 kept frames: 6 under the same number,
  3 such screens, the same one picture.

**Round 347: from volume 2 to volume 29 with both C libraries on main's
own image, past the level's next change of structure, and on to
volumes 21, 31, 26 and 22 and the level's last fight.** Main's source
is that of 2bbe27f71; both optimised images link with no name missing
(5,403,648 bytes with `msvcrt`, 5,404,160 with `ucrtbase`). Every run was a
software run on easy with the settings of round 346, and the scratch image,
which draws every tenth presented frame, is built as there. The load on the
32 processors was 39 to 103. The runs that got furthest (each number is
the run second at which the unit was first in the box):

| Run | Begun from | Volumes passed (run seconds) | Set back | Frames, end |
| --- | --- | --- | --- | --- |
| B, main's image, `msvcrt` (load 40) | start-up | 12 (1,483), 0 (2,251), 45 (2,325), 16 (2,605), 46 (2,917), 2 (3,264), 43 (3,271), 42 (3,290), 17 (3,332), 41 (3,347), 40 (3,359) | 2 | 22,238; 3,491 s |
| B, main's image, `ucrtbase` (40) | start-up | 12 (2,111), 0 (2,932), 45 (2,995), 16 (3,222), 46 (3,360) | 0 | 22,180; 3,876 s |
| G, main's image, `ucrtbase` (56) | past 46 | 2 (488), 43 (492), 42 (501), 17 (526), 41 (580), 40 (600), 39 (672), 18 (701), 24 (716), 19 (729), 20 (748), 32 (805), 34 (841) | 0, then 1 after its save | 9,408; 1,254 s |
| J, main's image, `msvcrt` (76) | before 2 | 2 (468), 43 (480), 42 (494), 17 (573), 41 (617), 40 (653), 39 (855), 18 (959), 24 (1,040), 19 (1,065), 20 (1,101), 32 (1,148), 34 (1,184), 35 (1,234), 4 (1,371) | 0 | 6,738; 1,514 s |
| M, main's image, `ucrtbase` (83) | in 32 | 34 (313), 35 (537), 4 (597), 29 (613) | 3 | 6,081; 1,104 s |
| N, scratch image, `msvcrt` (83) | in 32 | 34 (265), 35 (299), 4 (347), 29 (363) | 0 | 8,941; 597 s |
| P, main's image, `msvcrt` (78) | at 4 | 29 (335), 23 (549), 21 (988), 31 (1,660), 26 (1,755), 22 (1,795) | 4 (3 before 31's way was mended, 1 in the last fight) | 11,044; 2,082 s |
| R, main's image, `ucrtbase` (86) | past 21 | 31 (459, 669, 943), 26 (1,028), 22 (1,065) | 5 (1 by the door, 3 on the arm or at its foot, 1 in the last fight) | 6,879; 1,280 s |
| S, main's image, `msvcrt` (93) | past 22 | none: 3 enemies gone in 84 bursts | 3 | 5,329; 1,324 s |
| T, main's image, `ucrtbase` (93) | past 22 | none: 7 enemies gone in 74 bursts, the script's first wait there passed | 4 | 5,776; 1,362 s |
| U, main's image, `ucrtbase` (72) | past 21 | 31 (384), 26 (525) | 0 | 2,853; 600 s |

- **Main's own image walks the whole line now.** In round 346 it had come to
  volume 17. Run G (`ucrtbase`) went from volume 16 to the lock at 34 in one
  life, 451 s; run J (`msvcrt`) from volume 2 to 4 in one, 903 s, with the
  game drawing 4 to 5 frames a second; run M (`ucrtbase`) from 32 to 4 and
  29. So 41, 40, 39, 18, 24, 19, 20, 32, 34, 35 and 4 are passed with
  both C libraries.
- **One run from start-up** (B, `msvcrt`) came to 40, at 3,359 s; round
  346's best was at volume 16 after 5,574 s. The other (B, `ucrtbase`) came
  to 46 with no set back and then stood 361 s, held off by the file's own
  line for volume 16 (fixed, above).
- **The structure's index went from 0 to 3** as the unit stood in volume 4
  (N, J and M), a row of the level's table no Windows run had reached. Then
  scripts 373 and 376 wait for volumes 29 and 21, as port/play's round 407
  read from their bodies.
- **The door before 21 opened, and what lies past it.** Run P
  (`msvcrt`) fought round 29 until the door read open, at 516 s, and passed
  21 at 988 s. The hall past it held it for 11 minutes: the file's way to 31
  ended after four places, 23 from the middle of 31's box, and the unit
  was killed there three times. With the way carried on over the arm of the
  big gun (the way port/play's round 407 planned) it passed 31, the
  lift at 26, and 22 at the lift's lower end, all in one life of
  212 s. Run R (`ucrtbase`), begun from P's save past 21, did
  the same at 943, 1,028 and 1,065 s, at its third crossing.
- **The arm moves.** P's unit went down by 4.7 with it, at the same spot, and
  came up again within 22 s; R's went up and down with it for three minutes
  of its second crossing, its way lost while the arm was down (mended,
  above). Run U, with that mended, crossed it in its first life, its way
  on begun as it came into 31's box, and was on the lift 140 s later.
- **The level's last fight is not won.** Script 387 waits until no more than
  4 of the last group live, then until none does, and the level ends some
  steps later. Ten lives were spent on it: nine ended in a set back after 164
  to 397 s (P 1, R 1, S 3, T 4), and S's fourth was ended by hand after 390
  s. T's fourth brought the group down to 4, at 1,246 s, and was set back
  75 s later. Up to 6 enemies stand within 9 there, and their shields come
  back while the unit steps back to mend its own.
- **What held round 346's units at x 21.4 is an opening in a wall** and no
  door (above). With the way through its middle, G's and J's units went
  through with no failed push; the third unit that came there with that way
  (I's) was killed 11 s after it entered 17's box. With the leg as it was
  before, E's two stood at the opening's side for 40 s, then came through,
  and for 40 s until killed.
- **Real doors, waited for.** Two stand one behind the other on the leg after
  39's stair (objects 308 and 299), each opening only for a unit beside it.
  G's was through 12 s after it first met the shut one, J's, with a fight
  there, 99 s; the pushes that failed there were not counted. The lock's
  outer door stood open for every unit that came.
- **The jumps.** The one before 39 was up at the second try (from 1.37) in G and
  at the third (1.30) in J; tries from 1.45, 1.47 and 1.26 were not. The one
  before 24 was up at the third in both, from 0.96 and 1.05; the first two,
  from 1.16 to 1.40, gained 0.12 to 0.23 each. So its run-up place is about 0.2 too far off.

**Round 348: the level's last fight won with both C libraries, its end
seen, and the next level's first minutes, on main's own image.** Main's
source is that of 61595cff5; the optimised images are 5,733,888 bytes with
`ucrtbase` (no name missing) and 5,733,376 with `msvcrt` (one missing: a C
maths call the compiler makes of a power of two in port/graphics, below).
The scratch image of rounds 345 to 347 is gone: main's own start-up takes
`HALO2_PORT_DRAW_FRAMES=N` now (one frame in N drawn), given with `--env`.
"1 in 11" in the table is a run with it, about one game tick a frame, as a
player's console runs; "all" is a run that drew every frame, 9 to 17 ticks
a second here. Software runs on easy, load 45 to 105 on the 32 processors;
each number is the run second the unit was first in the box.

| Run | Drawn | Begun from | Volumes (run seconds) | Set back | Frames, end |
| --- | --- | --- | --- | --- | --- |
| D, `ucrtbase` (load 75) | all | start-up | 12 (1,160), 0 (2,611), 45 (2,691), 16 (3,102) | 0 | 25,269; 3,923 s |
| K, `msvcrt` (85) | all | start-up | 12 (1,683), 0 (2,343), 45 (2,404), 16 (2,807) | 1 | 18,186; 3,632 s |
| E, `ucrtbase` (92) | 1 in 11 | start-up | 12 (1,035), 0 (1,851) | 0 | 32,308; 1,988 s |
| F, `msvcrt` (93) | 1 in 11 | start-up | 12 (1,168), 0 (2,140), 45 (2,287) | 3 | 36,422; 2,296 s |
| N, `ucrtbase` (105) | 1 in 11 | past 16 | 46 (530), 2 (711), 43 (718), 42 (726), 17 (781), 41 (806), 40 (820), 39 (902) | 2 | 14,653; 1,301 s |
| R, `ucrtbase` (73) | 1 in 11 | before 2 | 2 (301), 43 (305), 17 (364), 41 (378), 40 (388), 39 (662) | 1 | 11,716; 786 s |
| X, `ucrtbase` (65) | 1 in 11 | past 17 | 41 (415), 40 (423), 39 (439), 18 (457), 24 (466), 32 (508), 34 (656), 35 (797), 4 (828), 29 (835), 21 (1,209), 31 (1,235), 26 (1,270), 22 (1,441), the last fight won (1,717), the next level (1,906) | 3, none after 34 | 41,449; 2,246 s |
| Y, `msvcrt` (65) | 1 in 11 | past 17 | 41 (321), 40 (330), 39 (358), 18 (375), 24 (389), 35 (724), 4 (751), 29 (763) | 8, 7 of them in the room of 29 | 47,268; 2,320 s |
| AA, `ucrtbase` (65) | 1 in 11 | start-up | 12 (969), 13 (1,069), 0 (1,450), 16 (1,612), 46 passed (1,853), 2 (2,070), 43 (2,075), 17 (2,117), 41 (2,134), 40 (2,143), 39 (2,368), 18 (2,390), 24 (2,405), 4 (2,604), 29 (2,619) | 5: one before 2, one past 40, three past 29 | 66,419; 3,350 s |
| BB, `msvcrt` (65) | 1 in 11 | X's save in the next level | none: the answer did not begin there (mended) | 0 | 10,176; 465 s |
| CC, `msvcrt` (61) | 1 in 11 | X's save, past 21 | 31 (286), 26 (310), 22 (319), the last fight won (930), the next level (939) | 3, all in the last fight | 20,131; 1,038 s |
| DD, `msvcrt` (65) | all | X's save in the next level | none: 64 s of play there | 0 | 2,251; 373 s |
| EE, `ucrtbase`, Vulkan (98) | 1 in 11 | the same | none: 148 s of play there | 0 | 3,719; 293 s |

- **The last fight.** Run X (`ucrtbase`) came to volume 22 at 1,441 s and
  had won at 1,717 s, in the first life it spent there; run CC (`msvcrt`),
  begun past 21 on X's save, won at 930 s in its fourth life, after three
  of 73, 150 and 250 s. (Ten lives in round 347 won nothing.) X went back
  to the place out of sight 5 times and came out again with a full shield,
  its body never under 0.55; the script's first wait there (no more than 4
  left) passed 48 s after it came in. Of 13 parts of the fight 5 took an
  enemy down, 6 in all, in 100 bursts. It loaded the first slot's weapon
  and used it up, and twice took up a weapon with 180 to 240 rounds from
  the floor. CC's first life went back along its own track, in the enemies'
  sight, and was lost so.
- **The level's end.** In X script 387 and the ending's scene ran from
  1,731 to 1,905 s, 5,223 ticks at the 30 a second a console has. The scene
  was drawn whole, with the bars of a wide picture. In CC the harness's own
  press for a jump fell on the scene's first ticks and skipped it, as a
  player's does: the state before the scene was restored, and the next
  level began within 0.5 s. Either way the next level loaded with no pause
  to be seen in the reads. It has 132 trigger volumes and a table of 4
  changes of structure. Its own opening scene takes some 2,200 ticks, then
  its clock starts again near 0 and the player's own view comes 12 s later.
  The unit walked there, a save was asked for and written, and the menus
  led back to it with both libraries. No crash, no line of the start-up's,
  nothing missing: the end of a level asks nothing of the Windows build
  that it lacks.
- **A black floor in the next level (the software backend).** The first
  room's floor is exactly black on the software backend, and things below
  it show through: it is not drawn. In five runs with either C library,
  with every frame drawn or one in 11, it was so in the player's own view
  from the first seconds on, for as long as they stood there (BB: 200 s,
  14% of the lower half of the picture); one frame of DD, as the scene
  ended, had it right. The Vulkan backend draws the floor in every frame
  looked at (EE, 17 of them in play), from the same save. With
  the software path's own switches off, all eleven of the pixel stage and
  the triangle walk, it is black as well, so it is none of the faster ways.
  The unit stands at 8.9 -97.1 4.3 there. No other place was looked
  at for it.
- **Volume 21 with `ucrtbase`** (X, at 1,209 s) was the last volume of this
  level that only one library had passed. The door before it opened as the
  group of 29 fell to 0.35 of its strength, 156 s after X came to 29.
- **Deaths.** 11 of round 348's set backs were looked at one by one: 6 came
  from full health in one stroke, by an enemy with its shield whole at 0.4
  to 0.9. The room of 29 is what still costs lives: X was through it in one
  life, Y lost seven and never saw the door open.
- **24's jump** came up from 1.07 before it or nearer in every life, and
  never from 1.12 or further. A run-up place 0.2 nearer (17.92 -67.76) was
  tried and put back: the unit stops 0.2 short of it, at the thing it jumps
  onto, and spends up to 4 small pushes there. The tries themselves press
  it closer; it was up at the 3rd to 6th. 39's was up at the first or
  second try in most lives.
- **From start-up.** Run AA (`ucrtbase`, one frame in 11 drawn) went from
  the title to volume 29 in one run, at 2,619 s, with two set backs, one
  before volume 2 and one past 40; round 347's best was 40 at 3,359 s. The
  door before 21 opened for it in its first life there. It stood on a loose
  thing over a place of the way, gave the way up (mended since, above) and
  was killed at 3,010 s with every round spent, and twice more in the room
  of 29, at 3,199 and 3,344 s, where I ended it. So no one run has gone
  from start-up to the last fight yet. With one frame in 11 drawn a run
  from start-up needs about 45 minutes to 29 here; D and K, with every
  frame drawn, needed 52 and 47 to volume 16.

**Round 349: the fourth level, as far as its open ground, and the room of 29
from the ramp.** Main's own source of cf2b53884, its two optimised images (the
sizes and the one name missing are round 348's), the software backend on easy,
one frame in 11 drawn in every run. The load was 94 to 165 on the 32
processors for A to E and 40 to 72 after. The harness changed between the
runs, so they are not repeats; each number is the run second the unit was
first in the box. D's and E's first save in the fourth level was made by a
scratch image that starts there; the runs after them began from saves of the
runs before.

| Run | Begun from | Volumes (run seconds) | Set back | Frames, end |
| --- | --- | --- | --- | --- |
| A, `ucrtbase` | start-up | the third level: 27 (1,078), 12 (1,135), 13 (1,252), 7 (1,374), 0 (1,635), 45 (1,692), 16 (1,997), 2 (3,066), 17 (3,128), 41 (3,184), 4 (3,952), 29 (3,960) | 6, two of them in the room of 29 | 61,755; 4,392 s |
| D, `msvcrt` | the fourth level's start | 79 (189), the yard's waves | 1 | 14,895; 1,441 s |
| E, `ucrtbase` | the same | 79 (178), the yard's waves | 1 | 17,887; 1,300 s |
| F, `ucrtbase` | its yard | the gate open (505), 16 (568), 18 (653), 23 (691), 29 (755), 37 (786), 41 (811), 47 (877), then held by containers before 50 | 0 | 34,442; 1,946 s |
| G, `msvcrt` | its yard | 16 (518), 18 (563), 23 (586), 29 (661), 37 (713), 41 (752), 47 (964), held there too | 1 | 14,268; 1,321 s |
| I, `ucrtbase` | before 50 | 50 (384), 51 (588) | 2 | 24,223; 821 s |
| L, `ucrtbase` | past the containers | 50 (171), 51 (531), then as far as 63 short of the end of the way to 53 | 2 | 25,114; 994 s |
| Q, `msvcrt` | past the containers | 50 (161), 51 (312) in its first life, then as far as 69 short | 0 | 15,764; 741 s |
| U, `ucrtbase` | past the containers | 50 (163), 51 (564) in its third life, then as far as 67 short | 3 | 13,784; 694 s |
| NN, `msvcrt` | past the containers | 50 (162), 51 (486) in its first life, every round spent; then as far as 58 short | 1 | 33,859; 1,200 s |
| VV, `ucrtbase` | past the containers | 50 (165), 51 (757) in its second life, then as far as 69 short | 2 | 26,951; 960 s |
| R, `msvcrt` | A's save, before the room of 29 | none: 8 enemies gone, the lift | 1 | 14,719; 547 s |
| J, `msvcrt` | R's save, the same place | none: 8 enemies gone, the lift twice | 1 | 20,406; 706 s |
| M, `msvcrt` | R's save | none: 5 enemies gone | 3 | 15,093; 571 s |
| O, `msvcrt` | R's save, a stand on the ramp | **21 (537)**, 31 (572), 26 (600), 22 (608), then the last fight, two lives lost in it | 2 | 29,767; 1,224 s |
| P, `msvcrt` | O's save, in the last fight | none: 3 enemies gone | 1 | 7,547; 366 s |
| K, `ucrtbase` | start-up | the third level: 27 (989), 12 (1,076), 13 (1,183), 7 (1,237), 0 (1,435), 45 (1,480), 16 (1,824), 46 passed (2,355) | 3 | 78,024; 2,917 s |

- **The fourth level** has 132 trigger volumes, and its scripts ask for some 20
  of them from its first tick on, the nearest a box over a wall's top that no
  way leads to. The story's order comes from the scripts (`goals`, above). Its
  first gate stays shut until the waves in the yard are beaten and the player
  has it within 30 degrees of the view; global 44 tells. port/play walked the
  level before (its rounds 407 and 408), and the file's places come from its
  notes; what lies between them in the first two structures is this harness's
  own planner's answer (`plan-now`).
- **Two enemies come out of the gate** whom bullets and blows from the front
  take next to nothing from. No script waits for them, so the unit runs past
  them, and on as far as 50. From there it walks and fights: run I ran into a
  group 1.3 to 2.3 away with its shield gone and was lost.
- **Loose containers before 50** (x 68 to 72.5, on both sides of y 158.45) leave
  a gap the unit fits through only straight along that line. F and G were held
  there to their ends. The mesh has none of them: the answer reads them
  from the object headers now (above).
- **The open ground from 50 to 53** is what stops units now. L was hit 132 times
  there and went back 11 times. At 78 of the hits its nearest enemy was more
  than 6.5 away, at 38 one within 8 stood more than 1.6 higher or lower, and
  its 18 fights took one enemy down. Its second set back was its own retreat,
  which walked it at them. The height and the retreat are mended since (above):
  run Q took two enemies down in its first fight there and 3 in 16, came from 50 to
  51 in 151 s with its body never hurt, and was hit 33 times in 741 s. All six
  runs that went on from 51 were stopped at one stretch, 58 to 69 short of the end
  of a way of 197: a group stands at about (20 to 28 262 to 265) there, some of it
  2 to 4 higher. Another enemy stands raised at (80.1 196.0), before 51: it was
  among the nearest at 47 of the 49 hits I's and L's units took within 20 of it.
- **With no round left** run NN came to that stretch three times, 60, 63 and 58
  short, the last the furthest of the six runs by 3. It still went up to enemies to
  strike them: at 699 to 711 s it gave 20 blows for one enemy down, with its
  shield gone for the last eight, and was lost there. Whether a unit with nothing
  to fire does better to walk on past them is not tried.
- **From further than any fight.** Run VV's second life past 50 came to 51 with 307
  rounds and a full shield, and was lost 107 s later: at seven of the last nine
  hits nobody was within 11 of it, and its retreat had ended where they still
  hit it. This run fired from up to 12 away to no use; the harness as it is now,
  without that (above), has passed its checks but has not been in a run yet.
- **The room of 29.** Between the ramp's foot and the door before 21 (x under
  0.5, some 3 wide) lies a lift. It carries whoever stands on it from -13 to -4
  in some 45 s, to a place no way leads from: R once and J twice were taken up
  so in the middle of a fight they were winning. A stand on the ramp
  (`stay 21`), further back than the group's touch and in sight of the door,
  keeps the unit off it. Run O's unit stood there and came through in its first
  life, the first to do so with `msvcrt`, and went on by 31 and 26 to 22 in 71 s.
- **The aim.** R's unit fired 20 bursts at an enemy 3.7 away and took 1.24: the
  weapon's own fire had lifted the view (above). With the aim as it is now J took
  6.99 with 41, and four of the group were gone in one life.
- **The pace.** A jump of 45 at a reload was once learned as a walk, and F's
  pushes were then a fifth as long as they should have been for as long as it
  ran. The pace after a set back is learned afresh now (above).
- **Vehicles.** Enemies drive vehicles in the open ground. One stayed 1.3 to 2.5
  from run Q's unit while it was pushed 23 along the ground in 5 s. A fifth of the
  enemies read at Q's and L's hits stood within 1.2 of a vehicle, which may be why
  whole magazines at 5 to 6 away took nothing from some. The harness does not know
  one that comes at it, and does not step aside.
- **One stroke.** Five lives ended between two reads with the body whole at the
  last: I's first and U's first two in the open ground, two of K's in the third
  level. No read shows what struck them; a vehicle may be it in the open ground.
- **A bend of the way to 51** at about (75 211.3) held I, L, Q and U against
  something, and two units were killed as they pushed there. The way goes straight
  on now, as L and Q came through; U's next life walked it without a stop.
- **The black surfaces of this level (the software backend)** are there still, and
  are more than the first room's floor: whole walls round a doorway are exactly
  black too. Of the frames kept in runs B and C past the first room most are 23
  to 67% black in their lower half. A scratch image with port/graphics' two files
  as its lane's round 259 has them (its stipple pattern) shows the same.
- **From start-up** no run came as far as the last fight: A was ended in the room
  of 29 at 4,392 s, K at the squad after 46, whose last enemy no planned way led to.

**Round 350: the open ground crossed, the third structure run through, and one
run from start-up to the last fight.** Main's own source of 560079b8a. B, C, D
and E ran main's own images of that commit, A, F, G, H, J and L those of its source
with port/ as port PR 30 brought it (since on main), X and K a scratch image with
the drawing as lane 2's round 260 has it (not on main). The software backend on
easy, one frame in 11 drawn in every run. The load was 35 to 112 on the 32
processors. The harness changed between the runs, so they are not repeats; each
number is the run second the unit was first in the box. The first save in the
fourth level was made by a scratch image that starts there (S); every run in that
level begins from it or from a save of a run before.

| Run | Begun from | Volumes (run seconds) | Set back | Frames, end |
| --- | --- | --- | --- | --- |
| A, `msvcrt` | start-up | the third level: 27 (930), 12 (985), 13 (1,100), 7 (1,157), 0 (1,315), 45 passed (1,404), 16 (1,538), 46 passed (1,795), 2 (1,914), 17 (1,950), 41 (1,963), 39 (1,986), 24 (2,020), 4 (2,939), 29 (2,950), 21 passed (4,017), 31 (4,081), 26 (4,448), 22 (4,458), then the last fight, 12 lives lost in it | 31 | 162,350; 6,600 s |
| B, `ucrtbase` | the fourth level's start | 79 (175), the yard's waves | 0 | 22,100; 1,118 s |
| C, `msvcrt` | the same | 79 (172), the gate open (955), 16 (999), 18 (1,034), a save, 29 (1,385) | 2 | 26,984; 1,532 s |
| X, `ucrtbase` | past the gate | 37 (399), 41 (461), then the way to 50 | 2 | 13,696; 684 s |
| D, `msvcrt` | past the gate | 16 (210), 18 (246), 23 (267), 29 (298), 37 (332), 41 (369), 47 (414), 50 (670), 51 (835), **53 (1,458)**, then as far as (23 632), 34 short of 84 | 16 | 147,280; 5,399 s |
| E, `ucrtbase` | before 50 | 50 (695), 51 (1,050), 51 again (3,037), **53 (3,538), 84 (4,342)** | 9 | 151,757; 5,400 s |
| F, `ucrtbase` | past 84, E's save | 63 (160), **69 (415)**, 69 again after its own save (725), then along the bank past it | 0 | 35,190; 1,275 s |
| G, `msvcrt` | past 53, E's save, no round in any weapon | **84 (605)**, 63 (623) | 0 | 18,371; 710 s |
| H, `msvcrt` | past 53, D's save, with rounds | 84 (1,189) in its fifth life there, 63 (1,307), then 15 of the 51 places toward 69 | 4 | 42,252; 1,499 s |
| J, `ucrtbase` | the same save as G, the way bent round (9.9 532) | 84 (703) | 1 | 21,924; 741 s |
| K, `ucrtbase` | F's save, lane 2's drawing | 63 (167), 69 (419) | 0 | 14,224; 480 s |
| L, `msvcrt` | G's save before 69 | 63 (167), **69 (356)** | 0 | 10,957; 366 s |

- **The open ground from 51 to 53** is crossed with both C libraries, D in its
  fourth life there and E after three lost on it. The planner was asked for the
  way again with each step dearer the more of the group's places see it: 131 long
  instead of 105, but in the mean place's sight for 15.8 of it instead of 42.1.
  It is dashed over, with two rests. 55 of the 56 hits D took there came with a
  vehicle among the units nearest to it; it stepped aside 46 times in its run,
  E 85 times.
- **From 53 to 84 it is better to walk on than to fight.** No script the way goes
  by waits for a squad. The units without a round lost next to nothing on it: G's
  was in 84 after 460 s, E's (none for the first half) in one life too, J's lost
  one at (-27 407), with its shield at 0.77 at the last read. D's stopped to
  fight and lost seven between (-23 406) and (-27 495). H's had rounds and
  walked by the same rule; four of its lives went between (27 622) and (19 637),
  where four and more enemies stand by the way and things held it in two of
  them, before the fifth came through on the way as it is now.
- **Things the level's mesh does not have** stand on the straight way: loose ones
  at (9.9 532), (32.8 590) and (23 631), and a vehicle at (20.4 637.7). One that
  holds the unit makes the harness plan a way of its own to the volume, which
  leads it into the next; H lost its first life so. The file's way goes round
  all four now: J walked the first bend, H the last, by the line G's unit had
  found (a line laid out offline had held both beside the vehicle).
- **Past 69 round 350 found no way on, wrongly.** The road comes out on a bank that
  runs from (-190 841) to (-41 827), and the next two places the level's script waits
  for, 62 and 64, are on another bank 4 lower. The search of the mesh looked only from
  x -190 eastward, where nothing joins the two. The ground goes round the west end
  (round 351, below).
- **A long turn.** C's unit made 11 turns of more than half a circle in 14 s at an
  enemy 1.4 away and was lost without a shot; mended since (above).
- **From start-up to the last fight** in one run: A, 4,461 s. The squad after 46,
  at which round 349's K stood to its end, was passed at the first try. Six of
  its set backs, before 31, came 36.5 s apart, each about a second after the
  first step with the unit whole at the last read: what ended those lives was not
  known then (round 351: the harness's own rest at a checkpoint in the enemies'
  fire, above). Twelve lives went in the last fight.
- **The black surfaces.** Main's software path as before: 17 to 71% of the lower
  half in most frames, 50 to 70% past 84, and at 69 and by the bank up to 82 to
  84% of the whole picture. With lane 2's round 260 (X, and K from F's save) 0.0
  to 0.4%, at 69 too: floor, walls and beams are drawn.

**Round 351: the fourth level walked to its end with both C libraries, and the view
turned by the game's own rule.** The images are main's own source of 81598a86a, both C
libraries, one frame in 11 drawn, the software backend on easy. The load was 40 to
134 on the 32 processors. The harness changed between the runs, so they are not
repeats; each number is the run second the unit was first in the box. Every run but B
begins from a save of the run named.

| Run | Begun from | Volumes (run seconds) | Set back | End |
| --- | --- | --- | --- | --- |
| P, `msvcrt` | the fourth level's start | 79 (165), 16 (854), 18 (900), 23 (938), 29 (981), 37 (1,011), 41 (1,042), 47 (1,091), 50 (1,328), 51 (1,609), 53 (2,626), 84 (3,148), 63 (3,164), **69 (3,274), 62 (3,952), 64 (4,141)**, then four lives lost on the road to 65 | 5 | ended by hand at 4,713 s |
| Q, `ucrtbase` | the fourth level's start | 79 (166), 16 (1,095), 18 (1,126), 23 (1,146), 29 (1,174), 37 (1,201), 41 (1,618), 47 (1,671), 50 (1,969), 51 (2,190), 53 (2,482), then three lives lost before 84 | 6 | ended by hand at 3,041 s |
| R, `ucrtbase` | Q, on the way to 84 | 84 (865) in its fourth life there, 63 (884), 69 (1,044), again 63 (1,170) and 69 (1,349), **62 (1,783), 64 (1,992)**, then one life lost on the road to 65 | 4 | ended by hand at 2,151 s |
| T, `msvcrt` | P, on the road to 65 | **65 (503) in its third life, the fifth level loaded at 507**; there 81 (588), 3 (803), 4 (836), 5 (886), 6 (938), 7 (985), 8 (1,054), 9 (1,167) | 2 | ended by hand at 1,523 s |
| U, `ucrtbase` | R, on the road to 65 | **65 at the first try, the fifth level loaded at 298** | 0 | ended by hand at 319 s |
| B, `ucrtbase` | **start-up** | the third level: 27 (1,022), 12 (1,079), 13 (1,197), 7 (1,309), 0 (1,477), 45 (1,522), 16 (1,817), 46 passed (2,506), 2 (2,933), 17 (2,966), 41 (2,975), 39 (3,001), 24 (3,031), 35 (3,383), 21 (4,121), 31 (4,341), 26 (4,369), **22 (4,372)**, then twelve lives lost in the last fight | 17 | ended by hand at 6,377 s |
| V, `ucrtbase` | B, before the door past 21 | 31 (180), 26 (203), 22 (211), **the last fight won in its second life at some 768 s, the fourth level loaded at 947** | 1 | ended by hand at 960 s |
| W, `ucrtbase` | the same save, the aim by the look | four lives lost before 26 (three of them at rest in the enemies' fire, two of those at the checkpoint), 22 (457), **the last fight won in its second life there, 84 s long, the fourth level loaded at 658** | 5 | 1,329 s, in the fourth level's yard: 20 enemies gone, no life lost |
| X, `msvcrt` | the same save, no rest in fire | 31 (195), then knocked off the arm on the way to 26 | 0 | ended by hand at 351 s |
| Z, `msvcrt` | the same save as V and W | 31 (188), 26 (217), 22 (225), **the last fight won in its second life there (393), the fourth level loaded at 571**; there 79 (671), 16 (1,731), 18 (1,778), 23 (1,808), 29 (1,845), 37 (1,882), 41 (1,914), 47 (1,961), 50 (2,175), 51 (2,299), and 21 places short of 53, **no life lost in that level** | 1 | its time limit, 2,400 s |
| N, `msvcrt` | T, in the fifth level | **81 (164), 3 (238), 4 (275), 5 (342), 6 (370), 7 (411), 8 (443), 9 (509), 11 (597), 13 (745), 16 passed (925), 14 (1,421), 15 (1,450), 78 (1,486), 79 (1,522), 17 (1,594), 100 (1,644)**, and to 100 again (2,431) after a life lost there | 2 | its time limit, 3,200 s |
| Y, `ucrtbase` | **start-up**, with all of this round's rules | the third level: 27 (992), 12 (1,039), 13 (1,130), 7 (1,173), 0 (1,271), 45 passed (1,376), 16 (1,584), 46 passed (1,886), 2 (2,072), 17 (2,103), 41 (2,115), 39 (2,134), 24 (2,158), 29 (2,600), 21 (2,897), 31 (2,955), **26 (2,988)**, on the lift to the last fight; then set back by its own save, and dropped off the arm | 3 | ended by hand at 3,485 s |

- **There is no hole past 69.** Round 350's search of the mesh had been cut off at x
  -190. The bank the road comes out on goes round the west end, by (-208 880), and back
  along the other side, 4 lower, to 62 and 64. All 14 legs from 69 to 65 are planned whole
  by the harness's planner, and P walked them to 64 on foot at the first try. Two
  loose things stood on the planned line at (-114 838); P went round them by a way of its
  own, and the file's way bends round them now. No vehicle's seat is needed.
- **One run of the whole file.** P went from the level's start to 69 and on to 64 in one
  game with one C library. It lost one life before 69, on the open ground before 53, and
  none on the third structure.
- **The road from 64 to 65** is some 170 long, half of it in sight of a group of 12
  posts at its end, and vehicles follow. P lost four lives there and R one while the unit
  stepped aside from every vehicle as on a run way; T lost two more, the first held
  between two vehicles 0.2 to 0.4 away. What ended P's and R's was the group: a unit 20 to 25
  away, 0.8 to 1.1 of vitality in all. With its own speed counted in what comes at it, and the
  way led through the free lane beside the parked vehicle, by (24.6 930), T came through in
  its next life and U in its first.
- **The view by the game's rule** (above). Enemies' vitality taken a second in fights: 0.17
  to 0.21 in P and Q, 0.04 to 0.07 in round 350's B, C, D and E; 6.5 to 10 enemies gone a
  minute of fighting against 1 to 3.3. The groups met and the weapons differ, so the ratio is
  rough. All runs before W aimed by the camera's direction, which is as old as the last
  frame drawn (above).
- **Grenades cost more than they gave.** P and Q threw 37; the unit fired no round for 2.2 s
  after each on average, and six took anything from the enemy they were thrown at. None is
  thrown now while there is something to fire.
- **Back to a held way**: Q was led back to the file's way 8 times, twice before 37 and six
  times before 50, round loose containers near (72 157) and (100 138).
- **A weapon fetched**: B, with 87 rounds left, walked to one with 240 that lay 8.7 away and
  had 327 after.
- **At (-27 407)**, on the way to 84, a group of five stands on a ramp in the way and the
  unit is held between them. Q lost two lives there and R three, some from a whole body
  between two reads; R's fourth life there came through with its body at 0.49. What ends such a
  life in one stroke is not known: the game's own record of who struck the unit had nothing
  larger than 0.06 for it.
- **The third level's last fight** was won three times, with both C libraries, by V, W and
  Z, each in its second life there and from a save that B, begun at start-up, had made
  before the door past 21. B itself, with grenades thrown and the aim by the camera, lost
  twelve lives there. W had the view on its enemy at 86% of the reads and Z at 84% (B
  41%, V 36%); they took 0.38 and 0.59 of vitality a second, and their winning lives lasted
  84 and 81 s.
- **From start-up to the last fight's lift** Y took 2,988 s and three lives; B took 4,369 s
  and five. A save asked for before 22 (`--save-at 22`) then put it back to the game's newest
  checkpoint, before the arm of the gun, and on the second crossing it dropped off the arm. No
  run from start-up has won the fight in one game yet.
- **The arm before 26** dropped the unit in two of the eight crossings of this round (X,
  Y), onto the hall's floor 9.7 below. The planner finds no way up from there in any of the
  level's three structures, so the unit stood there to the run's end.
- **The fourth level with the aim by the look**: Z came from its start to 51 and to 21 places
  short of 53 in 1,830 s and lost no life there; P lost one and Q three as far as that.
- **The fifth level** is played by ways the harness plans itself: 16 of its volumes passed by
  N, with two lives lost and, from 16 on, no round left.

**Round 352: one run from start-up through the third level's last fight and the fourth
level to the fifth, and the fifth level walked to its last fight with both C libraries.** The images
are main's own source of 925b5e3e2, both C libraries, one frame in 11 drawn, the software
backend on easy. The load was 46 to 125 on the 32 processors. The harness changed between the
runs, so they are not repeats; each number is the run second the unit was first in the box. A run
from a save is in play at about 145 s.

| Run | Begun from | Volumes (run seconds) | Lives lost | Back to the checkpoint | End |
| --- | --- | --- | --- | --- | --- |
| A, `msvcrt` | **start-up** | the third level: 27 (1,018), 12 (1,068), 13 (1,162), 7 (1,227), 0 (1,360), 45 (1,462), 16 (1,573), 46 (1,668), 2 (1,812), 17 (1,844), 39 (1,872), 24 (1,891), 35 (2,091), 29 (2,128), 21 (2,558), 31 (2,615), 26 (2,749), 22 (2,760), **the last fight won in its first life there (2,885 to 3,057)**; **the fourth level (3,246)**: 79 (3,347), 16 (4,240), 37 (4,369), 50 (4,728), 51 (4,894), 53 (5,052), 84 (5,641), 69 (5,796), 62 (6,142), 64 (6,370), 65 (6,512); **the fifth (6,516)**: 81 (6,597), 9 (6,921), 13 (6,997), 16 (7,136) | 3 in the third, 2 in the fourth | 1, not needed (below) | its time limit, 7,200 s |
| C, `msvcrt` | the fifth level's start | 81 (162), 3 (212), 4 (236), 5 (274), 6 (305), 7 (380), 8 (417), 9 (566), 11 (620), 13 (687), 16 (846), 17 (1,036), **73 (1,117), 71 (1,315), 69 (1,362), 70 (1,376)**, then held by crates before volume 0 | 2 | 1 | its time limit, 4,500 s |
| D, `ucrtbase` | the same | 81 (160), 3 (203), 6 (366), 9 (555), 11 (653), 13 (716), 16 (882), 17 (1,089), 73 (1,182), then before 71 to its end | 0 | 3 | its time limit, 4,500 s |
| E, `msvcrt` | the same | 81 (162), 3 (220), 6 (439), 8 (505), 9 (588), a life lost at 643, 13 (1,206) | 1 | 0 | ended by hand at 1,219 s |
| G, `msvcrt`, `--camera-walk` | the same | 81 (163), 3 (245), 6 (419), 8 (501), 9 (622), 11 (666), 13 (738), 16 (1,047), 17 (1,397) | 0 | 0 | its time limit, 1,500 s |
| F, `ucrtbase` | the same | 81 (158), 3 (202), 6 (302), 8 (376), 9 (485), 11 (513), 13 (568), 16 (716), 17 (913), 73 (989), 71 (1,211), 69 (1,227), 70 (1,235), **0 (1,278), 20 (1,667), 90 (2,563), 24 (2,985), 25 (3,019), 104 (3,088), 31 (3,801), 61 (3,880)** | 6 | 0 | ended by hand at 4,550 s |
| I, `msvcrt` | a save of F before 71 | 71 (214), 69 (232), 70 (257), **0 (305), 20 (311), 90 (521), 24 (607), 25 (645), 104 (845), 31 (1,676), 61 (1,945)** | 1 | 0 | ended by hand at 2,188 s |
| M, `msvcrt` | a save of F in 61 | **89 (276)**, then onto the object | 3 | 0 | ended by hand at 633 s |
| N, `ucrtbase` | the same | **89 (266)**, then onto the object | 3 | 0 | ended by hand at 677 s |
| O, `msvcrt` | a save of N in 89 | none | 1 | 0 | ended by hand at 225 s |
| P, `msvcrt` | the same | **85, on the object (374)** | 5 | 0 | ended by hand at 606 s |
| Q, `ucrtbase` | the same | **85, on the object (474)** | 4 | 0 | ended by hand at 607 s |
| R, `msvcrt` | the same | none: on the roof, over 85 | 2 | 0 | ended by hand at 460 s |
| S5, `ucrtbase` | the same | **85, on the object (733, 879 and 1,025)** | 8 | 0 | ended by hand at 1,071 s |
| T, `msvcrt` | the same | **85, on the object (205)** | 1 | 0 | ended by hand at 327 s |
| U, `msvcrt` | the same | **85, on the object (199)** | 1 | 0 | ended by hand at 257 s |
| V, `ucrtbase` | the same | **85, on the object (204)** | 1 | 0 | ended by hand at 257 s |
| K, `ucrtbase` | **start-up** | the third level: 27 (1,026), 12 (1,078), 13 (1,161), 7 (1,199), 0 (1,360), 45 (1,396), 16 (1,550), 46 (1,689), 2 (1,906), 17 (1,932), 39 (1,996), 24 (2,021), 35 (2,227), 29 (2,259), 21 (3,457), 31 (3,522), 26 (3,899), 22 (3,912), **the last fight won at its second try (4,495 to 4,575)**; **the fourth level (4,577)**: 79 (4,600) | 4 in the third, all before 26 | 3: 1 by its own rule, 2 asked for by hand | its time limit, 5,000 s |

- **From start-up through the last fight in one game.** A won it with one life, 172 s after
  it began, with its body never touched: 12.8 of the enemies' vitality taken in 72 s of
  fighting. It asked for no save. Round 351's B lost twelve lives there with the aim by the
  camera. A then walked the whole fourth level with two lives lost, both on the open ground
  past 53, and went on into the fifth. Everything the harness has so far was so played in one
  game of 7,200 s and 171,271 frames. K did the same with `ucrtbase` as far as the fourth level, with four
  lives lost before volume 26 and none in the last fight, which it won at the second try, in 80 s.
- **Back to the level's own checkpoint.** A dropped off the arm before 26 once more, and an
  enemy ended that life before the 12 s were up. It was sent back once, 100 s, for the drop that is the way
  itself (volume 22 to the last fight's floor); such a drop is forgotten now. In the fifth
  level C was sent back once and D three times: neither had fallen, they had stood 240 s with
  nothing gained. That did not bring D on, since the same way led it to the same place. The
  answer to that was a better way, not another try. K went back three times. Once by the
  clock, while it stood at the door before 21 for a group to be fought down, for nothing. Twice it
  was asked to by hand: it had dropped off the arm while it stood for a script, a case the
  rule left out and has now; and in the last fight it stood 230 s and found no enemy to go for, though the
  script still waited for the squad's end. That second case has no rule yet: a stand's clock would
  also end stands a story asks for.
- **What stops at volume 100.** Nothing has to be done there. Script 198 waits for it in a
  wait that ends in false, so it looks after the players for as long as the level lasts, and
  script 373 waits for a global that a later part of the story sets. The way on from 17 is 73,
  71, 69 and 70, and volume 0 changes the level to its second structure.
- **The three places a planned way did not lead through** all have loose things on them, which
  the level's mesh does not show: two vehicles beside the start, a crate at (248.0 256.6), and
  scenery and crates at (252.0 246.6). C stood 3,000 s before the last. `ways/level-way-3.txt`
  leads round each. All other ways of the level are the planner's.
- **The second structure with both C libraries.** Past volume 0 the way goes over the
  bridge head to 20, down to the shore, 90, and along the road: 24, 25, 104. All of it is walked by
  the planner's ways. After 20 the scripts take 21 or 90; 21's box, 119 by 80 by 16, hangs
  in the air over the road, F searched under it for 140 s, and 90 is the goal now.
- **The road from 90 to 24** has vehicles on it. I, without a round left, ran by them and was there in 82 s;
  F, with 52 rounds, stopped to fight and lost three lives on it, and came through at the next
  try, in 58 s, once the file said `run 24`.
- **After 104** nothing is asked for until script 316 has waited twice for a squad's end, each
  time for a limited time, 3,600 and 1,800 steps of the game. The door before 31, at (399 81), is shut till then.
  The harness went after the squad (I) and stood at the door (F), and both units were lost there to
  what drives on the road. The file leads back at once now by the road the unit came, to beside 25; there
  both stood untouched until 31 was asked for, and both walked to it, through the door, and on to 61.
- **After 61, the level's last scene.** A great object walks by on its own track. Its script waits
  for the player in 89, at the end of the gallery beside the track, which no goal named at first: F and I stood
  over the empty track. With 89 in the file M was there 40 s after it was asked for, and N came there on a way to an enemy. The
  object then goes on for 40 s and stands for good at (485 2). The level's end waits for the player in volume 85, a box
  on its deck, so the harness works out a box carried by an object now (above).
- **The way onto the object.** Seven units left the gallery's end at x 479.2 to 479.5 and fell past the side of
  the ledge that begins at x 480: some to the ground, most onto a side part of the object 3.5 lower,
  from which neither a crouched jump nor a leap reached the deck. From the ledge's far edge a leap
  lands on the object's roof, 1.9 lower. With a run of 0.7 or 0.9 before the jump 7 of 13
  landed: the others had jumped almost from standing, and fell 2 short. With a run of 1.4, begun 1.0
  further back, all seven landed.
- **From the roof to the deck** the unit must not go straight west: a ridge beside the slope
  leads over the box, 2.5 above it, where R stood until its end. East of the landing, over an edge
  0.5 high by a crouched jump, and round is the way P, Q and S5 found; the file leads so now, and S5's
  unit was in volume 85 11 s after its leap began, untouched; T,
  U and V did it too, each at its first try.
- **On the object** a crew of eight or so stands, and the level's end waits until its last member is
  dead. After the wait for 85 had passed P's unit lived 4 s, Q's 27, S5's 49, 45 and 16, T's 102, U's 22 and V's 9.
  P's and V's were lost on the deck from a whole body and shield between two reads, and no read said what
  by; T's stood without a shot for its last 17 s (mended since, above).
  S5's spent 19 rounds on one 1.2 to 2.0 away whose body lost nothing by them: something lies
  between, or the crew member stood on another floor of the object.
- **The walk by the look's record.** The runs' pushes counted, a push being one move of the
  stick that was given and judged (the loads differ, and A had no rule yet for several places
  in one push, which C, D, E and F had):

| Stretch | Run | Time | Pushes | Seconds each | Ground a second | Turns in 100 pushes |
| --- | --- | --- | --- | --- | --- | --- |
| third level, 27 to 26 | A, look | 1,739 s | 550 | 1.15 | 0.86 | 2.5 |
| | round 351's Y, camera | 2,003 s | 648 | 1.28 | 0.74 | 2.0 |
| | round 351's B, camera | 3,351 s | 786 | 1.31 | 0.69 | 3.8 |
| fourth level, 79 to 51 | A, look | 1,573 s | 573 | 1.28 | 0.91 | 11.9 |
| | round 351's P, Q and Z, camera | 1,464 to 2,047 s | 537 to 821 | 1.33 to 1.41 | 0.80 to 0.91 | 5.2 to 19.2 |
| fifth level, 81 to 3 | E and G side by side: E, look | 74 s | 34 | 1.90 | 0.90 | 0 |
| | G, camera | 99 s | 57 | 1.50 | 0.67 | 0 |
| fifth level, 81 to 8 | E, look | 359 s | 106 | 1.72 | 0.83 | 0.9 |
| | G, camera | 355 s | 156 | 1.41 | 0.70 | 0 |
| fifth level, 11 to 17 | C and D, look | 463 and 516 s | 250 and 240 | 1.43 | 1.14 and 1.16 | 2.0 and 2.5 |
| | G, camera | 771 s | 385 | 1.64 | 0.67 | 4.4 |

  So the unit covers more ground in a second (0.83 against 0.70, and 1.15 against 0.67, on
  the same stretches), with a third fewer pushes. The turns do not change: there are few of
  either kind. The whole time gains less than the walk does, and not always (81 to 8 took E and
  G the same), since a fight, a rest or a weapon fetched is the larger part of it. Between two
  pushes 0.7 to 0.9 s still pass with the stick at rest.
- **Weapons with a charge** are told from empty ones now, and the presses beside a weapon the
  game will not give are gone, but the units run dry all the same: C had no round left at 16, D
  none from 9 on, G 28 at 16 and none at 17, F none from 16 to 73. Taken up were 12 of the 30
  weapons gone to beside the way in A and 3 of its 4 fetched, 5 of 29 fetched in F, 4 of 11 in all in I, and one or
  two in C, D and G. Why the game refuses the others was not read then; each press is noted since
  with how far off the weapon lay and what the unit held (round 353 found a cause: "What lies
  free", above).
- No run crashed, hung or was ended by a signal of the host.

**Round 353: the fight on the fifth level's object seen by the planner, weapons that really
lie free, and the sixth level begun.** Main's own images (617b9cef1), both C libraries, one
frame in 11 drawn, the software backend, easy, no window and no sound. The load at their starts was 62 to 99 on
the 32 processors for A to S, 31 and falling for T, and 10 to 18 for U to Y. The harness changed between the runs, so they are not repeats. D and E
began in the fifth level by a scratch image, to make a save there; the later ones began from saves, on
main's own image. Each number is the run second the unit was first in the box; a run from a save is in
play at about 145 s.

| Run | Begun from | Volumes (run seconds) | Lives lost | Back to the checkpoint | End |
| --- | --- | --- | --- | --- | --- |
| A, `msvcrt`, and B, `ucrtbase` | the fourth level's start, by mistake | 79 (341 and 339) | 0 | 0 | ended by hand: the wrong level |
| C, `msvcrt` | start-up, one harness from beginning to end | the third level whole, 27 (942) to 22 (2,865), no life lost; the fourth from 3,355: 79 (3,501), 67, 16, 18, 23, 29, 37, 41, 47 (4,396), 50, 51 (5,000), 53, 84 (5,814), 63, 69, **62 (8,398), 64 (8,517), 65 (8,636); the fifth level from 8,640** | 1, in the fourth level (4,762) | 5: once after a drop off the way to 26 (2,668), four times by the clock's fault below (5,572, 6,373, 7,051, 7,780) | its time limit, 9,000 s, on the fifth level's first bridge |
| D, `msvcrt` | the fifth level's start | 81 (320), 3 (360), 4 (379), 5 (417), 6 (446), 7 (489), 11 (651), 13 (705), 16 (1,051), 17 (1,233), 73 (1,330), 71 (1,373), 69 (1,397) | 1 | 0 | ended by hand at 1,418 s |
| E, `ucrtbase` | the same | 81 (321), 3 (367), 4 (386), 5 (412), 7 (455), 8 (504), 9 (563), 11 (613), 13 (674), 16 (864), 17 (1,076), 73 (1,167), 71 (1,187), 69 (1,236), 70 (1,322), **0 (1,361), 20 (1,365)** | 0 | 0 | ended by hand at 1,394 s, its save kept |
| F, `msvcrt` | E's save, before 70 | 70 (176), 0 (222), 20 (228), 90 (452), then nearly at 24 with no round left | 0 | 0 | ended by hand at 518 s |
| G, `ucrtbase` | E's save | 70 (162), 0 (204), 20 (209), 90 (347), 24 (430), 25 (472), 104 (531), **31 (711), 61 (772)**, 89, on the object (1,361) | 1, a fall in the gallery | 0 | ended by hand at 1,520 s: stuck at the roof's front lip |
| H, `msvcrt` | E's save | 70 (153), 0 (229), 20 (235), 90 (307), **24 (394), 25 (438), 104 (485)** | 1, before 70 | 0 | ended by hand at 602 s |
| I, `msvcrt` | a save of G in 89 | none | 2, falls at the gallery's corner (167 and 190) | 0 | ended by hand at 202 s |
| K, `msvcrt` | the same | on the object (208), 85 (414) | 1 there, at 709, two of the second crew left | 0 | ended by hand at 718 s |
| L, `ucrtbase` | the same | on the object (210), 85 (452) | 1 there, at 575, with no round left | 0 | ended by hand at 601 s |
| M, `ucrtbase` | the same | on the object (207), 85 (284) | 1 there, at 498, three of the second crew left, and 1 off the gallery right after | 0 | ended by hand at 565 s |
| N, `msvcrt` | the same | on the object (214) | 0 | 0 | ended by hand at 270 s, for a newer harness |
| O, `msvcrt` | the same | on the object (209), **85 (310), the last fight won at its first try (515), the sixth level (608)** | 0 | 0 | in the sixth level: its opening scenes to 871, its first wait (volume 16, under the roof it stands on) from 981; its save kept at 1,173; ended by hand at 1,385 s |
| R, `ucrtbase` | the same | none | 1, a fall on the way to a rifle (199) | 0 | ended by hand at 255 s |
| S, `ucrtbase` | the same | on the object (216), lost there; on it again (400), **85 (525), the last fight won in its second life (739), the sixth level (830)** | 1 there, at 326 | 0 | ended by hand in the sixth level's opening scenes |
| T, `msvcrt` | O's save, the sixth level's start | none; through the building's door (203), 230 s before the hall's sill | 0 | 0 | ended by hand at 507 s, for a corrected way |
| U, `msvcrt` | E's save, on a quiet machine | 70 (four times) | 4, all between 70 and 0 (181, 251, 302, 365) | 0 | ended by hand at 367 s, for the rule about a run begun hurt |
| V, `msvcrt` | O's save, the sixth level's start | **16 (541)**; then 170 s on the lift's platform with its switch unused | 1, a fall off the car's far end (384) | 0 | ended by hand at 801 s, its save kept |
| X, `msvcrt` | E's save, on a quiet machine | 70 (162), 0 (233), 20 (251), 90 (357), **24 (1,290)**, 25 (1,326), 104 (1,373), 31 (1,607), 33 (1,618), 61 (1,678), 89 (1,819), lost on the object and on it again (2,047), 85 (2,161), **the last fight won in its second life there (2,864)** | 6: five between 90 and 24 (443, 677, 910, 1,051, 1,163), one on the object (1,949) | 0 | its time limit, 3,000 s, in the level's closing scenes |
| Y, `msvcrt` | V's save, the last harness | **17 (169), by the lift** | 4 at the lift's foot (736, 1,180, 1,635, 2,128) | 0 | its time limit, 2,400 s, before a shut door on the way to 48 |

- **The fifth level's last fight is won, and the sixth level begins (O, `msvcrt`).** On the object at 209 s at the first jump,
  once up to the roof (shield 0.44, whole again 11 s later), the first crew of six gone at 271, a rifle with 73 rounds
  taken up from the deck, down into 85 and up again (310), six calls down the slope, once behind the wall
  (shield 0.44, two of the crew by the way to the roof), the last two gone at 515; the body was never under 1.00.
  The closing scenes ran, and at 608 s a level of 123 trigger volumes began, which no run of this folder had
  seen. S won it too (`ucrtbase`), in its second life there: lost once at 326 with a part of
  the first crew left, on board again at 400, that crew gone at 471 with its body down to 0.17, a rifle with 75 rounds from
  the deck, 85 at 525, a grenade call and once behind the wall, three more weapons taken up there, the last two gone at 739; the
  same level began at 830 s. X won it as well (`msvcrt`, the last harness), in its second life there, after walking all the way from 70: 85 at 2,161,
  the last one, who stayed below, struck down at 2,864, script 263 at its end 2 s later.
- **There are two crews.** With 85's wait passed script 263 places five more on the lower floor and waits for them too. The game
  makes no checkpoint between the two: whoever is lost goes back to the one in the gallery, and both have to be beaten in one life.
  K, L, M and O beat the first crew without a life lost, S in its second (G and N were ended by hand in that fight, alive), and lived 295, 123, 214 and
  205 s after 85's wait passed, O and S (214) to the end; round 352's seven had lived 4 to 102 s.
- **What each run was lost by, and what changed for the next:** G stood at the roof's front lip (the step down by a long
  push); K and L walked to and fro between a weapon and the post, and ran dry (a weapon is walked to until it is taken); K, its body whole, went up to
  the roof between the last two of the crew (behind the wall instead: O's shield came back there); K and M were walked off
  the gallery by a read of before the set back (no unit counts as on board for 4 s after one); R fell on a short cut to a
  rifle that the way leads by (gone for from the way's nearest place); S, hurt in its second life, joined the way to the roof at its last
  place, 1.3 over it, and jumped at it for 7 s in the sight of three (a line is joined at a place the unit can come up to).
- **The road from 90 to 31, where round 352 lost five lives on foot,** is still not safe. G went all of it without a life lost (G: 90 at 347 s, 24 at 430, 25 at 472, 104 at 531, 31 at 711, its body untouched)
  and H came to 104 (body down to 0.31 before 24), but X, on the quiet machine, lost five lives between 90 and 24, its shield gone
  each time by about two thirds of the way; its sixth try came through with its body at 0.23. From 24 to 31 nobody lost one. F had no round left when it was ended beside 24. What changed: the way to 90 begins where units come out of 20 and
  passes a rifle with 60 rounds and a weapon with 24, the road to 24 is run, and the unit stands beside 25 until 31 is asked for.
  No vehicle was driven. The level lays out eight, none of them between 90 and 31; the runs
  saw two empty ones of one kind on the shore before 90, at (226.6 174.0) and (214.2 175.3), and past 90 only
  one with a driver in it.
- **What the level lays out.** Its ways pass a rifle with 60 rounds, a long-range weapon with 24 and three grenades at (228 206); along the gallery
  to 89 and 85 rifles with 36 at (438.2 71.6) and (431.7 68.2) and two at (429.5 34.0); and on the ledge by the object two more and two weapons
  of 12. Round 352's ways went by them 1.1 to 2.2 off, where the game gives nothing. The level's file has two numbers for each;
  the running game has the first of them and no more (60, 36 and 12 read of three kinds).
- **The gallery's corner before the object** cost three falls (G once, I twice) until the way turned inside it; K to O and Q to S came
  round it at the first try.
- **One sitting (C): from start-up into the fifth level in 9,000 s,** on one harness from beginning to end: the profile, the opening
  scenes, the first two levels, the third level with its last fight, the whole fourth level, and 360 s of the fifth. One life was lost, before volume 51.
  Round 352's longest got to the fifth level's volume 16 in 7,200 s; C lost some 2,200 s to the fault that follows.
- **The 240 s clock sent C back four times from good walks,** three of them toward volume 62. It counted at most 60 new places since the last wait that
  passed, and the fourth level has ways of 194 and 246 places without one. A way's own places count now, each once. C ran
  on the harness it began with, to the end, so the mended clock has been in the later runs and the tests, not in a whole sitting.
- **The game runs as fast as the machine lets it, the harness does not.** At a load of 60 to 95 it made 16 to 25 steps a second, on a quiet
  machine 30, so enemies did half as much again between two of the harness's steps. From 70 to 0 F and G lost nothing at 21, U four
  lives of four at 30. From 90 to 24 G and H came through at the first try at 24 and 29; X lost five lives there at 30. O's
  first crew was beaten at 23, S's second at 30, X's second at 15, with other lanes' work back on the machine.
- **The sixth level.** The unit is set down on a roof, right over its first wait, volume 16, which is in what hangs under that roof. T, U and V showed the way
  round: off the roof by its south ramp, through the building to a door that opens by itself after 10 s, over the hall's
  sill by its ramp's foot, down inside, off the upper floor's end along a beam 1 wide, and back underneath. V passed 16 at
  541 s. Y used the lift's switch, passed 17 at 173 s and fought at the lift's foot. A door there with a red sign stayed shut to it. It lost four lives while it searched for another way:
  the first by a fall, the others with body and shield whole at the last read, so most likely by falls too.
- **Addresses:** in every run of the whole game 1,157 MB were held below 4 GB from the first read on, and the largest free piece was 1,777 MB
  at its lowest and at its last: this harness's runs come nowhere near the end of them.
- **Pictures:** no black floor on the fifth level's bridge, in its tunnel, on the second structure's ground and water, in the gallery or
  on the object, none in the third level to its last fight, and none in the sixth level's opening scenes, on its roof, in the building and the hall, or at the lift's foot.
- No run of the 25 crashed, hung or was ended by a signal of the host.

**What does not work yet, and whose it is:**

- *The scripts' fixed press times* (port/play's scripts; the scripted
  gamepad in port/runtime). A press is lost when no frame is drawn while
  it is down, and `campaign.txt` holds each press 3 s where a busy
  machine's menus draw a frame every 3.5 to 8 s; its first press goes
  down at 8 s, before the title screen is ready on a busy machine, and
  no hold saves it then. The harness answers both from outside
  (`--script-delay auto`, `--script-hold`), by running a changed copy of
  the script; a scripted gamepad that put a button down after a frame
  and let it up only after the next would need no hold, and one that
  began its clock at the title screen would need no delay.
- *The start-up's crash report* (port/runtime). It lists the first 8
  words on the stack that point into the image; at stop 9, 7 of the 8 are
  not return addresses (they do not follow a call instruction, or point
  into the image's data), so the report names one caller where the Linux
  report names twelve. The harness leaves the 7 out. At the time limit
  the start-up cannot say where the main thread is.
- *The optimised game build's fault* (above) is gone: the game source's
  change to `function_16eff0` is on main, and in round 332 the optimised
  image of main's source went through the load with both libraries.
- *The loader's Windows build* is on main since the port pull request
  (#2163). Main's own images build it with both C libraries, and every
  run of round 334 passed stop 9 on them. A run's report still names the
  port files its image lacks or has from a scratch form, and
  `--allow-left-out` passes link.py's flag of that name on when the link
  knows it.
- *A script that answers the level.* The level's view test asks at no
  fixed second, so a time-based script (port/runtime's scripted gamepad)
  gets through it in some runs only. Since round 332 the harness answers
  it itself from the camera (`--pad live --answer-view`, through
  port/runtime's stand-in gamepad library). Since round 333 it can also
  answer through the runtime's own script reader (`--pad follow
  --answer-view`; main has it). The harness's reading of the camera on a
  machine so busy that the level draws under a frame a second is still
  untried with the round 332 rules: rounds 333 and 334 drew 2.4 to 7.2
  frames a second in the level.
- *The look tests' other branch* (the harness, with port/play). In 3 of
  round 334's 24 runs the harness judged pushes by the camera, misjudged
  ones the game had counted, and the game took its other branch. Since
  round 335 the harness judges each tap by the game's own counts
  (globals 17 and 18): 7 runs of 7 passed the four tests the normal way.
  The other branch itself is still not answered (the harness walks on
  and tries the move stick).
- *The camera's second view* (the harness). Dropped since round 335 (15
  to 76 reads a run).
- *The spiral after turned walk tries* (the harness): done in round
  336. Since round 335 the walk tries turn between them, so the spiral
  started facing another way each run and took 1 to 54 walks to reach
  the flag, and once never. `--device-near 6`, the default since round
  336, hands over to the device answer as the walk begins: 11 runs of
  11 set the group.
- *The tutorial's device test* is answered (`--answer-device`): the
  control is usable only from its front and near, and the harness
  stands there; every run of rounds 335 and 336 that reached the front
  (16 of 16) set the group with one press.
- *The test after the device test* is answered (`--answer-volume`,
  round 337): the players in volume 0, as port/play's reading of the
  level's scripts says. 12 runs of 12 got in, both C libraries,
  optimised and not, and the level then lifted the player to the next
  floor.
- *The second level's last test* is answered (`--volume-next`, round
  337): volume 3 on the lift's floor; a ride then carries the player
  away and the next level loads (6 runs of 6, all four images). Whether
  volume 3 is the test the level's script asks (and not a place that
  happens to end the level) is for port/play's reading.
- *The next level's first waits* are answered (`--answer-level`, round
  338): read from the level's own script threads, script 337's players
  in volume 27, then in volume 28 (8 runs of 8 that reached the level,
  all four images). The hint count (global 46) is the level's reminder,
  not its wait.
- *The next level's device wait* is answered (`--answer-level`, round
  339): script 337 calls script 334, which waits for a device it makes
  (object name 467) to have its *position* (not its power: src/
  devices.cpp's names for the two are swapped) at 0.1 or under. The
  device moves only while its cluster is active, so the player stands
  where volume 28's wait passed until script 337 waits for a volume
  again: 5 runs of 5 that reached it passed. Script 338's volume 7 lies
  behind a wall from where the player stands (the walk stops 4.21 from
  its middle) and is not the next step. The wait passes only with the
  player in part of volume 28's box (1 run of 12 in round 341 and 1 of
  6 in round 342's batch A stood 600 s outside it): the way file's
  stand place puts the player there (round 342's batch C: 6 runs of 6
  passed, in 18 to 118 s).
- *Volumes 12 and 13* are answered (`--level-cell`, round 340): the
  straight walk stops at a wall 10.2 from volume 12's middle, and the
  harness's own search finds the way down to the lowest room (17 runs
  of 17 that reached the wait, all four images) and then into volume 13
  (17 of 18).
- *Volume 7* (the harness): script 337's next wait, a box on the floor
  above the lowest room's edge. The stair up to it was found in 1 run of
  18 in round 340 and 1 of 12 in round 341, each time by the wide
  search; round 341's finer search near the box (`--level-fine`) finds
  the stand-in level's stair every time and the real one never (0 of 4):
  the real flight is shut toward the platform the search starts on and
  is entered from the far end, along a strip of the lowest floor under
  the box (round 341 above gives its place in the box's frame). Since
  round 342 a kept way (`--level-way`) walks it: the stair was climbed
  in 8 runs of 11 that reached the room before it (batches B and C; 5
  of 5 in batch C), 6 by the way from end to end and 2 by the search
  after the way was left on the upper flight. The search by itself
  still does not find it from the platform (the rebuilt stand-in: 0 of
  3), and the way's turn on the landing costs 14 to 27 failed pushes a
  walk.
- *Script 337's last wait* (the harness): the index of the level's
  current structure at 2 or more. The level's own table of structure
  changes says where (round 341): trigger volume 0 changes it from 0 to
  2. The answer takes the row and walks for the box by the kept way
  (round 342: 6 runs came within 4.5 to 9.3 of the box's middle, none
  stood in it). Round 343, on the campaign's easiest difficulty and by
  port/play's round 403 route (volumes 9 and 10 first, round the room's
  south side): 8 runs of the 10 that reached volume 8 stood in it, and
  the index went from 0 to 2 each time (3 times more after a set back).
  Then scripts wait for volumes 15, 45 and 16: 15 passed after every
  change; the kept way to 45 was left on the second ramp up to its
  landing (5 walks of 5); 16 was not reached. Round 344: 45, 16 and 46
  passed (6 runs came through all three), then volume 2 (2 runs), which
  sets the index back to 0. Round 345: volumes 43 and 42 after it, with
  both C libraries.
- *The room past volume 2* (the harness): 9 set backs in a row in one
  run, all within 143 s of the entry, 2 units within 5 at 8 of the 9
  last reads. port/play's round 404 had 11 of 13 entries end so. The next
  waits are volumes 43, 42 and 17 there. Round 345 runs the ways to 43 and
  42 (above): 6 entries in 3
  runs, 3 set backs, all in one run, 27, 29 and 248 s after the entry.
  Round 346 begins each way on in the box before it and does not stop to
  fight between them: the best walk from volume 2 to 17's box took 43
  s. Units still die there. In round 347 four of the five that entered it
  with main's image came through to 40 or on, but only one of the scratch
  image's eight was not set back (it was ended by hand): at the scratch
  image's 10 to 25 frames a second the enemies do more between two of
  the answer's steps than at the 4 to 10 of main's.
- *Past volume 17* (the harness): done in round 347 as far as volume 29.
  The stop at x 21.4 was no door but an opening in a wall the way met at its
  side (above); 41, 40, 39, 18, 24, 19, 20, 32, 34, 35 and 4 are walked with
  both C libraries on main's own image.
- *Past volume 29* (the harness): done in round 347 as far as the level's
  last fight. The door before 21 opens once round 29's group is down to
  0.35 of its strength (P; O's and Q's units, on the scratch image, were set
  back there five times and never saw it open); 21, 31, 26 and 22 are walked,
  all four with both C libraries since round 348. Left there: the room of
  29, whose group comes again and again to touching distance (round 348's
  run Y was set back there seven times), and the gun's arm, where units are
  shot at from three sides (round 347's run R was killed there three times;
  round 348's X crossed it twice of twice). Round 349: of ten lives in the
  room none came through at first (A 2, R 2, J 3, M 3), three of them carried off
  by the lift there; the first that stood on the ramp with the aim and the
  height rule as they are now did (run O), and crossed the arm too. Round 350's
  run A, from start-up, came through both: in 29's box at 2,950 s, 21 passed at
  4,017 s.
- *The level after it, the campaign's fourth* (the harness): no ways until
  round 349. With `ways/level-way-2.txt` its gate is opened and its volumes to
  51 are passed with both C libraries. Since round 350 the open ground from
  there to 53 is crossed, a vehicle that comes is seen and stepped aside from,
  and the third structure's part is laid out by the planner and walked, 84, 63
  and 69, with both. Round 351: 62, 64 and 65 too, with both, and the
  level ends there: the campaign's fifth loads a few seconds after the unit is in 65.
- *The last road of the fourth level, 64 to 65* (the harness): some 170 long, half of
  it in sight of a group at its end, with vehicles that follow. Walked by the way
  file since round 351; seven lives went on it in three runs before the way led
  through the free lane beside the parked vehicle and the unit counted its own speed
  when it stepped aside. Both runs that had the two came through, T in its third life
  and U in its first.
- *The level after that, the campaign's fifth* (the harness): walked by the planner's own
  ways past volume 17 in round 351, and in round 352, with `ways/level-way-3.txt`, to its last fight with both C
  libraries: 73, 71, 69, 70, the change of structure in volume 0, 20, 90, 24, 25, 104, 31, 61, 89, and 85 on the
  great object that stands beside the gallery there. Volume 100, where round 351 stood, needs nothing done.
  Round 353: the fight on that object is won and the level ends, with both C libraries (O, S and X). Script 263 waits, before 85 and after it, until the last of
  a crew is dead: there are two, and the second is placed once 85 has passed. A set back there goes to the checkpoint in the gallery,
  40 s of walk before the object, whichever of the two was fought. X went from the
  save before 70 to the level's end in one run, on this round's last harness but for the `use` line. Left: the level in one run from its start; the road from 90 to 24, where X lost
  five lives before it came through (G and H lost none there); and a vehicle for that road, which is walked.
- *The level after that, the campaign's sixth* (the harness): reached in round 353, 123 trigger volumes. Its opening scenes are
  played to their end. `ways/level-way-4.txt` leads from the roof to volume 16 (V) and by the lift to 17 (Y). Left: a door with a red sign, shut to Y in all its
  five lives, on the way to volume 48. What opens it is not known yet.
- *The level's last fight* (the harness): won in round 348 (above), by the
  first slot's weapon loaded, the trigger held, an enemy whose shield is
  down finished first, the place out of sight by the lift's lower end, and
  weapons taken up from the floor. Script 387 waits, after 22, until no
  more than 4 of the last group live, then until none does, and the level
  ends some steps later.
  Ten lives were spent on it in round 347, none won; the best brought the
  group down to 4.
  Round 351: from a save of a run begun at start-up it is won with both C libraries,
  each time in the second life there: V and W (`ucrtbase`), Z (`msvcrt`); W and Z, with
  the aim by the look itself, took 84 and 81 s for it. Round 352: won in one run from
  start-up (A, `msvcrt`), in its first life there. Round 353: again (C, `msvcrt`), in its first life there.
- *A run from a save before volume 45* (the harness): done in round 347. It
  has not seen volume 15 pass, so the way on from there (`onward 15 45 40`)
  did not begin, and run U of round 346 stood for script 341's squad to its
  end. The volume whose box holds the unit counts as passed now (above): a
  run from such a save passed 45, 16 and 46.
- *A squad's last enemy behind a wall* (the harness): after volume 15
  script 341 waits on a squad's count; in batches A and F two runs stood
  602 s on it. The walk to the nearest enemy made 182 pushes at one it
  could not reach (its "let be" counted only blocked pushes in a row, and
  a step to the side started that count again). Since round 345 an enemy
  that comes no nearer is let be, and after volume 15 the unit walks on to
  the door the squad is behind (`onward`): 3 stands ended 6 to 25 s after
  that walk began, 2 to 5 places in. In round 348 two runs that drew every
  frame, on the code of its start, stood for volume 16's squad without
  end, the enemies left out of sight behind a wall and counted as near;
  since the answer asks for a line of sight (above) the two stands there
  ended by themselves after about 250 s.
- *The game's read of a prop that is none* (the game source): the crash of
  round 344's batch B, above; it came again in round 346 (run P), at the
  same place and by the same callers. The game source tests for an actor
  with no prop there since batch 694, which is on main, and the four runs of
  round 347 that came through that part of the level, past volume 16, all
  went on past it (B with both C libraries, D and G).
- *An end by the host's signal 11* (port/graphics' Vulkan backend, or
  the host's software graphics driver under it; not the start-up, not
  the harness): 2 runs of 18 in round 340 and 2 of 12 in round 341, none
  in round 342, no crash line from the start-up, none of Wine's lines.
  Round 342 found what such an end is (above): a fault on one of the 65
  threads the driver makes for itself, which Wine's handler cannot take
  and faults on again; the host's record is of that second fault, in the
  host C library's read of a thread's own block. What the driver's
  thread read at its first fault is not known: the record keeps no
  memory. The stop now names the thread and says which kind it is. The
  software backend makes no such thread and cannot end this way; a
  Vulkan run with the driver's own setting for no drawing threads in
  its environment (`--env`) draws on the game's thread, where a fault
  would get the start-up's crash line.
- *The link's missing names* (port/runtime's Windows start-up with
  port/graphics; done on main e4d295fde): on main fe77423b9 the images
  lack the two names a thread's own variables need, and the software
  backend faults at its first read of one (round 341). The report names
  such names now.
- *The player's unit dies in the next level* (the harness): the level
  was set back in 7 runs of 18 in round 340 and 3 of 12 in round 341
  (once ten times in a row, about a minute apart, after volume 13's
  wait). The answer never fought then and takes no cover. After a set back
  it reads the waits again and walks on (round 341: every one of 12 set
  backs in real runs was followed by a walk to the wait read anew).
  Round 342 placed the deaths: in the room beyond volume 13's door (17
  set backs in 26 entries in batches B and C, 20 to 72 s after the
  wait passed, one at 100 s; a hold until script global 37 reads 0
  does not prevent them) and near volume 0 (6 runs of 6 that came
  near). Round 343 read what kills it (above): bipeds of another team at
  touching distance (the nearest 1.03 away at the median hit, 3 to 11
  within 5 at a death), a tenth of the shield or body a second on the
  default difficulty; the retreat saves it once in 21 there, since
  they follow. On the easiest difficulty (`--difficulty easy`) the room
  set the level back 5 times in 16 entries, and volume 0 was walked into
  in 8 runs of the 10 that reached volume 8 (batches A and B). After the
  change the same kind of death comes beside volume 0 and on the way to
  volumes 45 and 16 (15 deaths in 4 runs). Since round 344 the answer
  fights: 3 set backs in that room in 16 runs, both runs on the default
  difficulty through it at the first try; most deaths are now on the way
  to volume 16 and past volume 2.
- *A death and the revert* (the harness; the death's cause not found):
  in 1 run of 13 in round 338 the player's unit died on the spiral's walk
  in the second level and the level went back to its start. Since round
  339 `--answer-revert` starts the look tests and the answers after it
  again (tested on a made-up run only: no revert came there in round
  339's 10 Windows runs or round 340's 18). The report lists each step
  back of the game time.
- *`--skip-scenes`* (the harness) is untuned: presses of one read did not
  end the first level's opening.

**What is left before the Windows build reaches the first level:** what
is left for the Linux build (port/play/README.md): stop 8 in the game
source (until then `--stand-in g_484b38`). Stop 9 is passed on main
since round 334: main's own images, with either C library, optimised or
not, play the first level's opening and reach the second level. With
`--pad follow --answer-view --answer-device --answer-volume` they answer
its four look tests (by the level's counts), walk in it, pass the
tutorial's place test, set its device group, walk into volume 0 and are
lifted to the next floor (round 337: 12 runs of 12, both C libraries,
optimised and not). With `--volume-next` they walk into volume 3 there,
ride on, and the next level loads (round 338: 12 runs of 13 more, all
four images, its opening scene and the player's view reached). With
`--scripts --answer-level` they then answer the next level's first two
waits, the players in volumes 27 and 28 (round 338: 8 runs of 8 that
reached the level with it, all four images). Standing still after
volume 28 they pass its device wait (round 339: 5 runs of 5 that reached
it, both C libraries). With `--level-cell` (the default) the harness's
search then finds the way to volumes 12 and 13 (round 340: 17 runs of 17
and 17 of 18, all four images; round 341: 11 of 12 and 12 of 12) and,
in 2 runs of 30, up the stair to volume 7 and on into volume 8, to script
337's last wait (the level's structure index at 2 or more), which the
level's own table answers: trigger volume 0 changes the structure from
0 to 2 (round 341). With `--level-way` and the kept file (round 342)
they walk to volume 12 by it (17 runs of 17), stand where the device
wait passes (6 of 6), hold before the door, walk to volume 13 (11 walks
of 11 since the drop is answered), climb the stair to volume 7 (8 runs
of 11 that reached the room before it; 5 of 5 in the last batch), walk
into volume 8 (7 runs) and on toward trigger volume 0, to 4.5 from its
middle. With `--difficulty easy` and the file's ways by volumes 9 and
10 (round 343) they stand in volume 0 and the level's structure changes
from 0 to 2 (8 runs of 10 that reached volume 8), and volume 15 passes
after it in each. Since the answer fights and the ways go on past the
change (round 344) they pass volumes 45, 16 and 46 (6 runs) and stand in
volume 2, where the index goes back to 0 (2 runs, one with each C
library; on the default difficulty one run came past volume 46). With
the weapons changed and the ways past the change run (round 345) they
pass volumes 43 and 42 in the room beyond, with both C libraries, and
the doors there open. With the stair's places and each way on begun in
the box before it (round 346) they pass volumes 17 and 41 with both C
libraries, and 40 with one; with the way through the opening past 17, the
doors waited for and the ways run on to 4 (round 347) 40 and every volume
after it to 29, with both, and from there 21, 31, 26 and 22 to the level's
last fight. With the fight's rules of round 348 both C libraries win it,
the level ends, and the next one loads. With that level's own way file
(round 349) its gate is opened and its volumes to 51 are passed, with both.
Since round 350 they cross its open ground to 53 and walk the structure after
it to volume 69, with both, and one run has gone from start-up to the third
level's last fight. Since round 351 they walk the fourth level to its end, with
both, and the fifth is played from its opening scene past its volume 17 with ways the
harness plans itself. Round 352's file leads them, with both, through that level's second
structure and onto the object its last fight is on, and with each C library one run has gone from start-up through the
third level's last fight into the fourth; one of them went on into the fifth.
Round 353 wins the fight on that object, with both, and the sixth level begins and is walked past its volume 17.
Left before it: the player's unit kept alive past volume 2; the fifth level's road from 90 to 24
without a life lost; the shut door before the sixth level's volume 48; the
search itself, which still does not find the stair from the platform;
`--answer-revert` in a real revert; and the look tests' other branch
should it come.
Of the Windows start-up, the Windows runtime and Wine, one thing is
open. 4 runs of 30 in rounds 340 and 341 ended by the host's signal 11
with no crash line, at 2,041 to 2,843 s (none of round 342's 26 runs
with the data, 12 of them on the Vulkan backend). Round 342 found what
such an end is: a fault on a thread the host's graphics driver made for
itself, which Wine's handler cannot take, so neither Wine nor the
start-up can report it; what that thread read is not known. The
software backend makes no such thread. Its fault of round 341 for the
link's two missing names is gone on main.
