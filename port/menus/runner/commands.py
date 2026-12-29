"""The command that plays a path's script: port/play/run.py's for the Linux program, port/winplay/run.py's for the
Windows one."""
import os
import sys

from runner import PLAYERS_GAME, PLAY_OUT
from runner.pictures_drawn import draw_frames_env
from runner.saves_folders import saves_env, saves_folder
from runner.scripts import DEFAULTS, GAME_START, PREFERENCES
from runner.windows_program import WINDOWS_TAG, winplay_command
from winplay.paths import wine_path

# the runtime goes on reading the script while the run goes: the runner adds the steps it makes itself to its end
FOLLOW_ENV = "HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1"
# --times: beside a path's table, what was read at each of its frames (press_times.py), and the graphics device's own
# times
FRAMES_KEPT, PARTS_KEPT = ".frames.tsv", ".parts.tsv"
PARTS_ENV = "HALO2_PORT_GRAPHICS_TIMES"
# what port/play does with a kept cache's preferences, by the runner's --preferences
PREFERENCES_OPTIONS = {"reset": "--forget-preferences", "frozen": "--freeze-preferences", "kept": None}


def last_of(own, option, otherwise):
    """The value a script's settings OWN give an option (the last one counts), or OTHERWISE."""
    return own.get(option, [otherwise])[-1]


def preferences_mode(args, own):
    """What a path that keeps a cache does with the preferences in it, or None for one without a cache."""
    return last_of(own, "--preferences", args.preferences or PREFERENCES[0]) if "--cache" in own else None


def run_command(args, play, path, name, own, follow):
    """(the command, the settings its table tells of) for the script at PATH, whose settings line gives OWN: a list of
    values for each option. PLAY is port/play's run.py as a loaded module; ARGS.play is the path of the program to start.
    FOLLOW: the runner makes the steps itself."""
    common = {"seconds": float(last_of(own, "--seconds", args.seconds or DEFAULTS["seconds"])),
              "tag": last_of(own, "--tag", args.tag or DEFAULTS["tag"]),
              "every": args.every or DEFAULTS["every"]}
    cmd, settings = (windows_command if args.windows else linux_command)(args, play, path, name, own, follow, common)
    if GAME_START in own:       # (whether the run gets the player's own executable, never its name)
        settings["game start"] = {"executable": bool(os.environ.get("HALO2_PORT_XBE"))}
    return cmd, settings


def linux_command(args, play, path, name, own, follow, common):
    """port/play/run.py's command, and the table's settings. Takes the same arguments as windows_command, since run_command
    calls either; PLAY is not needed here."""
    cmd = [sys.executable, args.play, "--script", path, "--name", "menus-" + name, "--tag", common["tag"],
           "--seconds", "%g" % common["seconds"], "--no-trace", "--every", str(common["every"])]
    if args.look:
        cmd.append("--png")
    for option in ("--online-loopback", "--cache"):
        if option in own:
            cmd += [option, own[option][-1]]
    if PREFERENCES_OPTIONS.get(preferences_mode(args, own)):
        cmd.append(PREFERENCES_OPTIONS[preferences_mode(args, own)])
    cmd += ["--link-arg=" + word for word in PLAYERS_GAME]
    saves = saves_folder(own, out=args.menus_out)
    env = own.get("--env", []) + (saves_env(saves) if saves else [])
    env += [FOLLOW_ENV] if follow else []
    env += [draw_frames_env(args.draw_frames)] if args.draw_frames else []
    env += (["%s=%s" % (PARTS_ENV, os.path.abspath(os.path.join(args.menus_out, name + PARTS_KEPT)))] if args.times
            else [])
    cmd += ["--env=%s" % value for value in env]
    if args.data:
        cmd += ["--data", args.data]
    cmd += args.play_arg
    if args.out:
        cmd += ["--out", args.out]
    return cmd, dict(common, saves=saves, own=dict(own))


def windows_command(args, play, path, name, own, follow, common):
    """port/winplay/run.py's command for the same path, and the table's settings. The tag is WINDOWS_TAG, since one image
    serves every run: a script's own --tag and the option --tag do not count here. Only --tags does, which run.py puts into
    OWN. FOLLOW is not needed here: --windows plays only with --ready, so the runner always makes the steps itself."""
    bases = play.online_loopback(own["--online-loopback"][-1]) if "--online-loopback" in own else []
    saves = saves_folder(own, "-windows", args.menus_out)
    tag = common["tag"] if args.tags else WINDOWS_TAG
    settings = {"seconds": common["seconds"], "every": common["every"], "windows": True, "saves": saves, "tag": tag,
                "own": dict(own)}
    env = list(own.get("--env", [])) + (saves_env(saves, wine_path) if saves else []) + [FOLLOW_ENV]
    if args.draw_frames:
        env.append(draw_frames_env(args.draw_frames))
    if args.times:
        env.append("%s=%s" % (PARTS_ENV, wine_path(os.path.join(args.menus_out, name + PARTS_KEPT))))
    if "--cache" in own:
        settings["cache folder"] = os.path.join(args.out or PLAY_OUT, "cache", own["--cache"][-1])
        settings["preferences"] = preferences_mode(args, own)
    cmd = winplay_command(play, path, name, dict(settings, bases=bases), env, settings.get("cache folder"), args.data,
                          args.look, args.winplay_out, args.port_out, args.winplay)
    return cmd, settings
