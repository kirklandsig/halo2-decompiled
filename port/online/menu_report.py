"""port/online/menu_report.py: what menu_run.py says of a copy after a run: how it
ended, what it showed, what its plan did, its games and its online service calls."""
import os
import re
import signal

from menu_copies import describe_accounts, profile_accounts
from menu_screens import RESULTS_ROWS, SESSION_IN_GAME, SESSION_MANAGER, SESSION_POST_GAME, SESSION_PRE_GAME, Session

TIME_SIGNAL = signal.SIGTERM        # link.py's run: the stand-ins' handler reports where the run was
TRACE_RE = re.compile(r"port online: call (\w+) from ((?:0x[0-9a-f]{8}(?: <- )?)+|\?), call (\d+), at (\d+) ms")
ERROR_RE = re.compile(r"port online: ERROR: ")
FAULT_RE = re.compile(r"port link: signal 0x([0-9a-f]{8}) at 0x([0-9a-f]{8}), address 0x([0-9a-f]{8})")
FRAME_RE = re.compile(r"port link: frame 0x([0-9a-f]{8})")
STEP_RE = re.compile(r"port runtime: gamepad script: (.*)")
# --windows: the lines of the port's Windows start-up (port/runtime/windows/start.c): its time limit's
# end and the main thread's place then, its crash report, and the program's own interrupt (the pad's
# "end" line); and how long the runner waits past a copy's own time limit (it never stops a copy)
WINDOWS_LIMIT_RE = re.compile(r"port windows: still running after (\d+) s")
WINDOWS_MAIN_RE = re.compile(r"port windows: the main thread at 0x([0-9a-f]{8}) \(image base 0x([0-9a-f]{8})\)(.*)")
WINDOWS_CRASH_RE = re.compile(r"port windows: crash: exception 0x([0-9a-f]{8}) at 0x([0-9a-f]{8}) "
                              r"\(image base 0x([0-9a-f]{8})\)(.*)")
WINDOWS_INTERRUPT_RE = re.compile(r"port windows: an interrupt from the program")
WINDOWS_GRACE_SECONDS = 60


def windows_chain(names, text, moved):
    """The callers a line of the Windows start-up lists ("; stack: 0x...
    0x..."), named. The start-up finds them by reading the stack for
    words that follow a call, so one may be left from an earlier call."""
    chain = []
    for a in re.findall(r"0x([0-9a-f]{8})", text.partition("; stack:")[2]):
        w = names.where(int(a, 16) - 1 - moved)
        if not chain or chain[-1] != w:
            chain.append(w)
    return chain


def summarise_windows(copy, names, seconds):
    """The first lines of a Windows copy's summary: how it ended, from the
    port's Windows start-up's own lines (no signal is ever sent)."""
    out = []
    crashes = [(t, WINDOWS_CRASH_RE.search(l)) for t, l in copy.lines if WINDOWS_CRASH_RE.search(l)]
    limits = [(t, l) for t, l in copy.lines if WINDOWS_LIMIT_RE.search(l)]
    interrupts = [t for t, l in copy.lines if WINDOWS_INTERRUPT_RE.search(l)]
    places = [(t, WINDOWS_MAIN_RE.search(l)) for t, l in copy.lines if WINDOWS_MAIN_RE.search(l)]
    if copy.status is None:
        ended = "still running %d s past its time limit; left to end itself, not stopped, its drives kept" \
            % WINDOWS_GRACE_SECONDS
    elif crashes:
        ended = "stopped at %.1f s (the start-up's crash report)" % crashes[0][0]
    elif interrupts:
        ended = "ended itself at %.1f s when the runner asked (the pad's end line)" % interrupts[0]
    elif limits:
        ended = "still going when the run ended (%d s)" % seconds
    else:
        ended = "ended at its own exit, status %s" % copy.status
    out.append("copy %s (a Windows program, under Wine): %s; exit %s; %d frames kept" % (
        copy.name, ended, copy.status, copy.frames))
    if crashes:
        t, m = crashes[0]
        moved = int(m.group(3), 16) - copy.windows[1]
        out.append("  exception 0x%s at %s%s" % (m.group(1), names.where(int(m.group(2), 16) - moved),
                                                 m.group(4).partition("; stack:")[0]))
        chain = windows_chain(names, m.group(4), moved)
        if chain:
            out.append("  callers found on its stack (a stale one may be among them): " + " <- ".join(chain[:16]))
    elif places:
        t, m = places[0]
        moved = int(m.group(2), 16) - copy.windows[1]
        out.append("  the main thread at the time limit: %s" % names.where(int(m.group(1), 16) - moved))
        chain = windows_chain(names, m.group(3), moved)
        if chain:
            out.append("  callers found on its stack (a stale one may be among them): " + " <- ".join(chain[:16]))
    return out


