"""port/winplay/dry_run.py: what a run would do, in words (--dry-run)."""

import json
import os

from winplay.follow_pad import FOLLOW_SETTING
from winplay.paths import tidy
from winplay.image import link_command
from winplay.wine import LOADER_SETTING
from winplay.report import then_text


def environment_text(env, beside):
    """The run's own settings; the player's executable and the data folder are not named."""
    hidden = {"HALO2_PORT_DRIVE_D": "(a folder of two links: the data's maps folder and the player's executable)" if beside
              else "(the data folder)", LOADER_SETTING: "(the player's executable)"}
    return ", ".join("%s=%s" % (k, hidden.get(k) or tidy(env[k])) for k in sorted(env)
                     if k.startswith("HALO2_PORT_") or k in ("WINEPREFIX", "WINEDEBUG", "WINEDLLOVERRIDES"))


def level_words(args):
    """How the levels after the first are played."""
    text = ""
    if args.level_way:
        text += "; the ways, holds, stand places and avoided places of the way file %s first" % ", ".join(
            os.path.basename(w) for w in args.level_way)
    if not args.level_cell:
        return text + "; no search for a way round"
    fine = ", a finer one (%g) near a box on another floor" % args.level_fine if args.level_fine else ""
    return text + ("; a search for a way round over cells %g wide%s; a wait on the level's structure index answered from "
                   "its table of structure changes" % (args.level_cell, fine))


def answers_words(args):
    """What the answers do, in their order."""
    text = "the view answer's steps (the look tests by %s)" % (
        "the level's counts" if args.look_by == "counts" else "the camera")
    if args.answer_device:
        text += " and the device answer's (object %d, group %d, flag %d)" % (
            args.device_object, args.device_group, args.device_flag)
    if args.answer_follow:
        press = "" if not args.follow_press else ", the action button" if args.follow_buttons == ["x-button"] else \
            ", the buttons %s in turn" % " ".join(args.follow_buttons)
        text += ", then the follow answer's (object %d, near %g%s)" % (args.follow_object, args.follow_near, press)
    if args.answer_volume is not None:
        text += ", then the volume answer's (trigger volume %d, %s)" % (
            args.answer_volume, "at once" if args.volume_global < 0 else
            "once global %d changes, %g s at most" % (args.volume_global, args.volume_wait))
        if args.volume_next:
            text += "; after a lift, the nearest volume on the new floor"
        if args.answer_level:
            text += "; then, in another level, the level answer's (its waits on a trigger volume, read from its script " \
                "threads%s)" % level_words(args)
    if args.answer_revert:
        text += "; after a revert in the tests' level, the look tests again"
    return text


def gamepad_text(run):
    """Who plays the gamepad, when it is not the run's own script alone."""
    args = run.args
    if run.live_pad:
        return "gamepad: the harness plays it through port/runtime's stand-in library (%s), from %s%s" % (
            run.pad_note, "the script copy" if run.script else "no script",
            "; then the view answer from the camera" if args.answer_view else "")
    added = answers_words(args) if args.answer_view else "the second script a round at a time" if run.then else "nothing"
    return "gamepad: port/runtime's script reader follows the run's copy (%s=1); the harness adds %s to it as the run " \
        "goes" % (FOLLOW_SETTING, added)


def dry_run_text(run):
    """The commands and the settings of a run (session.Run)."""
    args = run.args
    lines = ["build: none (%s)" % run.why if run.ready else
             "build (%s): %s" % (run.why, " ".join(link_command(args, args.tag))),
             "run: %s %s" % (tidy(run.wine), tidy(run.image)),
             "run environment: %s" % environment_text(run.env, run.side),
             "no display: %s" % ("NO" if "DISPLAY" in run.env or "WAYLAND_DISPLAY" in run.env else "yes"),
             "script delay: %g s%s" % (run.delay, " (%s)" % run.delay_why if run.delay_why else ""),
             "script hold: %s" % ("every press %g s or longer" % args.script_hold if args.script_hold else
                                  "the script's own")]
    if args.scripts:
        lines.append("script threads: read every %g s with port/link.py's reader%s" % (
            args.scripts, ", with every script's body" if args.script_bodies else ""))
    if run.then:
        lines.append("second script: %s" % then_text(run.settings["then"], run.delay)[len("; then "):])
    if run.live_pad or run.follow:
        lines.append(gamepad_text(run))
    if args.fault_record:
        lines.append("fault record: on (the host's record of an end by a signal, with none of the process's memory in it, "
                     "read into the report and deleted)")
    lines.append("settings: %s" % json.dumps(run.settings, sort_keys=True))
    return "\n".join(lines)
