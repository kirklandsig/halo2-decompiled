"""port/winplay/report.py: a run's report.txt, from what its report.json holds.

report_text() puts the sections together, one function each: the settings, how the gamepad was played, what was reached,
where it stopped, the gamepad's steps, the threads, the frames, and what the run left behind. What the answers did is in
player_report.py. report_again() writes a finished run's report again."""

import json
import os

from winplay.fault_record import FAULT_SIGNALS
from winplay.faults import ImageCode, Places, find_stop
from winplay.follow_pad import FOLLOW_SETTING
from winplay.image import image_files, image_map_path, names_missing_text
from winplay.options import frames_requested
from winplay.pad_notes import first_script_presses, note_presses, presses_of_steps, read_progress, second_down, title_frame
from winplay.paths import ROOT, refuse
from winplay.player_report import answer_text
from winplay.report_words import listed, plural, shown
from winplay.room import ROOM_EVERY
from winplay.run_summary import output
from winplay.script_threads import scripts_text
from winplay.watched import pad_spans, read_watch_table, watch_summary, watch_text

NAMES_MISSING_SHOWN = 12        # the names the link left without a definition that a report names
THREAD_ROWS_SHOWN = 24          # rows of the threads' table, one for each start or end, that a report lists
HOLD_EXTRA_SECONDS = 2          # added to the whole seconds of the longest frame gap


def write_table(path, keys, rows):
    """Rows (dictionaries) as a table with a column for each of KEYS; a value that is not there stays empty."""
    with open(path, "w") as f:
        f.write("\t".join(keys) + "\n")
        for r in rows:
            f.write("\t".join("" if r.get(k) is None else str(r[k]) for k in keys) + "\n")


# ---- the settings

def then_text(then, delay):
    """The settings line's words for a second script."""
    if not then:
        return ""
    if not then.get("followed"):
        return "; then %s (%d steps) from script second %g%s" % (
            then["path"], then["steps"], then["at"] + delay,
            ", repeated every %g s, %d rounds" % (then["length"], then["rounds"]) if then["rounds"] > 1 else "")
    after = max(0.0, then["at"] + delay - then["first_end"]) if "first_end" in then else then["at"] + delay
    return "; then %s (%d steps), added to the followed copy %g s after the first script's last step%s" % (
        then["path"], then["steps"], after,
        ", a round at a time, each once the one before was made (every %g s; %s rounds added)" % (
            then["length"], then.get("rounds added", "?")) if then["rounds"] > 1 else "")


def hold_text(seconds):
    """The settings line's words for --script-hold, the shortest hold of a press in SECONDS. It applies to the first
    script's presses that name no pad and have a numeric or omitted hold."""
    return "every press held %g s or longer (first script only, no pad number, numeric or omitted hold)" % seconds


def settings_text(settings):
    """What was run, and how."""
    script = [settings["script"] or "none"]
    if settings.get("script_delay"):
        script.append(", every step %g s later" % settings["script_delay"])
    if settings.get("script_delay_why"):
        script.append(" (%s)" % settings["script_delay_why"])
    if settings.get("script_hold"):
        script.append(", " + hold_text(settings["script_hold"]))
    data = "yes" if settings["data"] else "no"
    if settings.get("xbe_beside"):
        data += "; the player's executable beside it (d: is a folder of two links, the data's maps folder and the executable), " \
                "not named to the run: the loader's own search"
    elif settings.get("xbe"):
        data += "; the player's executable named for the physics library's start-up values"
    lines = ["settings: the %s image (%s bytes; %s); Wine %s; script %s%s; time limit %g s; graphics %s; port C files -O%s; data "
             "on d: %s; defines %s; file trace %s; Wine channels %s" % (
                 settings["library"], settings.get("image_bytes", "?"), settings.get("image_note", ""),
                 settings.get("wine", "?"), "".join(script),
                 then_text(settings.get("then"), settings.get("script_delay") or 0),
                 settings["seconds"], settings["graphics"], settings["port_opt"], data,
                 ", ".join(settings["defines"]) or "none", "on" if settings["trace"] else "off", settings["wine_debug"])]
    if settings.get("left_out"):
        lines.append("a scratch image: port files left out of it or built from a scratch form: %s" % "; ".join(
            "%s (%s)" % (r["file"], r["why"]) if r["why"] else r["file"] for r in settings["left_out"]))
    missing = settings.get("names_missing") or []
    if missing:
        more = len(missing) - NAMES_MISSING_SHOWN
        lines.append("the link left %d %s with no definition in this image (a reference to one is address 0: code that reads "
                     "through it, or calls it, faults): %s%s" % (
                         len(missing), plural(len(missing), "name"), "; ".join(
                             "%s (referred to by %s)" % (r["name"], ", ".join(r["by"])) if r["by"] else r["name"]
                             for r in missing[:NAMES_MISSING_SHOWN]), "; and %d more" % more if more > 0 else ""))
    if settings.get("link_line"):
        lines.append("the link: %s" % settings["link_line"])
    return lines


