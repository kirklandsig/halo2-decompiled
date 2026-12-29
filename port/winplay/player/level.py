"""Play the campaign levels after the second with --answer-level.

Start with LevelAnswer.poll. Each time it runs, read_all gathers the latest observations and
checks whether the turn is already over. If the turn continues, do_first chooses the first action
that needs attention.

The level's script threads say what they wait for. Most waits require the player to stand in a
trigger volume. LevelAnswer handles these waits in turn, including what happens inside the volume,
when the game returns to a checkpoint and when another level begins.

Each class in PARTS supplies behavior and state from a neighboring module. Its fresh() method
sets up all its state. Where the class defines begin_again(), fresh() calls it to set up the state
that resets when the game goes back to a checkpoint.

The parts share their fields. self.target is the wait gone for now. self.kept is the way that is walked, and walking.py
lists its fields. self.hop is the note of the walk to the newest wait, and choosing.py lists its fields. self.stand_for is
the script that is given time to go on after its wait has passed (waits.py)."""

import collections
import math

from winplay.geometry import box_parts, flat, off, turned_to, volume_inside, world_to_frame
from winplay.player.common import (
    LEVEL_BACK_SAME, LEVEL_CELL, LEVEL_RETREAT_MOST, LEVEL_SHIELD_FULL, LEVEL_VOLUME_TESTS, REVERT_BACK, VOLUME_SETTLED,
    WAY_STILL, WAY_STILL_PART)
from winplay.player.view import release_sticks
from winplay.player.volume import VolumeAnswer
from winplay.player.vitals import Vitals
from winplay.player.movers import Movers
from winplay.player.steering import Steering
from winplay.player.doors import Doors
from winplay.player.arms import Arms
from winplay.player.pickups import Pickups
from winplay.player.sight import Sight
from winplay.player.aim import Aim
from winplay.player.fight import Fight
from winplay.player.retreat import Retreat
from winplay.player.deck import Deck
from winplay.player.structures import Structures
from winplay.player.waits import Waits
from winplay.player.goals import Goals
from winplay.player.walking import Walking
from winplay.player.stands import Stands
from winplay.player.hunts import Hunts
from winplay.player.switches import Switches
from winplay.player.riding import Riding
from winplay.player.blades import Blades
from winplay.player.searching import LEVEL_FINE_CELL, SEARCH_MIN_GAIN, Searching, required_gain
from winplay.player.plans import Plans
from winplay.player.saves import Saves
from winplay.player.progress import Progress
from winplay.player.choosing import Choosing

PARTS = (Vitals, Movers, Steering, Doors, Arms, Pickups, Sight, Aim, Fight, Deck, Retreat, Structures, Waits, Goals, Walking, Stands, Hunts,
         Switches, Riding, Blades, Searching, Plans, Saves, Progress, Choosing)

VIEW_NEAR = 1.0                 # the camera this near the player's unit (flat): the player's own view
LOOK_VIEW_BACK, LOOK_VIEW_NEAR = 3.0, 0.6   # or this near a place the unit had within so many seconds, for a picture may be old
WAIT_GONE = 3                   # new reads of the scripts in a row without the volume's test: the wait has passed
BACK_SETTLE = 30.0              # so long after a set back a unit found out of the box was moved by it, not carried
FRAME_WAIT = 10.0               # seconds waited for a settled read of the player's start before the first push
# A clock drop to PLAY_FROM or below can mark the start of a level or the end of its opening scene.
# The scripts can show a new level later than the volume count does. Before any wait passes or a walk
# moves the unit at least WALKED per read, such a drop resets the player without recording a death.
# The stick cannot move the unit during a scene.
PLAY_FROM, WALKED = 150, 0.05
# After a set back the unit stands longer after each one in a row to the same checkpoint, with extra time for its shield.
# A hit ends the stand.
BACK_REST, BACK_REST_MOST = 6.0, 45.0
SETTLE = 0.3                    # seconds after a push's end before it is judged, fewer than in pushes.py; two pictures at least
QUICK_SETTLE = 0.1              # after a quick push, as in a fight or a dash, before the look's shorter wait applies
LOOK_WALK_SETTLE = 0.12         # after a walk or a turn judged by the look's own record, which needs no picture

# what one look at the scripts gave. TESTS: the waits, [(script, volume)], None before the first read; FRESH: whether it is a
# new read
Scripts = collections.namedtuple("Scripts", "threads tests fresh")