def summarise_fight(copy):
    """The fights of a copy's games: the limits the game's
    options hold, each score as it changed, and how each game ended."""
    out = []
    for k, g in enumerate(copy.fighter.games if copy.fighter else []):
        out.append("  fight %d: the score to win %s, the time limit %s seconds (g_game_globals, the game's options); "
                   "%d deaths, %d frames of fire, %d melee blows, held in place %d times, %d steer lines" % (
                       k + 1, "-" if g["limits"] is None else g["limits"][0],
                       "-" if g["limits"] is None else g["limits"][1], g["deaths"], g["shots"], g["strikes"],
                       g["stuck"], g["lines"]))
        for t, tick, text in g["events"]:
            out.append("    %7.1f s  %s%s" % (t, "" if tick is None else "tick %d: " % tick, text))
    return out


def summarise(copy, names, seconds):
    out = []
    faults = [(t, l) for t, l in copy.lines if FAULT_RE.search(l)]
    if copy.windows is not None:
        out += summarise_windows(copy, names, seconds)
        faults = []
    else:
        if copy.signalled and faults and int(FAULT_RE.search(faults[-1][1]).group(1), 16) == TIME_SIGNAL:
            ended = "still going when the run ended (%d s)" % seconds
        elif faults:
            ended = "stopped at %.1f s" % faults[0][0]
        else:
            ended = "ended at its own exit, status %s" % copy.status
        out.append("copy %s: %s; exit %s; %d frames kept" % (copy.name, ended, copy.status, copy.frames))
    if faults:
        t, line = faults[0]
        m = FAULT_RE.search(line)
        sig, ip, address = (int(g, 16) for g in m.groups())
        out.append("  %s 0x%x at %s, address 0x%08x" % ("the time limit's signal" if sig == TIME_SIGNAL else "signal",
                                                         sig, names.where(ip), address))
        after = [l for tt, l in copy.lines if tt >= t]
        chain = []
        for l in after:
            f = FRAME_RE.search(l)
            if f:
                w = names.where(int(f.group(1), 16) - 1)
                if not chain or chain[-1] != w:
                    chain.append(w)
        if chain:
            out.append("  frame chain: " + " <- ".join(chain[:16]))
    if copy.screen_log:
        out.append("  screens shown (the window manager's screen objects, each time they changed): %d"
                   % len(copy.screen_log))
        for t, shown in copy.screen_log:
            out.append("    %7.1f s  %s" % (t, ", ".join(shown) or "none"))
    if copy.state_log:
        out.append("  the session's owner state (%s, each change): %d" % (SESSION_MANAGER, len(copy.state_log)))
        for t, state in copy.state_log:
            out.append("    %7.1f s  %s" % (t, Session.describe(state)))
        if copy.lead_log:
            out.append("  leads its session (network_session_manager_is_leader's test on the copy's memory, each change): %s" % "; ".join(
                "%s from %.1f s" % ("yes" if leads else "no", t) for t, leads in copy.lead_log))
        if copy.house_log:
            out.append("  the session as the copy has it (each change): %d" % len(copy.house_log))
            for t, text in copy.house_log:
                out.append("    %7.1f s  %s" % (t, text))
        # each game: in the game, then the post-game state, then the pre-game state again
        games = []
        log = copy.state_log
        for k, (t, state) in enumerate(log):
            if state == SESSION_IN_GAME:
                game = [t, None, None]
                if k + 1 < len(log) and log[k + 1][1] != SESSION_POST_GAME:
                    game[1] = log[k + 1]            # out of the game with no post-game state: (when, state)
                if k + 1 < len(log) and log[k + 1][1] == SESSION_POST_GAME:
                    game[1] = log[k + 1][0]
                    if k + 2 < len(log) and log[k + 2][1] == SESSION_PRE_GAME:
                        game[2] = log[k + 2][0]
                games.append(game)
        for k, (began, ended, lobby) in enumerate(games):
            if isinstance(ended, tuple):
                out.append("  game %d: in the game from %.1f s; out of it at %.1f s with no post-game state "
                           "(the owner state then: %s), %.1f s in the game" % (
                               k + 1, began, ended[0], Session.describe(ended[1]), ended[0] - began))
                continue
            out.append("  game %d: in the game from %.1f s; %s" % (
                k + 1, began, "not ended in this run" if ended is None else
                "post-game (the results) from %.1f s, %.1f s in the game; %s" % (
                    ended, ended - began, "not back in the lobby in this run" if lobby is None else
                    "the lobby again from %.1f s" % lobby)))
    out += summarise_fight(copy)
    if copy.results_log:
        out.append("  the results the post-game statistics screen shows (the game's own rows, %s, read while the "
                   "screen is shown: each time it came up, and each change): %d" % (RESULTS_ROWS, len(copy.results_log)))
        for t, line in copy.results_log:
            out.append("    %7.1f s  %s" % (t, line))
    if copy.planner:
        presses = [(t, n) for t, n in copy.planner.notes if not n.startswith("screens:")]
        if copy.planner.stopped is not None:
            out.append("  plan: stopped at step %d of %d (%d done); presses and waits: %d" % (
                copy.planner.stopped, len(copy.planner.steps), copy.planner.stopped - 1, len(presses)))
        else:
            out.append("  plan: %d of %d steps done; presses and waits: %d" % (
                min(copy.planner.index, len(copy.planner.steps)), len(copy.planner.steps), len(presses)))
        for t, n in presses:
            out.append("    %7.1f s  %s" % (t, n))
        if copy.planner.list_views:
            out.append("  the title's list of profiles, read from the copy's memory each time the step acted:")
            for t, text in copy.planner.list_views:
                out.append("    %7.1f s  %s" % (t, text))
        if copy.planner.guests_in:
            out.append("  the guests: %s" % "; ".join("guest %d %s at %.1f s" % (g, how, t)
                                                      for t, g, how in copy.planner.guests_in))
        if copy.planner.account_views:
            out.append("  the list of accounts, read from the copy's memory each time the step acted:")
            for t, text in copy.planner.account_views:
                out.append("    %7.1f s  %s" % (t, text))
        if copy.planner.end_views:
            out.append("  the pause list and the dialogs of the game's end, read from the copy's memory each time "
                       "a step acted:")
            for t, text in copy.planner.end_views:
                out.append("    %7.1f s  %s" % (t, text))
        if copy.planner.profile_taken:
            what, when = copy.planner.profile_taken
            item = copy.planner.profile_item
            out.append("  profile: %s, at %.1f s%s" % (
                ("a saved profile of the drive, taken from the title's list with no name asked" +
                 (" (%s, %s %d%s)" % (item["name"], "the game's own cached profile" if (item["index"] >> 21) & 1
                                       else "file", item["index"], ", by its name after %d move%s" % (
                     copy.planner.profile_moves, "" if copy.planner.profile_moves == 1 else "s")
                     if copy.planner.profile_name is not None else "")
                  if item and item["index"] is not None else "") +
                 (" (after B on the name screen and one move down: the focus started on the first item)"
                  if copy.planner.profile_moved else "") +
                 ("; the game signed it in at once with the account it remembers (the online task screen "
                  "after A: the console's automatic sign-in)" if copy.planner.profile_signed_in else "") +
                 ("; the first A signed it in at once with the account it remembers (the console's automatic "
                  "sign-in), which ended in a dialog at %.1f s: Cancel, and the profile taken again (the game "
                  "tries the automatic sign-in once a run)" % copy.planner.profile_auto_dialog
                  if copy.planner.profile_auto_dialog is not None and copy.planner.profile_retaken else "")) if what == "kept"
                else "a new one, made at the title (the name screen)", when,
                "" if copy.saved_profiles is None else "; the drive had %d saved at the start" % copy.saved_profiles))
    if copy.profiles_start is not None:
        # what the game's own profile files say at the end (a profile signed in with no
        # account forgets the one it remembered: player_slot_remember_gamertag with an empty name)
        end = profile_accounts(os.path.join(copy.folder, "root"))
        before = dict(copy.profiles_start)
        changes = ["%s %s" % (n, "is new" if n not in before else "now remembers %s" % a if a else
                              "forgot %s" % before[n]) for n, a in end if before.get(n) != a]
        if copy.profiles_start or end:
            out.append("  saved profiles (the game's profile files): at the start %s; at the end %s%s" % (
                describe_accounts(copy.profiles_start), describe_accounts(end),
                " (%s)" % "; ".join(changes) if changes else ", the same"))
    steps = [(t, STEP_RE.search(l).group(1)) for t, l in copy.lines if STEP_RE.search(l)]
    if steps:
        out.append("  gamepad script steps: %d" % len(steps))
    for t, s in steps:
        out.append("    %7.1f s  %s" % (t, s))
    calls = {}
    order = []
    for t, l in copy.lines:
        m = TRACE_RE.search(l)
        if not m:
            continue
        name, count = m.group(1), int(m.group(3))
        caller = tuple(int(a, 16) for a in re.findall(r"0x([0-9a-f]{8})", m.group(2)))
        key = (name, caller)
        if key not in calls:
            calls[key] = [t, count]
            order.append(key)
        calls[key][1] = max(calls[key][1], count)
    out.append("  online service calls (first call, name, calls the trace showed, the calls that led to it): %d"
               % len(order))
    for key in order:
        t, count = calls[key]
        out.append("    %7.1f s  %-38s %-12s from %s" % (
            t, key[0], "%d" % count if count <= 16 else "at least %d" % count,
            " <- ".join(names.where(a - 1 - copy.moved()) for a in key[1]) or "?"))
    errors = [(t, l.strip()) for t, l in copy.lines if ERROR_RE.search(l)]
    if errors:
        out.append("  the port's error lines (a port the copy could not bind): %d" % len(errors))
        for t, l in errors:
            out.append("    %7.1f s  %s" % (t, l[l.find("port online:"):]))
    return out
