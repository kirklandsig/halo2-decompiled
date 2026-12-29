"""port/winplay/player/setup.py: build the automated player from a run's options.

The player is made of "answers". Each plays through one of the game's tests or waits and takes over from the one before:
the view answer (the first level's look tests, then a walk), the device answer (the control in that level), the volume
answer (the way back into a trigger volume), and the level answer for every later level."""

import os

from winplay.memory import WATCH_ALIASES
from winplay.pad_scripts import THEN_GAP, script_end
from winplay.player.device import DeviceAnswer, device_specs
from winplay.player.goals import PLAN_ASK
from winplay.player.level import LevelAnswer
from winplay.player.planner import WayPlanner
from winplay.player.saves import SAVE_ASK
from winplay.player.look_tests import LOOK_COUNTS
from winplay.player.reverts import REVERT_SPECS
from winplay.player.view import ViewAnswer
from winplay.player.volume import VolumeAnswer, volume_specs, volume_specs_all


class Columns:
    """Where the values an answer reads stand in a sample of the watcher."""

    def __init__(self, watcher):
        self.names = [spec[0] for spec in watcher.specs]

    def of(self, specs):
        """{role: spec} as {role: column}"""
        return dict((role, self.names.index(spec)) for role, spec in specs.items())

    def camera(self):
        point, direction = WATCH_ALIASES["camera"]
        return {"point": self.names.index(point), "direction": self.names.index(direction)}

    def with_camera(self, specs):
        return dict(self.of(specs), **self.camera())


def make_device(columns, watcher):
    device = DeviceAnswer(columns.with_camera(device_specs()))
    device.watcher = watcher
    return device


def make_volume(columns):
    cols = dict(columns.with_camera(volume_specs()), flag=columns.names.index(device_specs()["flag"]))
    return VolumeAnswer(cols, others=dict((k, columns.of(specs)) for k, specs in volume_specs_all().items()))


def make_level(args, columns, watcher, scripts, map_file, run_dir, keep_saves):
    cols = dict(columns.camera(), **{"unit centre": columns.names.index(WATCH_ALIASES["player"][0])})
    level = LevelAnswer(cols, scripts, watcher, cell=args.level_cell, fine=args.level_fine, ways=args.ways)
    if args.plan_ways:
        level.planner = WayPlanner(args.plan_ways, map_file, watcher)
    level.save_at = set(args.save_at)
    level.save_ask, level.plan_ask = os.path.join(run_dir, SAVE_ASK), os.path.join(run_dir, PLAN_ASK)
    level.live_to = level.live_row(os.path.join(run_dir, "level-live.tsv"))
    if args.keep_saves:
        level.keep_saves = keep_saves
    return level


def make_answers(args, watcher, scripts, map_file, steps, run_dir, keep_saves):
    """Build the view answer and the answers that follow it.
    With no STEPS, the start time is zero. Otherwise the start is THEN_GAP times the answer
    pace in seconds after the last step ends."""
    columns = Columns(watcher)
    camera = columns.camera()
    answer = ViewAnswer(script_end(steps) + THEN_GAP * args.answer_pace if steps else 0.0, args.answer_pace,
                        (camera["point"], camera["direction"]), make_device(columns, watcher) if args.answer_device else
                        None, tuple(columns.names.index(n) for n in LOOK_COUNTS))
    if args.answer_revert:
        answer.revert_cols = tuple(columns.names.index(n) for n in REVERT_SPECS)
    if args.answer_volume:
        answer.volume = make_volume(columns)
    if args.answer_level:
        answer.level = make_level(args, columns, watcher, scripts, map_file, run_dir, keep_saves)
    if args.saves_from:
        answer.resume = args.ways[0]["level"]
    return answer
