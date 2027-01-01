#!/usr/bin/env python3
"""port/play/run.py: plays the native port, by a gamepad script or with the driver, and reports how far it came.

It builds and runs the port with port/link.py, using the player's data and a gamepad script if supplied.
It keeps the frames asked for and writes a report under build/play/NAME/ by default. The report gives frames
and seconds reached, gamepad messages, files opened if traced, and where the run stopped.

Start at main. Plan turns the options into a script, a command and settings.
With --dry-run, main shows the plan. With --report-only, it calls write_report on the previous run.
With --clean, it removes saved data and scratch files. None of these options starts the game.

    python3 port/play/run.py --script campaign --xbe FILE --seconds 600 --every 10 --name first
    python3 port/play/run.py --script tutorial --xbe FILE --drive --name walk   # the driver beside it, playing on
    python3 port/play/run.py --no-data --seconds 20                 # the start-up and the frame loop only
    python3 port/play/run.py --script campaign --dry-run            # the command and settings, no run
    python3 port/play/run.py --script system-link-host --online-loopback 47300,47400 --name host &
    python3 port/play/run.py --script system-link-join --online-loopback 47400,47300 --name join
    python3 port/play/run.py --clean                                # saves, grids, unused caches and finished runs' frames and roots deleted

By default, output goes under build/. The data folder is read only. The run's scratch drives live under
build/play/NAME/root, which is removed after the run. Reports call the player's maps map A, map B and so on.
The shared key is build/play/map-letters.tsv. The parts of run.py are in harness/, by subject.
Python 3, standard library only."""
import importlib.util
import json
import os
import re
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(HERE)
from harness import ROOT, arguments, folders, launch, network, outcome, script_copy  # noqa: E402
from harness.frame_time import frame_time, work_per_frame  # noqa: E402
from harness.launch import DISPLAY_SETTINGS, XBE_SETTING, XBE_SHOWN, hide_executable  # noqa: E402
from harness.launch import link_command, run_environment  # noqa: E402
from harness.map_letters import MapLetters  # noqa: E402
from harness.pad_script import SCRIPTS, find_script, read_script, script_steps  # noqa: E402
from harness.pictures import FrameKeeper, picture_counts  # noqa: E402
from harness.report import report_text  # noqa: E402
# what port/menus, port/longrun and port/winplay use of the harness, through this file
from harness.folders import CACHE_DRIVES, cache_lock, copy_saves, forget_preferences  # noqa: E402, F401
from harness.folders import freeze_preferences, release_lock, take_lock  # noqa: E402, F401
from harness.network import loopback_env, online_loopback  # noqa: E402, F401
from harness.pad_script import BUTTONS  # noqa: E402, F401
from harness.pictures import bmp_pixels, frame_note_number  # noqa: E402, F401
from harness.report import file_result, game_path  # noqa: E402, F401
from harness.script_copy import MENU_SCRIPTS, drive_cut, menu_cut  # noqa: E402, F401

DRIVE = os.path.join(HERE, "drive.py")      # port/longrun/campaign.py overrides both DRIVE and drive_module
DRIVE_SAMPLE = 0.12         # default minimum seconds between a driven run's samples
FOLLOW = "HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW"
# link.py's files that a run's folder gets a copy of
KEPT_FILES = ("run.txt", "progress.tsv", "files.tsv", "run.log", "samples.tsv", "scripts.tsv", "watch.tsv",
              "script-bodies.txt")
# a stream too long for run.log, which link.py writes whole beside it
LONG_STREAMS = ("run-stdout.txt", "run-stderr.txt")
STOPPED = 130               # run.py's answer when it was stopped from outside


