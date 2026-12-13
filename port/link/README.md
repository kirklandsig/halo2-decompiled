<!-- port/link: how to run port/link.py (the port's link and run check),
     its current numbers, and the work it ranks. -->

# The port's link

`port/link.py` compiles every game source file the probe accepts to an
object, adds the port's own code, links one 32-bit image with missing names
allowed, and lists what the image still lacks. With `--run` it also links a
runnable image, starts it on the host and reports the first missing
function the game calls, or, with `--run-through`, every missing function
in the order the game first calls them. Its lists rank the platform layer's
work and show the declaration questions the game source still has for a
non-Microsoft link. Nothing here is part of the console build, and nothing
here changes the game source.

## Running it

From any checkout, with Python 3 and the compilers (no Wine):

    python3 port/link.py --compiler clang --run 20                # the port's compiler (clang, msvc-elf); run the image
    python3 port/link.py --compiler clang --run 60 --run-through --fake-objects
                                                                  # run past missing functions, list them in order
    python3 port/link.py --compiler clang --no-game-build         # the checker's build, to compare
    python3 port/link.py --compiler clang --target linux          # clang with the host's layout
    python3 port/link.py                                          # GCC, the probe's own command
    python3 port/link.py --compiler clang --compare TAG           # what changed since an earlier run
    python3 port/link.py --tag one --files src/actors.cpp         # a few files while working
    python3 port/link/link_test.py                                # link.py's own test (also --compiler gcc, --target linux)

With the game's own files (the user's copy of the disc's maps folder, read
only, never part of this repository):

    HALO2_PORT_DRIVE_D=/path/to/copy python3 port/link.py --compiler clang --run 60 \
        --trace-files --stack-words 512 --port-root /scratch/root
    HALO2_PORT_DRIVE_D=/path/to/copy python3 port/link.py --compiler clang --run 260 --frame \
        --press start-button@8/6,a-button@50/3,start-button@100/3   # past the title screen (below)

`d:` is then the user's folder, and the game's other drives go to the
scratch root (`--port-root`): the start-up copies its fonts to `z:` and makes
its cache partitions and saved-game buffers on `z:` and `n:` (about 1.5 GB
nominal, sparse). Since round 303 link.py deletes them itself once `run.txt`
has their numbers: every drive folder the run made (one a
`HALO2_PORT_DRIVE_<LETTER>` folder stands in for, and one that was there
before the run, are never touched), and the frame file; `--keep-run-files`
keeps them. `files.tsv` says which files the run opened on each drive, and
none for writing on `d:`; the summary gives no byte total for a drive the
user's folder stands in for.

**The scripted gamepad (`--press`).** A run has no input device (the
runtime's search of the host's event devices finds none a user can open
without a seat), and the title screen waits for the start button. With
`--press BUTTON@SECONDS[/HOLD]` (repeatable, or a comma list)
`port/link/pad.c` plugs one gamepad into the runtime's first free port at
the start and presses each button at its time for its hold (default 0.5 s),
through the runtime's own backend calls (`port/runtime/host_input.h`:
`port_gamepad_claim`, `port_gamepad_set_state`), as a host input device
would. The buttons are the game's own names (its text parser's list):
`a-button`, `b-button`, `x-button`, `y-button`, `black-button`,
`white-button`, `left-trigger`, `right-trigger`, `dpad-up`, `dpad-down`,
`dpad-left`, `dpad-right`, `start-button`, `back-button`, `left-thumb`,
`right-thumb`. The host's own gamepad search is turned off for such a run
(`HALO2_PORT_GAMEPADS=0`) unless the environment sets it, and `run.txt`
lists each press with its time. Without `--press` the file does nothing.
The times are seconds from the run's start; while the pixel stage runs in
software a menu frame takes about a second and a title frame about three,
so leave about 20 s between presses and hold each for a few seconds.

**The frame file (`--frame [N]`).** The graphics device writes presented
frame N, or without N the newest at most once a second
(`HALO2_PORT_FRAME_FILE`, `HALO2_PORT_FRAME_NUMBER`, port/graphics/README.md),
to the run's folder; `run.txt` gives its numbers (size, pixels not black,
distinct colours) and the file is deleted unless `--keep-run-files`.

