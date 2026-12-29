"""Summarize each copy after a menu test run.

Start at summarise. It puts the sections in report order, covering how
the copy ended, what it showed, what its plan did, its games and its
online service calls."""
import os
import re
import signal

from menu_copies import describe_accounts, profile_accounts
from menu_screens import (RESULTS_ROWS, SESSION_IN_GAME, SESSION_MANAGER, SESSION_POST_GAME, SESSION_PRE_GAME,
                          Session, is_cached_profile_index)

MAX_CALLERS_SHOWN = 16
TIME_SIGNAL = signal.SIGTERM        # ends a Linux copy's run: its handler (port/linker/missing_code.s) reports where the program was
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


def caller_chain(names, addresses, moved):
    """Return the callers in stack order, folding adjacent duplicates.
    Subtract the image's load offset and look up the byte before each return address."""
    chain = []
    for address in addresses:
        caller = names.where(address - 1 - moved)
        if not chain or chain[-1] != caller:
            chain.append(caller)
    return chain


def first_windows_event(lines, pattern):
    """Return the time and match of the first matching log line, or None."""
    for t, line in lines:
        match = pattern.search(line)
        if match:
            return t, match
    return None


def summarise_windows(copy, names, seconds):
    """The first lines of a Windows copy's summary: how it ended, from the
    port's Windows start-up's own lines (no signal is ever sent)."""
    out = []
    crash = first_windows_event(copy.lines, WINDOWS_CRASH_RE)
    if copy.status is None:
        ended = "still running %d s past its time limit; left to end itself, not stopped, its drives kept" \
            % WINDOWS_GRACE_SECONDS
    elif crash:
        ended = "stopped at %.1f s (the start-up's crash report)" % crash[0]
    elif interrupt := first_windows_event(copy.lines, WINDOWS_INTERRUPT_RE):
        ended = "ended itself at %.1f s when the runner asked (the pad's end line)" % interrupt[0]
    elif first_windows_event(copy.lines, WINDOWS_LIMIT_RE):
        ended = "still going when the run ended (%d s)" % seconds
    else:
        ended = "ended at its own exit, status %s" % copy.status
    out.append("copy %s (a Windows program, under Wine): %s; exit %s; %d frames kept" % (
        copy.name, ended, copy.status, copy.snapshots_kept))
    if crash:
        exception, address, base, stack = crash[1].groups()
    elif place := first_windows_event(copy.lines, WINDOWS_MAIN_RE):
        exception = None
        address, base, stack = place[1].groups()
    else:
        return out
    moved = int(base, 16) - copy.windows[1]
    where = names.where(int(address, 16) - moved)
    if exception is not None:
        out.append("  exception 0x%s at %s%s" % (exception, where, stack.partition("; stack:")[0]))
    else:
        out.append("  the main thread at the time limit: %s" % where)
    # The Windows stack scan can include stale return addresses.
    addresses = (int(a, 16) for a in re.findall(r"0x([0-9a-f]{8})", stack.partition("; stack:")[2]))
    chain = caller_chain(names, addresses, moved)
    if chain:
        out.append("  callers found on its stack (a stale one may be among them): " + " <- ".join(chain[:MAX_CALLERS_SHOWN]))
    return out


def summarise_fight(copy):
    """The fights of a copy's games: the limits the game's
    options hold, each score as it changed, and how each game ended."""
    out = []
    for k, g in enumerate(copy.fighter.games if copy.fighter else []):
        out.append("  fight %d: the score to win %s, the time limit %s seconds (g_current_game, the game's options); "
                   "%d deaths, held in place %d times, %d steer lines, the trigger in %d and the melee button in %d" % (
                       k + 1, "-" if g["limits"] is None else g["limits"][0],
                       "-" if g["limits"] is None else g["limits"][1], g["deaths"],
                       g["stuck"], g["lines"], g["trigger_lines"], g["melee_lines"]))
        for t, tick, text in g["events"]:
            out.append("    %7.1f s  %s%s" % (t, "" if tick is None else "tick %d: " % tick, text))
    return out


def rows(title, seen):
    """Format the observations with their times. Include a title only if given and there are rows."""
    if not seen:
        return []
    lines = [] if title is None else [title]
    lines.extend("    %7.1f s  %s" % one for one in seen)
    return lines