def drive_module():
    """drive.py, loaded for its watches and options."""
    spec = importlib.util.spec_from_file_location("play_drive", DRIVE)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class Plan:
    """What a set of options comes to: the run's folders, its copy of the script, the driver's files, and the settings
    that the report tells."""

    def __init__(self, args):
        self.args, self.tag = args, args.tag or "play-" + args.name
        self.run_dir, self.tag_dir = os.path.join(args.out, args.name), os.path.join(args.port_out, self.tag)
        self.root, self.link_run = os.path.join(self.run_dir, "root"), os.path.join(self.tag_dir, "run")
        self.loopback = online_loopback(args.online_loopback) if args.online_loopback is not None else []
        if self.loopback:
            args.link_arg = args.link_arg + ([] if "--online-native" in args.link_arg else ["--online-native"])
            args.env = loopback_env(self.loopback) + args.env               # (a later --env of the same name wins)
        self.opens_on = folders.remembered_difficulty(args)
        self.script, self.copy, self.drive = find_script(args.script), None, None
        self.film_taps_added = False
        self.steps = []
        if self.script:
            with open(self.script) as f:
                text = f.read()
            self.steps, problems = script_steps(text.split("\n"))
            if problems:
                raise SystemExit("run.py: %s: %s" % (os.path.relpath(self.script, ROOT),
                                                     "; ".join("line %d: %s" % p for p in problems)))
            self.change_script(text)

    def file(self, name):
        """The path of a file in the run's folder."""
        return os.path.join(self.run_dir, name)

    def with_film_taps(self, text):
        """Return the script TEXT with taps to skip the opening film (script_copy.with_film), and record whether
        this added any. Without a title step timed in seconds the script stays as it is."""
        changed = script_copy.with_film(text)
        self.film_taps_added = changed != text
        return changed

    def change_script(self, text):
        """The run's own copy of the script, where anything in it is to be changed: the kept one is never written."""
        args, kept = self.args, text
        # Add film taps only to scripts in port/play/scripts. port/menus can append to its own scripts during a run.
        add_film_taps = os.path.dirname(self.script) == os.path.abspath(SCRIPTS) and script_copy.film_files(args.data)
        try:
            if args.difficulty:
                text = script_copy.with_difficulty(text, args.difficulty, self.opens_on)
        except ValueError as e:
            raise SystemExit("run.py: --difficulty: %s" % e)
        if args.drive:
            try:
                text = self.with_driver(text, add_film_taps)
            except ValueError as e:
                raise SystemExit("run.py: --drive: %s" % e)
        elif add_film_taps:
            text = self.with_film_taps(text)
        if text != kept or args.drive or args.difficulty:
            self.copy, self.steps = text, script_steps(text.split("\n"))[0]

    def with_driver(self, text, add_film_taps):
        """Settle the driver's files and options in self.drive and return the script's text up to the driver's part.
        Add the driver's watches and settings to args, and a sample interval if none is given.
        Raise ValueError if the script's hand-over lines do not alternate (script_copy.drive_cut)."""
        args, options, mod = self.args, list(self.args.drive_opt), drive_module()
        players = mod.parse_opts(options)["players"]
        if players > 2:
            args.env = args.env + ["HALO2_PORT_CAMPAIGN_PLAYERS=%d" % players]
        way = script_copy.MENU_SCRIPTS.get(os.path.splitext(os.path.basename(self.script))[0])
        if way and args.menus == "screens" and not any(o.startswith("menus=") for o in options):
            text, _ = menu_cut(text)  # The driver asks to skip the film when it can.
            way += "-kept" if way == "shared" and args.saves_from else ""   # (two players who are there already)
            options.append("menus=" + way + (":" + args.difficulty if args.difficulty else ""))
        elif add_film_taps:
            text = self.with_film_taps(text)
        first, held, replaced = drive_cut(text)
        if args.keep_saves and not any(o.startswith("save_at=") for o in options):
            options.append("save_at=" + mod.SAVE_GOALS)
        self.drive = {"file": DRIVE, "script": self.file("followed.txt"), "log": self.file("drive.log"),
                      "held": self.file("held.txt"), "opts": options, "held_lines": held, "replaced": replaced}
        args.watch = args.watch + [w for w in mod.WATCHES if w not in args.watch]
        args.sample = args.sample or DRIVE_SAMPLE
        if not any(e.startswith(FOLLOW + "=") for e in args.env):
            args.env = args.env + [FOLLOW + "=1"]
        return first

    def command(self):
        """link.py's command."""
        args, script = self.args, self.script
        if self.copy is not None:
            script = self.file("followed.txt" if self.drive else "script.txt")
        return link_command(args, self.tag, script, self.root, bool(args.frames or args.every or args.at), self.drive)

    def settings(self):
        """What the report tells of the options."""
        args = self.args
        told = {"name": args.name, "tag": self.tag, "seconds": args.seconds, "graphics": args.graphics,
                "script": os.path.relpath(self.script, ROOT) if self.script else None,
                "port_opt": args.port_opt, "data": bool(args.data), "defines": args.define,
                "trace": args.trace, "frames": args.frames, "every": args.every, "at": args.at, "env": args.env,
                "link_args": args.link_arg, "online_loopback": self.loopback, "steps": len(self.steps),
                "cache": args.cache, "saves_from": args.saves_from, "xbe": bool(args.xbe),
                "difficulty": args.difficulty or "normal", "difficulty_asked": args.difficulty,
                "difficulty_opens": self.opens_on, "sample": args.sample, "film_taps_added": self.film_taps_added}
        if self.drive:
            told["drive"] = {"opts": self.drive["opts"], "held": len(self.drive["held_lines"]),
                             "replaced": self.drive["replaced"]}
        if args.cache:
            told["cache_preferences"] = "deleted before the run" if args.forget_preferences else \
                "put back as saved, or saved now" if args.freeze_preferences else "kept"
        return told


