"""Read the level's script waits and decide when to pursue the next one.

Start with note_waits(). A thread with "sleep until" on its stack is waiting.
Its innermost expression may show only part of the condition.
Each volume wait is a (script, volume) pair. standing_boxes() checks which boxes the unit can pursue
and tracks a box that moves with an object.

When a wait passes, the player gives that script time to continue.
During this "stand", the script's next volume wait takes priority unless a hold or the way file's goals apply.
stand_by() decides when the stand ends."""

import math

from winplay.geometry import box_center, flat
from winplay.carriers import carried_box
from winplay.script_threads import script_expression
from winplay.player.common import (
    LEVEL_SLEEP_UNTIL, VOLUME_COUNT_SPEC, VOLUME_NONE, VOLUME_PLAYER, WAY_ELSE)
from winplay.player.scripts_read import condition_never_true, expr_calls, is_structure_wait, volume_tests, volumes_out
from winplay.player.volume import VOLUME_BOX_ROLES, volume_specs

CARRIED_STILL, CARRIED_FOR = 1.0, 2.0   # maximum drift of the box center and seconds required to count it as still
CARRIED_OFF = 2.5                       # distance from the first center read while following the box that ends the walk
CARRIED_EVERY, CARRIED_ROWS = 0.2, 40   # seconds between samples and report row limit per box
WAITS_KEPT, WAIT_TEXT = 60, 600         # the waits the report keeps, the letters of each one's expression
LEVEL_STAND_MOST = 600.0                # seconds allowed for one script step
STAND_RESET_WINDOW = 1800.0             # seconds from the start of a stand during which progress resets the timer
LEVEL_STAND_GLOBAL = 45.0               # shorter wait for sleep-until alone if another volume awaits and no ways apply
STAND_DOINGS = 8                        # the things a script did in a stand that the report keeps
SLEEP_FINISHED = -1                     # a thread's sleep once it has run to its end


