"""The rules of trouble.py: each gives the faults it finds in what a case showed."""

import re
import signal

from rules.places import LEVEL
from rules.saves import WHOLE

RATE = 30                                               # the game's ticks a second
WAKE_EXTRA_SECONDS = 1
WAKE_RATE_MARGIN = 0.15
WAKE_EXTRA_TICKS = 6
# How long a close may take. The program cuts its own end off after 15 seconds and says so (port/runtime: program_end_linux.h, and
# windows/start_exit.h); a level is left and saved before that.
END_SECONDS, LEVEL_END_SECONDS = 20, 45
CUT_OFF = "did not finish in"


def judge_close(place, seconds, status, lines, usual=-signal.SIGINT):
    """Check the exit status, log and elapsed SECONDS after closing the window at PLACE.
    STATUS is None if the program failed to exit. USUAL is the platform's expected Ctrl+C status."""
    faults = []
    must_leave_level = place in LEVEL
    if status is None:
        faults.append("the program did not end")
    elif status != usual:
        faults.append("the program ended with %s, not as at Ctrl+C" % status)
    if status is not None and seconds > (LEVEL_END_SECONDS if must_leave_level else END_SECONDS):
        faults.append("the program took %.0f s to end" % seconds)
    if any(CUT_OFF in line for line in lines):
        faults.append("the program's end was cut off")
    if not any("port window: the window was closed; " in line for line in lines):
        faults.append("the window did not say that it was closed")
    if must_leave_level != any("the window was closed in a campaign level" in line for line in lines):
        faults.append("the level was not left first" if must_leave_level else "a level was left where none is played")
    if any("the level did not end" in line for line in lines):
        faults.append("the level did not end")
    return faults + crashes(lines)


def judge_sign_out(seconds, status, lines, usual, killed):
    """Check how the program ended when the user signed out of Windows. USUAL is its status when it ends by itself.
    KILLED is the status when the stand-in ends what is left of it. It asks the program's windows whether
    the session may end, then enumerates them again to announce the end. It waits up to five seconds per answer."""
    faults = []
    if status is None:
        faults.append("the program did not end")
    elif status == killed:
        faults.append("Windows had to end the program after %.0f s" % seconds)
    elif status != usual:
        faults.append("the program ended with %s, not by itself" % status)
    return faults + crashes(lines)


# Match the Linux signal numbers in the log even on a host that numbers signals differently.
CRASH_SIGNALS = {"SIGSEGV": 11, "SIGILL": 4, "SIGABRT": 6, "SIGBUS": 7, "SIGFPE": 8}
CRASH = re.compile(r"port runtime: .*(?:crash|signal (?:%s)\b)|Segmentation|AddressSanitizer|terminate called"
                   % "|".join(map(str, CRASH_SIGNALS.values())), re.I)


def crashes(lines):
    return ["a crash: " + line[:160] for line in lines if CRASH.search(line)][:3]


def judge_sleep(place, tick_on_waking, tick_after_wait, seconds, state_before_sleep, state_after_wait):
    """Check that the game keeps its state and advances at a reasonable pace after waking.
    SECONDS measures the wait after waking. Sleeps.sleep checks ticks during sleep."""
    faults = []
    if state_after_wait != state_before_sleep:
        faults.append("the game is in another place after it (%s, was %s)" % (state_after_wait, state_before_sleep))
    elif None in (tick_on_waking, tick_after_wait):
        faults.append("the game's time cannot be read")
    elif tick_after_wait - tick_on_waking > (seconds + WAKE_EXTRA_SECONDS) * RATE * (1 + WAKE_RATE_MARGIN) + WAKE_EXTRA_TICKS:
        faults.append("the game runs ahead: %d ticks in %.1f s" % (tick_after_wait - tick_on_waking, seconds))
    elif tick_after_wait <= tick_on_waking:
        faults.append("the game stands still")
    return ["%s: %s" % (place, fault) for fault in faults]


def judge_card(ticks, heard_before, heard_after, lines):
    """Check ticks per second without the card, audible buffer counts before and after, and the log.
    The port reports the first loss and recovery individually. judge_cards checks the final count."""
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
    """Report a fault unless the log gives exactly one final count of TIMES sound card losses."""
    counted = [int(m.group(1)) for m in (
        re.match(r"sound: .* the host stopped (\d+) times", line) for line in lines) if m]
    return [] if counted == [times] else ["the card went %d times, the port counted %s" % (times, counted or "none")]


def drives_said(lines):
    """What the port told the player of the folders the game writes in."""
    return [line.split("drives: ", 1)[1] for line in lines if "port runtime: drives: " in line]


def judge_folder(kind, kept, found, lines):
    """Check the resumed campaign against the last known save after restoring the folder.
    Only folder-closed requires a warning. A full disk or a ban on new files can still allow
    the game to overwrite an existing save."""
    faults = judge_found(kept, found)
    if kind == "folder-closed" and not drives_said(lines):
        faults.append("nobody said that the folder is closed to writing")
    return faults + crashes(lines)


def judge_found(kept, found):
    """Check the resumed (map, tick) in FOUND. If KEPT is known, require the same map and at least its tick."""
    faults = []
    if found is None:
        faults.append("the campaign does not go on")
    elif kept and found[0] != kept[0]:
        faults.append("another map (%s) than the last whole save's (%s)" % (found[0], kept[0]))
    elif kept and found[1] < kept[1]:
        faults.append("an older place (tick %d) than the last whole save's (%d)" % (found[1], kept[1]))
    return faults


def judge_killed(status, killed, before, after, unfinished):
    """Check the expected kill status and whether any existing save file disappeared.
    BEFORE and AFTER map paths to digests. UNFINISHED lists the files that still await their final names,
    complete or not.
    Return the faults and whether to expect the new save on restart. A .port-whole file or
    a changed digest counts as evidence of the new save."""
    faults, new = [], any(name.endswith(WHOLE) for name in unfinished)
    if status != killed:
        faults.append("the program ended with %s, not at once in the save" % status)
    gone = sorted(set(before) - set(after))
    if gone:
        faults.append("of the saves' files these are gone: %s" % ", ".join(gone))
    changed = any(name in after and after[name] != digest for name, digest in before.items())
    return faults, new or changed
