"""port/winplay/session.py: one run of the program with one C library, from its files to its report.

Run finds or builds the image, makes the run's folder, starts the program and writes the report. Attempt is one start of the
program under Wine and the loop beside it, which reads the program's lines, memory and frames and plays the gamepad. There is
a fresh attempt only when the title screen cannot have taken the first press (--script-delay auto)."""

import json
import os
import shutil
import signal
import subprocess
import time

from winplay.drives import data_state, drive_counts, drop_side, file_state, make_side, saves_folder
from winplay.paths import HIDDEN, ROOT, refuse, wine_path
from winplay.image import (
    MISSING_FLAG, Stopped, build_image, image_files, image_left_out, image_names_missing, image_ready, link_missing_lines,
    link_refusal, link_summary, load_link, refusal_flag, stop_group, stop_signal)
from winplay.wine import FILE_CHANNEL, ensure_prefix, no_randomisation, run_environment, wine_channels, wine_version
from winplay.pad_scripts import delayed_script, then_plan
from winplay.memory import Watcher
from winplay.room import RoomLog
from winplay.watched import pad_spans, watch_summary, write_watch_table
from winplay.script_threads import ScriptReader
from winplay.faults import ErrorReader, ImageCode, Places
from winplay.fault_record import FaultRecord
from winplay.files_opened import is_wine_line, traced_files
from winplay.follow_pad import FOLLOW_SETTING, FollowPad
from winplay.live_pad import LivePad, pad_events
from winplay.pad_library import PAD_SOURCE, pad_layout, pad_library
from winplay.pad_notes import PRESS_SLACK, first_down, first_press_lost, note_presses, presses, second_down, title_frame
from winplay.player.common import REVERT_BACK
from winplay.player.goals import PLAN_ASK
from winplay.player.saves import SAVE_ASK
from winplay.player.setup import make_answers
from winplay.player.reverts import REVERT_MOST
from winplay.player.view import ANSWER_LINE, ANSWER_ROW_KEYS
from winplay.player.device import DEVICE_ROW_KEYS
from winplay.player.guide import FOLLOW_ROW_KEYS
from winplay.player.volume import VOLUME_ROW_KEYS
from winplay.report import write_report, write_table
from winplay.run_summary import kept_frames, summarise
from winplay.title_times import TITLE_TIMES_NAME, auto_delay, first_press, note_title_time, read_title_times

TITLE_RESTARTS = 2                  # so often a run is started again whose first press the title screen cannot have taken
PLACES_REQUEST = "places-request"   # --script-places: the request file, in the run's folder
PASS_MOST = 0.25                    # seconds to sleep between two passes of the loop, at most
PACE_FRAMES = 4                     # the pace of the frames is taken from so many of the newest frame notes
GAMEPAD_LIBRARY_SETTING = "HALO2_PORT_GAMEPAD_LIBRARY"
SCRATCH = ("root", "live", "work")  # the folders of a run that go at its end: copies of the user's maps are in them
# what a run before may have left in the folder
OLD_FILES = ("stdout.txt", "stderr.txt", "files.tsv", "progress.tsv", "link.out", "gamepad-script.txt", "watch.tsv",
             "answer.tsv", "device.tsv", "follow.tsv", "volume.tsv", "scripts.tsv", "samples.tsv", "script-bodies.txt",
             "scripts-live.tsv", "level.tsv", "level-live.tsv", "room.tsv")