class Waits:
    """The waits as read, and the current stand for a script.
    This is a part of LevelAnswer (level.py). Fields and methods not set here, such as self.target, self.current_way and
    self.way_near(), come from that class and its other parts. THREADS are LevelThread tuples (script_threads.py)."""

    box = None                      # the box of the volume gone for

    def fresh(self):
        self.waits, self.wait_keys = [], set()  # each distinct wait as first read, for the report
        self.endless = {}                       # each script's first volume list for an always false condition
                                                # a timeout can still end the wait
        self.carried = {}                       # where each box on an object was read and whether it is still
        self.volume_scripts = {}                # a script: the game time it was first seen at a volume's wait
        self.volume_seen = {}                   # and last
        self.stands = []                        # each stand's note
        Waits.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.outs = set()                       # the waits that ask the player to be out of the volume
        self.waiting_now = {}                   # a script's state: waits on the "structure" index, "finished", or "other"
        self.stand_for = None                   # (the script stood for, when its step timer began)
        self.stand_doing = None                 # what that script did at the newest read
        self.living_first = False               # whether a living count or vitality took priority over a far wait
        self.go_on = set()                      # the scripts a stand ended for because the structure has to change

    def read_box(self, index):
        """A volume's fields as they are now: {role: value}."""
        roles = ("volume count", "volume object", *VOLUME_BOX_ROLES)
        specs = volume_specs(index, VOLUME_PLAYER, -1)
        got = {role: self.watch_value(specs[role]) for role in roles}
        if got["volume object"] not in (None, VOLUME_NONE):
            got = carried_box(self.watcher, index, got) or got
        return got

    def standing_boxes(self, tests, second, r):
        """Return the waits in TESTS whose boxes are stationary or already being followed.
        Update the current target as it moves. End the walk if its center moves CARRIED_OFF from the first position
        recorded while following it."""
        got = []
        for script, vol in tests:
            box = self.read_box(vol)
            if box.get("carried by") is None:
                got.append((script, vol))
                continue
            middle = box_center(box)
            note = self.note_carried(vol, box, middle, second, r)
            if self.target is not None and self.index == vol:
                note.setdefault("gone for", middle)
                if math.dist(note["gone for"], middle) < CARRIED_OFF:
                    self.box, self.center = box, middle
                    got.append((script, vol))
                    continue
                self._row(second, "volume %d's box moved off with object %d: the walk to it ends" % (
                    vol, box["carried by"]), None)
                self.end_way("its box moved off", second, r)
                self.end_search("its box moved off", second)
                self.drop_wait()
            note.pop("gone for", None)
            if note["still"]:
                got.append((script, vol))
        return got

    def note_carried(self, vol, box, middle, second, r):
        """Record where the carried box of volume VOL is now and return the box's note.
        Its "still" flag tells whether the box has kept still for CARRIED_FOR seconds."""
        note = self.carried.setdefault(vol, {"seen": [], "still": None, "rows": 0})
        seen = note["seen"]
        if not seen or second - seen[-1][0] >= CARRIED_EVERY:
            seen.append((second, middle))
        while len(seen) > 2 and second - seen[1][0] >= CARRIED_FOR:
            seen.pop(0)
        still = second - seen[0][0] >= CARRIED_FOR and all(math.dist(middle, at) < CARRIED_STILL for _, at in seen)
        if still != note["still"] and note["rows"] < CARRIED_ROWS:
            note["rows"] += 1
            u = r.get("unit center") if r else None
            self._row(second, "volume %d's box (%s) is carried by object %d, its middle at %.1f %.1f %.1f%s: %s" % (
                vol, " by ".join("%.1f" % e for e in box["volume extents"]), box["carried by"], middle[0], middle[1],
                middle[2], "" if u is None else ", %.1f away and %+.1f in height" % (flat(u, middle), middle[2] - u[2]),
                "it stands" if still else "it moves, and is not gone for while it does"), None)
        note["still"] = still
        return note

    def note_waits(self, threads, second):
        """Return the latest volume waits in thread order. Record the first WAITS_KEPT distinct waits in the report.
        Skip a volume wait whose condition is always false. Also skip later waits for that script
        with the same stored volume list, even when the whole condition is visible."""
        got, self.waiting_now = [], {}
        for _, script, function, expr, sleep, chain in threads:
            waits = LEVEL_SLEEP_UNTIL in chain
            self.waiting_now[script] = "structure" if is_structure_wait(chain, expr) else \
                "finished" if sleep == SLEEP_FINISHED else "other"
            volumes = volume_tests(expr, self.tests) if waits and expr else []
            if volumes and condition_never_true(expr):
                self.endless.setdefault(script, volumes)
                continue
            if not waits or script in self.endless and self.endless[script] == volumes:
                continue            # An inner expression can hide the condition that is always false.
            out = set(volumes_out(expr, self.tests)) if volumes else ()
            for vol in volumes:
                wait = (script, vol)
                if wait not in got:
                    got.append(wait)
                if vol in out:
                    self.outs.add(wait)
                else:
                    self.outs.discard(wait)
                self.volume_seen[script] = self.scripts.game_time() or 0
                self.volume_scripts.setdefault(script, self.volume_seen[script])
            if function is not None and sleep != SLEEP_FINISHED:
                self.note_wait(script, function, expr, volumes, second)
        return got

    def note_wait(self, script, function, expr, volumes, second):
        text = script_expression(self.scripts.sampler.code, expr) if expr is not None and \
            hasattr(self.scripts, "sampler") else repr(expr)
        key = (script, function, text)
        if key not in self.wait_keys and len(self.waits) < WAITS_KEPT:
            self.wait_keys.add(key)
            self.waits.append({"run second": round(second, 1), "script": script, "function": function, "volumes": volumes,
                               "expression": text[:WAIT_TEXT]})

    def squad_first(self, threads, choices, second, r):
        """Try to wait for a living count or average vitality before pursuing distant volume waits.
        Return True if the stand starts. Give it priority only once per reset.
        Skip it when goals apply or a choice is nearby, has a nearby way, requires a structure change or lacks a box."""
        if self.living_first or not choices or any(
                c.no_way == 0 or c.row is not None or c.no_box or c.far <= WAY_ELSE for c in choices):
            return False
        self.stand_for_living(threads, second, r)
        self.living_first = self.stand_for is not None
        return self.living_first

    def last_passed(self):
        """The volume of the wait passed last, None before the first."""
        _, vol = self.passed[-1] if self.passed else (None, None)
        return vol

    # ---- the stand after a passed wait

    def open_stand(self):
        """Return the latest stand if it has no end time, otherwise None."""
        return self.stands[-1] if self.stands and self.stands[-1]["to"] is None else None

    def stand_by(self, threads, tests, second, r):
        """Decides whether to keep standing for the current script or pursue another wait.
        Returns None while the stand continues. When it ends, returns the script's own waits if available,
        otherwise all current waits, which may be an empty list."""
        script, _ = self.stand_for
        mine = [t for t in threads if t.script == script]
        # The latest open stand sets the timer window. Only its own script can close it here.
        stand = self.open_stand()
        self.note_step(mine, second, stand)
        if stand is not None and stand["script"] != script:
            stand = None
        own = [(number, vol) for number, vol in tests or [] if number == script and self.waiting((number, vol))]
        finished = False
        if own:
            why = "script %d waits for volume %s" % (script, ", ".join(str(v) for _, v in own))
        elif mine and all(t.sleep == SLEEP_FINISHED for t in mine):
            finished = True
            why = "script %d's thread has finished" % script
        else:
            why = self.stand_over(script, mine, tests, second, r) or self.goal_calls(threads, tests, second, r)
        if why is None:
            self.note_stand(stand, script, mine, second, r)
            return None
        self.end_hunt("the stand ended", second)
        self.stand_for = None
        if stand is not None:
            stand["to"], stand["why"] = round(second, 1), why
            self._row(second, "the stand ends: %s" % why, r)
        elif finished:
            self._row(second, "no stand: %s" % why, r)
        return own or tests or []

    def note_step(self, mine, second, stand):
        """Restart the step timer when the script changes function or expression, while resets are still allowed."""
        doing = [(t.function, repr(t.expression)) for t in mine]
        if doing == self.stand_doing:
            return
        begun = stand["from"] if stand is not None else second
        if self.stand_doing is not None and second - begun < STAND_RESET_WINDOW:
            script, _ = self.stand_for
            self.stand_for = (script, second)
        self.stand_doing = doing

    def stand_over(self, script, mine, tests, second, r):
        """Return a reason to end the stand for SCRIPT, or None if none of these checks ends it.
        MINE contains the threads of that script."""
        _, since = self.stand_for
        stood = second - since
        if not mine:
            return "script %d's thread ended" % script
        if any(is_structure_wait(t.functions, t.expression) for t in mine):
            self.go_on.add(script)
            return "script %d waits on the level's structure index: the player has to go on" % script
        if stood >= LEVEL_STAND_MOST:
            return "stood %.0f s" % stood
        if stood >= LEVEL_STAND_GLOBAL and (not self.ways or self.ways_off) and all(
                t.function == LEVEL_SLEEP_UNTIL and not expr_calls(t.expression) - {LEVEL_SLEEP_UNTIL} for t in mine) and any(
                    other != script and self.waiting((other, vol)) for other, vol in tests or []):
            return "script %d waits for a script global only, and another script for a volume" % script
        if self.current_way is not None:
            return None
        if self.chained is not None or self.living_first:
            nearby_waits = self.waits_by_way(tests, second, r)
            past = "" if self.chained is None else "the way on led past that wait to volume %d, and " % self.chained
            return "%sscript %d waits for volume %d, whose way is near" % ((past,) + nearby_waits[0]) if nearby_waits else None
        wait = self.door_opened(tests, second, r) if self.shut_out else None
        return "script %d waits for volume %d, and its door is open" % wait if wait is not None else None

    def goal_calls(self, threads, tests, second, r):
        """Return the reason a goal ends the current stand, or None to keep waiting.
        Before the first recorded pass, use a goal whose way is near the unit. Otherwise check the order of goals."""
        if not self.goals():
            return None
        if not self.passed:
            nearby_waits = self.waits_by_way(tests, second, r) if self.current_way is None else None
            return "script %d waits for volume %d, a goal whose way is near" % nearby_waits[0] if nearby_waits else None
        at = self.goals_stood_in(self.goal_rank(self.last_passed()), tests, r)
        asked = [w for w in self.goal_waits(tests) if self.waiting(w)]
        next_goal_waits = [(script, vol) for script, vol in asked if self.goal_rank(vol) == at + 1]
        change = self.goal_change(threads)
        afters = self.ways["afters"]
        early = [(script, vol) for script, vol in asked if vol in afters and self.goal_rank(vol) > at]
        if next_goal_waits:
            return "script %d waits for volume %d, the next of the way file's goals" % next_goal_waits[0]
        if early and self.too_early(*early[0], second):
            # End the stand so the player can fight nearby enemies while the goal is still deferred.
            return "script %d waits for volume %d, a goal the way file says is too early yet" % early[0]
        rank, _, _, row = change or (None, None, None, None)
        if rank is not None and rank == at + 1:
            return "the way file's next goal is the structure %d" % row["wanted"]
        return None

    def note_stand(self, stand, script, mine, second, r):
        """The stand goes on: what its script does now, and whether enemies are to be walked to for it."""
        doing = ["waits on function %s" % t.function if LEVEL_SLEEP_UNTIL in t.functions and t.function is not None else "sleeps or runs"
                 for t in mine]
        if stand is None:
            stand = {"script": script, "from": round(second, 1), "to": None, "why": None, "doing": []}
            self.stands.append(stand)
            self._row(second, "script %d goes on (%s): standing where its wait passed" % (script, "; ".join(doing)), r)
        for d in doing:
            if d not in stand["doing"] and len(stand["doing"]) < STAND_DOINGS:
                stand["doing"].append(d)
        if not self.for_the_living(mine):
            self.end_hunt("the script waits for no count of the living", second)
        elif self.hunt is None and r is not None and r.get("unit center") is not None:
            self.begin_hunt(second, r["unit center"])

    def waits_by_way(self, tests, second, r):
        """Return waits the player can pursue now that have a nearby route in the way file.
        Keep only unfinished goals if goals apply. Skip waits already passed, set aside or deferred."""
        u = r.get("unit center") if r else None
        return [(script, vol) for script, vol in self.goal_waits(tests) if u is not None and self.waiting((script, vol)) and
                self.way_near(vol, self.watch_value(VOLUME_COUNT_SPEC), u) is not None and
                not self.too_early(script, vol, second)]

    def forget_volumes(self, gt):
        """The scripts first seen at a volume's wait after the game time GT are forgotten: the game went back to it."""
        self.volume_scripts = dict((k, at) for k, at in self.volume_scripts.items() if at <= gt)
        self.volume_seen = dict((k, min(at, gt)) for k, at in self.volume_seen.items() if k in self.volume_scripts)

    def volume_total(self):
        """The level's count of trigger volumes now, or None."""
        count = self.watch_value(VOLUME_COUNT_SPEC)
        return count if isinstance(count, int) and count > 0 else None