def pad_text(settings, summary):
    """How the gamepad was played, when the runtime followed the run's script."""
    if settings.get("pad") == "follow":
        fp = summary.get("followed script") or {}
        if fp.get("found at run second") is None:
            what = "the runtime never said it reads the copy"
        else:
            # Older reports called action lines steps, even when a press produced two steps.
            actions = fp["actions added"] if "actions added" in fp else fp["steps added"]
            followed = ", and said it follows it" if fp.get("followed") else \
                ", but did NOT say it follows it: the lines added were never read"
            rounds = "; %d rounds of the second script" % fp["rounds added"] if fp.get("rounds added") else ""
            what = "it read the copy from run second %.1f%s; the harness added %d %s (%d %s%s), and the reader wrote %d " \
                "notes of steps" % (fp["found at run second"], followed, fp["lines added"], plural(fp["lines added"], "line"),
                                    actions, plural(actions, "action"), rounds, fp["step notes"])
        return ["gamepad: port/runtime's script reader on the run's copy, which it follows (%s=1): %s" % (FOLLOW_SETTING, what)]
    return []


# ---- what was reached, and where it stopped

def title_text(settings, summary):
    """The title screen's time and the first press: the runs started again, then what the last run measured."""
    lines = []
    for r in settings.get("restarts") or []:
        before = r["title second"] - r["first press began"]
        lines.append("started again: the title screen's first frame (frame %d) came at %.1f s of the run, the first press began "
                     "at %.1f s (%.1f s %s it; every step %g s later then), and %s: the game cannot have taken it" % (
                         r["frame"], r["title second"], r["first press began"], abs(before), "before" if before > 0 else "after",
                         r["script delay"], r.get("why") or "no frame of that screen's was drawn while it was down"))
    title = summary.get("title")
    if not title:
        if settings.get("script") and settings.get("data"):
            lines.append("the title screen: not timed (%s)" % (
                "the frame notes show no pause before it" if frames_requested(settings) else
                "the run asked for no frame, and the frame notes time it"))
        return lines
    after = title.get("after the title")
    if after is None:
        press = "no button step came"
    else:
        press = "the first press began %.1f s %s it" % (abs(after), "after" if after >= 0 else "BEFORE")
        if title.get("lost"):
            press += ": NOT taken (%s)" % title["lost"]
        elif "lost" in title:
            press += ", and the title screen can have taken it (its first frame while down came when the screen was ready)"
    return lines + ["the title screen: its first frame, frame %d, came at %.1f s of the run (the first frame after the pause in "
                    "which the menus' map loads%s); %s" % (
                        title["frame"], title["second"],
                        "; the frame before the pause came at %.1f s" % title["ready"] if "ready" in title else "", press)]


def reached_text(settings, summary):
    """The addresses left, the frames, the title screen and the start-up values."""
    lines, room, r = [], summary.get("room"), summary.get("reached", {})
    if room:
        (low_at, low_held, low_free), (last_at, _, last_free) = room["lowest"], room["last"]
        lines.append("addresses (below 4 GB, read %d times, %g s apart): the largest free piece was %d MB at its lowest, at run "
                     "second %.0f with %d MB held; %d MB at the last read, at %.0f" % (
                         room["reads"], ROOM_EVERY, low_free, low_at, low_held, last_free, last_at))
    if frames_requested(settings):
        frames = "frame %s (the newest the device wrote, at %s of the run; it writes one a second at most)" % (
            r.get("frames", "?"), shown(r.get("frames_last_changed"), "%.1f s", "no time"))
    else:
        frames = "frames not counted (the device's frame file gives the number, and the run asked for no frame: --every, --at " \
                 "or --frames)"
    lines.append("reached: %s; the run's last line came at %.1f s; Wine and the start-up took %s before the game's main" % (
        frames, r.get("seconds") or 0, shown(r.get("start-up seconds"), "%.1f s", "?")))
    lines += title_text(settings, summary)
    values, beside = summary.get("start-up values"), settings.get("xbe_beside")
    if values == "not found":
        lines.append("the physics library's start-up values: NOT loaded (the port's loader said it found none%s)" % (
            "; the player's executable was beside the data, not named" if beside else
            "; the player's executable was named" if settings.get("xbe") else "; name the player's executable with --xbe"))
    elif values == "asked for":
        lines.append("the physics library's start-up values: the player's executable was %s and the port's loader did not say it "
                     "found none (it says nothing when it has them, and nothing when the image has no loader)" % (
                         "beside the data, not named," if beside else "named"))
    return lines