def summarise_end(copy, names, seconds):
    """How a Linux copy ended: its fault, or the time limit's signal, with the calls that led there."""
    faults = [(t, match) for t, line in copy.lines if (match := FAULT_RE.search(line))]
    if copy.signalled and faults and int(faults[-1][1].group(1), 16) == TIME_SIGNAL:
        ended = "still going when the run ended (%d s)" % seconds
    elif faults:
        ended = "stopped at %.1f s" % faults[0][0]
    else:
        ended = "ended at its own exit, status %s" % copy.status
    out = ["copy %s: %s; exit %s; %d frames kept" % (copy.name, ended, copy.status, copy.snapshots_kept)]
    if not faults:
        return out
    began, m = faults[0]
    sig, ip, address = (int(g, 16) for g in m.groups())
    out.append("  %s 0x%x at %s, address 0x%08x" % ("the time limit's signal" if sig == TIME_SIGNAL else "signal",
                                                     sig, names.where(ip), address))
    addresses = (int(frame.group(1), 16) for t, line in copy.lines if t >= began and (frame := FRAME_RE.search(line)))
    chain = caller_chain(names, addresses, 0)
    if chain:
        out.append("  frame chain: " + " <- ".join(chain[:MAX_CALLERS_SHOWN]))
    return out


def games_of(states):
    """Return each game's start time, next (time, state) pair and lobby time.
    Count a return to the lobby only if it follows the results directly.
    A missing transition or lobby time is None."""
    games = []
    for k, (began, state) in enumerate(states):
        if state != SESSION_IN_GAME:
            continue
        after = states[k + 1] if k + 1 < len(states) else None
        lobby = None
        if after is not None and after[1] == SESSION_POST_GAME and k + 2 < len(states):
            when, following = states[k + 2]
            if following == SESSION_PRE_GAME:
                lobby = when
        games.append((began, after, lobby))
    return games


def describe_game_end(began, ended, lobby):
    """Describe how long the game lasted and whether the results and lobby followed it."""
    if ended is None:
        return "not ended in this run"
    when, state = ended
    if state != SESSION_POST_GAME:
        return "out of it at %.1f s with no post-game state (the owner state then: %s), %.1f s in the game" % (
            when, Session.describe(state), when - began)
    return "post-game (the results) from %.1f s, %.1f s in the game; %s" % (
        when, when - began, "not back in the lobby in this run" if lobby is None else "the lobby again from %.1f s" % lobby)


def summarise_session(copy):
    """The session's states, whether this copy leads it, machine and player counts, and each game."""
    if not copy.state_log:
        return []
    out = rows("  the session's owner state (%s, each change): %d" % (SESSION_MANAGER, len(copy.state_log)),
               [(t, Session.describe(state)) for t, state in copy.state_log])
    if copy.lead_log:
        out.append("  leads its session (network_session_manager_is_leader's test on the copy's memory, each change): %s"
                   % "; ".join("%s from %.1f s" % ("yes" if leads else "no", t)
                               for t, leads in copy.lead_log))
    out += rows("  the session as the copy has it (each change): %d" % len(copy.session_details_log),
                copy.session_details_log)
    for number, (began, ended, lobby) in enumerate(games_of(copy.state_log), 1):
        how = describe_game_end(began, ended, lobby)
        out.append("  game %d: in the game from %.1f s; %s" % (number, began, how))
    return out


def describe_profile(planner):
    """Describe the profile the plan takes without entering a new name.
    Include its source when known, any retry and any automatic sign-in attempt."""
    out, item = "a saved profile of the drive, taken from the title's list with no name asked", planner.profile_item
    if item and item["index"] is not None:
        by_name = "" if planner.profile_name is None else ", by its name after %d move%s" % (
            planner.profile_moves, "" if planner.profile_moves == 1 else "s")
        source = "the game's own cached profile" if is_cached_profile_index(item["index"]) else "file"
        out += " (%s, %s %d%s)" % (item["name"], source, item["index"], by_name)
    if planner.profile_moved:
        out += " (after B on the name screen and one move down: the focus started on the first item)"
    if planner.profile_sign_in_tried:
        out += ("; the game went to sign it in at once with the account it remembers (the online task screen after A: "
                "the console's automatic sign-in)")
    if planner.profile_auto_dialog is not None and planner.profile_retaken:
        out += ("; the first A signed it in at once with the account it remembers (the console's automatic sign-in), which "
                "ended in a dialog at %.1f s: Cancel, and the profile taken again (the game tries the automatic sign-in "
                "once a run)" % planner.profile_auto_dialog)
    return out