class Attempt:
    """One start of the program, and the loop beside it until it ends."""

    def __init__(self, run):
        args, self.run = run.args, run
        self.keeper = run.play.FrameKeeper(run.frame_file or os.path.join(run.live, "frame.bmp"), run.path("frames"),
                                           args.frames, args.every, args.at, args.png)
        self.watcher = Watcher(run.image, run.map_file, args.watch, args.watch_every) \
            if args.watch or run.live_pad or args.scripts else None
        self.scripts = None
        if args.scripts:
            self.scripts = ScriptReader(run.link, run.map_file, args.scripts, args.script_bodies,
                                        run.path("scripts-live.tsv"),
                                        run.path(PLACES_REQUEST) if args.script_places else None)
            self.scripts.environment(run.env)
        self.reader = ErrorReader(run.path("stderr.txt"))
        self.fault = FaultRecord(run.dir) if args.fault_record else None
        self.room = RoomLog(run.path("room.tsv"))
        self.pad, self.answer = None, None
        self.first_lines = None         # the lines of the run's own script; what the harness adds comes after them
        if run.live_pad or run.follow:
            self.make_pad()
        self.progress = []              # (run second, the number of the newest frame), as it changes
        self.title = None               # (run second, frame, second before the pause) of the title screen's first frame
        self.title_over = False         # no title screen can be found any more
        self.first_press_judged = False
        self.lost_press_at = None       # when the first press began, if the title screen cannot have taken it
        self.lost_why = None
        self.harness_stop = None
        self.proc, self.launched = None, None

    def make_pad(self):
        run, args = self.run, self.run.args
        steps = run.play.read_script(run.run_script)[0] if run.run_script else []
        if run.live_pad:
            self.pad = LivePad(run.layout, pad_events(steps), self.reader.lines)
            self.first_lines = ANSWER_LINE
        else:
            then_lines = []
            if run.then:
                with open(run.then["path"]) as f:
                    then_lines = [line.rstrip("\n") for line in f]
            self.pad = FollowPad(run.run_script, self.reader.lines, pad_events(steps), run.then, then_lines,
                                 limit=args.seconds)
            self.first_lines = self.pad.count
        if args.answer_view:
            self.answer = make_answers(args, self.watcher, self.scripts, run.map_file, steps, run.dir, run.keep_saves)

    @property
    def origin(self):
        """time.time() of the run's second 0: the start-up's line, or the start of the process before it came."""
        return self.reader.started or self.launched

    def pressed(self):
        return presses(self.reader.lines, self.origin)

    def menu_presses(self):
        """The first script's presses, which the title screen and the menus take: not a second script's, nor those the
        harness adds as the run goes."""
        then = self.run.then
        return [p for p in self.pressed() if (not then or p[2] < then["first_line"]) and
                (self.first_lines is None or p[2] <= self.first_lines)]

    def play(self):
        """The program started, and read and played until it ends or is stopped."""
        run = self.run
        self.launched = time.time()
        with open(run.path("stdout.txt"), "wb") as out, open(run.path("stderr.txt"), "wb") as err:
            self.proc = subprocess.Popen([run.wine, run.image], cwd=run.work, env=run.env, stdin=subprocess.DEVNULL,
                                         stdout=out, stderr=err, start_new_session=True, preexec_fn=no_randomisation)
            before = signal.signal(signal.SIGTERM, stop_signal)
            try:
                while self.proc.poll() is None:
                    time.sleep(min(PASS_MOST, run.args.watch_every / 2) if self.pad else PASS_MOST)
                    if self.one_pass():
                        stop_group(self.proc)
                        break
            except (KeyboardInterrupt, Stopped):
                stop_group(self.proc)
                run.drop_scratch()
                raise
            finally:
                signal.signal(signal.SIGTERM, before)
                self.close()
        self.reader.poll()
        self.reader.lines.sort(key=lambda line: line[0])
        self.note_frame(time.time() - self.origin)

    def close(self):
        if self.scripts:
            self.scripts.finish(self.watcher.pid)
        if self.answer and self.answer.level and self.answer.level.planner:
            self.answer.level.planner.close()
        for one in (self.watcher, self.pad):
            if one:
                one.close()

    def one_pass(self):
        """One look at the going program; whether it is to be stopped."""
        self.reader.poll()
        now = time.time()
        second = now - self.origin
        self.read_memory(now, second)
        if self.pad:
            self.play_pad(now, second)
        if self.run.frame_file:
            self.look_at_frames(second)
            if self.first_press_lost(second):
                return True
        # (the program ends itself at its limit: this is for one that is there long after it)
        limit, grace = self.run.args.seconds, self.run.args.grace
        if second > limit + grace:
            self.harness_stop = "still there %g s after its time limit of %g s" % (grace, limit)
        return self.harness_stop is not None

    def read_memory(self, now, second):
        watcher, pid = self.watcher, self.proc.pid
        if watcher:
            watcher.poll(second, pid)
            if self.scripts or self.fault or self.pad:
                watcher.find(pid)
        if self.scripts:
            self.scripts.poll(watcher, now, second)
        if self.fault:
            # (with nothing watched the run's own process, once the start-up has spoken)
            self.fault.poll(watcher.pid if watcher else pid if self.reader.started else None, now)
        if watcher:
            self.room.poll(watcher.pid, second)

    def play_pad(self, now, second):
        if not self.pad.attach(self.watcher.pid if self.watcher else None, now, second):
            return
        self.pad.poll(now)
        if self.answer:
            if len(self.progress) >= 2:
                (began, first), (ended, last) = self.progress[max(0, len(self.progress) - PACE_FRAMES)], self.progress[-1]
                self.answer.frame_time = (ended - began) / max(1, last - first)
            self.answer.poll(self.pad, now, second, self.watcher.samples)

    def note_frame(self, second):
        """The newest frame's number, when it is a new one; whether it is."""
        frame_file = self.run.frame_file
        number = self.run.play.frame_note_number(frame_file + ".txt") if frame_file else None
        if number is None or self.progress and number == self.progress[-1][1]:
            return False
        self.progress.append((second, number))
        return True

    def look_at_frames(self, second):
        if self.note_frame(second) and self.title is None and self.run.args.data and not self.title_over:
            down = second_down(self.pressed()[:2])
            self.title = title_frame(self.progress, down)
            # (no pause beginning after the second press can be the title's)
            self.title_over = down is not None and second > down
        if self.keeper.wanted():
            self.keeper.poll(second)

    def first_press_lost(self, second):
        """Whether the run is to be started again: its first press is over, and the title screen cannot have taken it."""
        run = self.run
        if not run.auto_delay or self.first_press_judged or not self.title or \
                len(run.settings["restarts"]) >= TITLE_RESTARTS:
            return False
        first = self.pressed()[:1]
        if not first or first[0][1] is None or second <= first[0][1] + 2 * PRESS_SLACK:
            return False
        down, up = first[0][:2]
        self.first_press_judged = True
        self.lost_why = first_press_lost(self.progress, down, up, self.title)
        if self.lost_why is not None:
            self.lost_press_at = down
        return self.lost_press_at is not None