def stop_line(stop):
    """Where and how a run stopped, in one line."""
    lead = "stopped: " + ("" if stop.get("started") else "the start-up did not reach the game's main; ")
    kind, status, signal = stop.get("kind"), stop.get("status"), stop.get("by signal")
    if kind == "crash":
        return "%s%s (%s) at %s%s; exit status %s" % (
            lead, stop["what"], stop["exception"], stop["at"]["text"], ", " + stop["access"] if stop.get("access") else "", status)
    if kind == "missing":
        return "%sa missing function, %s (%s), called from %s" % (
            lead, stop["missing"], stop["group"], stop["called from"]["text"])
    if kind == "time limit":
        # (a negative status is a signal's: something ended the process after the runtime's own lines at its limit)
        return "%sstill going at the time limit of %g s (%s)" % (
            lead, stop.get("seconds", 0), "the runtime said so, then the process was ended by signal %d, not by its own exit" %
            -status if isinstance(status, int) and status < 0 else "the program ended itself, exit status %s" % status)
    if kind == "stopped by the harness":
        return "%sby the harness (%s)" % (lead, stop.get("why", ""))
    if signal:
        return "%sthe host ended the program by signal %d%s, exit status %s; no crash line came from the start-up" % (
            lead, signal, " (%s)" % FAULT_SIGNALS[signal] if signal in FAULT_SIGNALS else "", status)
    return "%sthe program ended with exit status %s" % (lead, status)


def stop_text(stop):
    """Return the lines that explain where and how the run stopped.
    Include the callers on the stack and the host's fault record when available.
    If the stop is classified as an exit by signal and has no host record, explain why the record is missing."""
    lines = [stop_line(stop)]
    if stop.get("kind") == "crash" and stop.get("stack"):
        lines.append("  callers on the faulting thread's stack (newest first; the %d of its first words that point into the "
                     "image's code after a call instruction, %d others left out; one may be stale):" % (
                         len(stop["stack"]), stop.get("not after a call", 0)))
        lines += ["    %s" % p["text"] for p in stop["stack"]]
    record = stop.get("host record")
    lines += ["  " + line for line in (record or {}).get("lines", [])]
    if stop.get("by signal") and not record:
        state = stop.get("fault record")
        lines.append("  no record of the fault from the host: %s" % (
            "--fault-record was not given" if state is None else state.get("problem") or
            "the host wrote none into the process's folder"))
    return lines


# ---- the gamepad's steps