# ---- a run


def show(plan, env):
    """--dry-run: the command, selected environment variables and the settings."""
    asked = [e.partition("=")[0] for e in plan.args.env]
    hidden = {"HALO2_PORT_DRIVE_D": "(the data folder)", XBE_SETTING: XBE_SHOWN}
    print("command: %s" % " ".join(plan.command()))
    shown = [k for k in sorted(env) if k.startswith("HALO2_PORT_") or k in asked]
    print("run environment: %s" % ", ".join("%s=%s" % (k, hidden.get(k, env[k])) for k in shown))
    display = "kept" if plan.args.keep_display else "taken out (%s)" % ", ".join(DISPLAY_SETTINGS)
    print("display settings: %s" % display)
    print("settings: %s" % json.dumps(plan.settings(), sort_keys=True))


def free_ports(bases):
    """Stops if a UDP socket cannot bind to any one of this copy's ports."""
    if not bases:
        return
    base = bases[0]
    busy = network.ports_in_use(base)
    if busy:
        raise SystemExit("run.py: --online-loopback %d: cannot use UDP port%s %s. Choose another base and update the "
                         "other copies. This run needs ports %d to %d free." % (
                             base, "s" if len(busy) > 1 else "", ", ".join(map(str, busy)),
                             base + network.GAME_PORTS[0], base + network.GAME_PORTS[-1]))


def ready_cache(args):
    """The kept cache drives made ready, once their lock is this run's: what "--forget-preferences" or
    "--freeze-preferences" did with the game's preferences, in words."""
    folder = folders.cache_folder(args)
    for letter in CACHE_DRIVES:
        os.makedirs(os.path.join(folder, letter), exist_ok=True)
    if args.forget_preferences:
        gone = forget_preferences(folder)
        if not gone:
            return "not there to delete"
        return "deleted before the run (%d file%s)" % (gone, "" if gone == 1 else "s")
    if args.freeze_preferences:
        what, size = freeze_preferences(folder)
        return {"put back": "put back as an earlier run saved it (%d bytes)" % size,
                "saved": "saved for later runs to begin from (%d bytes)" % size, "none": "not there to save"}[what]
    return "kept"


