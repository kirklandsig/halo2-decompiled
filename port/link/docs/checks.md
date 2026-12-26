# What the link checks

Faults that no compiler tells, since each lies between two files. Every list has a `*_known.tsv` with what a person has
read and accepted; a new row is named in the link's summary.

## Variables shorter than their use

A function given the address of a 6-byte variable that writes 8 bytes there changes whatever lies behind it. No
compiler reports it when the function is in another file, and what lies behind a variable is each build's own
choice. `--reach` (`reach.py`, half a minute, clang only) looks for such places over the whole program: it compiles
each file to the compiler's text form, follows each address through fixed offsets, calls and pointers nothing
changes, and compares the last byte reached with the variable's size. It does not follow an offset worked out while the
game runs, a pointer read back from memory, a call through a pointer, or inline assembly: an empty list is no proof.

`reach_known.tsv` holds the 8 variables that are reached past their end and are no fault, each with its reason: the next
variables are meant and the program keeps them there, or the code reads further only in a case its caller never asks
for. A variable the list lacks is named by the summary and fails the tests. One that is gone is named too: delete its
row.

## One name, two meanings

A linker joins two files by a name alone. Two disagreements pass it without a word:

- **An inline function or a class table written differently in two files.** The linker keeps the first copy it
  meets. `bodies.tsv`, which every unoptimised link of the port's compiler makes, lists each such name.
- **A structure two files define differently under one name**, or a global one file declares larger than it is. A
  caller may then leave too little room for a result, or look for it in another place. `signatures.tsv` lists them,
  with `--reach`.

`names_known.tsv` holds the 8 that are known (7 functions with two bodies, one that is called with more room than
it needs), with why none is a fault. A new one is named by the summary: read both files, then correct the source or
add the row.

Two files of the port that define one name, or whose objects would have one name (`x.c` and `x.cpp` in one folder), stop
the link with a sentence that names both.

## Past a variable's end

The opposite: a file names a place before a variable or behind it, where the console's memory has the next one.
`past.py` reads every place the objects name and lists the ones outside their variable (`past.tsv`). There are none.
Optimised code may name such a place and never read it (a loop that counts from the end of its table), so the check
is left out with `--game-opt`, and of the port's C files, which are always optimised, it reads the start values only.

An index or a pointer known only while the game plays is found by a program with the compiler's own checks
(`--flag=-fsanitize=...` for the game's files). What it finds is the console's own, but for [What the link needs
next](../README.md#what-the-link-needs-next), 3.

## A campaign saved by another build

The game saves a campaign as its state lies in memory, 4 MB for one address, and reads it back the same way. The console
has one program for ever, so the addresses of its functions in that state stayed right. The port's program is another
one in each version and on each system, and Windows may put it in another place after each start of the PC. A machine
that joins a running game is sent the host's state in the same way.

So an address of the program's in the state has to be set again after a load, or never used. `saved_state.py SAVE
PROGRAM` lists the ones a save holds, by their names and the state's tables. `saved_known.tsv` has the 7 names there
are, each with its reason: the game sets five again after every load, and nothing reads the other two. A name the list
lacks ends it with status 1 (on Windows, where a program lies low in memory, it can be a small number that is like an
address). It needs a real save, so it is run by hand, after a change of the game's source that keeps a new address in
the state.

A save is taken only when the build's name, the state's address and the sum over its tables' sizes are the program's own
(`game_state_header_fits_build`). Otherwise the level begins from its start without a word. All three are the same on
Linux and Windows. A change that makes a table of the state larger would cost every player the campaign.

Tried so: saves of earlier programs loaded by later ones on both systems, saves of the Windows program loaded on Linux,
and a Windows program that joined a Linux host's match. A cooperative game is never saved, as on the console.

## A change that must change nothing

The game's source is held to the console's program function by function. The port may change it only where the program
would not run or would answer differently, and then under `GAME_BUILD`, which the checker leaves undefined. Such a line
has to be nothing in the matching build, and a comment or a header of the port's nothing in either.
`same_objects_test.py` shows it without the console's compiler:

    python3 port/link/same_objects_test.py                            # the tree as it lies, against its last commit
    python3 port/link/same_objects_test.py --from COMMIT --to COMMIT  # two commits; a folder will do for either

It finds the game files that read a changed text, compiles each from both trees with that tree's own command, and
compares the objects: each function's code, each variable's start value, where every address in them leads, and their
order. Lines may move. In the matching build every object must be the same, or the test fails and names the functions.
In the game build it lists the functions the change reaches, which is what a mend is for; `--game-too` holds that build
to the same rule. Each time it first tries itself on a made-up game with 17 changes, harmless ones and others, each of
which it has to tell rightly.

The compiler is the port's, and the proof is the console's (`tools/check.py`). "The same" is a good sign. A difference
is a fault in a change of the kind above, and only a question in one that writes the code another way (a helper split).

## The compiler's own checkers

A checked program finds what the lists cannot: `--port-flag=-fsanitize=address,undefined` for the port's files, with
`--source` for a small handler in place of the compiler layer's file, or `-Xclang -fsanitize=thread`. Two of the checks
do not fit this program: `-fno-sanitize=function` and `-fno-sanitize-address-globals-dead-stripping` turn them off.