class LevelAnswer(*PARTS, VolumeAnswer):
    """Driven by ViewAnswer once the volume answer has seen another level. COLS: the camera's columns, and "unit centre", the
    first player's unit's; SCRIPTS: the run's ScriptReader; WATCHER: the run's Watcher, by which all else is read.
    TESTS: the numbers of the script functions that test a trigger volume, not the waits that Scripts.tests holds.
    CELL and FINE: the widths of the cells in the search's two grids, 0 for no such search.
    WAYS: the way files, as a list, one or None."""

    name = "level"
    by_look = False             # whether the newest read gave the player's look by its own record

    def __init__(self, cols, scripts, watcher=None, tests=LEVEL_VOLUME_TESTS, cell=LEVEL_CELL, fine=LEVEL_FINE_CELL,
                 ways=None):
        VolumeAnswer.__init__(self, cols, -1, -1, 0.0, None)
        self.init_args = (cols, scripts, watcher, tests, cell, fine, ways)
        self.scripts, self.watcher, self.tests = scripts, watcher, tuple(tests)
        self.cell, self.fine_cell = cell, fine      # the cells of the search's grids; 0: no such search
        for part in PARTS:
            part.fresh(self)
        self.take_ways(ways)
        self.state = "reading"          # reading (no wait gone for), scene (the player's view not yet given), walk, inside,
                                        # carried
        self.target = None              # the wait gone for now: (script, volume)
        self.scripts_at = None          # the run second of the newest read of the scripts
        self.fresh_before, self.fresh_at = None, None   # the run seconds of the last two new ones
        self.time_high = None           # the highest game time since the last fall judged a reset
        self.level_count, self.count_new = None, None   # the level's trigger volumes; another count as just read
        self.levels, self.backs = [], []    # each change of level and each set back, for the report
        self.play_began = False         # whether a walk has moved the unit in this level
        self.back_at = None             # when the level was last set back
        self.back_times = []            # the game times of the set backs in a row to one checkpoint
        self.back_rest, self.back_rests = None, []      # the stand after one: {"until", "from", "of"}; each one's note
        self.taken = False              # whether the volume answer's learnt turn and walk were taken over
        self.resumed = False            # whether this is a run from a kept save
        self.unit_at = None             # the unit's centre as last read

    # ---- what is read

    def read(self, samples, after=None):
        """Return the latest camera and unit reading with the target box, or None if no reading qualifies.
        Use the player's own yaw when available because the camera can lag by a picture.
        Keep the camera's pitch and save its original direction under "camera" when replacing the yaw."""
        r = self.newest_read(samples, after, ("unit centre",))
        if r is None:
            return None
        r.update(self.box or {})
        look = self.look_now()
        self.by_look = look is not None
        return dict(r, camera=r["direction"], direction=turned_to(r["direction"], look[1])) if self.by_look else r

    def view_given(self, samples, r):
        """Whether the view is the player's own, and no scene's."""
        if flat(r["point"], r["unit centre"]) <= VIEW_NEAR:
            return True
        if not self.by_look:
            return False
        col = self.cols["unit centre"]
        for second, v in reversed(samples):
            if second < r["second"] - LOOK_VIEW_BACK:
                return False
            if v[col] is not None and flat(r["point"], v[col]) <= LOOK_VIEW_NEAR:
                return True
        return False

    def read_scripts(self, second):
        threads, at = self.scripts.newest()
        tests = self.note_waits(threads, second) if at is not None else None
        fresh = at is not None and at != self.scripts_at
        self.scripts_at = at
        if fresh:
            self.fresh_before, self.fresh_at = self.fresh_at, second
        return Scripts(threads, tests, fresh)

    # ---- one look at the level

    def poll(self, view, pad, now, second, samples):
        """One look at the level, reading and noting what each part needs until one takes over."""
        got = self.read_all(view, pad, now, second, samples)
        if got is not None:
            self.do_first(view, pad, now, second, samples, *got)

    def read_all(self, view, pad, now, second, samples):
        """Update the player's observations and return (latest reading, scripts) for do_first().
        Return None when this poll ends here. A save, a reset, a flight, a missing reading,
        a pending push or the end of a script wait can end the poll."""
        self.last_second = second
        if self.first_polled_at is None:
            self.first_polled_at = second
        if (self.trigger_may_be_on or self.left_on) and self.push is None and self.fight is None and \
                not self.dashing(second):
            self.let_go(view, pad, now, "the fight is over")
        if self.save_step(view, pad, now, second):
            return None
        self.take_learnt(view)
        scripts = self.read_scripts(second)
        if scripts.fresh and self.clock_went_back(view, pad, now, second):
            return None
        if scripts.fresh and self.target is not None and self.change is None:
            self.gone = 0 if self.target in scripts.tests else self.gone + 1
        self.read_vitals(second)
        self.read_doors(second)
        self.service_plan_file()
        r = self.read(samples)
        if r is None:
            return None
        self.unit_at = r["unit centre"]
        self.read_carrier(second)
        if self.fly_step(view, pad, now, second, r):
            return None
        self.read_sight(second, r)
        if self.push:
            r = self.after_push(view, pad, now, second, samples, r)
            if r is None:
                return None
        if scripts.tests:
            scripts = scripts._replace(tests=self.standing_boxes(scripts.tests, second, r))
        if self.target is not None and self.wait_over(second, r, scripts.fresh):
            return None
        return r, scripts

    def do_first(self, view, pad, now, second, samples, r, scripts):
        """The first thing there is to do: what the unit needs, a rest, an errand, a stand, or a step toward the volume."""
        seen = self.view_given(samples, r)
        if seen and self.unit_step(view, pad, now, second, r, scripts):
            return
        if self.back_rest is not None and self.resting(second):
            return
        if self.target is not None and self.search is not None and self.kept is None:
            self.reread_ways(second)            # (a search can last minutes)
        if seen and self.errand_step(view, pad, now, second, r):
            return
        if self.target is None:
            if not seen or self.no_frame_yet(second, r) or self.air_step(view, pad, now, second, r):
                return
            standing, own = self.stand_step(view, pad, now, second, r, scripts)
            if standing or not self.choose(view, pad, now, second, r, scripts.threads, scripts.tests, own):
                return
            r = self.read(samples)
        self.go_step(view, pad, now, second, samples, r, seen, scripts.tests)

    def take_learnt(self, view):
        """What the volume answer has learnt of the sticks is taken over, once."""
        if self.taken or view.volume is None:
            return
        v, self.taken = view.volume, True
        self.turn_rate, self.turn_sign, self.turn_deflect, self.walk_rate = v.turn_rate, v.turn_sign, v.turn_deflect, \
            v.walk_rate

    def after_push(self, view, pad, now, second, samples, r):
        """Judge the pending push once it ends and a reading shows its effect.
        After a dash, return that reading so the next step can start in the same poll.
        Return None while waiting and after any other push."""
        p = self.push
        settle = max(QUICK_SETTLE, view.frame_time) if p.get("quick") else max(SETTLE, 2.0 * view.frame_time)
        if self.by_look and p["kind"] in ("walk", "turn"):
            settle = min(settle, LOOK_WALK_SETTLE)
        # Level pushes can settle sooner than the minimum wait in Pushes.judge_push().
        if not self.push_ended(pad, now, second, settle):
            return None
        after = self.push_seen(samples, second, settle, r)
        if after is None:
            return None
        self.push = None
        self.judge(view, p, after, second)
        self.dash_at = second if p.get("dash") else None
        return after if p.get("dash") else None

    def unit_step(self, view, pad, now, second, r, scripts):
        """Handle the player's immediate needs before pursuing a script wait.
        Return True when riding, dodging, fighting, reloading or starting a save takes this turn.
        A save can also start recovery when the player is stuck. Return False to continue the turn."""
        if self.deck_step(view, pad, now, second, r, scripts.tests) or \
                self.playing() and self.dodge_step(view, pad, now, second, r) or self.fight_step(view, pad, now, second, r) or \
                self.load_step(view, pad, now, second, r):
            return True
        self.turn_to_way(scripts.tests, second, r)
        if self.shut_out and self.stand_for is None and self.kept is None:
            wait = self.door_opened(scripts.tests, second, r)
            if wait is not None and wait == self.target and self.state == "walk":
                self.end_search("the door on the way is open", second)
                self.begin_way(self.index, (self.box or {}).get("volume count"), second, r)
        if self.save_asked():
            self.begin_save(view, pad, now, second, None, r)
            return True
        self.note_gain(r, second, scripts.threads)
        self.note_nobody(second, scripts.threads)
        why = self.stuck(r, second)
        if why is not None:
            self.begin_save(view, pad, now, second, None, r, back=why)
        return why is not None

    def errand_step(self, view, pad, now, second, r):
        """Try to clear a marked obstacle before looking for a weapon.
        Skip weapon pickups while inside the volume. Return True if an errand takes this turn."""
        return bool(self.ways and self.ways["cuts"]) and self.cut_step(view, pad, now, second, r) or \
            self.state != "inside" and (self.arm_step(view, pad, now, second, r) or self.fetch_step(view, pad, now, second, r))

    def resting(self, second):
        """Whether the unit still stands after a set back. A hit ends it: then the checkpoint is in somebody's fire."""
        rest, vital = self.back_rest, self.vital
        full = vital is None or vital["max shield"] <= 0.0 or \
            vital["second"] >= rest["from"] and vital["shield"] >= LEVEL_SHIELD_FULL
        if (self.hit_at is None or self.hit_at <= rest["from"]) and (
                second < rest["until"] or not full and second < rest["until"] + LEVEL_RETREAT_MOST):
            return True
        self.back_rests.append([round(rest["from"], 1), round(second, 1), rest["of"]])
        self.back_rest = None
        return False

    def no_frame_yet(self, second, r):
        """Whether to wait on for a settled read of the player's start, by which the way file's places are found.
        After FRAME_WAIT seconds the wait is given up, and a row says what that means for the way file."""
        if not self.ways or self.frame_read is not None or self.frame_over:
            return False
        if self.frame_first is None:
            self.frame_first = second
        if self.note_frame(second, r):
            return False
        if second - self.frame_first < FRAME_WAIT:
            return True
        self.frame_over = True
        self._row(second, "the player's start was not read settled in %g s: %s" % (
            FRAME_WAIT, "the way file's start line alone gives the frame" if self.frame is not None
            else "no frame for the way file's places, its ways are not used"), None)
        return False

    def stand_step(self, view, pad, now, second, r, scripts):
        """The stand after a passed wait: (whether the stand goes on, that script's own waits once it ends or all the
        current waits if it has none)."""
        if self.stand_for is None or scripts.tests is None:
            return False, None
        if self.kept is None:
            self.reread_ways(second)
        own = self.stand_by(scripts.threads, scripts.tests, second, r)
        if own is not None:
            self.end_stand_place("the stand ended", second, r)
            if self.kept is not None and "through" not in self.kept:
                self.end_way("the stand ended", second, r)
            return False, own
        self.walk_onward(second, r)
        if self.kept is not None and "through" in self.kept:
            going = self.follow_through(view, pad, now, second, r)
        else:
            going = self.retreat_step(view, pad, now, second, r) or \
                self.kept is not None and self.follow_way(view, pad, now, second, r)
        if not (going or self.sally_step(view, pad, now, second, r) or self.stand_walk(view, pad, now, second, r) or
                self.hunt_step(view, pad, now, second, r)):
            self.look_round(view, pad, now, second, r)
        return True, None

    # ---- the wait gone for

    def drop_wait(self):
        """No wait is gone for any more."""
        self.target, self.box, self.centre, self.state, self.gone = None, None, None, "reading", 0
        self.change = None

    def close_way(self, why, second):
        """The way that is walked ends with the note WHY."""
        if self.kept is not None:
            self.kept["note"]["ended"], self.kept["note"]["to"] = why, round(second, 1)
            self.kept = None

    def wait_over(self, second, r, fresh):
        """Whether the wait gone for has passed, or its structure change is done or given up. Clears the target then."""
        if self.change is not None:
            return self.change_over(second, r, fresh)
        if self.gone < WAIT_GONE:
            return False
        script, vol = self.target
        count, out = (self.box or {}).get("volume count"), self.target in self.outs
        self.note_passed(second)
        if self.kept is not None and not out and "through" not in self.kept:
            self.close_way("the wait passed", second)
        self.begin_stand_place(vol, count, second)
        self._row(second, "script %d no longer tests volume %d: the wait passed" % (script, vol), r)
        self.end_search("the wait passed")
        on, seconds = self.way_on_from(vol)
        late = on is not None and seconds <= 0.0 and self.kept is None and self.hop.get("through") is None and not out
        self.drop_wait()
        if late:
            self._row(second, "volume %d's wait passed before the unit was seen in its box: the way file's way on to volume "
                              "%d is walked at once" % (vol, on), r)
            if self.go_through(on, count, vol, second, r):
                self.hop["through"], self.hop["through at"] = on, round(second, 1)
        return True

    def note_passed(self, second):
        """The wait gone for has passed: its script is stood for next."""
        self.passed.append(self.target)
        script, vol = self.target
        self.went[vol] = self.time_high or 0
        self.stand_for, self.stand_doing = (script, second), None
        self.hop["passed at"] = round(second, 1)

    def go_step(self, view, pad, now, second, samples, r, seen, tests):
        """One step toward the volume gone for, or in it."""
        if self.state == "walk" and not seen:
            self.state = "scene"
            self._row(second, "the camera %.2f from the unit (flat): a scene, the walk waits" % flat(
                r["point"], r["unit centre"]), r)
            return
        if self.kept is not None and "through" in self.kept:
            # (on the way on already, the wait not yet seen gone)
            if not seen or self.follow_through(view, pad, now, second, r):
                return
            self.finish_stay(r)
            self.state = "scene"
        if self.state == "scene":
            # (at the end of that way: nothing until WAIT_GONE reads have shown the wait gone; one still tested is gone for)
            if self.hop.get("through") is not None and (tests is None or self.target not in tests) or not seen:
                return
            self.begin_walk(second, r)
        if self.state == "inside" and self.change is None and self.target not in self.outs and \
                (self.leave_door(view, pad, now, second, r) or self.door_hunt(view, pad, now, second, r)):
            return
        inside, self.last_local = volume_inside(r["unit centre"], *box_parts(r))
        away = round(flat(r["unit centre"], self.centre), 2)
        if self.hop.get("nearest") is None or away < self.hop["nearest"]:
            self.hop["nearest"] = away
        if inside and self.state != "inside":
            self.came_in(second, r, self.last_local)
            if self.walk_through(second, r):
                return
        elif not inside and self.state == "inside":
            self.came_out(second, r, self.last_local)
        if self.state == "carried":
            self.carry_most = max(self.carry_most, flat(r["unit centre"], self.centre))
        if self.change is None and self.target in self.outs:
            self.feed(samples)
            self.act_out(view, pad, now, second, r, inside, self.last_local)
        elif self.state == "walk":
            self.feed(samples)
            self.act(view, pad, now, second, r)

    def begin_walk(self, second, r):
        """The player's own view is given: the walk to the volume begins."""
        self.state = "walk"
        if self.hop["view at"] is None:
            self.hop["view at"] = self.hop["began"] = round(second, 1)
        if self.began is None:
            self.began, self.began_why = round(second, 1), "the player's own view"
        self.walk_straight(second, r)
        self._row(second, "the player's own view (the camera %.2f from the unit, flat): the walk to volume %d begins, %.2f "
                          "away" % (flat(r["point"], r["unit centre"]), self.index, flat(r["point"], self.centre)), r)
        if self.search is None:
            self.begin_way(self.index, (self.box or {}).get("volume count"), second, r)

    def came_in(self, second, r, local):
        at = round(r["second"], 1)
        self.times_inside += 1
        self.inside_since = r["second"]
        self.inside_at = at if self.inside_at is None else self.inside_at
        self.hop["inside at"] = at if self.hop["inside at"] is None else self.hop["inside at"]
        if self.search is not None and self.search_note.get("inside at") is None:
            self.search_note["inside at"] = at
        self.state = "inside"
        self._row(second, "inside volume %d (the unit's centre at %s of %s in its frame)" % (
            self.index, " ".join("%.2f" % x for x in local), " ".join("%.2f" % e for e in self.extents)), r)

    def came_out(self, second, r, local):
        """Out of the box: moved by a set back, carried by the level, or walked."""
        self.finish_stay(r)
        if self.back_at is not None and second - self.back_at < BACK_SETTLE:
            self.state = "walk"
            self.walk_straight(second, r)
            self.hop["inside at"] = None
            self._row(second, "out of volume %d: the set back moved the unit, the walk begins again" % self.index, r)
            if self.search is None:
                self.begin_way(self.index, (self.box or {}).get("volume count"), second, r)
        elif self.last_push_end is None or r["second"] - self.last_push_end >= VOLUME_SETTLED:
            self.state, self.carried_at = "carried", round(r["second"], 1)
            self.carry_most = flat(r["unit centre"], self.centre)
            self._row(second, "carried out of volume %d with no push of ours: standing" % self.index, r)
        else:
            self.state, self.at = "walk", 0
            self._row(second, "out of volume %d again" % self.index, r)

    def act(self, view, pad, now, second, r):
        """One push toward the volume: back from a fight, by the way file's way, by a planned one, straight, or by search."""
        if self.retreat_step(view, pad, now, second, r) or \
                self.kept is not None and self.search is None and self.follow_way(view, pad, now, second, r) or \
                self.kept is None and (self.use_step(view, pad, now, second, r) or self.board_step(view, pad, now, second, r)):
            return
        before = self.kept
        if self.plan_step(second, r):
            return
        if self.kept is not None and self.kept is not before:
            # (a way that has just come is walked at once: the walks before it that gained nothing would begin a search)
            self.blocked = self.no_gain = 0
            if self.follow_way(view, pad, now, second, r):
                return
        if self.search_wanted():
            self.begin_search(second, r)
        if self.search is None:
            VolumeAnswer.act(self, view, pad, now, second, r)
        elif self.search_to_way(second, r) and self.follow_way(view, pad, now, second, r):
            return
        elif self.search is not None:           # (it may have ended for a way that is over at once)
            self.search_step(view, pad, now, second, r)

    def judge(self, view, p, r, second):
        """What a push did: to the walk's learnt size, and to the way or the search it was a step of."""
        pace, before, after = self.walk_rate, p["before"].get("unit centre"), r.get("unit centre")
        if self.by_look and p["kind"] == "walk" and before and after:
            # (by the unit's own place: the camera's is a picture old)
            VolumeAnswer.judge(self, view, dict(p, before=dict(p["before"], point=before)), dict(r, point=after), second)
        else:
            VolumeAnswer.judge(self, view, p, r, second)
        if p["kind"] != "walk" or before is None or after is None:
            return
        # (a dash's push goes on while it is judged: no size of a walk is learnt from it)
        if p.get("dash") or not self.learn_rate(flat(before, after), p["reads"]):
            self.walk_rate = pace
        if p.get("dodge") is not None and self.vital is not None:
            p["dodge"]["after"] = [self.vital["body"], self.vital["shield"]]
        # ("retreat" is not only set by a retreat: a step aside, a walk to a near weapon and one on a deck set it too)
        if p.get("retreat") is not None:
            self.blocked = 0
        elif p.get("kept") is not None:
            self.judge_way(p["kept"], before, after, p["reads"])
        elif p.get("step") is None:
            if self.centre is not None:
                gain = flat(before, self.centre) - flat(after, self.centre)
                self.no_gain = 0 if gain >= SEARCH_MIN_GAIN else self.no_gain + 1
        elif p["grid"] in (self.search, self.fine):     # (else the search it was a step of has ended)
            self.judge_step(p["step"], p["grid"], before, after, p["reads"])

    def judge_way(self, kept, before, after, reads):
        """A push along a way: whether it came nearer its place, and whether it moved the unit at all."""
        way, at = kept
        if way is not self.kept or at >= len(way["places"]):
            return
        self.blocked = 0
        gain, free = self.gained_on(way["places"][at], before, after, reads)
        if free > WAY_STILL:
            still = flat(before, after) < max(WAY_STILL, WAY_STILL_PART * free)
            way["stuck"] = way.get("stuck", 0) + 1 if still else 0
        if gain >= required_gain(free):
            way["fails"] = 0
            return
        way["fails"] += 1
        way["note"]["failed"] += 1
        self.rows[-1]["what"] += ": failed (%.2f nearer of %.2f)" % (gain, free)

    # ---- the level's clock

    def clock_went_back(self, view, pad, now, second):
        """Check the game clock and volume count for a level change, the start of play or a return to an earlier time.
        Return True when set_back handles the change and the caller must end this poll.
        A clock drop with no active progress to reset can return False.
        The clock and count are read separately, so a changed count needs two readings unless the clock also drops."""
        gt = self.scripts.game_time()
        if gt is None:
            return False
        count, high = self.volume_total(), self.time_high
        back = high is not None and gt < high - REVERT_BACK
        if self.level_count is None:
            self.level_count = count
        elif count is None or count == self.level_count:
            self.count_new = None
        elif self.count_new == count or back:
            was, self.level_count, self.count_new = self.level_count, count, None
            self.set_back(view, pad, now, second, gt, "another level began (%d trigger volumes, %d before)" % (count, was))
            self.new_level(second, gt, was)
            self.time_high = gt
            return True
        else:
            self.count_new = count
        self.play_began = self.play_began or self.rate_best >= WALKED
        if back and not self.play_began and gt <= PLAY_FROM and not self.passed:
            self.set_back(view, pad, now, second, gt, "the level begins, or its opening scene is over")
            if self.levels:
                self.levels[-1]["play began"] = [round(second, 1), high, gt]
            self.time_high = gt
            return True
        if back:
            if self.passed or self.left or self.track or any(
                    one is not None for one in (self.target, self.stand_for, self.kept, self.cut)):
                self.set_back(view, pad, now, second, gt)
                self.time_high = gt
                return True
            self.forget_volumes(gt)
        self.time_high = gt if high is None or back else max(high, gt)
        if self.change is not None and self.structure_now() == self.change["from"]:
            self.change["not yet at"] = gt      # (whatever the scripts waited for then, the change had not been made)
        return False

    def new_level(self, second, gt, was):
        """What the parts kept of the level before is forgotten; WAS: its count of trigger volumes."""
        self.levels.append({"run second": round(second, 1), "game time": [self.time_high, gt],
                            "volumes": [was, self.level_count]})
        self.resumed, self.play_began, self.went, self.endless = False, False, {}, {}
        self.structures_left, self.backs_noted = {}, set()
        self.stuck_tries, self.stuck_to = 0, None
        self.volume_scripts, self.volume_seen, self.vital_recent = {}, {}, []
        self.ways_off, self.back_times, self.back_rest = None, [], None
        self.ways_here(self.level_count)

    def set_back(self, view, pad, now, second, gt, nondeath_reason=None):
        """Reset the player for game time GT. The scripts can repeat earlier waits, so forget
        which waits the player passed or skipped.
        Supply NONDEATH_REASON for a level change, the start of play or a reload after saving.
        Otherwise record a death and schedule a rest at the checkpoint."""
        why = "the level was set back"
        if nondeath_reason is None:
            self.note_death(second, gt)
            self.backs.append({"run second": round(second, 1), "game time": [self.time_high, gt],
                               "passed": len(self.passed), "left alone": len(self.left),
                               "answering": None if self.target is None else list(self.target), "state": self.state})
        self.end_retreat_note(why, second)
        self.let_go(view, pad, now, "set back")
        self._row(second, "the game time went from %s back to %d: %s; the %d waits passed and %d left alone are forgotten and "
                          "read again" % (
                              self.time_high, gt, nondeath_reason or why, len(self.passed), len(self.left)), None)
        if self.push is not None or self.state == "walk":
            view._step(pad, now, release_sticks(), "the level: set back, the sticks let go")
        self.push = None
        self.end_search(why, second)
        self.close_way(why, second)
        self.end_holds(why, second)
        self.end_stand_place(why, second, None)
        if self.stands and self.stands[-1]["to"] is None:
            self.stands[-1]["to"], self.stands[-1]["why"] = round(second, 1), why
        self.end_flight(why, second)
        self.end_deck(why, second)
        self.end_hunt(why, second)
        if self.fight is not None:
            self.end_fight(why, second, None)
        self.forget_moment(gt)
        self.forget_volumes(gt)
        self.forget_rate()
        if nondeath_reason is None:
            same = self.back_times and abs(gt - self.back_times[-1]) <= LEVEL_BACK_SAME
            self.back_times = (self.back_times if same else []) + [gt]
            self.back_rest = {"from": second, "of": len(self.back_times), "until": second + min(
                BACK_REST_MOST, BACK_REST * len(self.back_times))}
            self.back_at = second

    def forget_moment(self, gt):
        """Resets the parts of the player that define begin_again() when the level goes back to game time GT.
        Forgets the waits passed or left alone but keeps the volumes passed and structures left by GT."""
        self.drop_wait()
        for part in PARTS:
            if "begin_again" in vars(part):
                part.begin_again(self)
        self.went = dict((v, at) for v, at in self.went.items() if at <= gt)
        self.structures_left = dict((k, at) for k, at in self.structures_left.items() if at <= gt)
        self.blocked = self.no_gain = 0

    def live_row(self, path):
        """Return a function that appends one report row to PATH for reading during the run.
        Each row gives the run time in seconds, the unit's body and shield, the loaded and spare
        rounds for each weapon, and the row's message. A star marks the weapon in hand."""
        def write(row):
            v, hand = self.vital, self.in_hand()
            body = "-" if v is None or v["body"] is None else "%.2f/%.2f" % (v["body"], v["shield"])
            rounds = ["%s%d+%d" % ("*" if x is hand else "", x["loaded"], x["spare"]) for x in self.held_arms()]
            with open(path, "a") as f:
                f.write("%.1f\t%s\t%s\t%s\n" % (row["run second"], body, " ".join(rounds) or "-", row["what"]))
        return write

    def summary(self):
        """What the report has of the answer: its own part here, the way file's and the unit's below."""
        if self.search is not None:
            self.search_note.update(self.search.summary())
        if self.fine is not None:
            self.fine_note.update(self.fine.summary())
        return {
            "state at the end": self.state, "tests": list(self.tests), "cell": self.cell, "fine cell": self.fine_cell,
            "structure tables": self.tables, "way file": self.way_file_summary() if self.ways else None,
            "structure changes": [dict(c) for c in self.changes],
            "endless": dict((str(k), list(q)) for k, q in self.endless.items()),
            "searches": self.searches, "set back": self.backs, "levels": self.levels,
            "saves": self.saves, "plans": self.plans, "sights": list(self.sights),
            "planner": None if self.planner is None else self.planner.problem or "at work",
            "began at run second": None if self.first_polled_at is None else round(self.first_polled_at, 1),
            "waits": self.waits, "hops": self.hops, "passed": [list(t) for t in self.passed],
            "left alone": sorted(list(t) for t in self.left),
            "distances": [[*k, d] for k, d in sorted(self.distances.items())],
            "walks": self.walks, "turns": self.turns, "steps aside": self.steps_aside, "stalls": self.stalls,
            "seconds inside": self.time_inside(), "row count": len(self.rows), "problem": self.problem,
            "stands": self.stands, "struck down": list(self.cuts),
            "switches": [dict(volume=n["volume"], place=[round(x, 2) for x in n["place"]], presses=n["note"]["presses"],
                              moved=n["note"]["moved"], **{"run second": n["run second"]}) for n in self.switched],
            "other ways": dict((str(k), n) for k, n in sorted(self.other_ways.items())),
            "flights": [dict(n) for n in self.flights], "way first": sorted(list(k) for k in self.way_firsts),
            "on board": [dict(d) for d in self.decks],
            "vehicles": [dict(v, index=k) for k, v in sorted(self.vehicles.items(), key=lambda q: q[1]["run second"])],
            "doors": [dict(d) for _, d in sorted(self.doors.items())], "vitality": self.unit_summary()}

    def way_file_summary(self):
        ways = self.ways
        first = None
        if self.frame_read is not None and self.frame is not None:
            place, way = self.frame_read
            _, facing = self.frame
            first = [round(x, 2) for x in world_to_frame(self.frame, place)] + [round(off(math.degrees(facing), way), 1)]
        return {"file": ways.get("file"), "level": ways.get("level"), "not used": self.ways_off, "frame from": self.frame_from,
                "ways": dict((str(v), len(q)) for v, q in sorted(ways["ways"].items())),
                "holds": sorted(ways["holds"]), "avoid": sorted(ways["avoid"]), "holes": len(ways["holes"]),
                "pushes past holes": self.holes_passed, "afters": sorted(ways["afters"]),
                "too early": [dict(n) for n in self.earlies], "read again": [list(q) for q in self.rereads],
                "onwards": dict((str(v), list(q)) for v, q in sorted(ways["onwards"].items())),
                "stands": sorted(ways["stands"]), "runs": sorted(ways["runs"]), "dashes": sorted(ways["dashes"]),
                "rests": sorted(ways["rests"]), "stood": [dict(n) for n in self.stood_notes], "first read": first,
                "walked": [dict(n) for n in self.kept_notes], "held": [dict(h) for h in self.holds],
                "detours": [dict(d) for d in self.detours]}

    def unit_summary(self):
        """The unit's strength, its fights and its weapons."""
        last = None if self.vital is None else {k: self.vital[k] for k in (
            "second", "body", "shield", "max body", "max shield", "place", "others within", "team within", "units", "nearest")}
        arms = {"reads": self.arms_rows, "last": self.arms, "swaps": self.swaps, "blows": self.blows,
                "weapons gone to": self.takes, "weapons fetched": self.fetches,
                "weapons no player may take": sorted(self.arms_barred.values(), reverse=True),
                "loaded": self.loaded, "grenades": self.grenades,
                "aim by the look rule": self.tracks + [round(self.tracked_for, 1)],
                "told": [[*k, n, rounds, round(took, 2)]
                         for k, (n, rounds, took) in sorted(self.told.items(), key=str)]}
        return {"reads kept": self.vital_rows, "last": last, "hits": self.hits, "deaths": self.deaths,
                "retreats": self.retreats, "retreat": self.retreat_on, "fight": self.fight_on, "fights": self.fights,
                "hunts": self.hunts, "arms": arms, "dodges": self.dodges, "dodged": self.dodged,
                "stands after a set back": self.back_rests}
