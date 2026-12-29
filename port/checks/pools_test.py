"""port/checks/pools_test.py: the game's pools, caches, heaps and level data under the address checker, and some plain faults
that the checkers find without this folder's marks (in a block of the host's allocator, on the stack, a shift, a division).
A small program is made of the game's own code for pools, page caches and heaps (record_pool.cpp, physical_memory.cpp,
loop_allocator.cpp) and its calls round a load (game_state_modules.cpp), built as run.py builds
the game's files, with the files that mark its memory in front of the pool functions as in the game's link. Each case of
pools_test.cpp does one thing with a record or with a block, and the test reads what the checkers said: a finding where one
is due, of the kind and in the function that are due, and none where the game does nothing wrong. test.py runs it."""

import concurrent.futures

from testing import (
    CHECKS, HOST_CC, HOST_LINK, OUT, ROOT, check, checked_words, game_command, link_copy, must, run,
    source_tree)


SIDE_BY_SIDE = 6            # compilers and cases of the program at once
POOL_SETTING = "HALO2_PORT_CHECKS_POOLS"
CACHE_SETTING = "HALO2_PORT_CHECKS_CACHES"
HEAP_SETTING = "HALO2_PORT_CHECKS_HEAPS"
LEVEL_SETTING = "HALO2_PORT_CHECKS_LEVEL"

