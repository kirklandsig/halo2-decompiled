"""The driver in a vehicle."""
import math

from driver import boarding, driving, geometry, levels, look, watches
from driver.levels import level4, level5
from tests.common import check, load_drive
from tests.worlds import ToyRide


@check
def driver_vehicle():
    """A vehicle in the fourth level: one that nobody drives is found in the pool of objects, gone to, taken by the
    action button from beside it and driven along the known road, the goals on the way passed; one that is driven, far
    off, or on its side is left alone; one that a wall holds is backed out, and left if that does not help."""
    drive = load_drive()
    look_read = look.Look.read
    assert math.dist(level4.ROAD[-1], (112.0, 957.1, -8.3)) < 1.0 and len(level4.ROAD) > 100
    for a, b in zip(level4.ROAD, level4.ROAD[1:]):
        assert 0.5 < geometry.flat(a, b) < 40.0 and abs(a[2] - b[2]) < 0.75 * geometry.flat(a, b), (a, b)
    o = level4.START

    def at(q):
        return [a + b for a, b in zip(o, q)]
    n = min(range(len(level4.ROAD)), key=lambda k: geometry.flat(level4.ROAD[k], (7.0, 272.7)))
    first = level4.ROAD[n]                                  # (by the two that squad 98 leaves)
    try:
        w = ToyRide(drive, at((first[0] + 1.0, first[1] - 6.0, first[2])), at((10.5, 273.0, -5.4)))
        w.boxes = [(53, at(level4.ROAD[n + 6]), 1.5), (55, at(level4.ROAD[n + 13]), 1.5),
                   (56, at(level4.ROAD[n + 18]), 2.0)]
        assert w.run(40.0, lambda w: w.seat), w.logs
        assert w.run(120.0, lambda w: w.driver.goals[w.driver.s["goal"]] == 1057), w.logs
        said = "\n".join(w.logs)
        assert "that nobody drives" in said and "in the vehicle, seat 0" in said, said
        assert "goal 1055 done" in said and "goal 1056 done" in said, said
        # set back in its seat, 500 ticks and 7 of the road's places: on along the road from there, not to where it was
        was_, first_ = w.driver.s["ride"]["i"], w.driver.s["ride"]["i"] - 7
        w.tick, w.at, w.speed = w.tick - 500, list(at(level4.ROAD[first_])), 0.0
        w.run(1.0)
        assert w.seat and w.driver.s["ride"]["i"] <= first_ + 2 < was_, (w.driver.s["ride"], w.logs[-6:])
        # an enemy ahead of it is fired at
        w.driver.actors = lambda *a: w.driver.s.update(actors=[(0, 60, 3, tuple(
            c + 12.0 * v for c, v in zip(w.at, (math.cos(math.radians(w.head)), math.sin(math.radians(w.head)), 0.0))),
            3, 1.0)], team=1)
        w.run(8.0)
        assert w.fired > 60, w.fired
        # to the end of the road, and out there
        w.driver.actors = lambda *a: w.driver.s.update(actors=[])
        assert w.run(600.0, lambda w: not w.seat) and "the road's end" in "\n".join(w.logs), w.logs[-12:]
        assert geometry.flat(w.at, at(level4.ROAD[-1])) < 8.0, (w.at, w.logs[-5:])
        # from every side of it, either kind: in at the first press or the second
        for kind in level4.RIDES:
            for k in range(8):
                w = ToyRide(drive, at((10.5 + 3.0 * math.cos(k * 0.785), 273.0 + 3.0 * math.sin(k * 0.785), -5.4)),
                            at((10.5, 273.0, -5.4)))
                w.KIND, w.yaw = kind, 45.0 * k
                assert w.run(15.0, lambda w: w.seat), (kind, k, w.logs[-8:])
                assert 1 <= "\n".join(w.logs).count("the action button at the vehicle") <= 2, (kind, k, w.logs)
        # the fifth level's big one, from the level's first step to the end of its road, and not into it again there
        road5 = level5.ROAD
        for a, b in zip(road5, road5[1:]):
            assert 0.5 < geometry.flat(a, b) < 40.0 and abs(a[2] - b[2]) < 0.75 * geometry.flat(a, b), (a, b)
        w = ToyRide(drive, at((167.4, 951.2, -5.4)), at((169.1, 952.3, -5.1)), goal=2003)
        w.boxes = [(n_, at(min(road5, key=lambda q: geometry.flat(q, levels.WAYS[2000 + n_][-1]))), 3.0)
                   for n_ in (3, 9, 12, 63, 17)]
        assert w.run(30.0, lambda w: w.seat), w.logs[-6:]
        w.driver.actors = lambda *a: w.driver.s.update(actors=[(0, 60, 3, tuple(
            c + 12.0 * v for c, v in zip(w.at, (math.cos(math.radians(w.head)), math.sin(math.radians(w.head)), 0.0))),
            3, 1.0)], team=1)
        w.fired, pulls_ = 0, 0
        for _ in range(100):
            was_ = w.trigger
            w.run(0.1)
            pulls_ += w.trigger and not was_
        assert 3 <= pulls_ <= 9 and w.fired < 150, (pulls_, w.fired)     # (pulled again and again, and never held)
        w.driver.actors = lambda *a: w.driver.s.update(actors=[])
        assert w.run(400.0, lambda w: not w.seat) and "the road's end" in "\n".join(w.logs), w.logs[-8:]
        assert geometry.flat(w.at, at(road5[-1])) < 8.0 and w.driver.goals[w.driver.s["goal"]] == 2113, \
                (w.at, w.driver.s["goal"])
        w.run(10.0)
        assert not w.seat, w.logs[-6:]
        # the ones left alone
        for more, place in (({"taken": True}, (10.5, 273.0, -5.4)), ({}, (10.5, 300.0, -5.4)),
                            ({}, (10.5, 273.0, -1.0)), ({"opts": ("ride=0",)}, (10.5, 273.0, -5.4)),
                            ({"goal": 1041}, (10.5, 273.0, -5.4)), ({"flags": (4, 0)}, (10.5, 273.0, -5.4)),
                            ({"flags": (0, 0x1000)}, (10.5, 273.0, -5.4))):
            w = ToyRide(drive, at((8.0, 266.7, -5.4)), at(place), **more)
            w.run(12.0)
            assert not w.seat and "to the vehicle" not in "\n".join(w.logs), (more, place, w.logs)
            assert ("not to be entered: kind 2" in "\n".join(w.logs)) == ("flags" in more), (more, w.logs)
        # thrown out of it as it goes over: turned back up by the button beside it, and on in it
        w = ToyRide(drive, at((8.0, 266.7, -5.4)), at((10.5, 273.0, -5.4)))
        w.seat = 1
        w.run(3.0)
        w.up = -0.2
        assert w.run(1.0, lambda w: not w.seat), w.logs[-4:]
        w.up, w.speed = 0.1, 0.0
        assert w.run(20.0, lambda w: w.seat) and w.up > 0.9, w.logs[-8:]
        assert "\n".join(w.logs).count("to turn it back up") == 1, w.logs[-8:]
        # a crate beside the road's middle holds it, and it goes round that on the road's side
        a_, b_ = at(level4.ROAD[n + 2]), at(level4.ROAD[n + 3])
        side_ = math.atan2(b_[1] - a_[1], b_[0] - a_[0]) + math.pi / 2.0
        for off_ in (0.6, -0.6):
            crate = ((a_[0] + b_[0]) / 2.0 + off_ * math.cos(side_), (a_[1] + b_[1]) / 2.0 + off_ * math.sin(side_))
            w = ToyRide(drive, at((8.0, 266.7, -5.4)), at((10.5, 273.0, -5.4)),
                        wall=lambda p: math.dist(p, crate) < 1.6)
            assert w.run(40.0, lambda w: w.seat), w.logs
            assert w.run(90.0, lambda w: geometry.flat(w.at, at(level4.ROAD[n + 4])) < 4.0) and w.seat, \
                    (off_, w.logs[-8:])
            bumps_ = w.driver.s["ride"].get("bumps")
            assert bumps_ and bumps_[0]["n"] <= 3, bumps_
        # a big one that somebody drives stands across the road: round it, with no touch
        big = tuple(c + e for c, e in zip(a_, (0.8 * math.cos(side_), 0.8 * math.sin(side_), 0.0)))
        w = ToyRide(drive, at((8.0, 266.7, -5.4)), at((10.5, 273.0, -5.4)), other=(6, big),
                    wall=lambda p: math.dist(p, big[:2]) < 3.0)
        assert w.run(40.0, lambda w: w.seat), w.logs
        assert w.run(90.0, lambda w: geometry.flat(w.at, at(level4.ROAD[n + 4])) < 4.0) and w.seat, w.logs[-8:]
        assert not w.driver.s["ride"].get("bumps") and "another vehicle, kind 6" in "\n".join(w.logs), w.logs[-8:]
        # one left behind on the road, farther than it looks for one: back along the road for it, once
        w = ToyRide(drive, at(level4.ROAD[n + 3]), at(level4.ROAD[n]))
        far_ = sum(geometry.flat(level4.ROAD[k - 1], level4.ROAD[k]) for k in range(n + 1, n + 4))
        assert boarding.NEAR < far_ < level4.RIDE_BACK, far_
        assert w.run(60.0, lambda w: w.seat), w.logs[-8:]
        assert "back along the road for the vehicle of kind 2" in "\n".join(w.logs), w.logs
        w.run(1.0)
        assert len(w.driver.s["ridden"]) == 1, w.logs[-4:]
        # one that stands still well beside the road is not steered round: the road is planned past it
        beside_ = tuple(c + 4.5 * e for c, e in zip(a_, (math.cos(side_), math.sin(side_), 0.0)))
        # in the seat of one on wheels that points back down the road: it is driven round, not stood in
        w = ToyRide(drive, at(level4.ROAD[n]), at(level4.ROAD[n]))
        w.seat, w.spot = 1, False
        w.head = w.yaw = math.degrees(math.atan2(level4.ROAD[n - 1][1] - level4.ROAD[n][1],
                                                 level4.ROAD[n - 1][0] - level4.ROAD[n][0]))
        w.run(20.0)
        assert w.seat and geometry.flat(w.at, at(level4.ROAD[n])) > 5.0 and w.driver.s["ride"]["i"] > n, \
                (w.at, w.logs[-6:])
        w = ToyRide(drive, at((8.0, 266.7, -5.4)), at((10.5, 273.0, -5.4)), other=(3, beside_))
        assert w.run(40.0, lambda w: w.seat), w.logs
        while geometry.flat(w.at, a_) > 3.0 and w.t < 200.0:
            w.run(0.2)
        assert w.seat and not w.driver.s["ride"]["others"], w.driver.s["ride"]
        # the last volume, with the gap before it: the vehicle is stopped and left before it, and the rest is walked
        last_ = min(range(len(level4.ROAD)), key=lambda k: geometry.flat(level4.ROAD[k], (22.0, 921.5)))
        w = ToyRide(drive, at(level4.ROAD[last_ - 2]), at(level4.ROAD[last_ - 2]), goal=1065)
        w.seat = 1
        assert w.run(60.0, lambda w: not w.seat), w.logs[-5:]
        assert level4.LAST_GAP < w.driver.frame(w.pos)[1] < 933.0, w.logs[-5:]
        w.run(10.0)
        said = "\n".join(w.logs)
        assert not w.seat and said.count("the rest is walked") == 1 and "to the vehicle" not in said, w.logs[-9:]
        assert "on foot before the last volume" in said and "back along the trail" not in said, w.logs[-9:]
        assert levels.RUSH[1065] > geometry.flat(level4.ROAD[last_], (119.4, 955.6)), \
                "a run from there on, when both are dry"
        w.pos = at((112.0, 957.1, -8.3))
        w.boxes = [(65, w.pos, 3.0)]
        w.run(3.0)
        assert w.driver.goals[w.driver.s["goal"]] == "end4", w.logs[-5:]
        reads_, w.reads = w.reads, lambda: dict(reads_(), **{watches.VOLUMES: 117})
        w.run(2.0)
        assert "after the fourth level: volumes 117" in "\n".join(w.logs), w.logs[-5:]
        # a seat that is no driver's, or in another level: out of it by the action button, and it is walked on from
        # there
        for no, fourth in ((3, True), (0, False)):
            w = ToyRide(drive, at((9.0, 272.0, -5.4)), at((10.5, 273.0, -5.4)))
            w.seat, w.place_no, w.driver.s["level"] = 1, no, 4 if fourth else 3
            w.driver.s["take"], w.driver.o["ride"] = {"t0": 5000}, 0
            assert w.run(8.0, lambda w: not w.seat), (no, w.logs)
            w.run(8.0)
            assert not w.seat and "take" not in w.driver.s and len(w.driver.s["seat_bad"]) == 1, (no, w.logs)
            assert "not to be driven" in "\n".join(w.logs) and "out of the seat" in "\n".join(w.logs), (no, w.logs)
        # a wall across the road holds it: back, again and again, then out of it and on by foot
        far = at(level4.ROAD[n + 4])
        w = ToyRide(drive, at((8.0, 266.7, -5.4)), at((10.5, 273.0, -5.4)), wall=lambda p: p[1] > far[1])
        assert w.run(40.0, lambda w: w.seat) and w.run(200.0, lambda w: not w.seat), w.logs
        assert "held too long" in "\n".join(w.logs), w.logs
        w.run(20.0)
        assert not w.seat, w.logs[-5:]                      # (not back into it at once)
    finally:
        look.Look.read = look_read


