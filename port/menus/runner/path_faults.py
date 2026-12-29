"""Whether a path went as its script is written, and if not, everything that says so."""
from measures.probe import probe_name
from measures.words import is_finished, measurement_faults
from runner.presses import black_presses
from runner.ready import PROGRAM_STOPS
from runner.run_report import STILL_ENDED, STILL_GOING
from runner.screens import row_words
from runner.scripts import ENDS_DASHBOARD
from runner.session import guard_words


def path_faults(table):
    """Return a list of explanations for failed checks, empty if the run matches its script.
    TABLE is the path's table as tables.table_data makes it."""
    faults = end_faults(table) + press_faults(table)

    # {program stops} ends the run without producing a measurement.
    measured = table.get("settings in the level") or []
    asked = [name for name in map(probe_name, table.get("measurements") or []) if name != PROGRAM_STOPS]
    missing = len(asked) - sum(map(is_finished, measured))
    if missing > 0:
        faults.append("%d of %d measurements of the settings were not finished" % (missing, len(asked)))
    faults += measurement_faults(measured)

    if table.get("fonts") and table["fonts"][-1][1] == 0:
        faults.append("the game showed no text: it did not find its fonts")

    # Check the last screen the watch saw unless the script explicitly stopped the program.
    ends = table["settings"].get("ends")
    if isinstance(ends, int) and not (table.get("ended") or {}).get("stopped"):
        last = table["screens"][-1] if table["screens"] else {"top": None, "screens": "no screen read"}
        if last["top"] != ends:
            faults.append("the run ended on another screen than 0x%x: %s" % (ends, last["screens"]))
    return faults


def end_faults(table):
    """What is wrong with how the run ended."""
    ends, ended, stop = str(table["settings"].get("ends")), table.get("ended") or {}, table["stop"]
    if table.get("no report"):
        return ["the run left no report"]
    if table.get("guard"):
        return ["the guard stopped the run at %.1f s: %s" % (table["guard"]["second"], guard_words(table["guard"]))]
    if ends.startswith(ENDS_DASHBOARD):
        reason = ends[len(ENDS_DASHBOARD):]
        return [] if (table.get("dashboard") or {}).get("reason") == int(reason) else [
            "the run did not end by asking for the dashboard with reason %s: %s" % (reason, stop)]
    if ended.get("stopped"):            # (the script's own last step stopped the program)
        return []
    if stop.startswith(STILL_ENDED) and ended:
        return [] if ended.get("whole") else ["the runner ended the run early: %s" % ended["why"]]
    return [] if stop.startswith(STILL_GOING) else ["the run did not last to its time limit: %s" % stop]


def press_faults(table):
    """What is wrong with the presses: each kind once, with its first line."""
    presses, faults = table["presses"], []

    def say(rows, words, more=""):
        if rows:
            faults.append("%d %s, the first line %s (%s)%s" % (
                len(rows), words % ("" if len(rows) == 1 else "es"), rows[0]["line"], rows[0]["note"], more))
    say(table.get("not made") or [], "press%s never came")
    if presses and not table.get("reads known", bool(table.get("reads"))):
        faults.append("the runner read no button counts, so nothing shows that the game read the presses")
    wrong = [r for r in presses if r["as expected"] in ("no", "no screen read", "not read")]
    say(wrong, "press%s not read, or read on another screen", wrong and ": %s; on top when it came %s" % (
        wrong[0]["as expected"], wrong[0]["screen before"]))
    off = [r for r in presses if r.get("row as expected") in ("no", "no row read") and r not in wrong]
    say(off, "press%s on another row, or in a list of another length",
        off and ": the script names %s, the game had %s" %
            (row_words(*off[0]["expected row"]),
             row_words(*off[0]["row"]) if off[0].get("row") else "none that could be read"))
    say([r for r in presses if (r.get("read") or {}).get("moves", 1) > 1], "d-pad press%s moved more than once")
    # (the checks above can all pass while the picture is black: a screen reads its presses with nothing drawn too)
    say(black_presses(presses), "press%s left a black picture")
    return faults
