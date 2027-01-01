"""Format a run's settings, outcome and kept frames for report.txt."""
from harness.frame_time import frame_time_text
from harness.launch import XBE_SETTING
from harness.outcome import PACE_WINDOW
from harness.script_copy import DIFFICULTIES, DIFFICULTY_DEFAULT


def game_path(f):
    """Format a file's drive and path as the game sees them.
    The caller supplies the path with map names on drive d: already replaced by letters."""
    return "%s:\\%s" % (f["drive"].rstrip(":") or "?", f["path"].replace("/", "\\"))


def file_result(f):
    """Summarize one file's open attempts. The opens count includes failures."""
    try:
        opens, failed, writes = int(f["opens"] or 0), int(f["failed"] or 0), int(f["writes"] or 0)
    except ValueError:
        return "%s opens, %s failed" % (f["opens"], f["failed"])
    if not opens:
        result = "not opened"
    elif failed:
        result = "opened %d, failed %d (%s)" % (opens - failed, failed, f["first failure"] or "?")
    else:
        result = "opened %d time%s" % (opens, "s" if opens != 1 else "")
    if writes:
        result += ", %d for writing" % writes
    if f["kind"] and f["kind"] != "file":
        result += " [%s]" % f["kind"]
    return result


def report_text(settings, summary, frames):
    """The whole report: the settings, what was reached, the stop, and a part for each thing there is to tell of."""
    parts = [["port/play run: %s" % settings["name"]], ["; ".join(settings_words(settings))]]
    if summary.get("failed"):
        parts.append(["failed: the game's port could not be bound: %s" % summary["failed"]])
    parts += [reached_lines(summary), stop_lines(summary.get("stop", {}))]
    if summary.get("time per frame"):
        parts.append(frame_time_text(summary["time per frame"]))
    if summary.get("work per frame"):
        parts.append(work_lines(summary["work per frame"]))
    if summary.get("gamepad"):
        parts.append(gamepad_lines(summary["gamepad"]))
    if summary.get("held"):
        parts.append(held_text(summary["held"]))
    if settings.get("drive"):
        parts.append(driver_part(settings, summary))
    if frames:
        parts.append(["frames kept (number, run second, size, pixels not black, colors, checksum, why):"] + [
            "  %6d  %7.1f s  %s  %d of %d  %d  %s  %s" % (
                f["number"], f["second"], f["size"], f["lit"], f["pixels"], f["colors"], f["crc"], f["why"])
            for f in frames])
    if summary.get("files"):
        parts.append(["files the game opened (game path: result):"] + ["  %s: %s" % (game_path(f), file_result(f))
                                                                       for f in summary["files"]])
    parts.append(["link.py's summary: %s" % summary.get("note", "")])
    return "\n\n".join("\n".join(part) for part in parts) + "\n"


def settings_words(settings):
    """Yield the settings for the report, including optional settings that affect this run."""
    def some(words):
        return ", ".join(words or []) or "none"
    yield "settings: script %s" % (settings["script"] or "none")
    yield "time limit %s s" % settings["seconds"]
    yield "graphics %s" % settings["graphics"]
    yield "port C files -O%s" % settings["port_opt"]
    yield "data on d: %s" % ("yes" if settings["data"] else "no")
    yield "defines %s" % some(settings["defines"])
    yield "file trace %s" % ("on" if settings["trace"] else "off")
    if settings.get("env") or settings.get("link_args"):
        yield "run settings %s" % some(settings.get("env"))
        yield "link.py options %s" % (" ".join(settings.get("link_args") or []) or "none")
    if settings.get("saves_from"):
        yield "begun from a copy of the saved games kept as %s" % settings["saves_from"]
    if settings.get("cache"):
        yield "the cache drives z: and n: kept in build/play/cache/%s%s" % (
            settings["cache"], preferences_words(settings.get("cache_preferences")))
    if settings.get("xbe"):
        yield "the player's executable named for the physics library's start-up values (%s; raw fault words left out " \
                "of the logs)" % XBE_SETTING
    if settings.get("difficulty") not in (None, "normal"):
        yield "the campaign's difficulty %s (--difficulty)" % settings["difficulty"]
    if settings.get("sample"):
        yield "a sample asked for every %g s" % settings["sample"]
    if settings.get("difficulty_opens") not in (None, DIFFICULTY_DEFAULT):
        yield "the difficulty screen opens on %s, the one the kept cache remembers" % \
                DIFFICULTIES[settings["difficulty_opens"]]


def preferences_words(how):
    """Return the report's words for what the run did with the game's preferences file on a kept z:.
    They stand in brackets after a space. The result is empty if the file was kept as it is.
    how is settings["cache_preferences"], the words that ready_cache in run.py returns."""
    if how in (None, "kept"):
        return ""
    if how.startswith(("put back", "saved", "not there to save")):
        return " (the game's preferences file on z: %s: --freeze-preferences)" % how
    return " (the game's preferences file on z: %s: --forget-preferences; the game's start-up then deletes its map " \
            "copies)" % how


