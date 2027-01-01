# How the program is put together

To follow or change the build, start with `port/link.py`. By default it builds a 32-bit Linux program.
Clang's `msvc-elf` target gives the game Microsoft's C++ conventions (names, member calls, class layouts,
structure packing and 4-byte stack alignment) in ELF objects a Linux linker can read. The port's C++ files
use the game's command. For C files the Linux build looks for `RUNTIME_CC` in the folder's Python files and
uses `PORT_C_FLAGS` in `port/linker/commands.py` if it finds no command.

To follow a build, look in `build/port/TAG/`. `--tag` names the folder. The default is `link`.

1. The game's files and the port's compile side by side. `link.py` then makes the extra copies of inline
   functions and [prepares the names in the objects](names.md).
2. `image.elf` links the objects alone, allowing missing names.
3. `image-host.elf` adds the host's libraries to see which names they supply.
4. With `--windows`, `link.py` builds the [Windows programs](#the-windows-image) now.
5. `image-run.elf` is the Linux program to run. It includes the [stand-ins](#stand-ins-and-missing-names)
   for missing functions and variables.

## How the link program is laid out

Begin with `main()` in `port/link.py`. The steps share one `Link` object, defined in `port/linker/state.py`.
Each step reads the earlier results, adds its own and leaves lines for `report.py` to put in the summary.
The files below are in `port/linker/`. `__init__.py` sets the module search path.

| Files | What they do |
| --- | --- |
| `options.py`, `tools_needed.py`, `tag_folder.py` | the command line, the tools looked for before anything is built, the folder one link works in |
| `commands.py`, `compiles.py`, `reuse.py`, `leftovers.py`, `compiler_errors.py` | how a file is compiled, several at once, when an earlier object is kept and when it is deleted, and what a compiler said |
| `game_files.py`, `port_files.py`, `inline_units.py` | the objects: the game's, the port's, the units for inline functions |
| `source_index.py`, `names.py`, `objects.py`, `host.py` | what is read: the source's text, the names' spellings, objects and programs, the PC's libraries |
| `linux_names.py`, `runtime_calls.py`, `replacements.py`, `own_copies.py`, `link_copies.py`, `doubled.py`, `joined_names.py` | [what changes in the copies the linkers take](names.md) |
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
| `replaced.tsv` | marked replacements, including failures, and which definitions the image kept |
| `loops.tsv` | the loops only another thread, or nothing, can end |
| `port-resolved.tsv`, `shadows.tsv`, `host-check.tsv`, `port-left-out.tsv`, `codegen-fail.txt` | names only the port supplies to the game, names also defined by the host's libraries, disagreements between `undefined.tsv` and the link with those libraries, port files left out and game files that pass the syntax check and give no object all the same |
| `summary.txt`, `results.json`, `link.log`, `host-link.log`, `run-link.log`, `obj/`, `keep/` | the report, the same for a program, the linkers' words, the objects each with its log |

## The order at the linker, and three things arranged as it runs

On Linux the game's objects come first, then the port's. On Windows the port's come first. Both links put
the libraries last. A Linux linker will not take a member out of an archive for a weak reference alone.
So the port supplies its code as individual objects. On Windows the port's definitions of names such as
`new` are already there when the linker reaches the C library.

Where the game and the port both define a name, [a separate rule](names.md#a-name-the-port-and-the-game-both-have)
decides which definition to keep. In Clang C++ builds for ELF, `compat/msvc.h` also marks the game's `zlib_pack_buffer` weak.

Three things are arranged at run time:

- **The end.** The console never ran the destructors of the game's globals: it restarted. Run at a
  program's end some of them fault. So the port ends the process itself, after its own functions
  for the end have run and before the game's would.
- **Misaligned vectors.** The game reads some vectors with an instruction that needs a 16-byte
  boundary, in buffers the port's compiler places elsewhere. By default the runtime handles the fault and runs the
  instruction itself. `HALO2_PORT_SSE_FIXUP=0` turns this off. It logs each of the first 64 places once ([how](../../runtime/docs/crashes.md)).
- **Memory with a new user.** When the game lends memory from one part to another it tells the
  console; the runtime passes that on, so that the graphics card's copies of the old contents are
  dropped.

## An optimized game build

`--game-opt 1|2|3|s` optimizes the game's files and the port's C++ files. The player's build uses
`--game-opt 2 --port-opt 3`. The second option sets the optimization level for the port's C files, except for the separate Windows commands for `msvc_runtime.c` and startup.
[What takes time in a frame](../../speed/docs/numbers.md) depends on how the picture is drawn.

Plain `-O2` would hang before the title screen: the game waits in places for memory that another thread writes, plain
memory by the language's rules, and the compiler may read it once and keep the answer. The console's compiler did
not. With `--game-opt`, `link.py` adds these flags to clang's command.

| Flag | What it keeps |
| --- | --- |
| `-mllvm -enable-load-in-loop-pre=false` | a fresh read each time round a wait loop |
| `-fno-finite-loops` | an endless loop written on purpose |
| `-fno-strict-aliasing` | reads through pointers to other types |
| `-fwrapv` | signed sums that wrap |
| `-fno-delete-null-pointer-checks` | a null test after a use |
| `-fno-strict-return` | the code after a function's end with no return |
| `-fno-omit-frame-pointer` | a frame pointer so a fault report can name the callers |

`--flag` comes after these and can undo each. One flag is left out on purpose: `-fno-strict-float-cast-overflow`.
The console's conversion of a number too large for its type keeps the low bits; with that flag clang gives the type's
largest number instead.

`--loops` asks `port/link/loops.py` to look for possible hangs in the compiled game. `--game-opt` asks for
the same check unless you give `--no-loops`. In `loops.tsv`, `endless` means the check found a path
that can repeat without testing a value read from outside the stack. `wait` means every repeating path
it found tests such a value. Another thread can change it.

Build both tags with the loop check. Give the second build `--compare TAG`, where `TAG` names the first.
Look in `compare.txt` for waits that became endless and endless loops that disappeared. The check stops
at calls and indirect jumps and skips loops of more than 40 instructions, ignoring no-ops.

## The port's C files in SSE2

For a 32-bit PC clang 18 can use the old floating-point unit unless told to use SSE. For Linux and Windows,
`link.py` adds whichever of `-msse2 -mfpmath=sse` the port's C command lacks, unless it already specifies
`-mfpmath=` or disables SSE. `--host-fp folder` leaves the command's floating-point flags alone.

The Linux program lies at a fixed address. Unless a Linux C command already says whether to make
position-independent code, `link.py` adds `-fno-pic`, since clang's Linux target otherwise reads each
variable of the port through a table. The Linux C commands also use `-mstackrealign` because the game
aligns the stack to 4 bytes.

## The program's size and its start

`summary.txt` gives the size of `image-run.elf` and the shared libraries it needs. Where available, the Linux
link takes static copies of the C++ library and the compiler's support library. Where there is debug information, the link tries `objcopy` to put it
in `image-run.elf.debug` beside the program and leave a link to it for the debugger.

With `--reuse --run`, `link.py` can start the last Linux program while it checks the objects.
`START_OPTIONS` in `port/linker/start_again.py` lists the options you can change from their defaults
and still use this shortcut. For example, `--frame` rules it out. The first eligible build writes
`start.json` beside the program. The next start checks the compiler command, build options, compiler
settings and files against that record. `--relink` makes the program again before starting it.

If the check rebuilds an object beside the running game, `link.py` warns you. Start again to use the change.

| What | How it is known |
| --- | --- |
| files under `src/`, `include/` and `port/` | size, modification time and status change time. Additions and deletions count. The walk skips `__pycache__`, `.pyc`, `.md` and `.txt` |
| compilers and tools | the same for selected tools, libraries `ldd` lists for the compilers and the host's 32-bit libraries and startup objects |
| the program | the same; another file in its place is not started |
| the record itself | it is replaced in one step after the program reaches disk. Unless the program starts early, the old record is deleted before compilation |
| a file changed while the link ran | headers and tools are read before the first compile, a source before its own, and all are looked at again after the last: the objects made from a changed one are not kept for the next build, no record is written, and link.py says so |

## Stand-ins and missing names

In `image-run.elf` a stand-in for a missing function reports its name and caller and ends the program with
status 99. A missing global gets zero-filled storage where `link.py` can identify it. `globals.tsv` gives
the size and how it was measured or estimated. The summary counts any names left at address zero.

A full build normally [refuses an unaccepted missing name it can reach](names.md#a-program-with-a-function-missing).
To try a Linux run past a missing function, give `--allow-missing --run --run-through`.
A stand-in that knows how many argument bytes to take off the stack reports its first call and returns zero.
The others still stop the program. `run-order.tsv` lists the first calls in order.

`undefined.tsv` groups names no object defines, including those the host's libraries supply. For a game name,
check whether its file compiled, whether the compiler emitted a definition and whether the signatures agree.
The other groups cover names without source, platform calls, runtime calls and compiler helpers. The summary
also names optional calls the port skips because no file supplies them.

## The Windows image

`python3 port/link.py --windows` builds the Windows programs on Linux. The commands and lists of files
come from `port/probe.py` and `port/runtime/test.py`.

1. clang compiles the game's files for `i686-pc-windows-msvc` with the generated units for inline functions.
2. Where a port C file needs headers Windows lacks, the build can try again with `-Iport/runtime/windows`.
   The headers there lead to `runtime/host_windows*.c`.
3. `runtime/windows/start.c` handles arguments, constructors, Ctrl+C, thread-local variables and crash reports.
   `start_msvcrt.c` or `start_ucrtbase.c` supplies the part for the chosen C library.
4. The build makes import libraries from the export lists of Wine's 32-bit DLLs or a PC's own DLLs.
   It adds the argument size where a system name in the objects specifies one.
5. `lld-link` uses `probe.py`'s `WINDOWS_LINK_FLAGS`. By default it makes `windows/image-msvcrt.exe` and
   `windows/image-ucrtbase.exe` where both libraries are available. `--windows-library` selects one.

See [the exit statuses](../README.md#exit-status) for build failures and the options that let the link go on.
By default a missing name used by a Windows port file gives status 4 even if the game cannot reach the call.
For status 7, look for `no Windows program` in `summary.txt`.

**The two builds must agree for network play.** `two_programs_test.py` compares the game functions in the
Linux and Windows objects. It checks for different library calls, which may round differently. In an
unoptimized build it also checks the order of calls. For example, if `a()` and `b()` in `memcpy(a(), b(), size)`
run in different orders, put the calls on separate lines. A full build also warns if fewer than 98% of the
functions compared have the same instructions. Look for `NOT THE SAME GAME ON BOTH SYSTEMS` in the summary.
If no other check failed, `link.py` ends with status 8. The comparison is of the objects. A network game between the two builds can drift apart.

The program needs only what every Windows has: one C library, `kernel32`, `ntdll`, `winmm`, and for the window
`user32`, `gdi32` and `imm32`. It looks for the graphics driver, the sockets, the sound and the gamepads as it runs.
