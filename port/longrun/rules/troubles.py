"""The rules of trouble.py: each gives the faults it finds in what a case showed."""

import re
import signal

from rules.places import LEVEL
from rules.saves import WHOLE

RATE = 30                                               # the game's ticks a second


def judge_close(place, seconds, status, lines, usual=-signal.SIGINT):
    """A start whose window was closed at PLACE, SECONDS before the program was gone with STATUS (none: it had to be ended; USUAL:
    how the system says that a program ended as at Ctrl+C)."""
    faults = []
    waits = place in LEVEL
    if status is None:
        faults.append("the program did not end")
    elif status != usual:
        faults.append("the program ended with %s, not as at Ctrl+C" % status)
    if status is not None and seconds > (45 if waits else 10):
        faults.append("the program took %.0f s to end" % seconds)
    if not any("port window: the window was closed; " in line for line in lines):
        faults.append("the window did not say that it was closed")
    if waits != any("the window was closed in a campaign level" in line for line in lines):
        faults.append("the level was not left first" if waits else "a level was left where none is played")
    if any("the level did not end" in line for line in lines):
        faults.append("the level did not end")
    return faults + crashes(lines)


CRASH = re.compile(r"port runtime: .*(?:crash|signal (?:11|4|6|7|8)\b)|Segmentation|AddressSanitizer|terminate called", re.I)


def crashes(lines):
    return ["a crash: " + line[:160] for line in lines if CRASH.search(line)][:3]


def judge_sleep(place, before, after, seconds, state_before, state_after):
    """BEFORE and AFTER: the game's ticks at the PC's waking and SECONDS later. The game must not have gone on in its sleep, nor
    make up for it now, and be where it was."""
    faults = []
    if state_after != state_before:
        faults.append("the game is in another place after it (%s, was %s)" % (state_after, state_before))
    elif None in (before, after):
        faults.append("the game's time cannot be read")
    elif after - before > (seconds + 1) * RATE * 1.15 + 6:
        faults.append("the game runs ahead: %d ticks in %.1f s" % (after - before, seconds))
    elif after <= before:
        faults.append("the game stands still")
    return ["%s: %s" % (place, fault) for fault in faults]


def judge_card(ticks, heard_before, heard_after, lines):
    """TICKS a second while the card was away; the sounds HEARD (buffers playing) before and after; the port's lines (which say
    the first time it goes and comes; the others are counted, judge_cards)."""
    faults = []
    if ticks < 1:
        faults.append("the game stood still while there was no card")
    if heard_before and not heard_after:
        faults.append("nothing plays after the card is back")
    if not any(line.startswith("sound: ") and "no sound device now" in line for line in lines):
        faults.append("nobody said that the card is gone")
    if not any(line.startswith("sound: ") and "a sound device opened" in line for line in lines):
        faults.append("the card was not taken again")
    return faults + crashes(lines)


def judge_cards(times, lines):
    """What the port counted by the end of a run whose card was taken TIMES times."""
    counted = [int(m.group(1)) for m in (re.match(r"sound: .* the host stopped (\d+) times", line) for line in lines) if m]
    return [] if counted == [times] else ["the card went %d times, the port counted %s" % (times, counted or "none")]


def drives_said(lines):
    """What the port told the player of the folders the game writes in."""
    return [line.split("drives: ", 1)[1] for line in lines if "port runtime: drives: " in line]


def judge_folder(kind, kept, found, lines):
    """A level saved and left while the saves' folder could not take it, then with the folder as it was. KEPT: (map, tick) of
    the last save that must have got there; FOUND: what the campaign goes on with. That save must not be lost, and the player be
    told why a folder takes nothing. (Where only a second file has no place, on a full disk or in a folder that takes no new one,
    a save that is there already is written over where it lies: nothing fails and there is nothing to tell.)"""
    faults = judge_found(kept, found)
    if kind == "folder-closed" and not drives_said(lines):
        faults.append("nobody said that the folder is closed to writing")
    return faults + crashes(lines)


def judge_found(kept, found):
    """What the campaign goes on with, FOUND, against KEPT, the save that must be there (or a newer one): (map, tick) both."""
    faults = []
    if found is None:
        faults.append("the campaign does not go on")
    elif kept and found[0] != kept[0]:
        faults.append("another map (%s) than the last whole save's (%s)" % (found[0], kept[0]))
    elif kept and found[1] < kept[1]:
        faults.append("an older place (tick %d) than the last whole save's (%d)" % (found[1], kept[1]))
    return faults


def judge_killed(status, killed, before, after, unfinished):
    """A start whose program ended at once in a level's save, with STATUS (KILLED: the system's word for it). BEFORE and AFTER: the
    saves' files and their sums; UNFINISHED: what lies beside them. Every file that was there must be there, and the save's either
    as it was or the new one, whole (the next start says which goes on). Gives the faults, and whether the new one counts."""
    faults, new = [], any(name.endswith(WHOLE) for name in unfinished)
    if status != killed:
        faults.append("the program ended with %s, not at once in the save" % status)
    gone = sorted(set(before) - set(after))
    if gone:
        faults.append("of the saves' files these are gone: %s" % ", ".join(gone))
    changed = [name for name in before if after.get(name, before[name]) != before[name]]
    return faults, new or bool(changed)