def ready_folder(plan, settings):
    """The run's folder made ready: the last run's frames gone, and this one's scratch root, copies and settings
    there."""
    args = plan.args
    for part in ("frames", "root"):
        folders.remove(plan.file(part))
    os.makedirs(plan.root)
    if args.keep_saves:
        for letter in folders.SAVES_DRIVES:             # (link.py deletes the drives' folders that a run made itself)
            os.makedirs(os.path.join(plan.root, letter))
    if args.saves_from:
        copy_saves(folders.saves_folder(args, args.saves_from), plan.root)
    files = {"settings.json": json.dumps(settings, indent=1, sort_keys=True)}
    if plan.drive:
        files.update({"followed.txt": plan.copy, "held.txt": "".join(l + "\n" for l in plan.drive["held_lines"]),
                      "drive.log": ""})
    elif plan.copy is not None:
        files["script.txt"] = plan.copy
    for name, text in files.items():
        with open(plan.file(name), "w") as f:
            f.write(text)


def play(plan, env):
    """Run link.py, remove the scratch root and return (exit status, kept frames, launch time).
    The status is None if the harness catches an interrupt or termination request."""
    args, launched = plan.args, time.time()
    keeper = FrameKeeper(os.path.join(plan.link_run, "frame.bmp"), plan.file("frames"), args.frames, args.every,
                         args.at, args.png)
    with open(plan.file("link.out"), "w") as log:
        status, elapsed = launch.watch(plan.command(), env, log, args.seconds, plan.link_run, keeper)
    if args.keep_saves:
        print("run.py: %d saved game files kept as %s" % (
            copy_saves(plan.root, folders.saves_folder(args, args.keep_saves)), args.keep_saves))
    folders.remove(plan.root)
    if status is None:
        for name in ("frame.bmp", "frame.bmp.txt"):
            folders.remove(os.path.join(plan.link_run, name))
        print("run.py: stopped from outside after %.0f s of the run; the run is stopped and its scratch root deleted "
              "(no report: link.py writes its files only at the end of a run)" % elapsed)
    return status, keeper.kept, launched


def keep_files(plan, launched):
    """Copy only files from this run and remove stale copies. Hide the player's executable in the logs,
    including link.out and the long streams. Leave the long streams in link.py's folder."""
    here = [name for name in KEPT_FILES + LONG_STREAMS if os.path.exists(os.path.join(plan.tag_dir, name)) and
            os.path.getmtime(os.path.join(plan.tag_dir, name)) >= launched]
    for name in here:
        hide_executable(os.path.join(plan.tag_dir, name), plan.args.xbe)
    hide_executable(plan.file("link.out"), plan.args.xbe)
    for name in KEPT_FILES:
        if name in here:
            shutil.copyfile(os.path.join(plan.tag_dir, name), plan.file(name))
        else:
            folders.remove(plan.file(name))


def no_run(plan, status):
    """If there is no fresh run.txt, report the status and up to twelve lines from the end of link.out."""
    with open(plan.file("link.out"), errors="replace") as f:
        last = f.read().rstrip().split("\n")[-12:]
    text = "port/play run: %s\n\nlink.py ended with status %s and made no run; its last lines:\n%s\n" % (
        plan.args.name, status, "\n".join("    " + l for l in last))
    with open(plan.file("report.txt"), "w") as f:
        f.write(text)
    folders.remove(plan.file("report.json"))
    print(text, end="")


# ---- the report


def frames_kept(plan, kept):
    """Write frames.tsv, the list of kept frames that frames_of_last_run reads for --report-only.
    Return the counts of each frame whose picture can be read."""
    with open(plan.file("frames.tsv"), "w") as f:
        f.write("frame\tsecond\twhy\n")
        f.writelines("%d\t%.2f\t%s\n" % (number, second, why) for number, second, _, why in kept)
    return [frame for frame in (counted(*k) for k in kept) if frame]


def frames_of_last_run(plan):
    """Return counts for the readable frame pictures still on disk for --report-only.
    Get each frame's time and the reason it was kept from frames.tsv when available."""
    known, folder = {r["frame"]: r for r in outcome.read_tsv(plan.file("frames.tsv"))}, plan.file("frames")
    out = []
    for name in sorted(os.listdir(folder)) if os.path.isdir(folder) else ():
        m = re.match(r"frame-(\d+)\.bmp$", name)
        if m:
            row = known.get(str(int(m.group(1))), {})
            out.append(counted(int(m.group(1)), float(row.get("second", 0) or 0), os.path.join(folder, name),
                               row.get("why", "kept before")))
    return [frame for frame in out if frame]


