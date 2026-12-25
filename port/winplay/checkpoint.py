"""port/winplay/checkpoint.py: what the unit does while the game waits to make a checkpoint, for port/play's driver.

A level's script asks for a checkpoint once, as a rule when the player comes
into a room, and the game then has eight seconds to make it: it looks three
times a second, and three looks in a row have to find the player safe
(src/checkpoint_sequence.cpp). An enemy within 4 is in the way, one within 12
that saw the player in the last three seconds, and one within 15 that is after
the player (src/ai.cpp). When the time is over the request is gone for good. A
unit that walks on into such a room, or fights at its door, gets none, and each
of its lives begins before the room again: ten in a row at one hall.
add() has the driver read the request. As long as it is there the unit goes no
further: it stands where it is while nobody is in the way, and else goes back
along the places it came by, to the one farthest from everybody that it can
reach in time. Then it goes forward again. On the later levels only: the driver
has rules of its own for the places of the first seven.

Python 3, standard library only.
"""

import math

STAGE = "g_checkpoint_sequence_globals"     # the watches: whether the game waits (1; 2 for one that waits as long as it takes),
SINCE = "g_checkpoint_sequence_globals+0x8"     # the tick the request was made at,
HOLDS = "g_checkpoint_sequence_globals+0x10"    # and the object that held it back at the game's last look, all bits set for none
WATCHES, NOBODY = (STAGE, SINCE, HOLDS), 0xffffffff
WAITS = (1, 2)
LASTS, COOL = 240, 300          # the ticks a request lasts, and those after a checkpoint in which none is made
CLOSE, NEAR, AFTER = 4.3, 12.3, 15.3    # an enemy so near is in the way: whatever it does; that saw the unit lately; that sees it now
SAW = 95                        # ticks since it saw the unit, and that is lately
LOOK, LOOKS = 12, 35            # the ticks to the game's next look, and those its three looks take
SPEED = 0.06                    # a walk back, a tick
LOOP = 1.2                      # places of the trail so near each other are beside each other
GAIN = 1.0                      # a place back there is worth the way if it is so much farther from everybody
LOW = 0.35                      # with less of its shield it does what it does at any other time (the game wants it whole, too)
STEPS = (None, "stand", "wait")     # the steps of a level's list during which the unit can stop: not on a ship, in a tube or at a car
ARM = 1.6                       # one so near is fought first
RISES, SINCE_LIFT = 0.05, 30    # a unit that rises or falls so much a tick is carried, by a lift or a fall, and for so many ticks after it
PATIENT = 40                    # so many ticks with somebody in the way at the end of the way back, and it goes on
AGAIN = 300                     # ticks before the next request after one that came to nothing


def may_stop(driver, tick):
    """Whether the unit is at nothing that a stop or a step back would spoil: a lift carried one through the volume it was to be
    counted in while it stood for a checkpoint, which was then made where no way led back."""
    s = driver.s
    if 0 <= tick - s.get("carried_at", -SINCE_LIFT) < SINCE_LIFT:
        return False
    goal = driver.goals[s["goal"]] if "goal" in s else None
    steps = driver.later_level()["waits"].get(goal) if goal is not None and not isinstance(goal, int) else None
    step = steps[min(s.get("later_step", {}).get(goal, (0,))[0], len(steps) - 1)][0] if steps else None
    return step in STEPS and not any(s.get(k) for k in ("seat", "ride", "restored", "retreat")) and (s.get("vit_now") or (0, 0, 0, 1))[3] >= LOW


def in_the_way(driver, pos, tick):
    """The enemies that hold a checkpoint back by the game's rule, as far as it can be told from what is read of them."""
    s, got = driver.s, []
    saw = s.setdefault("saw", {})
    for a in s.get("actors") or ():
        if not driver.enemy(a[2]):
            continue
        d = math.dist(a[3], pos)
        if driver.sees(a):
            saw[a[0]] = tick
        lately = 0 <= tick - saw.get(a[0], -SAW - 1) <= SAW
        if d <= CLOSE or lately and d <= NEAR or driver.sees(a) and d <= AFTER:
            got.append(a)
    return got


def way_back(trail, pos, foes, most):
    """The places of a trail, the newest last, back to the one farthest from the enemies that lies no more than MOST along
    it: [place, ...] from the unit on, or [] where none is farther from them than the unit is. Without the trail's loops: from each
    place to the oldest one beside it. (A unit that had fought up and down a hall came only 7 back in the time for 12.)"""
    clear = lambda p: min((math.dist(f, p) for f in foes), default=0.0)
    here, at, walked, best, path, i = clear(pos), pos, 0.0, 0, [], len(trail)
    far = here + GAIN
    while i > 0:
        i = next((k for k in range(i - 1) if math.dist(trail[k], at) <= LOOP), i - 1)
        walked += math.dist(trail[i], at)
        if walked > most:
            break
        at = trail[i]
        path.append(at)
        if clear(at) >= far:
            far, best = clear(at), len(path)
    return path[:best]


