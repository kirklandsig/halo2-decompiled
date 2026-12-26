"""port/winplay/player/setup.py: the answers a run asks for, made from its options.

Each answer takes over from the one before: the view answer (the first level's look tests, then a walk), the device answer
(its control), the follow answer or the volume answer (its guide, or the way back), and the level answer for every later
level."""

import os

from winplay.memory import WATCH_ALIASES, watch_specs
from winplay.pad_scripts import THEN_GAP, script_end
from winplay.player.device import DeviceAnswer, device_specs
from winplay.player.goals import PLAN_ASK
from winplay.player.guide import FollowAnswer, follow_specs
from winplay.player.level import LevelAnswer
from winplay.player.planner import WayPlanner
from winplay.player.saves import SAVE_ASK
from winplay.player.look_counts import LOOK_COUNTS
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


def make_device(args, columns, watcher):
    cols = columns.with_camera(device_specs(args.device_object, args.device_group, args.device_flag))
    device = DeviceAnswer(cols, args.device_object, args.device_group, args.device_near)
    device.watcher = watcher
    return device


def make_volume(args, columns):
    cols = columns.with_camera(volume_specs(args.answer_volume, args.volume_player, args.volume_global))
    flag = device_specs(args.device_object, args.device_group, args.device_flag)["flag"]
    if flag in columns.names:
        cols["flag"] = columns.names.index(flag)
    others = dict((k, columns.of(specs)) for k, specs in volume_specs_all().items()) if args.volume_next else None
    return VolumeAnswer(cols, args.answer_volume, args.volume_global, args.volume_wait, others)


def make_level(args, columns, watcher, scripts, map_file, run_dir, keep_saves):
    cols = dict(columns.camera(), **{"unit centre": columns.names.index(WATCH_ALIASES["player"][0])})
    level = LevelAnswer(cols, scripts, watcher, args.level_tests, args.level_cell, args.level_fine, args.ways)
    level.retreat_on, level.fight_on = not args.no_retreat, not args.no_fight
    level.look_walk, level.stuck_on = not args.camera_walk, not args.no_go_back
    if args.plan_ways:
        level.planner = WayPlanner(args.plan_ways, map_file, watcher)
    level.save_at = set(args.save_at)
    level.save_ask, level.plan_ask = os.path.join(run_dir, SAVE_ASK), os.path.join(run_dir, PLAN_ASK)
    level.live_to = level.live_row(os.path.join(run_dir, "level-live.tsv"))
    if args.keep_saves:
        level.keep_saves = keep_saves
    return level


def make_answers(args, watcher, scripts, map_file, steps, run_dir, keep_saves):
    """The view answer with those after it. It begins THEN_GAP times the answer pace in seconds after STEPS end."""
    columns = Columns(watcher)
    # (an image whose map lacks the counts' globals, as the checks' stand-in does, is answered by the camera alone)
    lacking = set(name for _, name, _, _ in watch_specs(LOOK_COUNTS)[0]) & set(watcher.missing())
    counts = tuple(columns.names.index(n) for n in LOOK_COUNTS) if args.look_by == "counts" and not lacking else None
    camera = columns.camera()
    answer = ViewAnswer(script_end(steps) + THEN_GAP * args.answer_pace if steps else 0.0, args.answer_pace,
                        (camera["point"], camera["direction"]), make_device(args, columns, watcher) if args.answer_device else
                        None, counts)
    answer.skip = args.skip_scenes and counts is not None
    if args.answer_revert:
        answer.revert_cols = tuple(columns.names.index(n) for n in REVERT_SPECS)
    if args.answer_follow:
        answer.follow = FollowAnswer(columns.with_camera(follow_specs(args.follow_object)), args.follow_object,
                                     args.follow_near, args.follow_press, args.follow_buttons, args.follow_press_every)
    if args.answer_volume is not None:
        answer.volume = make_volume(args, columns)
    if args.answer_level:
        answer.level = make_level(args, columns, watcher, scripts, map_file, run_dir, keep_saves)
    if args.saves_from:
        answer.resume = args.ways[0]["level"]
    return answer