class Run:
    """One run with one C library: its folder, its image, its attempts and its report."""

    def __init__(self, args, play, library, name, script, steps):
        self.args, self.play, self.library, self.name = args, play, library, name
        self.script, self.steps = script, steps
        self.dir = os.path.join(args.out, name)
        self.root, self.live, self.work = (self.path(d) for d in SCRATCH)
        self.side = self.path("side") if args.xbe_beside else None
        self.frame_file = os.path.join(self.live, "frame.bmp") if args.frames or args.every or args.at else None
        self.live_pad, self.follow = args.pad == "live", args.pad == "follow"
        if args.image:
            self.image, self.map_file = args.image, os.path.splitext(args.image)[0] + ".map"
            self.ready, self.why = True, "the image named"
        else:
            self.image, self.map_file, _ = image_files(args.port_out, args.tag, library)
            self.ready, self.why = (False, "a new build asked for") if args.rebuild else image_ready(args, args.tag, library)
        self.titles = os.path.join(args.out, TITLE_TIMES_NAME)
        self.auto_delay = args.script_delay == "auto"
        self.delay, self.delay_why = self.script_delay()
        self.then = then_plan(args, script, steps, self.delay) if args.then else None
        # the script the run reads: port/play's own file, or a copy where its lines are moved or added to
        self.run_script = self.path("gamepad-script.txt") if self.then or self.follow or script and (
            self.delay or args.script_hold or self.live_pad or args.difficulty) else script
        self.layout, self.pad_dll, self.pad_note = self.stand_in_pad() if self.live_pad else (None, None, None)
        self.wine = args.wine or "wine"
        self.env = self.environment()
        self.link = None            # port/link.py, for its reader of the script threads
        self.settings = self.first_settings()

    def path(self, name):
        return os.path.join(self.dir, name)

    def script_delay(self):
        """(the seconds each step of the script comes later, why so many)"""
        args = self.args
        if not self.auto_delay:
            return args.script_delay, ""
        if not self.script:
            return 0.0, "auto: no script"
        if not args.data:
            return 0.0, "auto: no data, so no title screen to wait for"
        return auto_delay(first_press(self.steps), read_title_times(self.titles, args.graphics, args.trace),
                          args.title_margin)

    def stand_in_pad(self):
        """The stand-in gamepad library of --pad live: (its record's layout, its file, a note on it)."""
        try:
            with open(PAD_SOURCE) as f:
                layout = pad_layout(f.read())
        except (OSError, ValueError) as e:
            refuse("--pad live: the stand-in's record cannot be read from %s (%s)" % (
                os.path.relpath(PAD_SOURCE, ROOT), getattr(e, "strerror", None) or e))
        return (layout,) + tuple(pad_library(self.args, dry=self.args.dry_run))

    def environment(self):
        env = run_environment(self.args, self.args.prefix, self.root, None if self.live_pad else self.run_script,
                              self.frame_file, self.side)
        if self.live_pad:
            env[GAMEPAD_LIBRARY_SETTING] = wine_path(self.pad_dll)
        if self.follow:
            env[FOLLOW_SETTING] = "1"
        return env

    def first_settings(self):
        """What the report says of the run's options."""
        args, script, then = self.args, self.script, self.then
        return {
            "name": self.name, "tag": args.tag, "library": self.library, "image_note": self.why,
            "seconds": args.seconds, "graphics": args.graphics, "port_opt": args.port_opt,
            "defines": args.define, "data": bool(args.data), "xbe": bool(args.xbe), "xbe_beside": bool(self.side),
            "wine_debug": wine_channels(args), "fault_record": args.fault_record, "new_threads": args.new_threads,
            "trace": args.trace, "frames": args.frames, "every": args.every, "at": args.at,
            "watch": list(args.watch), "watch_every": args.watch_every if args.watch else None,
            "scripts": {"every": args.scripts, "bodies": args.script_bodies} if args.scripts else None,
            "script": os.path.relpath(script, ROOT) if script else None, "steps": len(self.steps),
            "script_delay": self.delay, "script_delay_why": self.delay_why, "script_hold": args.script_hold,
            "restarts": [], "difficulty": args.difficulty or "normal",
            "then": dict(then, path=os.path.relpath(then["path"], ROOT), steps=len(args.then_steps)) if then else None,
            "pad": args.pad, "pad_library": self.pad_note,
            "answer_view": args.answer_view, "look_by": args.look_by if args.answer_view else None,
            "skip_scenes": args.skip_scenes,
            "answer_revert": {"back": REVERT_BACK, "most": REVERT_MOST} if args.answer_revert else None,
            "answer_device": {"object": args.device_object, "group": args.device_group, "flag": args.device_flag,
                              "near": args.device_near} if args.answer_device else None,
            "answer_follow": {"object": args.follow_object, "near": args.follow_near, "press": args.follow_press,
                              "buttons": args.follow_buttons, "every": args.follow_press_every}
            if args.answer_follow else None,
            "answer_volume": {"index": args.answer_volume, "player": args.volume_player, "global": args.volume_global,
                              "wait": args.volume_wait, "next": args.volume_next}
            if args.answer_volume is not None else None,
            "answer_level": {"tests": list(args.level_tests), "cell": args.level_cell, "fine": args.level_fine,
                             "way": ", ".join(os.path.basename(w) for w in args.level_way) or None}
            if args.answer_level else None,
            "retreat": not args.no_retreat, "fight": not args.no_fight, "plan_ways": bool(args.plan_ways),
            "saves_from": args.saves_from, "keep_saves": args.keep_saves, "save_at": args.save_at}

    def remove(self, *names):
        for folder in [self.path(name) for name in names]:
            if os.path.isdir(folder):
                shutil.rmtree(folder)

    def empty_scratch(self):
        self.remove("frames", *SCRATCH)
        for d in SCRATCH:
            os.makedirs(self.path(d))

    def make_folders(self):
        """The run's folder with the old scratch folders, frames, logs and tables cleared away."""
        self.empty_scratch()
        for name in OLD_FILES + (SAVE_ASK, PLAN_ASK):
            if os.path.exists(self.path(name)):
                os.unlink(self.path(name))
        if self.side:
            make_side(self.side, self.args.data, self.args.xbe)
            link = os.path.join(self.side, os.path.basename(self.args.xbe))
            HIDDEN.extend([wine_path(link), wine_path(link).replace("/", "\\"), link])

    def fill_folders(self):
        """The saves the run begins from, and its copy of the script."""
        args = self.args
        if args.saves_from:
            self.settings["saves_files"] = self.play.copy_saves(saves_folder(args.out, args.saves_from), self.root)
        if self.run_script != self.script:
            later = self.then if not self.follow else None      # (a followed copy gets the second script as the run goes)
            delayed_script(self.script, self.delay, self.run_script, args.script_hold, later, args.difficulty)
            if later:
                self.settings["then"]["later_line"] = later["later_line"]

    def write_settings(self):
        with open(self.path("settings.json"), "w") as f:
            json.dump(self.settings, f, indent=1, sort_keys=True)

    def find_image(self):
        """The image built, unless one is there that will do."""
        settings = self.settings
        if not self.ready:
            log = self.path("link.out")
            status = build_image(self.args, self.args.tag, log)
            if status != 0 or not os.path.isfile(self.image):
                refuse(self.no_image_text(status, log))
            settings["image_note"] = "built for this run"
            settings["link_line"] = link_summary(log, self.library)
        settings["image_bytes"] = os.path.getsize(self.image)
        settings["left_out"] = [{"file": f, "why": w} for f, w in image_left_out(self.image)]
        settings["names_missing"] = image_names_missing(self.image, self.library)

    def no_image_text(self, status, log):
        text = "the link made no %s image (exit %s; %s)" % (self.library, status, os.path.relpath(log, ROOT))
        refusal = link_refusal(log)
        flag = refusal_flag(refusal)
        if refusal and not flag:
            text += ": " + refusal
        elif refusal and not (self.args.allow_missing if flag == MISSING_FLAG else self.args.allow_left_out):
            text += ": %s; with %s the harness has it link the image without them, for a scratch run only" % (refusal, flag)
        missing = [m for m in link_missing_lines(log) if m[0] == "image-%s.exe" % self.library]
        if missing:
            text += "; this image lacks %d name%s: %s" % (len(missing), "" if len(missing) == 1 else "s", ", ".join(
                "%s (%s)" % (name, group) for _, name, group in missing[:12]))
        return text

    def find_wine(self):
        """Wine and the harness's prefix of it; and the link's reader when the script threads are read."""
        args = self.args
        if not shutil.which(self.wine):
            refuse("no wine on PATH (the image is built: %s)" % os.path.relpath(self.image, ROOT))
        problem = ensure_prefix(self.wine, args.prefix, os.path.join(args.out, "prefix-make.log"))
        if problem:
            refuse(problem)
        self.settings["wine"] = wine_version(self.wine)
        if args.scripts:
            self.link = load_link(args.link)
            if self.link is None:
                refuse("--scripts reads the script threads with port/link.py's own reader (WindowsSampler), and %s has none"
                       % os.path.relpath(args.link, ROOT))

    def keep_saves(self, volume):
        """The player's profile copied at a save before VOLUME (None: one asked for): (its name, the file count)."""
        kept = "%s-%s" % (self.args.keep_saves, "asked" if volume is None else volume)
        return kept, self.play.copy_saves(self.root, saves_folder(self.args.out, kept))

    def note_title(self, title, first_press_at):
        note_title_time(self.titles, self.name, self.library, self.args.graphics, self.args.trace, title, first_press_at,
                        self.delay)

    def play_through(self):
        """The program played to its end: the attempt that was not started again."""
        while True:
            attempt = Attempt(self)
            attempt.play()
            if attempt.lost_press_at is None:
                return attempt
            # this attempt's own title time joins the table, and the script moves by what the table now gives
            self.note_title(attempt.title, attempt.lost_press_at)
            self.settings["restarts"].append({
                "title second": attempt.title[0], "frame": attempt.title[1], "first press began": attempt.lost_press_at,
                "script delay": self.delay, "why": attempt.lost_why})
            self.delay, self.delay_why = self.script_delay()
            self.settings["script_delay"], self.settings["script_delay_why"] = self.delay, self.delay_why
            self.run_script = self.path("gamepad-script.txt")
            self.env = self.environment()
            self.empty_scratch()
            self.fill_folders()
            self.write_settings()

    def drop_scratch(self):
        self.remove(*SCRATCH)
        if self.side:
            drop_side(self.side)

    def summary(self, a, letters):
        """What the finished attempt reached: its files read once more, its tables written."""
        args = self.args
        with open(self.path("progress.tsv"), "w") as f:
            f.write("seconds\tframe (the newest the device wrote)\n")
            for second, number in a.progress:
                f.write("%.1f\t%d\n" % (second, number))
        title = (a.title or title_frame(a.progress, second_down(a.menu_presses()[:2]))) if args.data else None
        # (a run whose own script presses nothing stays out of the table: the pause found may be any map's)
        if title and self.steps and first_press(self.steps) is not None:
            self.note_title(title, first_down(a.reader.lines, a.origin))
        places = Places(self.map_file)
        record = a.fault.take_report(self.image, places, a.watcher.base if a.watcher else None, (
            args.data, self.dir, os.path.dirname(os.path.abspath(args.xbe)) if args.xbe else None)) if a.fault else None
        steps = self.play.read_script(self.run_script)[0] if self.run_script != self.script else self.steps
        summary = summarise(self.dir, self.settings, places, letters, steps, a.proc.returncode, a.harness_stop,
                            a.reader.lines, a.reader.started, a.launched, a.progress, ImageCode(self.image), record)
        if a.fault:
            summary["stop"]["fault record"] = a.fault.where()
        summary["room"] = a.room.summary()
        note_presses(summary, a.progress, a.menu_presses(), title)
        self.settings["script_lines"] = a.first_lines
        summary["drives"] = drive_counts(self.root)
        if a.pad:
            summary["followed script" if self.follow else "live pad"] = a.pad.where()
            if self.then and self.follow:
                self.settings["then"].update({"later_line": a.pad.later_line, "rounds added": a.pad.rounds})
        if a.answer:
            summary["answer"] = self.answer_tables(a.answer, summary.get("gamepad") or [])
        if a.watcher and args.watch:
            write_watch_table(self.path("watch.tsv"), a.watcher.specs, a.watcher.samples)
            spans = pad_spans(summary.get("gamepad") or [], self.run_script if self.then else None)
            summary["watch"] = watch_summary([spec[0] for spec in a.watcher.specs], a.watcher.samples, spans,
                                             a.watcher.unread, a.watcher.where())
            summary["watch"].update({"missing": a.watcher.missing(), "problem": a.watcher.problem})
        if a.scripts:
            summary["scripts"] = a.scripts.write(self.dir)
        return summary

    def answer_tables(self, answer, gamepad):
        """The answers' part of the summary, a table for each, and their words put beside the gamepad's steps."""
        for step in gamepad:
            if step.get("line") in answer.notes:
                step["note"] = answer.notes[step["line"]]
        for name, one, keys in (("answer", answer, ANSWER_ROW_KEYS), ("device", answer.device, DEVICE_ROW_KEYS),
                                ("follow", answer.follow, FOLLOW_ROW_KEYS), ("volume", answer.volume, VOLUME_ROW_KEYS),
                                ("level", answer.level, VOLUME_ROW_KEYS)):
            if one:
                write_table(self.path(name + ".tsv"), keys, one.rows)
        return answer.summary()

    def opened_files(self, lines, letters, summary):
        """The table of files the game tried to open (--trace-files), by drive. The player's executable is not named in it.
        Remove Wine's lines from stderr.txt unless its file channel was requested separately."""
        args = self.args
        drives = dict((letter, os.path.join(self.root, letter)) for letter in "abcdefghijklmnopqrstuvwxyz")
        if args.data:
            drives["d"] = self.side or args.data
        rows, summary["other paths opened"] = traced_files(lines, drives, args.prefix)
        for r in rows:
            if self.side and r["drive"] == "d" and \
                    r["path"].replace("\\", "/").strip("/").lower() == os.path.basename(args.xbe).lower():
                r["path"] = "(the player's executable)"
        files = [dict(r, path=letters.path_of(r["path"], r["drive"]), opens=str(r["opens"]), failed=str(r["failed"]),
                      writes=str(r["writes"])) for r in rows]
        with open(self.path("files.tsv"), "w") as f:
            f.write("drive\tpath in the drive's folder\topens\tfailed opens\topens for writing\tfirst failure\tkind\n")
            for r in files:
                f.write("\t".join(r[k] for k in ("drive", "path", "opens", "failed", "writes", "first failure", "kind")) +
                        "\n")
        if FILE_CHANNEL not in args.wine_debug.split(","):
            # (the channel's lines name the user's files: the table is kept, and the run's own lines without them)
            kept = [line for line in lines if not is_wine_line(line)]
            summary["output"]["Wine channel lines left out of stderr.txt"] = len(lines) - len(kept)
            with open(self.path("stderr.txt"), "w") as f:
                f.write("\n".join(kept) + ("\n" if kept else ""))
        return files

    def go(self):
        """The whole of it; the report."""
        args = self.args
        self.make_folders()
        self.fill_folders()
        self.find_image()
        self.find_wine()
        self.write_settings()
        letters = self.play.MapLetters(args.letters)
        data = data_state(args.data) if args.data else None
        executable = file_state(args.xbe) if args.xbe else None
        attempt = self.play_through()
        summary = self.summary(attempt, letters)
        if data is not None:
            summary["data"] = {"files": data[0], "unchanged": data == data_state(args.data)}
        if executable is not None:
            summary["executable"] = {"unchanged": executable == file_state(args.xbe)}
        files = self.opened_files([text for _, text in attempt.reader.lines], letters, summary) if args.trace else None
        self.drop_scratch()
        report = {"settings": self.settings, "summary": summary, "frames": kept_frames(self.play, attempt.keeper.kept),
                  "files": files}
        write_report(self.dir, report, self.play)
        return report