The compile command is the probe's (`port/probe.py`'s `command()`, with its
defaults: gnu++11, the fastcall default and the whole game's build,
`GAME_BUILD=1`, for clang), with `-c -o` in place of `-fsyntax-only`. Options: `--tag` (output folder under `build/port/`),
`--jobs` (default 8), `--files`, `--compiler gcc|clang`, `--target` (a
target port/probe.py names, or a triple), `--std` and `--cc` (passed to the
probe's command), `--host-headers`, `--port-flags` (adds `-fcheck-new
-fno-rtti -fno-exceptions` where the probe's command lacks them, as GCC's
does), `--game-build` (defines `GAME_BUILD=1` with GCC too; clang's command
has it already), `--no-game-build` (clang: leaves it out, as the checker's
build does), `--define` (reaches the port's C files as well as every C++
file, so a switch such as port/online's native one is on in all of its
files), `--flag` (to measure a proposed flag, C++ files only), `--compare
TAG`, `--no-keep-inline`, `--online-native` (port/online's native families
too; the same as `--define PORT_ONLINE_NATIVE`), `--run [SECONDS]`,
`--run-through`, `--fake-objects`, `--port-root DIR` (below),
`--trace-files` (the run under strace: every file it opens, by drive,
`files.tsv`), `--stack-words N` (how many stack words a fault report lists,
default 64), `--press` and `--frame` (above), `--keep-run-files`,
`--no-global-stand-ins`, `--no-rename` (to measure what the
renamed link fixes), `--no-host-link`, `--no-types`, `--reuse`. Without
port/probe.py it uses a copy of the probe's GCC command.

What it writes under `build/port/<tag>/`:

| File | What it holds |
| --- | --- |
| `obj/` | one object and one log per file; `obj/port/` the port's own code |
| `keep/`, `keep.tsv` | the generated units that keep inline-only functions, and which function each kept, in which form (below) |
| `link-objects/` | the objects as linked whose names carry `@`, with it replaced (below): every object in a Microsoft-named link, the port's own objects that name a Microsoft name in a Linux-named one |
| `undefined.tsv` | every name the image lacks: symbol, objects that reference it, group, where it is or is not defined |
| `platform-todo.tsv` | the platform names ranked by how many objects reference them, with the calling convention the game calls each with, and (in a Linux-named link) the Microsoft name under which the port's own code already defines each |
| `platform-by-header.tsv` | the same names by the port header that declares them |
| `duplicates.tsv` | names two or more objects define (strongly; weak data of two sizes; weak data a strong definition of another size overrides), with sizes, definition sites and the size the image kept |
| `type-clashes.tsv` | globals (and, with Microsoft names, functions) whose objects disagree on the type |
| `type-clashes-text.tsv` | the same question from the source text of every file, compiled or not |
| `codegen-fail.txt` | files the probe accepts that do not compile to an object |
| `port-resolved.tsv` | names the game needs that the port's own code defines |
| `shadows.tsv` | names a game object or the port's code defines that the host's runtime also defines |
| `image.elf`, `link.log` | the image, objects only |
| `image-host.elf`, `host-link.log`, `host-check.tsv` | the second link, with the host's start-up code and libraries, and where it disagrees with the groups |
| `stand-ins.s`, `image-run.elf`, `run-link.log` | the third link (the second plus a stand-in for every missing function and global) |
| `globals.tsv`, `globals/` | the missing globals: each one's size, how it was sized (and in which file, when the first file that uses it leaves its type incomplete), and the declaration a game file using it sees; the units that measured them |
| `fake-objects.tsv` | with `--fake-objects`: the creating calls and where their pointer-to-pointer arguments are |
| `run/`, `run/root/` | with `--run`: the run's folder, and the folder its console drives map to (each drive a folder named by its letter; the drive folders the run made are deleted once `run.txt` has their numbers, unless `--keep-run-files`) |
| `run/frame.bmp` | with `--frame`: the frame file, deleted once `run.txt` has its numbers unless `--keep-run-files` |
| `run.log`, `run.txt`, `run-order.tsv` | with `--run`: the run's output, where it stopped (the code addresses on its stack; at a fault, what kind of access, or for a fault with no address the faulting instruction; at the time limit, every thread, what it waited in and the image's code on its stack), the files it opened (with `--trace-files`), what it left in each drive, and (`--run-through`) the missing functions in the order the game first calls them |
| `progress.tsv`, `progress/` | with `--run`: what the run reached, read from the port's devices while it ran: frames presented, clears, immediate primitives, draw calls (lane 4's device) and the sound mixer's frame (lane B's), a row each time one changed; and the helpers that measured the fields' offsets |
| `files.tsv`, `files-trace.txt` | with `--run --trace-files`: every file the run opened by name in a console drive's folder (the root's, or one a `HALO2_PORT_DRIVE_<LETTER>` names), with its opens, failed opens and opens for writing, its size and whether it is a file or a folder; and strace's record (paths, flags and results; nothing a file holds) |
| `compare.txt` | with `--compare`: files that now build or no longer build, names new and gone |
| `summary.txt`, `results.json` | what is printed, and every file's status |

Groups, decided only by where each name is or is not defined:
game-not-compiled (its definition is in a file that does not compile yet),
game-other-signature, game-not-emitted (defined in a built file whose object
does not define it: `#if GAME_BUILD`, static in its file, or inline where no
generated unit could keep it), game-no-source, platform (declared under
port/platform or port/compat, a library function in config/functions.csv, a
member of a scope the game only declares locally, or declared by no game
file), runtime (the host's 32-bit C and C++ libraries define it, by `nm
-D`), compiler-helper (the compiler's support libraries or the linker
define it). The host link checks the grouping: every name grouped runtime
or compiler-helper must be resolved by it and every other name must not;
`host-check.tsv` lists any name where they disagree.

The port's own code joins every link: every `*.c` and `*.cpp` file of
every folder of `port/` (the compiler layer, the platform layer, the
runtimes and devices: `port/runtime`, `port/graphics`, `port/sound` and
`port/library` today, `port/online` and `port/link`: its start-up
`start.cpp` and the scripted gamepad `pad.c`), so a new folder
joins without a change to link.py (lane B's sound device and library
calls joined this way when they reached main: 42 port files in all).
Tests are left out: `*_test.*` and their helpers `*_test_*.*`
(port/online's `online_native_test_host.c`). C files are built for the
host's ABI with the compiler and flags their folder names (a `RUNTIME_CC`
list in one of the folder's Python files, the command the folder's own
`test.py` builds its code with, as port/runtime, port/graphics,
port/sound, port/library and port/online have), with its warnings left
out, or else clang (GCC with `--compiler gcc`) and the runtime's flags;
C++ files as a game file is. port/sound's command names a generated
include folder (`build/port/sound/include`) that holds a C view of the
sound header only while that header needs one; it does not exist since
the header compiles as C, and a stale one left by an older run of the
sound test would be read first. `--define` reaches both;
`--online-native` adds port/online's `PORT_ONLINE_NATIVE` to that folder's
files, as its README says, so its native families replace their offline
answers (round 298's link.py gave `--define` to the C++ files only, and
the native switch then left 21 of port/online's own host calls missing).

Every object goes to the linkers as an object, the port's runtimes too,
never as an archive: GNU ld takes an archive member only for a name still
undefined when it reaches the archive, and never for a weak reference, and
the compiler layer's file opening reaches the platform runtime's path
mapping by a weak reference (port/README.md, "Linking"). The host link adds
`-pthread`: the runtimes start threads (the gamepad search, the graphics
device's vertical blank); on this host's C library it changes nothing.

## Start-up and the run

`port/link/start.cpp` is the port's `main`. The host's start-up code runs
the game's static constructors and then `main`, which calls the game's own
start, `function_12190` (the console build's main), and returns 0.

**The end of a run.** The console never runs the game's exit-time
destructors (its game ends by rebooting), but the host's C library runs
every exit-time function when the process exits: on the port's dashboard
launch, which ends the program, and on a return from `main`. The game's
static objects register their destructors while the static constructors
run, before `main` (29 in 22 files on main, the network observer among
them, whose destructor faulted after a system link join). So `main` first
registers an exit-time function of its own that ends the process at once
with the exit status. Exit-time functions run in the reverse order of their
registration, so the port's own ones, registered later (the sound device's
output, the push buffer recorder), still run first, and the game's
destructors never run. `link_test.py`'s exit check shows both, with a plain
`main` as the control.

`--run` links a third image, `image-run.elf`: the host link plus
`stand-ins.s`, generated assembly with one stand-in for each missing
function and each missing global, and runs it in `run/`.

The run's console drives (the platform runtime's paths: `HALO2_PORT_ROOT`)
are `run/root/`, made fresh for each run, unless `--port-root DIR` names
another folder: the start-up makes its cache partitions, saved-game
buffers and preferences there (about 1.5 GB nominal, sparse files that take
a few kilobytes), which used to go to the user's data folder. A drive the
user points elsewhere (`HALO2_PORT_DRIVE_D` and the like) is passed through.
`run.txt` ends with what the run left in each drive; `d:` empty means the
game found none of its own files, which the port does not supply (below).

- A function's stand-in prints the function's name and its caller and exits
  with 99. With `--run-through`, one whose name gives its argument bytes
  (Microsoft's standard and fast call names, C++ functions by their
  Microsoft name; every Linux name when the compiler defines the
  conventions away) reports its first call, pops its arguments as the
  callee would and returns zero (0.0 for a float result), so the run goes
  on; `run-order.tsv` lists the missing functions in the order the game
  first calls them.
- With `--fake-objects` such a stand-in also stores, through each argument
  its declaration gives as a pointer to a writable pointer (`T **`, the way
  a creating call hands back its object), the address of a fresh
  zero-filled 4 KB block. The declaration is the one the game is compiled
  with (a port header's first, then the game's own; typedefs followed), and
  each argument's place comes from the convention (stack, `ECX`, `EDX`).
  Without it the graphics device's creation leaves the device pointer null
  and the game's start-up gives up at once.
- A missing global gets a zero-filled stand-in (16-byte aligned), so the run
  reads zero where it used to fault at address 0. Its size is the
  compiler's: a unit includes a game file that uses the global and declares
  `char[sizeof(name)]` (access checks off, for a class's static member).
  When the type is incomplete in that file, the next file is tried, up to
  four: the files whose objects use the global, then built files that
  declare it, then built files that name it (`globals/<file>.<n>.cpp`). An
  array declared without a bound gives only its element's size; its
  stand-in covers the highest constant offset the objects add to it (read
  from their relocations) and at least 4 KB, as does a global no file
  measures (on main: none with clang, 3 with GCC, each used by one file
  only, whose type it leaves incomplete; `globals/<file>.log` keeps each
  attempt's errors). `globals.tsv` lists each one with its size, how it
  was sized and the declaration (file and line).
  Virtual tables and type information are left at 0 (a zeroed table would
  only move the fault). `--no-global-stand-ins` leaves every global at 0.
- A fault handler, installed before the static constructors run, reports
  the signal, the faulting function, the address it touched, the
  processor's error code and trap number, and the code addresses among the
  stack's top 64 words (the calls that led there, and some stale ones), and
  exits with 99. An address in the lowest 64 KB, which the host never
  maps, is named from the error code: a read, a write, or a call or jump
  through a null pointer, with the offset past it (the field a null
  object's read or write reaches), and a missing global only when the run
  image leaves some at address 0 (how many). Before round 300 such a fault
  was put down to a missing global left at 0 even in an image that left
  none there (lane B's voice fault on main, a read through a null effects
  record whose global the link defines). A fault with no address is named
  from the faulting instruction, read from the image: a general protection
  fault (trap 13) at an SSE instruction that needs its memory operand
  16-byte aligned (the console build aligns a type or global this build
  does not), and an invalid instruction (trap 6) at `ud2`, the compiler's
  trap for code it treats as unreachable (a switch's `__assume(0)` default
  reached with a value outside its cases). Before round 301 both read as
  "address 0x0 (a null pointer)". `--stack-words` widens the window: the
  data run's callers sit past 64 words, under functions with large frames
  (a 512-word window can end a report early on a thread whose stack ends
  sooner).
- With `--trace-files` the run goes under strace (when it is installed),
  which records each file the run opens by name, with its flags and result,
  and nothing a file holds. `files.tsv` lists the ones in a console drive's
  folder, by drive, in the order the run first opened them, and run.txt
  sums them up (files, folders listed, not found, opened for writing). The
  time limit's snapshot and signal go to the image, strace's child.
- At the time limit, just before its signal, link.py reads every thread of
  the run from `/proc` (the run is its child, so no debugger is needed):
  what each was waiting in (a futex, a sleep, a poll) and the image's code
  on its stack, 16 KB from the stack pointer up (innermost first; some
  entries are stale). A thread that is running at that moment gives no
  registers, so a main thread caught between two waits is read again, up to
  25 times 20 ms apart. `run.txt` lists them, and the summary names the main
  thread's. Then the run gets SIGTERM, which the handler reports as it does
  a fault (passed on to the main thread when another thread catches it). A
  thread waiting in the host's C library has the library's and the device's
  frames above the game's, deeper than the handler's 64 words, so the
  snapshot is what says where a paced frame loop was.
- While the run goes, link.py reads what it reached from the port's
  devices every 0.1 s, through `/proc` as above: lane 4's frames presented,
  clears, immediate primitives and draw calls (draws from vertex streams
  and index lists), and lane B's mixer frame, whose first move after its
  start-up value is the game's sound update driving the device's work.
  Each field's offset and size come from a small helper built with the
  device folder's own C command (`progress/`), so a change in a device's
  record is followed, and a field the helper cannot measure is named
  instead of read. `progress.tsv` has a row each time a counter changed,
  and run.txt's progress line, also in the summary, gives each counter's
  last value and when it first moved. The last read is just before the
  time limit's signal; a run that ends by itself may change a counter
  after the last read (0.1 s).

When the compiler keeps Microsoft's conventions (clang reads the keywords;
lane 12's GCC layer maps them to GCC's attributes), a Linux name, which
records no convention, does not tell a stand-in how to return, so with GCC
and clang's linux target every stand-in stops the run. link.py asks the
preprocessor whether the conventions are defined away (main's seed header
does).

`link_test.py` builds small objects with Microsoft-named calls of each
convention, links them with link.py's stand-ins and checks: the stop, the
fault report (a read at address 0, named a missing global when the globals
are left there), the run-through (each call reported once, in order, with the
stack pointer unchanged across the calls), the stand-in objects (in a
register and on the stack), the global stand-ins and their sizes, a write
0x14 bytes past a null pointer in the image whose globals all have stand-ins
(named a write past a null pointer, no missing global), two
classes' member functions of one name defined in two objects (the renamed
link), the time-limit report, the thread snapshot of a run waiting in a
system call at the time limit (the main thread waiting, `main` on its
stack), the two faults with no address (`ud2`, and an aligned SSE store 4
bytes past a 16-byte boundary), the file trace (a small host program's opens
on `d:` and `z:` in a scratch root, with any `HALO2_PORT_DRIVE_*` of the
caller's cleared, so the test never reads the user's data and passes with
none present), the end of a run (`start.cpp`), and the progress readout (a
small program that counts frames and draw calls in lane 4's device record,
built with port/graphics's command, read while it runs; and the mixer
line's first move), the scripted gamepad (`pad.c` with a stand-in for the
runtime's two gamepad calls: each press at its time for its hold, in the
order of the times, and a bad entry left out) and the clean-up after a run
(the drive folders the run made and the frame file deleted, a folder that
was there before and one a `HALO2_PORT_DRIVE_*` folder stands in for kept,
and a made-up frame's numbers). Round 303: 21 checks pass with the port's
compiler, 16 pass and 1 skips with GCC and with clang linux. It builds at -O0: with optimisation the
compiler may defer a caller's argument pops, so the stack check would not
show a stand-in's mistake. `--no-rename` shows the names check failing.

### Where the run stops (the port's compiler)

On main as of round 303 every port lane's layer is merged, every game file
compiles with the port's compiler, the image lacks no name, and the game
source answers every layout question the data runs of rounds 301 and 302
found: the loading text's vertex format, the 8,000-byte block and the
orientations storage's alignment (round 301), and the main menu's world
view (round 302: `g_4e9c8c` is a name for `g_4e9bd4[0].state`, and the
observer's four limits take retail's start-up values). Round 301's fourth
(the Havok pools) is not met on main. No run needs a stand-in:

| Build | Missing functions the run goes through | Where it ends |
| --- | --- | --- |
| main, `--run`, no game data | 0: the host link leaves no name undefined | still going at the time limit, in the frame loop (below) |
| main, `--run-through --fake-objects` | 0 | the same |
| main, the game's data on `d:` | 0 | still going at 120 s: the title screen, waiting for the start button (below) |
| main, the data and the scripted gamepad (`--press`) | 0 | through the profile, the main menu and the campaign's screens into the first campaign level's load: at "LOADING 86%", 478 s, a null read in `cross3f` (stop 7, below) |
| a scratch fix root with stop 7 answered, the data and the gamepad | 0 | the same screens and load: at 482 s a null write in the level's first physics step (stop 8, below) |

**Without the game's data.** The sound start-up runs on lane B's device
and the game reaches its frame loop: lane 4's device presents 60 frames a
second, each cleared and none with anything drawn. At the time limit the
main thread waits in the device's paced swap, called from the game's
present (`function_13f10`), from `function_223240`, one loop pass
(`function_12b450`), `function_137c20`, the main loop (`function_12b690`)
and the game's main (`function_12190`).

**With the game's data (round 303).** The user's copy of the disc's maps
folder on `d:` (`HALO2_PORT_DRIVE_D`, read only; nothing of it is in this
repository, and no map is named here). In the order the run meets them,
on main (times from runs without the file trace; a traced run is about
0.1 s later at the start and up to 40 s later in the menus):

- 0.1 s: the font table and its fonts are read and copied to `z:`; the
  loading screen.
- 0.15 s to 2.2 s: the first map is read.
- 2.3 s: the main menu's session starts (the physics world, a second map,
  the structure's index). **The first sound update**: the mixer moves
  from then on (2.41 s traced).
- 3.5 s: **the first draw call. The world view draws on main**, with no
  fix root (3.61 s traced; 14,222 draws in 120 s). From frame 136 (3.6 s)
  **the title screen**: the logo, its "press start" line and the 3D scene
  behind them, drawn by lane 4's pixel stage in software, so a title frame
  takes about 3 s (180 frames in 120 s). The game waits there for the start
  button; a run has no input device.

With the scripted gamepad (`--press start-button@8/6,a-button@50/3,
start-button@100/3,a-button@140/3,a-button@185/3,a-button@215/3,a-button@300/3`)
the game's own screens follow, in order (the times are the presses'; each
screen shows 10 to 25 s after its press, up to 50 s with the file trace,
since a menu frame takes about 1 s):

1. 8 s, start: **choose profile** at about 18 s ("Create New Profile", and
   a "Default" entry the dpad did not select).
2. 50 s, A on "Create New Profile": **the profile name keyboard** at about
   74 s, with the game's default name.
3. 100 s, start ("done"; the A press at 140 s lands on the keyboard too
   when the run is slower): the profile is written to `u:` (2 files) and
   **the main menu** follows (campaign, Xbox Live, split screen, system
   link, settings). In the frame file its frames alternate with frames of
   the title scene behind it.
4. 185 s, A on "campaign": **campaign options** (new campaign,
   cooperative).
5. 215 s, A on "new campaign": "saving game" (3 files on `u:`), then
   **choose difficulty** ("normal").
6. 300 s, A on "normal": **the first campaign level's load**: four more
   files are opened on `d:`, the loading screen runs at 60 frames a second
   from about 450 s (its percentage rising), and at "LOADING 86%", 478 s
   (traced):
7. **Stop 7** (owner: the game source): a read at address 4 in `cross3f`
   (`include/vector_products.h`), its first operand null, called from
   `function_32350` (`src/unknown_0350e0.cpp`, the call at `+0x505`: the
   box's left vector, `cross3f(&up, &forward, &box.matrix.left)`).
   `function_32350` gives the light's shape a local `byte shape[0x74]`
   (line 8852) and passes it to `function_c1930` and `function_c1a80`
   (`src/unknown_0bffa0.cpp`) as an `s_light_shape_ab`, which is 0x7c bytes
   there; `function_c1a80` writes the cone's `endpoint` at +0x70 to +0x7c.
   In the port's frame the 8 bytes after the buffer hold the reference
   `up`, so the cross product reads through null. The file's two other
   callers give the shape 0x7c bytes (lines 4485 and 7972), and the
   function's own notes give its frame as 0xb34 against retail's 0xb40.
   With the buffer at 0x7c in a scratch fix root (one line changed;
   measurement only, the game source is never changed) the run passes this
   point and goes on to:
8. **Stop 8** (owner: the game source, the physics library), 482 s in the
   fix root: a write at address 0x10 in `function_31c100`
   (`src/unknown_31c100.cpp`, `scratch->active = 1`), from
   `class_3193c0::integrate` (`src/lane_a_motion_leaves.cpp`),
   `class_31ad80::integrate` (`src/unknown_31a8c0.cpp`) and
   `simulation_316a20::function_316a20` (`src/unknown_316a20.cpp`): the
   level's first physics step. Its scratch block `g_484b38`
   (`src/unknown_31c100.cpp:20`) is null: nothing in our source writes
   it. What sets it in retail (or under which name retail's writer reaches
   it) is the question.

The network page heap: the network configuration's initializer writes its
two sizes (1 MB and 64 KB), and the network stage start takes 1 MB and
places the heap at 0x82638000, inside the console's physical range the
runtime reserves; no global is missing, so no stand-in is involved.

In every report a caller's or a stack entry's offset is the call
instruction's last byte (the return address minus one), so it names the
call, not the instruction after it (`function_1253d0+0x1ef` returns to
`+0x1f0`).

Before the renamed link (`--no-rename`) the run went to the wrong function
after the second missing call: the game's graphics device release went to
port/online's voice engine release, and the run faulted outside the image's
code (below).

## Microsoft names and the linkers

A Microsoft name such as `?v3@c_main_menu_screen@@UAEXXZ` carries `@`, and
both linkers read `name@rest` as a symbol version of `name`. GNU ld makes
the names of every class's function `v3` (with no parameters) one symbol
`?v3`: two definitions clash (908 "multiple definition" errors in the
port's link, every class's numbered virtual slots `v0` to `v19`,
`get_load_proc`, `update`, `cast_ray` and others), and with
`--allow-multiple-definition` the first definition silently takes every
call. ld.lld cannot leave such a name unresolved at all. So link.py links a
Microsoft-named image from copies of the objects (`link-objects/`, made with
`objcopy --redefine-syms`) whose names have `@` replaced by a character no
name uses (`~` today), puts the same names in its stand-ins, and turns
every name it reads back from the link back into the real one. The game's
objects and every list keep the real names.

A Linux-named link (GCC, clang's linux target) renames the same way when
any object names a Microsoft name. The port's runtimes are written for the
port's compiler, so they define and call Microsoft names, which in a
Linux-named link only the port's own objects carry (238 in 23 objects with
GCC). Since lane B's library joined the link its page allocator calls the
Microsoft-named `operator delete`, which only clang's build of port/compat
defines; with GCC nothing defines it, and ld.lld stopped at that one name:
round 300's Start GCC link failed (0 bytes), and the linker's own offset
table name it would have defined fell into the platform group (the host
check disagreed). Renamed, the link succeeds and the name is listed as
missing like any other.

### Weak and strong definitions of one name

The game's network page allocator writes its derived class's table pointer
after the library constructor returns, and the game's own file
(`src/unknown_081780.cpp`) emits that table as a weak one-slot table, while
the other files call slots up to 13. port/library defines the same table
strongly, with the slots the game uses (56 bytes). The linkers keep a strong
definition over weak ones wherever each comes in the link, so the image
holds the library's table; `duplicates.tsv` lists every such pair (weak
data a strong definition of another size overrides) with the size the
image kept, so a link that took the weak one would show. One such pair in
the port's link (that table, 4 and 56 bytes, the image keeps 56), and one
more in clang's linux link: the class `c_2def90` is defined in six places
(five files and a header) with four different base lists, and under the host's layout the file that defines its
first virtual function out of line (`src/unknown_2e8240.cpp`) emits its
table strongly (36 bytes) over another file's weak one (16 bytes); the
port's compiler emits it only where the console build does.

## Inline-only functions

A function that is inline (`inline`, `__inline`, `__forceinline`) in its own
file and called from other files gets no out-of-line copy: no compiler
emits an inline function its own file does not call.

link.py keeps them without changing the game source. For each built file
that defines one, it compiles a generated unit, `keep/<file>.cpp`, that
includes the game file and then uses each function: it takes the
function's address (a plain name), or passes it to a typed template (an
overloaded name), or, for `__forceinline` functions, constructors and
virtual members, which clang does not emit out of line from an address,
calls it with placeholder arguments after `#define __forceinline inline`.
The unit's object replaces the file's own when it defines every name the
file's object did; `keep.tsv` says which form kept each function.
`--no-keep-inline` leaves the units out. On the port's compiler 64 are kept
in 47 files, and none is left. With `--no-game-build` three names stay
missing as not emitted: two drafts other files call and one global, all
inside `#if GAME_BUILD`. No compiler flag does what the units do
(`-femit-all-decls` still misses 16, measured in round 297).

With optimisation (`--port-flags=-O1` or `-O2`) more functions are
inline-only, since the files' own calls to them are expanded: 100 in 71
files. Until round 302 the units kept 1 of them at -O1: the optimiser
expanded the function that uses them, and dropped each address the typed
templates do not read, so nothing named the inline functions any more. The
function that uses them, and the templates it passes their addresses to,
are now compiled unoptimised and never expanded (clang's `optnone`, GCC's
`optimize("O0")`), whatever the level, so every address and call stays: 100
of 100 are kept at -O1 and at -O2 (the host link then leaves no name
undefined), and the -O0 link is unchanged.

On clang's linux target three inline constructors stay missing: the Linux
ABI names a constructor twice (complete and base object), and clang emits
an inline one's complete-object name as an alias it drops when nothing in
the file uses it. The port's compiler (one name per constructor) does not
meet this.

## Current numbers (2026-12-12, 1,825 game files)

Main has every port lane's layer (lane 12's compiler layer and probe,
lane 4's system services, graphics device and runtime, lane B's sound
device and library calls, lane 14's networking, online and voice), and
every game file compiles with the port's compiler. No fix root is needed
for a run without data, and with the data the world view draws on main
(above). Round 303 measured the rows marked (303); the others are round
302's, and each would now count 6 more runtime names: the host C library
calls of `port/link/pad.c` (`clock_gettime`, `nanosleep`, `pthread_detach`,
`qsort`, `strtod`, `strtok_r`), which the host links resolve.

| Tree, compiler | Objects | Undefined | not compiled | other signature | not emitted | no source | platform | runtime | helper | Duplicates (strong; weak a strong overrides) | The run (`--run`) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| main, clang msvc-elf (the port's compiler) (303) | 1,825 | 150 | 0 | 0 | 0 | 0 | 0 | 144 | 6 | 0; 1 | the frame loop, 60 frames a second |
| the same with `--no-game-build` | 1,825 | 147 | 0 | 0 | 3 | 0 | 0 | 138 | 6 | 0; 1 | 2 missing, then a null read in the AI start-up |
| the same with `--online-native` | 1,825 | 160 | 0 | 0 | 0 | 0 | 0 | 154 | 6 | 0; 1 | the frame loop |
| the same at -O1 (`--flag=-O1`) | 1,825 | 146 | 0 | 0 | 0 | 0 | 0 | 140 | 6 | 0; 1 (and 3 weak, sizes differ) | the frame loop |
| main, clang linux (303) | 1,821 | 424 | 28 | 23 | 3 | 0 | 211 | 152 | 7 | 2; 0 | stops at an inline constructor, from a static constructor |
| main, GCC (the probe's command) (303) | 338 | 452 | 249 | 4 | 0 | 2 | 48 | 140 | 9 | 0; 0 | stops at `function_12190` (not compiled) |

Every file the probe accepts compiles to an object (no code generation
failures in any row), every image links (the port's compiler: a 9.3 MB run
image, 5.4 MB at -O1), and in every run the host link agrees with the
groups. The port's own code defines 418 names main's msvc-elf objects need.
With the port's compiler the host link leaves no name undefined: the 150
are the host's C and C++ library names and the compiler's helpers, which
the host's libraries supply. The weak name a strong one overrides is the
network page allocator's table of virtual functions (lane 14's
`port/library/pages.c` and `src/unknown_081780.cpp`; the image keeps the
port's). At -O1 three inline virtual members of `c_child_transform`
(`include/child_transform.h:47-55`) are emitted in two files with
different sizes (`src/unknown_2de7b0.cpp`, where they call the member they
forward to, and `src/unknown_2de890.cpp`, which defines that member and
expands it): one source body, either copy is right.

In the Linux-named links (clang linux, GCC) every platform name, and the
library functions grouped "other signature", are names the port's own code
already defines, under the Microsoft name the port's compiler gives them
(`_Name@N`, `@Name@N`, `?Name@...`); `platform-todo.tsv` says which. Those
links would need the runtimes built with the game's own conventions and
names for a Linux target, not new platform code.

## The platform layer's work

No platform name is missing from the port compiler's link: lane 4's
runtime and graphics device, lane B's sound device and library calls and
lane 14's port/online define every one the game's objects call (the
generated `platform-todo.tsv` is empty for it). What the platform layer
still has to do is behaviour, not names, and with the game's own data the
run now reaches both (above):

- Drawing: since lane 4's round 336 the pixel stage draws textures, the
  game's pixel programs, blending and the depth test, and the stream draws
  read the game's vertex streams, so the title screen, the menus and the
  level's loading screen are drawn from the game's own pictures; in
  software a title frame takes about 3 s and a menu frame about 1 s.
- Input: a run has no input device (the runtime's search finds no event
  device a user can open without a seat); `--press` drives the runtime's
  own gamepad calls instead (above).
- Sound: the game's sound update drives lane B's device from the session's
  start (2.3 s).

## Declaration questions for the game source

A Microsoft name carries the type, so the port's compiler links these as
the console does; a Linux-named link (GCC, clang's linux target) gets one
symbol for each (`type-clashes.tsv`, `duplicates.tsv`):

- `g_468778`: `vector2f *` (`src/unknown_1b0cd0.cpp:72`, declared at
  `src/unknown_0de080.cpp:45`) and `point2f *` (`src/vehicles.cpp:519`,
  declared in six more files): two definitions.
- `g_485ac0`: `word` (`src/unknown_0167a0.cpp:310`, declared at
  `src/unknown_01cf50.cpp:1897`) and `short` (`src/unknown_12b070.cpp:143`,
  declared in three more files): two definitions.
- `object_get(long)`: inline, returning `s_object *` (`src/unknown_29f5b0.cpp:83`)
  and `s_slot_object_view *` (`include/slot_handler.h:466`, 73 objects).
- `unit_try_and_get(long)`: inline, returning `s_object *`
  (`src/unknown_29f5b0.cpp:687`) and `s_unknown_225f80_unit *`
  (`src/unknown_225f80.cpp:90`).

The last two bodies agree today, so a Linux link that keeps one copy
works. (`g_45dbc0`, two definitions in round 301, has one on main.)

The data runs add questions of layout, which matter to the port's compiler
too, since its image does not place globals at retail's addresses and its
frames are not retail's. Rounds 301 and 302's are answered on main (the
fourth of round 301, the Havok pools' life cycle, is not met there).
Round 303's two, in the order the first campaign level's load meets them
(above, stops 7 and 8):

- `function_32350` (`src/unknown_0350e0.cpp:8852`): `byte shape[0x74]`,
  passed as an `s_light_shape_ab` (0x7c bytes in `src/unknown_0bffa0.cpp`,
  whose `function_c1a80` writes all of it); the file's other two callers
  use `byte shape[0x7c]` (lines 4485 and 7972), and the function's notes
  give its frame as 0xb34 against retail's 0xb40.
- `g_484b38` (`src/unknown_31c100.cpp:20`): the physics solver's scratch
  block, which nothing in our source writes; `function_31c100` writes
  through it at the level's first physics step.

## Toolchain notes

- **GNU ld for Microsoft names, renamed.** See "Microsoft names and the
  linkers" above.
- **`-no-pie`.** Code for Microsoft's targets is not position-independent.
  The host's compiler drivers link a position-independent executable by
  default; the msvc-elf objects then link only with text relocations. With
  `-no-pie` they link cleanly. The host link uses it for every target.
- **`-fcheck-new`.** A new-expression tests the allocation for null before
  it constructs, as the console's code does; without it clang drops that
  test and the game's own (port/README.md). It is in the probe's clang
  flags; `--port-flags` adds it for GCC.
- **`-fno-rtti -fno-exceptions`.** The console build has neither, and the
  game uses neither. Without them the msvc-elf target fails in clang's back
  end; both are in the probe's clang flags.
- **The fastcall default reaches the platform layer.** The port compiles
  every file as the console build does, with fastcall as the default
  convention, so a platform function declared without a convention of its
  own is a fast call (`@Name@N`); one declared `WINAPI` is a standard call
  (`_Name@N`, N the bytes of its arguments). The native code must use the
  convention the game calls with (`platform-todo.tsv`'s convention column).
- **Microsoft names keep a global's type.** Two files that give one global
  two types are two symbols in the console build and in an msvc-elf link,
  and one clashing symbol in a Linux-named link (`type-clashes.tsv`).
- **Compiler helpers.** clang's code for Microsoft's targets calls
  Microsoft's helpers for 64-bit division and for large stack frames, which
  no host library has; the port's C runtime defines them.
- **The port's definitions come first.** Every link puts the objects
  (game and port) before the libraries, so a name the port's runtime
  defines is taken from it, not from a library. `shadows.tsv` lists every
  name the port's code or a game object defines that the host's runtime
  also defines (none on this host).

## What the link needs next

In order of what each brings in (the port's compiler):

1. The two layout questions the first campaign level's load meets (above,
   stops 7 and 8), answered in the game source: then a run with the data
   and the scripted gamepad goes past the level's load into its first
   physics step and, after that, its first frames.
2. Speed: with the pixel stage in software a run needs about 480 s to
   reach the level's load; lane 4's Vulkan backend drawing the pixel
   stage, or a faster software path, shortens every data run.
3. The declaration questions (needed by any Linux-named link).