def reached_lines(summary):
    """The frames and seconds reached, and the time the sampler held the game still."""
    lines, reached, sampler = [], summary.get("reached"), summary.get("sampler")
    if reached:
        lines.append(
            "reached: %s frames presented (the last at %.1f s of the run), %s draw calls, run read until %.1f s" % (
            reached.get("frames", "?"), reached.get("frames_last_changed") or 0,
            reached.get("draw calls", "?"), reached.get("seconds", 0)))
    if sampler:
        lines.append("held still by the sampler: %d stops, %.1f s in all%s, half of them under %.0f ms, the longest "
                     "%.2f s (time the game did not run: no slowness of its own)" % (
                         sampler["stops"], sampler["seconds"],
                         ", %.1f%% of the run" % sampler["share"] if sampler.get("share") else "",
                         1000 * sampler["middle"], sampler["longest"]))
    return lines


def stop_lines(stop):
    """Where the run ended."""
    lines, chain = [], []
    if stop.get("time limit"):
        lines.append("stopped: still going at the time limit; the main thread was %s" % stop.get("main thread", "?"))
        chain = stop.get("main stack", [])
    elif "signal" in stop:
        lines.append("stopped: signal %s at %s: %s" % (stop["signal"], stop["at"]["text"], stop["what"]))
        chain = stop.get("chain") or []
        if chain:
            lines.append("  call chain (frame pointers, innermost first):")
    elif "missing" in stop:
        lines.append("stopped: a missing function, %s (%s), called from %s" % (
            stop["missing"], stop["group"], stop["called from"]["text"]))
    else:
        lines.append("stopped: %s" % stop.get("text", "?"))
    lines += ["    %s" % p["text"] for p in chain]
    if stop.get("ended"):
        lines.append("ended (run.txt's ended row): %s: %s" % (stop["ended"]["kind"], stop["ended"]["words"]))
    return lines


def work_lines(w):
    """The graphics device's counters."""
    return ["the graphics device's work per frame (its notes of frames %d and %d, %d frames apart):" % (
            w["from frame"], w["to frame"], w["frames"])] + [
        "  %12.1f  %s" % (c["per frame"], c["name"]) for c in w["counters"]]


def gamepad_lines(steps):
    """The runtime's gamepad messages, including waits and rejected lines."""
    lines = ["gamepad (script second, line, step, run second, the game's read for a step timed in reads or its tick "
             "and level for one timed on the game, the line's note):"]
    for p in steps:
        if "line" not in p:
            lines.append("  %s" % p["what"])
            continue
        lines.append("  %7.2f  line %-3d %-28s %s%s%s  %s" % (
            p["script second"], p["line"], ("pad %d: " % p["pad"] if "pad" in p else "") + p["what"],
            "%7.1f s" % p["run second"] if p["run second"] is not None else "      ?", "  read %d" % p["read"]
            if "read" in p else "",
            "  tick %d of level %d" % (p["tick"], p["level"]) if "tick" in p else "", p["note"]))
    return lines


def held_text(held):
    """Format a nonempty list of presses from outcome.held_frames using their common pace window.
    A gap needs two frames in that window, even if one frame fell within the hold."""
    around = held[0].get("around", PACE_WINDOW)
    lines = ["presses and the frames presented while each was held (about the game's reads that saw it: a d-pad move "
             "needs one or two, a stick push one; the pace %g s around it: the median and longest time between two "
             "frames and the shortest two frames in a row, in seconds):" % around]
    for h in held:
        gaps = [h[k] for k in ("median gap", "longest gap", "shortest two") if h[k] is not None]
        pace = "pace " + " / ".join("%.2f" % gap for gap in gaps) if gaps else "too few frames to measure the pace"
        frames = "1 frame" if h["frames"] == 1 else "%d frames" % h["frames"]
        lines.append("  line %-3d %-24s %7.1f to %7.1f s (%4.1f s): %s; %s  %s" % (
            h["line"], h["press"], h["from"], h["to"], h["to"] - h["from"], frames, pace, h["note"]))
    return lines


def driver_part(settings, summary):
    """The driver's log's milestones, and the difficulty that was played."""
    d, played, asked = settings["drive"], summary.get("difficulty_played"), settings.get("difficulty_asked")
    lines = ["the driver (port/play/drive.py; options %s; %d script lines replaced, %d held for it to give back), from "
             "its log:" % (
        " ".join(d.get("opts") or []) or "none", d.get("replaced", 0), d.get("held", 0))]
    if played is not None:
        lines.append("  the game's own difficulty in the play: %s%s" % (DIFFICULTIES[played], "" if not asked or
                                                                        asked == DIFFICULTIES[played] else
                                                                        " -- NOT the one asked for (%s): do not count "
                                                                        "this run as %s" % (asked, asked)))
    return lines + ["  %s" % l for l in summary.get("driver") or ["(nothing logged)"]]