def summarise_plan(copy):
    """The plan's steps and presses, and what the planner read from the copy's memory."""
    planner = copy.planner
    if not planner:
        return []
    plan_notes = [(t, n) for t, n in planner.notes if not n.startswith("screens:")]
    steps = len(planner.steps)
    if planner.stopped is not None:
        title = "stopped at step %d of %d (%d done)" % (planner.stopped, steps, planner.stopped - 1)
    else:
        title = "%d of %d steps done" % (min(planner.index, steps), steps)
    out = ["  plan: %s; presses and waits: %d" % (title, len(plan_notes))] + rows(None, plan_notes)
    out += rows("  the title's list of profiles, read from the copy's memory each time the step acted:", planner.list_views)
    if planner.guest_outcomes:
        out.append("  the guests: %s" % "; ".join("guest %d %s at %.1f s" % (g, how, t) for t, g, how in planner.guest_outcomes))
    out += rows("  the list of accounts, read from the copy's memory each time the step acted:", planner.account_views)
    out += rows("  the pause list and the dialogs of the game's end, read from the copy's memory each time a step acted:",
                planner.end_views)
    if planner.profile_taken:
        what, when = planner.profile_taken
        out.append("  profile: %s, at %.1f s%s" % (
            describe_profile(planner) if what == "kept" else "a new one, made at the title (the name screen)", when,
            "" if copy.named_saves is None else "; the drive had %d saves with a name at the start" % copy.named_saves))
    return out


def summarise_profile_files(copy):
    """What the game's own profile files say at the end. (A profile signed in with no account
    forgets the one it remembered: player_slot_remember_gamertag with an empty name.)"""
    if copy.profiles_start is None:
        return []
    end = profile_accounts(os.path.join(copy.folder, "root"))
    if not copy.profiles_start and not end:
        return []
    before = dict(copy.profiles_start)
    changes = []
    for name, account in end:
        if before.get(name) == account:
            continue
        if name not in before:
            changes.append("%s is new" % name)
        elif account:
            changes.append("%s now remembers %s" % (name, account))
        else:
            changes.append("%s forgot %s" % (name, before[name]))
    left = [name for name, _ in end]
    changes += ["%s is gone" % name for name in before if name not in left]
    return ["  saved profiles (the game's profile files): at the start %s; at the end %s%s" % (
        describe_accounts(copy.profiles_start), describe_accounts(end), " (%s)" % "; ".join(changes) if changes else ", the same")]


def summarise_calls(copy, names):
    """Group trace entries by service function and caller chain, with the first
    time and the entries of each group. An entry's own number counts the calls
    of the function by all its callers. After 16 of them the trace shows only
    powers of two (online_host_trace.c), so that count stands beside the entries."""
    calls, in_all = {}, {}
    for t, l in copy.lines:
        m = TRACE_RE.search(l)
        if m:
            caller = tuple(int(a, 16) for a in re.findall(r"0x([0-9a-f]{8})", m.group(2)))
            first, shown = calls.get((m.group(1), caller), (t, 0))
            calls[m.group(1), caller] = first, shown + 1
            in_all[m.group(1)] = max(in_all.get(m.group(1), 0), int(m.group(3)))
    title = "  online service calls (first call, name, calls the trace showed, with the count by all callers where that is past " \
        "16, the calls that led to it): %d" % len(calls)
    return [title] + ["    %7.1f s  %-38s %-18s from %s" % (
        t, name, "%d" % shown if in_all[name] <= 16 else "%d (%d+ in all)" % (shown, in_all[name]),
        " <- ".join(names.where(a - 1 - copy.moved()) for a in caller) or "?")
        for (name, caller), (t, shown) in calls.items()]


def summarise(copy, names, seconds):
    """The lines that a run's summary has about one copy. NAMES gives the
    function at a code address (menu_screens.Names). SECONDS is the time
    from the run's start to its end."""
    out = summarise_end(copy, names, seconds) if copy.windows is None else summarise_windows(copy, names, seconds)
    out += rows("  screens shown (the window manager's screen objects, each time they changed): %d" % len(copy.screen_log),
                [(t, ", ".join(shown) or "none") for t, shown in copy.screen_log])
    out += summarise_session(copy) + summarise_fight(copy)
    out += rows("  the results the post-game statistics screen shows (the game's own rows, %s, read while the screen is "
                "shown: each time it came up, and each change): %d" % (RESULTS_ROWS, len(copy.results_log)), copy.results_log)
    out += summarise_plan(copy) + summarise_profile_files(copy)
    steps = [(t, match.group(1)) for t, line in copy.lines if (match := STEP_RE.search(line))]
    out += rows("  gamepad script steps: %d" % len(steps), steps)
    out += summarise_calls(copy, names)
    errors = [(t, line[line.index("port online:"):].rstrip()) for t, line in copy.lines if ERROR_RE.search(line)]
    return out + rows("  the port's error lines: %d" % len(errors), errors)