def add(driver, names=None):
    """The rule put into a driver's class. False where it has it already, or lacks what the rule uses."""
    used = ("later_sample", "shield", "fight", "fight_end", "retreat_step", "enemy", "sees", "send", "log", "where", "later_level")
    if getattr(driver, "waits_for_checkpoints", False) or not all(hasattr(driver, n) for n in used):
        return False
    own = dict((n, getattr(driver, n)) for n in ("later_sample", "shield", "fight"))
    driver.waits_for_checkpoints = True
    if "WATCHES" in (names or {}):
        names["WATCHES"] += [w for w in WATCHES if w not in names["WATCHES"]]

    def later_sample(self, seconds, tick, reads, scripts, pos, fw):
        s, was = self.s, self.s.get("height")
        s["asked"] = (reads.get(STAGE), reads.get(SINCE), reads.get(HOLDS))
        if tick is not None and pos is not None:
            if was and 0 < tick - was[0] < 60 and abs(pos[2] - was[1]) >= RISES * (tick - was[0]):
                s["carried_at"] = tick
            s["height"] = (tick, pos[2])
        return own["later_sample"](self, seconds, tick, reads, scripts, pos, fw)

    def left(self, tick):
        """The ticks the game will still wait, or 0: none is asked for, or it is too soon after the last one."""
        s = self.s
        stage, since, _ = s.get("asked") or (None, None, None)
        if not s.get("later") or stage not in WAITS or not isinstance(since, int):
            return 0
        over = tick + LASTS if stage == 2 else since + LASTS
        first = max(tick, (s.get("checkpoint") or -COOL) + COOL)
        return max(0, over - tick) if since <= tick and over - first >= LOOKS else 0

    def end(self, tick, pos, k, first=False):
        """The request made or gone, or something that comes first (then it goes on for the rest of the time after that): forward
        again by the places the unit went back by."""
        s = self.s
        s.pop("keeping", None)
        for n in ("retreat_path", "retreat_last"):
            s.pop(n, None)
        if k["back"]:
            i = min(range(len(k["back"])), key=lambda n: math.dist(k["back"][n], pos))
            s["return"], s["return_from"] = k["back"][i + 1:], tick
        if (s.get("asked") or (None,))[0] in WAITS and not first:
            s["kept_at"] = tick
        self.log("t%d the game %s, after %d ticks at %s" % (
            tick, "still waits, and something comes first" if first else "still waits: on" if s.get("kept_at") == tick else
            "has made its checkpoint, or waits no more", tick - k["since"], self.where(pos)))

    def stops(self, seconds, tick, pos, fw):
        """The rule for one sample: True while the unit does nothing else for it."""
        s = self.s
        k = s.get("keeping")
        if k and k["since"] > tick:
            s.pop("keeping")                    # (the level set back since)
            k = None
        if s.get("kept_at", -AGAIN) > tick:
            s.pop("kept_at")
        time = left(self, tick)
        foes = in_the_way(self, pos, tick) if time else []
        # (what the game itself has found counts more than what is read of the enemies here: it saw one that this did not)
        held = foes or bool(k) and tick - k["since"] >= LOOK and s["asked"][2] not in (None, NOBODY)
        if k and not time:
            end(self, tick, pos, k)
        elif not time or 0 <= tick - s.get("kept_at", -AGAIN) < AGAIN:
            return False
        elif not may_stop(self, tick) or any(math.dist(a[3], pos) <= ARM for a in foes):
            if k:
                end(self, tick, pos, k, True)
        else:
            if k is None:
                k = s["keeping"] = {"since": tick, "free": tick, "back": [], "went": False}
                self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"])
                s.pop("pending", None)
                self.log("%.1f s t%d: the game waits to make a checkpoint, %d ticks more: %d in the way at %s" % (
                    seconds, tick, time, len(foes), self.where(pos)))
            if held and not k["went"]:
                # (one way back for each request: a second would be too late. And away from everybody, not only from those in the
                # way: a unit went back to one it had left behind it)
                everybody = [a[3] for a in s.get("actors") or () if self.enemy(a[2])]
                path = way_back(s.get("trail") or [], pos, everybody, SPEED * max(0, time - LOOKS))
                k["went"] = True
                if path:
                    s["retreat_path"], k["back"] = list(path), path[::-1] + [pos]
                    self.log("t%d back out of their sight, to %s by %d places" % (tick, self.where(path[-1]), len(path)))
            if not held or s.get("retreat_path"):
                k["free"] = tick
            elif tick - k["free"] >= (PATIENT if k["back"] else 0):
                end(self, tick, pos, k)         # (there is no better place, and a stand among them wins nothing)
                return False
            pend = s.get("pending")
            if not (pend and tick < pend["t0"] + pend["n"] + 5) and s.get("retreat_path"):
                s.pop("pending", None)
                self.retreat_step(tick, pos, fw)
            return True
        return False

    def shield(self, seconds, tick, pos, fw):
        self.s["stops_asked"] = tick
        return stops(self, seconds, tick, pos, fw) or own["shield"](self, seconds, tick, pos, fw)

    def fight(self, seconds, tick, pos, fw, *more, **named):
        # (the driver does not ask shield() near the middle of the volume it goes for, and that is where many a request is made)
        s = self.s
        if s.get("stops_asked") != tick and stops(self, seconds, tick, pos, fw):
            if (s.get("fight") or {}).get("on"):
                self.fight_end(tick, "the game waits to make a checkpoint")
            return True
        return False if s.get("keeping") else own["fight"](self, seconds, tick, pos, fw, *more, **named)
    driver.later_sample, driver.shield, driver.fight = later_sample, shield, fight
    return True
