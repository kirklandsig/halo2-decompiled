# How the program is put together

link.py compiles each file of `src/` with the port's compiler, clang for its `msvc-elf` target: Microsoft's C++
conventions (names, member calls, class layouts, structure packing, 4-byte stacks) in ELF objects that a Linux
linker takes. The port's own files are compiled by the commands their folders' tests name. A name the port or the
game defines is taken from there, and only what neither defines is looked for in the host's libraries
(`shadows.tsv` lists the names both have).

A program is made in these steps: the game's files and the port's files compiled side by side; the generated units
for inline-only functions; the copies of the objects with their names and records mended; the link with every
missing name allowed, which gives the lists; the same through the host's compiler driver, with the host's libraries;
and the program itself, `image-run.elf`, with a stand-in for each name still missing (none in the port's link). With
`--windows` the same sources are compiled once more for Windows and linked by `lld-link`.

## How the link program is laid out

`port/link.py` is the place to begin: it names the steps from the first compile to the summary's last line. A step is a
function of one thing, the `Link` (`state.py`): it reads there what the steps before it left, adds its own, and gives
`report.py` its lines for the summary. In `port/linker/`:

| Files | What they do |
| --- | --- |
| `options.py`, `tools_needed.py`, `tag_folder.py` | the command line, the tools looked for before anything is built, the folder one link works in |
| `commands.py`, `compiles.py`, `reuse.py`, `leftovers.py`, `compiler_errors.py` | how a file is compiled, several at once, when an earlier object is kept and when it is deleted, and what a compiler said |
| `game_files.py`, `port_files.py`, `inline_units.py` | the objects: the game's, the port's, the units for inline functions |
| `source_index.py`, `names.py`, `objects.py`, `host.py` | what is read: the source's text, the names' spellings, objects and programs, the PC's libraries |
| `linux_names.py`, `runtime_calls.py`, `replacements.py`, `own_copies.py`, `link_copies.py`, `doubled.py`, `joined_names.py` | what is changed in the copies that the linkers take, a section below for each |
| `host_link.py`, `missing_code.py` (with `missing_code.s`), `missing_globals.py` | the links of the Linux program, and stand-ins for what it lacks |
| `undefined.py`, `definitions.py`, `agreement.py`, `type_check.py`, `code_lists.py`, `compare.py` | the lists |
| `run_program.py` with `run_*.py`, `start_again.py`, `streams.py`, `progress.py`, `fault_report.py` | a run: its settings, its start and end, its report, the start with nothing changed |
| `samples.py`, `call_chains.py`, `scripts.py`, `watches.py`, `sample_report.py` | what is read from the program while it runs |
| `windows_*.py`, `wine.py` | the Windows program: its files, its link, its run and samples |
| `common.py`, `report.py` | what every step uses; the summary, `results.json` and the exit status |
| `tests/` | the checks of `link_test.py` |

| List in the tag's folder | What it holds |
| --- | --- |
| `undefined.tsv`, `missing.tsv` | every name no object defines, by group and with who asks for it; those the program can come to, or not, with the way there |
| `duplicates.tsv`, `doubled.tsv`, `bodies.tsv`, `type-clashes.tsv`, `signatures.tsv` | a name defined twice; by the game and by the port; with two bodies; with two types; with two signatures (`--reach`) |
| `inside.tsv`, `past.tsv`, `reach.tsv`, `alignment.tsv` | names inside a record; places past a variable's end, in the objects and, with `--reach`, in the code; the globals' alignment |
| `keep.tsv`, `runtime-calls.tsv`, `linux-names.tsv`, `globals.tsv` | the inline functions kept; the C library's names the game calls; the bridge; the missing globals' sizes |
| `loops.tsv` | the loops only another thread, or nothing, can end |
| `port-resolved.tsv`, `shadows.tsv`, `host-check.tsv`, `port-left-out.tsv`, `codegen-fail.txt` | the game's names that only the port defines; names of the PC's libraries defined here; what the PC's libraries answered; the files of the port, and of the game, with no object |
| `summary.txt`, `results.json`, `link.log`, `obj/`, `keep/` | the report, the same for a program, the linkers' words, the objects each with its log |

## The order at the linker, and three things arranged as it runs

`link.py` puts the game's objects first, then the port's, and the libraries last. The order matters.
A Linux linker takes a library's member only for a name still missing, and never for a weak one. On
Windows the C library has names the port defines too (the prints, `new`), and a linker that has met
the port's first keeps those. So the port's code goes in as objects, never as a library.

Some names have a body on both sides. The game's is kept, except where it would come to a function nobody has written:
so it is with the writer of a packed block, whose body in the game's source calls two functions of the console's
compression library ([the rule](names.md#a-name-the-port-and-the-game-both-have)). `compat/msvc.h` declares that one
weak besides, for a link by other means.

Three things are arranged at run time:

- **The end.** The console never ran the destructors of the game's globals: it restarted. Run at a
  program's end some of them fault. So the port ends the process itself, after its own functions
  for the end have run and before the game's would.
- **Misaligned vectors.** The game reads some vectors with an instruction that needs a 16-byte
  boundary, in buffers the port's compiler places elsewhere. The runtime catches the fault, does the
  instruction itself and goes on, with one line in the log for each place ([how](../../runtime/docs/crashes.md)).
- **Memory with a new user.** When the game lends memory from one part to another it tells the
  console; the runtime passes that on, so that the graphics card's copies of the old contents are
  dropped.

## An optimised game build

`--game-opt 1|2|3|s` optimises the game's files; the player's build uses `--game-opt 2`. **What the optimised game is
worth:** its own code then takes about two thirds of the time for each frame.

Plain `-O2` would hang before the title screen: the game waits in places for memory that another thread writes, plain
memory by the language's rules, and the compiler may read it once and keep the answer. The console's compiler did
not. link.py therefore adds flags that take away what clang would assume and the game's source does not keep to. The
last column is how many of some 1,870 objects each one changes at `-O2`, beside the others:

| Flag | What it keeps | Objects |
| --- | --- | --- |
| `-mllvm -enable-load-in-loop-pre=false` | a wait's read on each way round its loop | 284 |
| `-fno-finite-loops` | an endless loop written on purpose | 15 |
| `-fno-strict-aliasing` | reads through pointers to other types | 469 |
| `-fwrapv` | signed sums that wrap | 352 |
| `-fno-delete-null-pointer-checks` | a null test after a use | 358 |
| `-fno-strict-return` | the code after a function's end with no return | 126 |
| `-fno-omit-frame-pointer` | a frame pointer in every function, so a fault's report names the callers; this one is the link's wish, not the source's | 1,687 |

`--flag` comes after these and can undo each. One flag is left out on purpose: `-fno-strict-float-cast-overflow`.
The console's conversion of a number too large for its type keeps the low bits; with that flag clang gives the type's
largest number instead.

`loops.tsv` (`loops.py`, made with `--game-opt` unless `--no-loops` is given) shows such a hang without a run: it
lists each loop with no call in it whose way out never changes inside the loop, as `wait` when the test reads memory
each time round and `endless` when it reads none. `--compare TAG` names each wait of an earlier build that is now
endless. The list does not see a loop with a call in it, one of more than 40 instructions, or an indirect jump.

## The port's C files in SSE2

For a 32-bit PC clang 18 picks a processor without SSE (clang 21 one that has it), so a folder's command that names no
SSE flag would have its arithmetic done by the old floating-point unit. link.py adds `-msse2 -mfpmath=sse` to the
commands of the port's C files, for Linux and for Windows, unless a command names its own. `--host-fp folder` leaves
the commands as they are.

The Linux commands also get `-fno-pic`: the program lies at a fixed address, and clang's Linux target otherwise reads
each variable of the port through a table. Each command has `-mstackrealign`, since the game's stack is aligned to 4
bytes.

## The program's size and its start

The player's program is 8.5 MB, 6.5 MB of it code. Its debug information goes to a file beside it, which the program
names for a debugger. The 72 MB of memory that starts as zero costs nothing until it is used. The program asks the
system for the C library and its mathematical part only: the C++ library and the compiler's support library are linked
into it.

Everything before the game's main takes about 15 milliseconds. What a player waits for is link.py, before the
program starts. So link.py keeps, beside the program, what the program was made of (`start.json`): the compile
command, the options that shape it, and the size and time of the compilers, the linker and every file under `src/`,
`include/` and `port/`. A player's start (`--reuse --run`) that finds all of it the same starts the program at once;
link.py's own steps go on beside the game and print nothing. Any other option than the ones the one command gives
takes the long way, and `--relink` does so on request.

A start must never run a program made of something else, so each part is held to what cannot lie:

| What | How it is known |
| --- | --- |
| a file of the tree | its size, its change time, and the time the system itself noted the last change, which copying and unpacking cannot set; added and missing files count, texts for people (`.md`, `.txt`) do not |
| the compilers and the linker | the same, of the program behind the name, of every library it loads (a compiler's own code is in one) and of the host's 32-bit libraries and start-up objects |
| the program | the same; another file in its place is not started |
| the record itself | it is written last and in one step, when the program is on the disk, and deleted before anything is built |
| a file changed while the link ran | it is read before the first compile and looked at again after the last: the objects made from it are not kept, no record is written, and link.py says so |

## Stand-ins and missing names

A name still missing in a program that is made all the same gets a stand-in in `image-run.elf`: a function that says
its name and its caller and ends the program with status 99, or a global of zeros in its declared size. With
`--run-through` a stand-in returns zero instead and the run goes on, so one run lists every missing function in the
order the game calls them.

`undefined.tsv` lists every name an image lacks, by group: a game name whose file does not compile, one that has
another signature, one without a source, a platform name, a runtime name, a compiler's helper. The summary names the
platform's. A name that the port's own code calls only where there is one is no fault, but what the function is for does
not happen, so the summary names each of those that no file of the port gives.

## The Windows image

`--windows` links the whole game as a Windows program after the Linux one, by the recipe below and with the lists and
commands of `port/probe.py` and `port/runtime/test.py`:

- the game's files are compiled for clang's Windows target, with the same flags and the same generated units;
- the port's files are compiled over the runtime's stand-in headers where they want a header Windows lacks;
- the start is the port's own, and the import libraries are made from the export lists of a folder of 32-bit DLLs;
- one program is linked for each C library the folder has.

A name that one of the port's own files uses and an image lacks fails the step, each on a line of its own (status 4), as
a function of the game's does ([A program with a function missing](names.md#a-program-with-a-function-missing));
`--allow-missing` goes on. A port file that does not compile, for Linux or for Windows, fails its link too (status 3),
named with the compiler's first error; `--allow-left-out` goes on without it. A program that is not made for any other
reason, such as a name defined twice or a tool that is missing, fails the link as well (status 7), and the last line
says why; the Linux program is there all the same. GCC alone leaves out a port file that reads one of the game's headers
with inline assembly, as it does the game's own files.

**Both programs are held against each other at every such link** (`two_programs_test.py`, a few seconds), because one
line of the game's source may not become the same in both, and then a network game between the two systems drifts apart,
which no run says. Two things are looked for: a call of one C library function for Linux and of another for Windows,
which may round differently (a flag in `port/probe.py` or a name in compat's headers mends it); and two calls made the
other way round, as in `memcpy(a(), b(), size)`, which written as two lines are the same everywhere (only a plain build
is looked at for this, since an optimised one moves its code about). Such a function is named, and the output ends with
`NOT THE SAME GAME ON BOTH SYSTEMS`. The link does not fail for it, since each program is good by itself.

It is made on Linux with LLVM's tools; `link.py --windows` does all of it.

- The game's files compiled for `i686-pc-windows-msvc`, with `link.py`'s own units for the inline
  functions other files call.
- The port's C files with `-Iport/runtime/windows` first: small headers there stand for the C and
  POSIX ones and lead to `runtime/host_windows*.c`, so the sound, graphics and library files
  compile unchanged.
- The program's start, `runtime/windows/start.c`, with `start_msvcrt.c` or `start_ucrtbase.c` for
  one of Windows's two C libraries. It stands for the static part of Microsoft's library: the
  arguments, the constructors, Ctrl+C, thread-local variables, the report of a crash.
- Import libraries made from the lists of names in 32-bit Windows libraries: Wine's or a PC's own.
  Only those lists are read. Each system call is named with the size of its arguments.
- `lld-link` with `probe.py`'s `WINDOWS_LINK_FLAGS`, the port's objects first. One method table is
  defined twice, by the library folder and by the game, and the first is kept.

The program needs only what every Windows has: one C library, `kernel32`, `ntdll`, `winmm`, and for the window
`user32`, `gdi32` and `imm32`. It looks for the graphics driver, the sockets, the sound and the gamepads as it runs.