def steps_text(settings, summary):
    """The script's steps as made, later rounds counted together, and the presses the frame notes suggest were lost."""
    if not summary.get("gamepad"):
        return []
    lines = ["", "gamepad (script second, line, step, run second, the line's note; for a press, the frames drawn while it was "
             "down; the first press: from when the title screen was ready):"]
    later, more = (settings.get("then") or {}).get("later_line"), []     # (a second script's later rounds are only counted)
    for p in summary["gamepad"]:
        if "line" not in p:
            lines.append("  %s" % p["what"])
        elif later and p["line"] >= later:
            more.append(p)
        else:
            drawn = "  [%d%s]" % (p["frames while down"], ", not taken" if p.get("lost") else "") \
                if "frames while down" in p else ""
            lines.append("  %7.2f  line %-3d %-28s %7.1f s  %s%s" % (
                p["script second"], p["line"], p["what"], p["run second"], p["note"], drawn))
    if more:
        lines.append("  and %d steps of the second script's later rounds, the last at %.1f s of the run (script second %.2f)" % (
            len(more), more[-1]["run second"], more[-1]["script second"]))
    late = sorted(p["read second"] - p["run second"] for p in summary["gamepad"] if "read second" in p)
    if late:
        lines.append("  (each run second is the step's own, by the runtime's clock; the harness read these notes %.2f s after "
                     "their steps in the middle, %.2f s at most)" % (late[len(late) // 2], late[-1]))
    return lines + lost_text(summary)


def lost_text(summary):
    """The presses the frame notes suggest were lost."""
    done, longest = summary.get("presses") or [], summary.get("menu frame seconds")
    lost = [p for p in done if not p["frames while down"] or p.get("lost")]
    if not done:
        return []
    lines = ["  presses the game cannot have taken (it reads the gamepad once a frame and takes a press as it goes down; no "
             "frame was drawn while these were down, or the first went down before the title screen was ready): %d of %d%s" % (
                 len(lost), len(done), " (script lines %s)" % listed([p["line"] for p in lost]) if lost else "")]
    if longest:
        lines.append("  the longest time between two frames while the script's presses came: %.1f s%s" % (
            longest, "; --script-hold %d would hold each press across it" % (int(longest) + HOLD_EXTRA_SECONDS)
            if any(not p.get("lost") for p in lost) else ""))
    return lines


# ---- the threads, the frames, and what the run left

def threads_text(t):
    """The program's threads (--new-threads)."""
    stacks = ", ".join("%s KB: %d" % kv for kv in sorted(t["stacks"].items(), key=lambda kv: int(kv[0]))) or "none given"
    lines = ["", "the program's threads (the start-up's lines, --new-threads): %d began, %d ended, at most %d at once, %d still "
             "running at the end; the main thread %s; stack sizes %s" % (
                 t["new"], t["ended"], t["most at once"], len(t["running"]), t["main"] or "not marked", stacks)]
    lines += ["  %s  %-5s %s%s%s" % (
        shown(second, "%7.1f s", "      -"), kind, thread, " (the main thread)" if main else "",
        "; stack %s to %s" % (low, top) if low else "")
        for second, kind, thread, main, low, top in t["rows"][:THREAD_ROWS_SHOWN]]
    if len(t["rows"]) > THREAD_ROWS_SHOWN:
        lines.append("  ... %d more lines in the run's report.json" % (len(t["rows"]) - THREAD_ROWS_SHOWN))
    return lines


def frames_text(frames):
    """The kept frames."""
    if not frames:
        return []
    return ["", "frames kept (number, run second, size, pixels not black, colours, checksum, pixels that differ from the kept "
            "frame before, colour values (three a pixel) far apart from it, why):"] + [
        "  %6d  %7.1f s  %s  %d of %d  %d  %s  %s  %s  %s" % (
            f["number"], f["second"], f["size"], f["lit"], f["pixels"], f["colours"], f["crc"],
            shown(f.get("changed"), "%7d", "      -"), shown(f.get("far"), "%7d", "      -"), f["why"]) for f in frames]


def left_text(summary, files, play):
    """The files the game tried to open, its writable drives, and whether the user's own files changed."""
    lines = []
    if files is not None:
        lines += ["", "files the game opened (game path: result):"]
        lines += ["  %s: %s" % (play.game_path(f), play.file_result(f)) for f in files] or [
            "  none in a console drive's folder"]
    if summary.get("drives") is not None:
        lines += ["", "the writable drives after the run (deleted then): %s" % (", ".join(
            "%s: %d files, %d bytes" % (d["drive"], d["files"], d["bytes"]) for d in summary["drives"]) or "empty")]
    if summary.get("data") is not None:
        lines.append("the data folder: %d files, %s by the run" % (
            summary["data"]["files"], "not changed" if summary["data"]["unchanged"] else
            "CHANGED (count, bytes or a change time differs)"))
    if summary.get("executable") is not None:
        lines.append("the player's executable: %s by the run" % (
            "not changed" if summary["executable"]["unchanged"] else "CHANGED (its size or change time differs)"))
    return lines


# ---- the report

def report_text(settings, summary, frames, files, play):
    lines = ["port/winplay run: %s" % settings["name"], ""] + settings_text(settings) + pad_text(settings, summary) + [""]
    lines += reached_text(settings, summary) + [""] + stop_text(summary.get("stop", {}))
    lines += names_missing_text(summary.get("stop", {}), settings.get("names_missing"))
    lines += steps_text(settings, summary)
    if summary.get("threads"):
        lines += threads_text(summary["threads"])
    if summary.get("said"):
        lines += ["", "what the port's layers said (run second, line):"]
        lines += ["  %s  %s" % (shown(s["run second"], "%7.1f s", "   output"), s["text"]) for s in summary["said"]]
    lines += frames_text(frames) + left_text(summary, files, play)
    for name, text in (("answer", answer_text), ("watch", watch_text), ("scripts", scripts_text)):
        if summary.get(name):
            lines += text(summary[name])
    return "\n".join(lines) + "\n"


def write_report(run_dir, report, play):
    with open(os.path.join(run_dir, "report.json"), "w") as f:
        json.dump(report, f, indent=1, sort_keys=True)
    text = report_text(report["settings"], report["summary"], report["frames"], report["files"], play)
    with open(os.path.join(run_dir, "report.txt"), "w") as f:
        f.write(text)
    print(text, end="")
    print("run.py: report in %s" % os.path.relpath(os.path.join(run_dir, "report.txt"), ROOT))


def load_report(name, out_root):
    """Read a run's report.json and return what it holds. NAME is a run's name under OUT_ROOT, a run's folder or the file
    itself. A port/play run's report can be read too, for --compare: its frames have the same counts.
    End the command when there is no such file."""
    for path in (name, os.path.join(out_root, name, "report.json"), os.path.join(name, "report.json")):
        if os.path.isfile(path):
            with open(path) as f:
                return json.load(f)
    refuse("no report for %r (a run's name under build/winplay, or a report.json)" % name)


def reached_line(report):
    """One line for what a report says its run reached: one of this folder's, or of port/play's."""
    s = report.get("summary", {})
    r, stop = s.get("reached", {}), s.get("stop", {})
    if "kind" in stop:
        where = stop_line(stop)
    elif stop.get("time limit"):
        where = "stopped: still going at the time limit"
    elif "signal" in stop:
        where = "stopped: signal %s at %s" % (stop["signal"], stop.get("at", {}).get("text", "?"))
    elif "missing" in stop:
        where = "stopped: a missing function, %s" % stop["missing"]
    else:
        where = "stopped: %s" % stop.get("text", "?")
    return "frame %s (last change at %s s); %s" % (
        r.get("frames", "?"), shown(r.get("frames_last_changed"), "%.1f", "?"), where)


def report_again(args, play, library, name, tag):
    """--report-only: a finished run's report written again from the files in its folder. The stop is read again from its
    output and the image's map, the title screen from the frame notes, the presses from the saved gamepad steps,
    the watched values from their table.
    """
    run_dir = os.path.join(args.out, name)
    if not all(os.path.isfile(os.path.join(run_dir, f)) for f in ("report.json", "stdout.txt", "stderr.txt")):
        refuse("no finished run in %s" % os.path.relpath(run_dir, ROOT))
    report = load_report(run_dir, args.out)
    settings, summary = report["settings"], report["summary"]
    if args.image:
        image, map_file = args.image, image_map_path(args.image)
    else:
        image, map_file, _ = image_files(args.port_out, settings.get("tag", tag), settings.get("library", library))
    old_stop = summary.get("stop", {})
    summary["stop"] = find_stop(old_stop.get("status"), output(run_dir, "stdout.txt"), output(run_dir, "stderr.txt"),
                                Places(map_file), settings["seconds"], old_stop.get("why"), ImageCode(image),
                                old_stop.get("host record"))
    if "fault record" in old_stop:
        summary["stop"]["fault record"] = old_stop["fault record"]
    # A live run can use the title time it detected during play. Here we need the saved frame notes
    # to find it again, and the original report for the watch diagnostics.
    progress, then = read_progress(run_dir), settings.get("then") or {}
    if progress:
        pressed = first_script_presses(presses_of_steps(summary.get("gamepad") or []), then, settings.get("script_lines"))
        note_presses(summary, progress, pressed, title_frame(progress, second_down(pressed)) if settings.get("data") else None)
    specs, samples = read_watch_table(os.path.join(run_dir, "watch.tsv"))
    if specs:
        old_watch = summary.get("watch") or {}
        spans = pad_spans(summary.get("gamepad") or [], os.path.join(run_dir, "gamepad-script.txt") if then else None)
        summary["watch"] = watch_summary(specs, samples, spans, old_watch.get("reads before the process was found", 0),
                                         old_watch.get("where"))
        summary["watch"].update((key, old_watch.get(key)) for key in ("missing", "problem"))
    try:
        write_report(run_dir, report, play)
    except KeyError as e:
        refuse("the run in %s is of another version of this script: its report has no %s" % (os.path.relpath(run_dir, ROOT), e))
    return report
