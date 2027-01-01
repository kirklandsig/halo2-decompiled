# What the link checks

These checks help you find disagreements between source files, bad addresses in saves and unintended
changes to compiled game files. To run the checks that `link.py` makes on Linux, run from the repository's root:

    python3 port/link.py --tag work --reach --loops

Read `build/port/work/summary.txt` and the [lists beside it](program.md#how-the-link-program-is-laid-out).
The command leaves the game unoptimized so that both function bodies and addresses in object files
can be checked. See [how to read `loops.tsv`](program.md#an-optimized-game-build) for the `--loops` check.
The `*_known.tsv` files in `port/link/` explain findings someone has reviewed.

## Variables shorter than their use

Suppose a caller passes the address of a 6-byte variable to a function that writes 8 bytes.
The last two bytes can overwrite whatever the compiler put next to it. Compiling the files
separately can miss the fault.

In a clang build `--reach` runs `reach.py` on the game and port files that compiled. It follows addresses through
fixed offsets, direct calls and global pointers that no file changes. `reach.tsv` lists accesses
outside a variable. A negative `reached` is the first offset before the start. A positive one
is one past the last byte accessed.

The check misses offsets computed at run time, most pointers read back from memory, calls through
pointers and inline assembly. An empty list is no proof.

`reach_known.tsv` explains the findings that are no faults. Some are on paths the caller never takes.
Others read a short parameter as a whole word and use only the low part. The summary names new variables,
accesses that go further than listed and entries no longer found. The default `link_test.py`
checks the game's files alone and fails on a new or further access. Review a missing entry
before deleting its row.

## One name, two meanings

A linker joins two files by a name alone. Two disagreements pass it without a word:

- **An inline function or a class table written differently in two files.** The linker keeps the first
  strong definition, or the first weak one if there is no strong one. An unoptimized link with the port's
  compiler lists the differing definitions in `bodies.tsv`.
- **A caller and a function that disagree on how to pass an argument or return a result.** For example, two files
  may give the same structure different sizes. The caller may then leave too little room for the result or look for
  it in the wrong place. With `--reach`, `signatures.tsv` lists these disagreements and globals that a file
  declares larger than their definitions.

`names_known.tsv` explains each reviewed disagreement. The summary marks a name as new if it has no row
or has more forms than its row says. Read the files listed for each form, then correct the source or
update the row. A full build also reports names that have gone. Check why before deleting their rows.

The link stops and names both port files if they give the same symbol strong definitions or would
produce the same object file, as `x.c` and `x.cpp` in one folder would.

## Past a variable's end

`past.py` checks addresses recorded in object files. Each such reference gives a symbol and a byte
offset. The check compares the offset with the size of the variable. It writes `past.tsv` only
when it finds an address before the start or at or beyond the end.

Optimized code can form an address outside a table without reading there. `--game-opt` skips this
check. For the port's C files the check always reads only the initial values.

An index or pointer computed during play may leave no such reference. The
[compiler's own checkers](#the-compilers-own-checkers) can catch a bad access when that code runs.

## A campaign saved by another build

The game saves a copy of its state in memory, 0x3fe000 bytes, and restores it at the same base
address. The state can contain addresses of functions and variables in the program. Those addresses
can change with the build, the system or where Windows loads the program. A machine joining a
running game can receive the host's state in the same form.

Run this check by hand after a change that stores a new program address in the state:

    python3 port/link/saved_state.py SAVE PROGRAM

Give `SAVE` a campaign save (`auxilary.bin`) from the [saves folder](../../docs/saves.md), or a folder
to search. The script takes the newest `auxilary.bin` below that folder, even if it holds no campaign.
In that case give the file you want by name.
Give `PROGRAM` the program that wrote the save. Look in `build/port/TAG/` for `image-run.elf`
or in `windows/` below it for the Windows executable and its `.map` file. Keep those two together.

The report lists words in the save that match the start address of a function, variable or class
table. It groups matches by name and field, marking matches outside tables `in no table`.
`saved_known.tsv` says which addresses the game sets again after each load and which it never uses again.
Status 0 means all names are known. Status 1 lists a new name under `NOT KNOWN`. Check who reads
it after a load. On Windows a small number can look like an address. Status 2 means the input
could not be read or the program does not match the save.

When the game loads a save, `game_state_header_fits_build` checks the game version, the state's base
address and a checksum of the allocation sizes in the order they were made. It checks that the stored
path contains a backslash and the session options are valid. The [load itself](../../../src/saves/README.md)
also checks that the saved game matches the running one.
Changing an allocation size can make an earlier checkpoint unusable. If the last checkpoint does not fit,
the level starts from its beginning, and the game does not say why.

## A change that must change nothing

The game's source is held to the console's program function by function. The port may change it only where the program
would not run or would answer differently, and then by a name of `include/base/port_differences.h` or under
`GAME_BUILD`. The **matching build** leaves `GAME_BUILD` undefined. The **game build** defines it. Such a change must
leave the matching build unchanged. To check a change meant to leave both builds unchanged, add `--game-too`.

Run `same_objects_test.py` from the repository's root:

    python3 port/link/same_objects_test.py                            # the tree as it lies, against its last commit
    python3 port/link/same_objects_test.py --from COMMIT --to COMMIT  # two commits; a folder will do for either

It recompiles files whose source or headers changed, or all common files if the command changed, and
compares the objects: each function's code, each variable's start value, where every address in them leads, and their
order. Lines may move. A difference in the matching build fails the test. In the game build a
difference is reported and fails the test only with `--game-too`. A file that is missing or does
not compile in one of the trees alone is a failure in either build. Look for `ok` or `FAIL` for each build.
Differing objects are kept in `build/port/same-objects-test/differ/`.

This test uses the port's compiler. Even a rewrite that gives the same bytes on the console can
give different code here. Use `tools/check.py` to settle whether the changed functions still match
the console's program.

## The compiler's own checkers

[`port/checks`](../../checks/README.md) builds the game with the compiler's run-time checks, plays it
and sorts the findings with one command. To build
one by hand, note that `link.py` takes one compiler option at a time. Repeat `--flag=FLAG` for the game's files and the
port's C++ files. Repeat `--port-flag=FLAG` for the port's C files in the Linux build.
To try a replacement for a port file, use `--source PORTFILE=FILE` for Linux or
`--windows-source PORTFILE=FILE` for Windows. Give `PORTFILE` from the repository's root and
use the same file extension for `FILE`. The Windows build always uses the original `port/compat/msvc_runtime.c`.

These options change compilation. The Linux link command in `port/linker/host_link.py` does not
pass the sanitizer flags to the linker. A checked build also needs the handlers for the checks
you enable. `port/compat/runtime/checks.h` shows the handlers the port supplies.
