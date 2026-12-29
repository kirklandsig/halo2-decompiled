"""A path's table to read (NAME.txt): what the run was, what the runner read beside the presses, and each press."""
from measures.words import measurement_lines
from runner.facts import builtins_words, facts_words, finish_lines
from runner.pictures_drawn import FRAME_RATE_START
from runner.press_times import frame_lines
from runner.presses import answer_lines, own_pictures, read_words
from runner.ready import ready_words
from runner.run_report import level_mark_words
from runner.screens import row_words
from runner.session import slots_words

# Each level start gets a label here. In run_report.level_mark_words the same reasons complete a sentence.
HOW_COUNTED = {"tick back": "its tick count gone back: the last level's end not seen",
               "restored": "its tick count gone back: the state saved at its start restored",
               "seen": "the time globals seen set up"}


def table_text(data, names, after_mark=0):
    """The whole text of a table's DATA. NAMES are the screens' names, AFTER_MARK the count of presses and taps
    after the level mark."""
    rows = data.get("presses") or []
    lines = ["port/menus path: %s" % data["name"], "", "settings: %s" % data["settings"]]
    lines += run_lines(data, after_mark) + reading_lines(data)
    lines += measurement_lines(data.get("settings in the level"))
    lines += answer_lines(rows) + frame_lines(rows)
    own, pictures = own_pictures(rows)
    if pictures:
        lines.append("pictures: %d of %d presses have a picture kept at or after the game's read (or the press if "
                     "no read was seen) and before the next press or the end of the run. The others are judged "
                     "by an earlier picture." % (own, pictures))
    lines.append("stopped: %s" % data.get("stop"))
    if data.get("wrong") is not None:
        lines.append("as the script is written: %s" % ("; ".join(["NO"] + data["wrong"]) if data["wrong"] else "yes"))
    lines += ["", "presses (line, run second, step, expected screen, as expected (the screen the game read it on, "
              "or on top when it came), on top when it came; the game's read; on top before the next press; "
              "the row with the focus, counted from 1, and its list's rows; "
              "the newest kept frame then: number, second, pixels not black, colours, checksum):"]
    for row in rows:
        lines += press_lines(row, names, bool(data.get("reads")))
    lines += ["", "screens in order (second: windows from the top down):"]
    lines += ["  %7.1f s  %s" % (one["second"], one["screens"]) for one in data.get("screens") or []]
    return "\n".join(lines) + "\n"


def run_lines(data, after_mark):
    """How far the run came, at what speed, and what the options changed."""
    settings, reached, speed = data["settings"], data.get("reached") or {}, data.get("frame rate")
    lines = ["reached: %s frames presented (the last at %.1f s of the run), run read until %.1f s" % (
        reached.get("frames", "?"), reached.get("frames_last_changed") or 0, reached.get("seconds") or 0)]
    if speed:
        lines.append("speed from %g s on: %.1f frames a second (%d in %.0f s), and %.1f s at the longest without a new "
                     "one" % (FRAME_RATE_START, speed["frames"] / speed["seconds"], speed["frames"],
                              speed["seconds"], speed["longest"]))
    if data.get("no films"):
        lines.append("films: the program showed none: %s" % data["no films"])
    if settings.get("level mark"):
        levels = data.get("runtime levels") or []
        if levels:
            lines.append("the runtime's level starts (run second: level, how it counted it): %s" % ", ".join(
                "%.1f: level %d (%s)" % (at, number, HOW_COUNTED[how]) for at, number, how in levels))
        lines.append("steps in the game: %s" % level_mark_words(levels, data.get("mark"), after_mark))
    if settings.get("pace"):
        lines.append("pace: every wait of the script times %g (--pace)" % settings["pace"])
    if data.get("ready"):
        lines.append(ready_words(data["ready"]))
    drawn = settings.get("draw frames")
    if drawn:
        lines.append("frames drawn: %s (--draw-frames; the others are played and not drawn)" % (
            "one every %s" % drawn.replace("s", " s") if drawn.endswith("s") else "one in %s" % drawn))
    return lines


def reading_lines(data):
    """What the runner read beside the presses: the saves, the session, the slots, the variants and the teams."""
    lines = []
    if data.get("saves"):
        lines.append("save folders on the writable drives (second: count): %s" % ", ".join(
            "%.1f: %d" % (at, count) for at, count in data["saves"]))
    if data.get("sessions"):
        lines.append(
            "session manager (second: manager state / session state / countdown flag / members / players; - none): %s" %
            (", ".join("%.1f: %s" % (row[0], " / ".join("-" if v is None else str(v) for v in row[1:]))
                       for row in data["sessions"])))
    if data.get("slots"):
        lines.append("player slots (second: pads 1 to 4, the profile handle each signed-in slot holds, the "
                     "controller its sign-in profile names and its session user; - not signed in): %s" % ", ".join(
                         slots_words(row) for row in data["slots"]))
    if data.get("builtins"):
        at, builtins = data["builtins"][-1]
        lines.append("built-in variants (the saved game cache, read at %.1f s; places count from 1 within an "
                     "engine, in the cache's order): %s" % (at, builtins_words(builtins)))
    if data.get("facts"):
        lines.append("teams and the finish countdown (second: the session variant's engine and team bits, the "
                     "same of a variant under edit in the settings, each "
                     "pad's team/handicap, the session's player records (record member.slot team/handicap, "
                     "asked>set where the host set another, none: no team, * this copy's, h the host's, l the "
                     "leader's), the finish countdown, the tick, a game options screen's rows): %s" % (
                         ", ".join(facts_words(row) for row in data["facts"])))
        lines += finish_lines(data["facts"])
    return lines


def press_lines(row, names, reads):
    """Return the table's lines for one press, whose data is ROW. NAMES are the screens' names.
    READS tells whether the runner saw the game read any button. Without it the line on the game's read is left out."""
    expected, frame = row["expected"], row["frame"]
    lines = ["  line %-3s %7s  %-24s expected %-5s %-3s | before: %s" % (
        row["line"], "%.1f s" % row["run second"] if row["run second"] is not None else "?", row["step"],
        expected if expected in (None, "any") else "0x%x" % expected, row["as expected"], row["screen before"])]
    more = []
    focus, wanted = row.get("row"), row.get("expected row")
    if focus or wanted:
        words = row_words(*focus) if focus else "no row read"
        if wanted:
            words += ", expected %s: %s" % (row_words(*wanted), row["row as expected"])
        more.append("focus: " + words)
    if reads:
        more.append("game: %s" % read_words(row.get("read"), names))
    more.append("after: %s%s" % (row["screen after"], "" if row.get("saves after") is None else
                                 "; save folders %d" % row["saves after"]))
    if frame:
        more.append("frame %d at %.1f s, %d of %d lit, %d colours, %s" % (
            frame["number"], frame["second"], frame["lit"], frame["pixels"], frame["colours"], frame["crc"]))
    more.append("(%s)" % row["note"])
    return lines + ["  %-47s %s" % ("", words) for words in more]