# a case of pools_test.cpp: its name, the finding that is due (its kind and the
# function it is in) or None, what the case shows, and the settings it is run
# with where it has any
POOL_CASES = (
    ("none", None, "a pool made and three records taken"),
    ("free", ("use-after-poison", "port_checks_test_read"), "a read of a record that was given back"),
    ("salt", None, "a free record's first bytes, which every walk of a pool reads"),
    ("again", None, "a record given back, handed out again and filled whole"),
    ("past", ("use-after-poison", "port_checks_test_fill"), "a write past a record's end into a free one"),
    ("save", None, "the game's save of its whole state, free records too"),
    ("saved", ("use-after-poison", "port_checks_test_read"), "a free record read after a save"),
    ("written", None, "the game's other two writes of its whole state, to a saved game and for a player who joins"),
    ("keep", ("use-after-poison", "port_checks_test_keep"), "the same copy of the whole state past the game's save"),
    ("nested", ("use-after-poison", "port_checks_test_read"), "a save with a load inside it: nothing until its end, "
     "then a free record read"),
    ("load", None, "a record that the state loaded holds in use"),
    ("loaded", ("use-after-poison", "port_checks_test_read"), "a record that the state loaded holds free"),
    ("all", ("use-after-poison", "port_checks_test_read"), "a record read after the pool was emptied"),
    ("off", None, "a free record read with the pools left unmarked (%s=0)" % POOL_SETTING),
    ("other", None, "a free record of a pool outside the game's state"),
    ("unnamed", None, "a free record when the game has not taken the state's memory"),
    ("pages", ("use-after-poison", "port_checks_test_read"), "a free record of a pool in a block of the game's page "
     "allocator"),
    ("pages-state", None, "the same with the game state's pools alone marked (%s=state)" % POOL_SETTING,
     {POOL_SETTING: "state"}),
    ("pages-disposed", None, "a pool given up by the game's own call, and its block taken again and filled"),
    ("pages-freed", None, "a pool whose block is given back with no word of the pool, taken again and filled"),
    ("console", ("use-after-poison", "port_checks_test_read"), "a free record of a pool over the console's memory"),
    ("console-handed", None, "the same memory filled by its next owner"),
    ("cache", None, "an entry of a page cache, filled in the bytes its owner asked for"),
    ("cache-sector", None, "the same filled to the end of its last 512 bytes, as the game reads an entry from a file"),
    ("cache-past", ("use-after-poison", "port_checks_test_read"),
     "a read of the byte behind a cache entry's last 512 bytes"),
    ("cache-pages", None, "the same with a block's pages opened whole (%s=pages)" % CACHE_SETTING,
     {CACHE_SETTING: "pages"}),
    ("cache-free", ("use-after-poison", "port_checks_test_read"), "a read of a cache's page that no block has"),
    ("cache-off", None, "the same with the caches left unmarked (%s=0)" % CACHE_SETTING, {CACHE_SETTING: "0"}),
    ("cache-deleted", ("use-after-poison", "port_checks_test_read"), "a read of a cache entry that was thrown out"),
    ("cache-flushed", ("use-after-poison", "port_checks_test_read"), "a read of an entry after the cache was emptied"),
    ("cache-again", None, "an entry thrown out and its pages taken by a longer one, filled whole"),
    ("cache-given-up", None, "a cache's memory given up and filled by its next owner"),
    ("cache-handed", None, "a cache's memory handed to a new owner with no word from the cache"),
    ("font", None, "an entry of the font's pixels, filled"),
    ("font-past", ("use-after-poison", "port_checks_test_read"), "a read behind it, in its last page of 16 bytes"),
    ("font-deleted", ("use-after-poison", "port_checks_test_read"), "a read of it after it was thrown out"),
    ("decal", None, "an entry of the decals' vertices, in the game state, filled"),
    ("decal-past", ("use-after-poison", "port_checks_test_read"), "a read behind it, in its last page of 64 bytes"),
    ("decal-saved", ("use-after-poison", "port_checks_test_read"), "a save of the whole state, then a page of the "
     "decals' that no entry has read"),
    ("decal-deleted", ("use-after-poison", "port_checks_test_read"), "a read of a decal's entry after it was thrown out"),
    ("heap-past", ("use-after-poison", "port_checks_test_read"), "a read past a block of the interface's heap"),
    ("heap-next", ("use-after-poison", "port_checks_test_read"), "the same for a block that ends where its neighbour's "
     "header begins"),
    ("heap-off", None, "the same with the heaps left unmarked (%s=0)" % HEAP_SETTING, {HEAP_SETTING: "0"}),
    ("heap-freed", ("use-after-poison", "port_checks_test_read"), "a read of a block of the heap that was given back"),
    ("heap-again", None, "a block given back, its place taken by another, and one made longer in its place"),
    ("heap-moved", ("use-after-poison", "port_checks_test_read"), "a block made longer moves, and its old place is read"),
    ("heap-message", None, "a message's block, given back by the message's own file"),
    ("heap-message-freed", ("use-after-poison", "port_checks_test_read"), "the same block read afterwards"),
    ("heap-handed", None, "a heap's memory handed to a new owner with no word from the heap"),
    ("object", None, "an object given back, the others' blocks moved together, the whole state saved"),
    ("object-freed", ("use-after-poison", "port_checks_test_read"), "an object read after it was given back"),
    ("object-saved", ("use-after-poison", "port_checks_test_read"), "the same after a save of the whole state"),
    ("level", None, "a level's three parts read, a structure changed for a smaller one, the next owner's fill"),
    ("level-behind", ("use-after-poison", "port_checks_test_read"), "a read behind the structure that is loaded"),
    ("level-end", ("use-after-poison", "port_checks_test_read"), "a read behind a level's own data"),
    ("level-left", ("use-after-poison", "port_checks_test_read"), "what a smaller structure leaves of the one before it"),
    ("level-off", None, "the same with the level's data left unmarked (%s=0)" % LEVEL_SETTING, {LEVEL_SETTING: "0"}),
    ("level-structure", ("use-after-poison", "port_checks_test_read"), "a structure read after it was given up"),
    ("level-gone", ("use-after-poison", "port_checks_test_read"), "a level's data read after the level was given up"),
    ("heap", ("heap-buffer-overflow", "port_checks_test_read"), "a read past a block of the host's allocator"),
    ("freed", ("heap-use-after-free", "port_checks_test_read"), "a read of a block that was freed"),
    ("returned", ("stack-use-after-return", "port_checks_test_read"), "a read of a variable of a function that returned"),
    ("stack", ("stack-buffer-overflow", "port_checks_test_stack"), "a read past a variable on the stack"),
    ("shift", ("shift", "port_checks_test_shift"), "a shift by more than the type's width"),
    ("bounds", ("bounds", "port_checks_test_index"), "an index past the end of an array"),
    ("overflow", ("overflow", "port_checks_test_sum"), "a signed sum that does not fit"),
    ("divide", ("divide", "port_checks_test_quotient"), "a division by zero"),
    ("bool", ("bool", "port_checks_test_bool"), "a bool that holds 2"),
    ("float", ("float", "port_checks_test_whole"), "a float too large for a whole number"),
    ("null", ("null", "port_checks_test_member"), "a member function called on a null pointer"),
)
# the cases whose program cannot go on after the report: the processor's own fault follows
NO_RESULT = ("divide",)


