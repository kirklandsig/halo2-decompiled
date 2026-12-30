#!/usr/bin/env python3
"""Test that the game refuses a network message that says more than there is room for.

    python3 port/compat/network_limits_test.py                       # all of them
    python3 port/compat/network_limits_test.py join_data             # only the named tests, and the check of decoders.tsv

A machine in a network game cannot trust what another one sends: a count, a size or an index in a message may lie
past the end of what it stands for, and a message may speak for a machine that did not send it. The console's program
trusts the message in a few places. The port checks there, under GAME_BUILD. It refuses the message as the game refuses
a damaged one, leaves out what the message asks for, or uses a valid value instead. limits.py says how the tests run.

network_limits/decoders.tsv lists functions that call the message readers named by READS.
It records what bounds the counts, indices and sizes they read. The test fails if a file and function pair
appears only in the source or only in the list."""

import re
import sys
from pathlib import Path

import limits

FOLDER = "port/compat/network_limits"
READS = re.compile(r"\b(?:bitstream_read_\w+|stream_read_bit|read_word_string|read_byte_string)\s*\(")
HEAD = re.compile(r"([\w:~]+)\s*\(")


def decoders(source):
    """Return the names of functions that call a message reader, each name once.
    An opening brace in column one starts a function. A closing brace in column one ends it.
    Look for the function name in the lines collected before the opening brace."""
    found, head, inside = set(), "", False
    for line in source.splitlines():
        if line.startswith("{"):
            name, inside = HEAD.search(head), True
        elif line.startswith("}"):
            head, inside = "", False
        elif not inside:
            head = "" if line.rstrip().endswith((";", "*/")) or line.startswith(("//", "#")) else head + line
        elif READS.search(line):
            found.add(name.group(1))
    return found


def missing_and_extra():
    """Return two sorted lists of (file, function) pairs.
    The first contains pairs found only in the source.
    The second contains pairs found only in decoders.tsv."""
    listed = {tuple(line.split("\t")[:2]) for line in Path(FOLDER, "decoders.tsv").read_text().splitlines() if line[:1] != "#"}
    files = limits.game_tests.source_tree.by_name(limits.game_tests.ROOT)
    there = {(file, name) for file, path in files.items()
             for name in decoders((limits.game_tests.ROOT / path).read_text(encoding="utf-8", errors="replace"))}
    return sorted(there - listed), sorted(listed - there)


def main():
    status = limits.main(FOLDER, "network limits", __doc__.split("\n")[0])
    lacks, extra = missing_and_extra()
    for words, names in (("not in decoders.tsv, so nobody has said what bounds it", lacks), ("in decoders.tsv and not in the source", extra)):
        for file, name in names:
            print("FAIL %s: %s is %s" % (file, name, words))
    if not lacks and not extra:
        print("ok   every function that reads from a message is in decoders.tsv")
    return status or bool(lacks or extra)


if __name__ == "__main__":
    sys.exit(main())