def counted(number, second, path, why):
    """A kept frame's counts, or None where the picture cannot be read."""
    try:
        return dict(picture_counts(path), number=number, second=second, file=os.path.relpath(path, ROOT), why=why)
    except (OSError, ValueError):
        return None


def last_settings(plan):
    """Use the script this run played. A reused folder can hold copies from older runs."""
    try:
        with open(plan.file("settings.json")) as f:
            settings = json.load(f)
    except OSError:
        return plan.settings(), plan.steps
    if not settings.get("script"):
        return settings, []
    script = os.path.join(ROOT, settings["script"])
    if settings.get("drive"):
        script = plan.file("followed.txt")
    elif settings.get("difficulty_asked") or settings.get("film_taps_added"):
        script = plan.file("script.txt")
    return settings, read_script(script)[0] if os.path.isfile(script) else []


def write_report(plan, settings, steps, frames, launched=0.0):
    """Write report.json and report.txt and print the text. Return 1 for a port bind failure, otherwise 0."""
    args = plan.args
    folder = plan.run_dir
    summary = outcome.summarize(folder, MapLetters(os.path.join(args.out, "map-letters.tsv")), steps)
    failed = outcome.bind_failure([plan.run_dir, plan.tag_dir] if launched else [folder], launched)

    # By default, start profiling ten seconds after the last timed gamepad entry, or at ten seconds if none.
    since = args.profile_from if args.profile_from is not None else 10.0 + max(
        (p["run second"] for p in summary["gamepad"] if p.get("run second") is not None), default=0.0)
    notes = [(f["second"], os.path.join(ROOT, f["file"]) + ".txt") for f in frames]
    samples, progress = (outcome.read_tsv(os.path.join(folder, name)) for name in ("samples.tsv", "progress.tsv"))
    more = {"failed": failed, "time per frame": frame_time(samples, progress, since, args.profile_to),
            "work per frame": work_per_frame([n for n in notes if os.path.exists(n[1])], since, args.profile_to)}
    summary.update({name: value for name, value in more.items() if value})
    if settings.get("drive"):
        log = plan.file("drive.log")
        summary.update(driver=outcome.driver_lines(log), difficulty_played=outcome.played_difficulty(log))
    text = report_text(settings, summary, frames)
    with open(plan.file("report.json"), "w") as f:
        json.dump({"settings": settings, "summary": summary, "frames": frames}, f, indent=1, sort_keys=True)
    with open(plan.file("report.txt"), "w") as f:
        f.write(text)
    print(text, end="")
    print("run.py: report in %s" % os.path.relpath(plan.file("report.txt"), ROOT))
    if failed:
        print("run.py: the run failed: the game's port could not be bound (port/online's line on standard error)")
    return 1 if failed else 0


def main(argv=None):
    args = arguments.parser(__doc__.split("\n\n")[0]).parse_args(argv)
    if args.clean:
        print("run.py: %d frame folders, scratch roots and frame files deleted" % folders.clean(args.out))
        return 0
    arguments.check(args)
    plan = Plan(args)
    if args.dry_run:
        show(plan, run_environment(args))
        return 0
    if args.report_only:
        if not os.path.isfile(plan.file("run.txt")):
            raise SystemExit("run.py: no run.txt for %s. Check --name or run the script again." % args.name)
        settings, steps = last_settings(plan)
        return write_report(plan, settings, steps, frames_of_last_run(plan))
    free_ports(plan.loopback)
    with folders.Held(args.out, args.name, plan.tag, folders.cache_folder(args)):
        settings = plan.settings()
        if args.cache:
            settings["cache_preferences"] = ready_cache(args)
        ready_folder(plan, settings)
        status, kept, launched = play(plan, run_environment(args))
        if status is None:
            return STOPPED
        keep_files(plan, launched)
        if not os.path.exists(plan.file("run.txt")):
            no_run(plan, status)
            return 1
        return write_report(plan, settings, plan.steps, frames_kept(plan, kept), launched)


if __name__ == "__main__":
    sys.exit(main())