def pools_program(marks, found, probe, log, side_by_side):
    """The program of the cases: the game's own files with those that mark its memory (marks) in front of their functions."""
    driver, link_words, game_words = checked_words(found)
    game, host = game_command(probe) + driver + game_words, HOST_CC + driver
    of_the_game = ("record_pool", "record_pool_dispose", "physical_memory", "physical_memory_candidates",
                   "game_state_modules", "loop_allocator")
    # each source with the command that builds it (pools_test_host.c has the stack probe that the page manager's file asks for)
    compiled = [(game, CHECKS / "pools_test.cpp"), (game, CHECKS / "pools_test_state.cpp")]
    compiled += [(game, ROOT / source_tree.path_of(name + ".cpp")) for name in of_the_game]
    compiled += [(host, source) for source in marks + (CHECKS / "pools_test_host.c",)]

    def make(step):
        command, source = step
        obj = OUT / (source.stem + ".o")
        must(command + ["-c", "-o", obj, source], log)
        return link_copy(obj, log)
    program = OUT / "pools_test"
    must(HOST_LINK + driver + link_words + ["-o", program] + list(side_by_side.map(make, compiled)), log)
    return program


def check_pool_case(checks, case, p):
    """What a run of the program said of one case, against what is due."""
    name, due, what = case[:3]
    got = [(f["kind"], f["function"]) for f in checks.reports.findings(p.stdout + "\n" + p.stderr)]
    went_on = ("case %s:" % name) in p.stdout
    if due is None:
        check(not got and went_on and p.returncode == 0, "pools: %s: no finding" % what,
              "found %s, exit %d" % (got, p.returncode))
    else:
        check(due in got and (went_on or name in NO_RESULT), "pools: %s: %s in %s%s" % (
            what, due[0], due[1], "" if name in NO_RESULT else ", and the program goes on"),
            "found %s, exit %d" % (got, p.returncode))


def test_pools(checks, probe, log):
    """Plays every case and checks what the checkers said of it. It also checks that the link puts this folder's functions
    in front of the game's, and that the files of MARKS define no name when they are built with no checker. checks is run.py
    and probe is port/probe.py, each loaded as a module by test.py. log is the open file that gets each command and what it
    said. found, here and in pools_program, is what run.py's settings() gives."""
    found = checks.settings(address=True, undefined=[w for w in checks.UNDEFINED_DEFAULT if w != "promises"])
    wraps = [w for w in checked_words(found)[1] if w.startswith("-Wl,--wrap=")]
    # (the files of MARKS name 32 functions: with fewer, marked_names has missed some)
    check(len(wraps) == len(checks.marked_names()) >= 32,
          "the link puts this folder's functions in front of %d of the game's functions" % len(wraps))
    with concurrent.futures.ThreadPoolExecutor(SIDE_BY_SIDE) as side_by_side:
        program = pools_program(checks.MARKS, found, probe, log, side_by_side)

        def play(case):
            setting = case[3] if len(case) > 3 else {POOL_SETTING: "0"} if case[0] == "off" else None
            return run([program, case[0]], log, env=setting, timeout=120)
        for case, p in zip(POOL_CASES, side_by_side.map(play, POOL_CASES)):
            check_pool_case(checks, case, p)
    # with no checker the files are nothing: no name of theirs in a plain link
    names = []
    for source in checks.MARKS:
        plain = OUT / (source.stem + "_plain.o")
        must(HOST_CC + ["-c", "-o", plain, source], log)
        names += [line for line in must(["nm", "--defined-only", "-g", plain], log).splitlines() if line.strip()]
    check(not names, "the files that mark the game's memory define no name when they are built with no checker",
          ", ".join(names))
