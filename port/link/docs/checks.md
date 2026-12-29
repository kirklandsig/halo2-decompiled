# What the link checks

These checks help you find disagreements between source files, bad addresses in saves and unintended
changes to game objects. For the full set of link checks, run from the repository's root:

    python3 port/link.py --tag work --reach --loops

Read `build/port/work/summary.txt` and the [lists beside it](program.md#how-the-link-program-is-laid-out).
Where a check has a `*_known.tsv` file, each row explains a finding someone has reviewed.
Use an unoptimised build for the checks of function bodies and addresses in object files.

## Variables shorter than their use

Suppose a caller passes the address of a 6-byte variable to a function that writes 8 bytes.
The last two bytes can overwrite whatever the compiler put next to it. Compiling the files
separately can miss the fault.

`--reach` runs `reach.py` with clang on the game and port files. It follows addresses through
fixed offsets, direct calls and global pointers that no file changes. `reach.tsv` lists accesses
outside a variable. A negative `reached` is the first offset before the start. A positive one
is one past the last byte accessed.

The check misses offsets computed at run time, most pointers read back from memory, calls through
pointers and inline assembly. An empty list is no proof.

`reach_known.tsv` explains eight findings. Some are on paths the caller never takes. Four read a
short parameter as a whole word and use only the low part. The summary names new variables,
accesses that go further than listed and entries no longer found. The default `link_test.py`
checks the game's files alone and fails on a new or further access. Review a missing entry
before deleting its row.

## One name, two meanings

A linker joins two files by a name alone. Two disagreements pass it without a word:

- **An inline function or a class table written differently in two files.** The linker keeps the first
  strong definition, or the first weak one if there is no strong one. An unoptimised link with the port's
  compiler lists the differing definitions in `bodies.tsv`.
- **A function whose arguments or result a caller passes another way than the definition does**, as where two files
  define a structure of one name with two sizes. A caller may then leave too little room for a result, or look for it
  in another place. `signatures.tsv` lists them, with `--reach`. It also lists a global that one file declares larger
  than it is.

`names_known.tsv` holds the ones that are known, each with why it is no fault. The summary names a new one: read both
files, then correct the source or add the row. It also names a row that no longer finds anything: delete it.

The link stops and names both port files if they give the same symbol strong definitions or would
produce the same object file, as `x.c` and `x.cpp` in one folder would.

## Past a variable's end

`past.py` checks addresses recorded in object files. Each such reference gives a symbol and a byte
offset. The check compares the offset with the size of the variable. It writes `past.tsv` only
when it finds an address before the start or at or beyond the end.

Optimised code can form an address outside a table without reading there. `--game-opt` skips this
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

Give `SAVE` a real campaign save (`auxilary.bin`) or a folder containing saves. The newest is taken.
Give `PROGRAM` the program that wrote it, either `image-run.elf` or a Windows executable with its
`.map` file beside it.

The report names the addresses and the tables that hold them. `saved_known.tsv` explains seven
names. The game sets five again after each load and never uses the other two old addresses.
Status 0 means all names are known. Status 1 lists a new name under `NOT KNOWN`. Check who reads
it after a load. On Windows a small number can look like an address. Status 2 means the input
could not be read or the program does not match the save.

`game_state_header_fits_build` checks the game version, the state's base address and the checksum
of the allocation sizes in order. It also checks the stored path and session options.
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

It finds the game files that read a changed text, compiles each from both trees with that tree's own command, and
compares the objects: each function's code, each variable's start value, where every address in them leads, and their
order. Lines may move. A difference in the matching build fails the test. In the game build a
difference is reported and fails the test only with `--game-too`. A file that is missing or does
not compile in one of the trees alone is a failure in either build. Look for `ok` or `FAIL` for each build.
Differing objects are kept in `build/port/same-objects-test/differ/`.

The compiler is the port's, and the proof is the console's (`tools/check.py`). "The same" is a good sign. A difference
is a fault in a change of the kind above, and only a question in one that writes the code another way (a helper split).

## The compiler's own checkers

[`port/checks`](../../checks/README.md) builds such a game, plays it and sorts the findings with one command. To build
one by hand, note that `link.py` takes one compiler option at a time. Repeat `--flag=FLAG` for the game's files and the
port's C++ files. Repeat `--port-flag=FLAG` for the port's C files in the Linux build. `--source PORTFILE=FILE`
substitutes a file for that build. Give `PORTFILE` from the repository's root and use the same file extension for
`FILE`.

These options change compilation. The Linux link command in `port/linker/host_link.py` does not
pass the sanitizer flags to the linker. A checked build also needs the handlers for the checks
you enable. `port/compat/runtime/checks.h` shows the handlers the port supplies.