@check
def driver_vehicle_tips():
    """The ridden vehicle's stick is let go as it tips over: at a thing it rides up on it comes back and goes
    round, where without the rule it turns over; on a slope that holds it at a slant it is driven on; and the lips that
    threw it up in a run are come to at half the stick."""
    drive = load_drive()
    look_read, tip_, lost_ = look.Look.read, driving.TIP, driving.TIP_LOST
    o, road = level4.START, level4.ROAD
    try:
        n = min(range(len(road)), key=lambda k: geometry.flat(road[k], (7.0, 272.7)))
        a_, b_ = ([c + e for c, e in zip(o, road[k])] for k in (n, n + 1))
        rock_ = ((a_[0] + 0.45 * (b_[0] - a_[0]) + 0.5, a_[1] + 0.45 * (b_[1] - a_[1])), 1.7)
        ends = []
        for on in (True, False):
            driving.TIP, driving.TIP_LOST = (tip_, lost_) if on else (-9.0, -9.0)
            w = ToyRide(drive, a_, a_, goal=1053, rock=rock_)
            w.seat = 1
            w.run(60.0, lambda w: not w.seat or geometry.flat(w.at, b_) < 3.0)
            ends.append((bool(w.seat), w.least, "\n".join(w.logs)))
        assert ends[0][0] and ends[0][1] > 0.0 and "the vehicle tips" in ends[0][2], ends[0]
        assert not ends[1][0] and ends[1][1] <= 0.0 and "the vehicle tips" not in ends[1][2], ends[1]
        # the rule by itself, over samples (ticks since the last one, the upward axis) as the traces had them
        driving.TIP, driving.TIP_LOST = tip_, lost_
        d = drive.Driver(lambda lines: None, lambda: "", lambda text: None)

        def over(samples, stick=1.0, speed=4.5):
            r, tick, got = {"back": -1}, 5000, []
            for ticks, up in samples:
                tick += ticks
                got.append(d.tips(r, tick, up, stick, speed))
            return got, r, tick
        # a run over the lip: from 0.93 to 0.01 between two samples, then upright again
        assert over(((11, 0.98), (10, 0.93), (13, 0.01), (10, -0.58), (12, -0.99), (12, 0.40), (13, 0.98)))[0] == \
            [False, False, True, True, True, True, False]
        # a run rides up on something it was backed into: let go at the first of them, and then ahead, not back again
        got, r, tick = over(((8, 0.97), (6, 0.84), (6, 0.61), (6, 0.52), (6, 0.58), (6, 0.90)), -1.0, 0.3)
        assert got == [False, False, True, True, False, False] and r["back"] == -1, (got, r)
        got, r, tick = over(((8, 0.97), (6, 0.84), (6, 0.61), (6, 0.52), (6, 0.58)), 1.0, 0.3)
        assert got[-1] is False and r["back"] == tick + 30, (got, r)            # (and one it drove up on: back from it)
        # a run along the slope at a slant: held for a moment, never for good
        slope = over([(6, 0.98), (4, 0.94), (4, 0.61), (2, 0.55), (4, 0.58), (5, 0.54), (4, 0.53)] +
                     [(8, 0.60), (6, 0.58)] * 12)[0]
        assert sum(slope) <= 3 and not any(slope[7:]), slope
        # a slant that neither falls nor rises is driven on after TIP_LONG ticks
        flat = over([(6, 0.9), (6, 0.6)] + [(6, 0.6)] * 20)[0]
        assert 4 <= sum(flat) <= driving.TIP_LONG // 6 + 1 and not any(flat[-10:]), flat
        # over a lip: the stick is half ahead before it, whole again behind it, and the samples come at a fight's pace
        k = min(range(len(road)), key=lambda k: geometry.flat(road[k], (-35.0, 802.7)))
        w = ToyRide(drive, *([[c + e for c, e in zip(o, road[k - 1])]] * 2), goal=1062)
        w.seat, seen = 1, []
        while w.t < 60.0 and geometry.flat(w.driver.frame(w.at), road[k + 1]) > 3.0:
            w.run(0.2)
            seen.append((w.driver.frame(w.at)[:2], w.feet[1], w.driver.s.get("tilt_at", 0) > w.tick - 31))
        x, y, far = min(level4.SLOW, key=lambda q: math.dist(q[:2], (-34.6, 802.4)))
        inside_ = [q for q in seen if math.dist(q[0], (x, y)) < far - 2.0]       # (samples are up to 1.7 apart)
        assert inside_ and all(abs(q[1] - level4.SLOW_STICK) < 0.01 and q[2] for q in inside_), inside_
        assert seen[-1][1] == 1.0, seen[-3:]
        for x, y, far in level4.SLOW:
            assert min(geometry.off_line(a, b, (x, y))[0] for a, b in zip(road, road[1:])) < 1.5, (x, y)
    finally:
        look.Look.read, driving.TIP, driving.TIP_LOST = look_read, tip_, lost_
