"""The walk over a level's known ways, and the search where they end."""
import math
import os
import re
import struct

import ways
from driver import geometry, levels, options, watches
from driver.levels import level3
from tests.common import (AHEAD, FAR_BOX, FAR_BOX_2, HERE, ORIGIN, ROOT, check, fighter, framed, in_world, load_drive,
                          scratch)


@check
def way_jump_from_a_run_up():
    """A jump's run-up is come to within 0.15 by short pushes, eight at the most, any other place within 0.45; and a
    jump that has begun is let end, whatever comes near meanwhile."""
    drive = load_drive()
    run_up = [(0.0, 0.0, 0.0), (0.0, 3.0, 0.0), (1.5, 3.0, 1.0, "jump"), (3.0, 3.0, 1.3)]
    dj_ = fighter([])[0]
    for i_, aims_, near_ in ((0, 0, 0.45), (1, 0, 0.15), (2, 0, 0.45), (3, 0, 0.45), (1, 8, 0.45)):
        dj_.s.update(hint_i=i_, aims=aims_)
        assert dj_.near_enough(run_up) == near_, (i_, aims_)
    logj, sentj = [], []
    dj_ = drive.Driver(sentj.extend, lambda: "", logj.append, [], drive.parse_opts([]))
    dj_.s.update({"goal": level3.GOALS.index(9), "moved_once": True, "origin": (0.0, 0.0, 0.0), "fa": 0.0})
    dj_.ways = {9: run_up}
    dj_.s.update({"hint_i": 1, "hint_fail": 0})
    at_y, ticks_ = 2.7, 1000
    for k in range(3):
        dj_.approach(9, FAR_BOX, (0.0, at_y, 0.0), AHEAD, ticks_, 1.0)
        assert dj_.s["hint_i"] == 1 and dj_.s["pending"].get("aim") and dj_.s["pending"]["n"] <= 4, dj_.s["pending"]
        ticks_ += dj_.s["pending"]["n"] + 10
        at_y += 0.02                                    # (hardly moved: such a push counts as no failure)
    assert dj_.s["hint_fail"] == 0 and not any("press a-button" in l for l in sentj), (dj_.s, sentj)
    dj_.approach(9, FAR_BOX, (0.0, 2.9, 0.0), AHEAD, ticks_, 1.0)
    assert dj_.s["hint_i"] == 2 and "+3t press a-button 4t" in sentj, sentj[-5:]
    # a jump that has begun is let end, whatever comes near meanwhile; then the fight
    for at_tick, fights_ in ((1010, False), (1036, False), (1051, True)):
        dw_, sentw, logw = fighter([])
        row = watches.actor_specs(0)
        dw_.s.update({"goal": level3.GOALS.index(39), "passed": [(40, 500)], "play": 1.0, "fa_settled": True,
                      "max_tick": 1000,
                      "was_passive": False,
                      "pending": {"t0": 1000, "n": 30, "from": ORIGIN, "target": (0.0, 2.0),
                                  "why": "hint", "up": True}})
        dw_.play(9.0, at_tick,
                 {watches.TEAM: 1, row[0]: 1, row[2]: 60, row[3]: struct.pack("<3f", 3.0, 0.0, 0.0), row[4]: 3},
                 None, ORIGIN, AHEAD)
        assert bool(sentw) == fights_ and bool(dw_.s["fight"].get("on") if dw_.s.get("fight") else False) == fights_, (
            at_tick, sentw, logw)


@check
def way_jump_onto_a_landing():
    """A place marked "jump", a landing about 1.0 up: never where the walk takes up a way; one push from the place
    before it, crouched in the air; not up, back to that place for another run at it, twelve times; up, or past it, on
    from the later place nearest the unit."""
    up_way = [(0.0, 0.0, 0.0), (0.0, 3.0, 0.0), (1.5, 3.0, 1.0, "jump"), (3.0, 3.0, 1.3), (6.0, 3.0, 1.6)]
    du, sentu, logu = fighter([], face=-1)
    du.ways = {9: up_way}
    assert du.nearest_point(up_way, (1.5, 2.9, 1.0)) == 3 and du.nearest_point(up_way, (1.4, 3.0, 0.0)) == 1
    du.s.update({"goal": level3.GOALS.index(9), "moved_once": True})
    for k in range(12):
        du.approach(9, FAR_BOX, (0.0, 3.0, 0.0), AHEAD, 1000 + 200 * k, 1.0 * k)
        assert du.s["hint_i"] == 2 and du.s["pending"]["up"], (k, du.s["hint_i"], logu)
        assert sentu[-4:-1] == ["+0 stick left -0.000 1.000", "+3t press a-button 4t",
                                "+6t press left-thumb 24t"], sentu
        du.approach(9, FAR_BOX, (1.5, 3.0, 0.0), AHEAD, 1100 + 200 * k, 1.0 * k)
        assert du.s.get("hint_off") if k == 11 else du.s["hint_i"] == 1, (k, du.s, logu)
    for at_, next_ in (((1.4, 3.1, 1.0), 3), ((3.1, 3.0, 1.3), 4), ((1.4, 3.1, 0.5), 1)):
        du, sentu, logu = fighter([], face=-1)
        du.ways = {9: up_way}
        du.s.update({"goal": level3.GOALS.index(9), "moved_once": True, "hint_i": 2, "hint_fail": 0,
                     "pending": {"t0": 900, "n": 25, "from": (0.0, 3.0, 0.0), "target": (1.5, 3.0), "why": "hint",
                                 "up": True}})
        # (over the landing 37 ticks after the jump's start it may still be in the air: not judged until 50)
        du.approach(9, FAR_BOX, (1.0, 3.0, 1.3), AHEAD, 937, 0.9)
        assert du.s["hint_i"] == 2 and "pending" in du.s and not sentu, (at_, du.s["hint_i"], logu)
        du.approach(9, FAR_BOX, at_, AHEAD, 1000, 1.0)
        assert du.s["hint_i"] == next_, (at_, du.s["hint_i"], logu)
    # (the run-up's place 0.3 away at the unit's height is not one it is under: a short push at it, no try used up; 1.0
    # over the unit it is)
    for z_, tries_ in ((0.0, 0), (-1.0, 1)):
        du, sentu, logu = fighter([], face=-1)
        du.ways = {9: up_way}
        du.s.update({"goal": level3.GOALS.index(9), "moved_once": True, "hint_i": 1, "hint_fail": 0})
        du.approach(9, FAR_BOX, (0.0, 2.7, z_), AHEAD, 1000, 1.0)
        assert du.s.get("hint_restarts", 0) == tries_ and du.s["pending"]["aim"], (z_, du.s["pending"], logu)


@check
def way_over_an_edge():
    """At the edge over a place at the foot of a drop the unit walks slowly on, ten times at the most, and not back."""
    for from_, y_, z_, on_ in ((0.0, 0.0, 0.0, True), (-2.0, 0.0, 0.0, False), (0.0, 0.0, -2.0, False),
                               (0.0, -2.0, 0.0, False)):               # (the last a ramp, not a drop)
        du, sentu, logu = fighter([], face=-1)
        du.ways = {9: ((0.0, y_, from_), (0.0, 1.0, -2.0), (0.0, 4.0, -2.0))}
        du.s.update({"goal": level3.GOALS.index(9), "moved_once": True, "hint_i": 1, "hint_fail": 0})
        du.approach(9, FAR_BOX, (0.0, 0.7, z_), AHEAD, 1000, 1.0)
        assert (du.s.get("drops") == 1 and du.s["hint_i"] == 1 and "slowly on to the edge" in logu[-1]) == on_, (
            du.s, logu)
        assert not on_ or math.dist(du.s["pending"]["target"][:2], (0.0, 0.9)) < 0.001 and (
            sentu[-2:] == ["+0 stick left -0.500 0.000", "+8t stick left 0 0"]), (du.s["pending"], sentu)
        if on_:                 # (no push more once it falls)
            du.approach(9, FAR_BOX, (0.0, 0.9, -0.7), AHEAD, 1030, 1.0)
            assert du.s.get("drops") == 1 and "pending" not in du.s and len(sentu) == 2, (du.s, sentu)
    # and before it, from 0.45 to 1.5 off, the pushes at such a place are at half the pace and end 0.35 before it, with
    # no jump; further off, or at a ramp's foot, they are the usual ones
    for from_, y_, z_, at_, slow_ in ((0.0, 0.0, 0.0, 0.3, True), (0.0, 0.0, 0.0, -0.4, True),
                                      (0.0, 0.0, 0.0, -0.7, False), (0.0, -2.0, 0.0, 0.3, False)):
        du, sentu, logu = fighter([], face=-1)
        du.ways = {9: ((0.0, y_, from_), (0.0, 1.0, -2.0), (0.0, 4.0, -2.0))}
        du.s.update({"goal": level3.GOALS.index(9), "moved_once": True, "hint_i": 1, "hint_fail": 0})
        du.approach(9, FAR_BOX, (0.0, at_, z_), AHEAD, 1000, 1.0)
        go_, stop_ = sentu[-2:]
        n_ = int(stop_[1:].split("t ")[0])
        assert go_.split()[3:] == (["-0.500", "0.000"] if slow_ else ["-1.000", "0.000"]), (at_, sentu)
        assert not slow_ or 0.5 * geometry.SPEED * n_ <= max(1.0 - at_ - 0.3, 0.2), (at_, sentu)


@check
def way_given_up():
    """Pushes that bring the unit no nearer: after four the way's later place nearest the unit, and in the end the
    search; under or over a place again and again: four tries; blocked before a place with one of another line much
    nearer: on from that one."""
    drive = load_drive()
    dk, sentk, logk = fighter([], face=-1)
    dk.ways = {9: [(5.0, 0.0), (9.0, 3.0), (1.0, 2.0), (4.0, 4.0)]}
    dk.s.update({"goal": level3.GOALS.index(9), "moved_once": True, "hint_i": 0, "hint_fail": 0})
    for k in range(60):
        dk.approach(9, FAR_BOX, (0.58 * (k % 2), 0.0, 0.0), AHEAD, 1000 + 100 * k, 1.0 * k)
        assert k > 5 or dk.s["hint_i"] == (2 if k == 5 else 0), (k, dk.s["hint_i"], logk)
        if dk.s.get("hint_off"):
            break
    assert dk.s.get("hint_off") and dk.s["hint_skips"] == {9: 2}, (dk.s.get("hint_skips"), logk)
    # blocked before a place with one of another line much nearer: on from that one, by the way's own order (a run: from
    # the weapons south of the doorway before volume 41 a corner stands before the place past it)
    dk, sentk, logk = fighter([], face=-1)
    framed(dk).ways = levels.WAYS
    at_ = in_world(dk, (19.55, -47.4, -4.04))
    dk.s.update({"goal": level3.GOALS.index(41), "moved_once": True, "hint_i": 11, "hint_fail": 0, "hint_line": 0})
    for k in range(12):
        dk.approach(41, FAR_BOX, at_, AHEAD, 1000 + 100 * k, 1.0 * k)
        if dk.s.get("rejoins"):
            break
    assert dk.s["rejoins"] == {41: 1} and dk.s["hint_line"] == 1 and k <= 5 and \
        levels.LEADS[41][0][0][dk.s["hint_i"]][:2] == (18.95, -47.6), (k, dk.s, logk)
    # a unit under a way's place again and again: four tries from the nearest place, then the way is given
    # up for the search
    logu = []
    du = drive.Driver(lambda l: None, lambda: "", logu.append, [], drive.parse_opts([]))
    du.s["origin"], du.s["fa"] = (0.0, 0.0, 0.0), 0.0
    for k in range(6):
        du.s.pop("pending", None)
        du.approach(99, FAR_BOX, (1.2, 0.0, 0.0), (1.0, 0.0, 0.0), 100 * k, 1.0 * k, {99: [(1.0, 0.0, -2.0)]})
    assert du.s.get("hint_off") and du.s["hint_restarts"] == 4, du.s
    assert sum("under or over the known way's point" in t for t in logu) == 4 and \
        any("is blocked before its point 1" in t for t in logu), logu


@check
def way_taken_again():
    """A way given up as blocked, and the walk straight at the volume ended too: the way again from a later place of it
    within 3.0, twice a goal, and only then the search."""
    for after_, again_, taken_ in ((((0.0, 1.0, 0.0), (0.0, 2.5, 0.0), (0.0, 9.0, 0.0)), 0, 2),
                                   (((0.0, 1.0, 0.0), (0.0, 6.5, 0.0)), 0, None),
                                   (((0.0, 1.0, 0.0), (0.0, 2.5, 0.0)), 2, None)):
        du, sentu, logu = fighter([], face=-1)
        du.ways = {9: ((0.0, 0.0, 0.0),) + after_}
        du.s.update({"goal": level3.GOALS.index(9), "moved_once": True, "hint_i": 1, "hint_fail": 3, "detours": 2,
                     "straight_fail": 2, "again": {9: again_}})
        for k in range(3):
            du.approach(9, FAR_BOX, (0.0, 0.3, 0.0), AHEAD, 1000 + 100 * k, 1.0 + k)
            if du.s["again"][9] > again_:
                break
        if taken_:
            assert du.s["hint_i"] == taken_ and "search" not in du.s and "hint_off" not in du.s and not k, (du.s, logu)
        else:
            assert "search" in du.s and du.s["again"] == {9: again_}, (du.s, logu)


@check
def way_with_two_lines():
    """A second way onto a known way: from the save north of volume 2's room the line that begins there, from the walk
    south of it the way's own."""
    for start_, line_, first_ in (((42.4, -28.4, -4.0), 1, (41.4, -28.9)), ((39.6, -41.1, -4.0), 0, None)):
        d4, sent4, log4 = fighter([], face=-1)
        d4.approach(2, FAR_BOX_2, start_, AHEAD, 100, 1.0)
        assert d4.s["hint_line"] == line_, (start_, d4.s["hint_line"])
        if first_:
            assert d4.s["pending"]["target"] == first_, d4.s["pending"]
    # (a way that gains its second line in a going run: the walk was on it with no line chosen yet)
    d4.s.pop("hint_line")
    d4.s["hint_i"] = 0
    d4.approach(2, FAR_BOX_2, (39.6, -41.1, -4.0), AHEAD, 300, 2.0)
    assert d4.s["hint_line"] == 0
    for g_, leads_ in levels.LEADS.items():
        assert all(0 <= j_ < len(levels.WAYS[g_]) and lead_ for lead_, j_ in leads_), g_


@check
def way_beside_a_stair():
    """A unit off the side of a known way's stair goes back to the way's nearest place on its own floor; one down on the
    low floor takes the line up from there; and a way given up for the search is tried again after 1,200 ticks of it."""
    drive = load_drive()
    ds_, logs_ = drive.Driver([].extend, lambda: "", lambda t: None, [], drive.parse_opts([])), []
    ds_.log, ds_.s["origin"], ds_.s["fa"], ds_.s["passed"] = logs_.append, (0.0, 0.0, 0.0), 0.0, [(42, 10)]
    way17 = levels.WAYS[17]
    assert way17[7] == (17.2, -49.3, -4.5) and ds_.off_side(way17, 7, (17.0, -48.37, -5.5)) and \
        not ds_.off_side(way17, 7, (18.8, -48.95, -5.4)) and not ds_.off_side(way17, 7, (17.0, -48.6, -4.6))
    ds_.s.update(hint_i=7, hint_fail=0, hint_line=0)
    ds_.push((17.0, -48.37, -5.5), (1.0, 0.0, 0.0), (17.2, -49.3), 6, 100, "hint")
    box17 = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (19.0, -46.0, -4.0), (4.0, 4.0, 1.4))
    assert not ds_.approach(17, box17, (17.0, -48.4, -5.5), (1.0, 0.0, 0.0), 200, 5.0)
    assert ds_.s["hint_i"] == 4 and any("beside and below" in l for l in logs_), (ds_.s["hint_i"], logs_)
    for k in ("hint_i", "hint_line", "pending"):
        ds_.s.pop(k, None)
    ds_.approach(17, box17, (23.93, -44.83, -7.0), (1.0, 0.0, 0.0), 300, 6.0)
    assert ds_.s["hint_line"] == 1 and "from its point 3 of 20" in "".join(logs_), logs_
    # fallen off volume 39's platform on the way to 18: by the line that goes back to the jump up to it, and on the
    # platform by the way itself
    box18 = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (19.0, -68.0, -2.0), (3.0, 3.0, 1.4))
    for start_, line_, said_ in (((25.0, -62.0, -2.5), 0, False), ((31.4, -62.5, -4.0), 1, True)):
        ds_.s.pop("pending", None)
        ds_.s.update(hint_i=4, hint_fail=0, hint_line=0, goal=level3.GOALS.index(18))
        del logs_[:]
        ds_.approach(18, box18, start_, (1.0, 0.0, 0.0), 400 + 100 * line_, 6.5)
        assert ds_.s["hint_line"] == line_ and any("fallen under the known way" in l for l in logs_) == said_, logs_
    assert ds_.s["hint_i"] == 1 and levels.LEADS[18][0][0][1][:2] == (31.9, -58.5), ds_.s["hint_i"]
    for k in ("hint_i", "hint_line", "pending"):
        ds_.s.pop(k, None)
    ds_.s["goal"] = level3.GOALS.index(17)
    # a known way given up for the search is tried again after 1,200 ticks of it, and the search then goes on with
    # what it had found
    ds_.s.update(search=ds_.new_search((20.0, -42.0, -6.2)), hint_off=True, hint_i=7, detours=2, hint_line=0)
    ds_.s["search"].update(goal=17, steps=40)
    ds_.s.pop("pending", None)
    ds_.approach(17, box17, (20.0, -42.0, -6.2), (1.0, 0.0, 0.0), 1000, 7.0)
    kept_ = ds_.s["search"]
    ds_.s.pop("pending", None)
    ds_.approach(17, box17, (20.0, -42.0, -6.2), (1.0, 0.0, 0.0), 2100, 8.0)
    assert ds_.s["search"] is kept_ and ds_.s["hint_off"]
    ds_.s.pop("pending", None)
    ds_.approach(17, box17, (20.0, -42.0, -6.2), (1.0, 0.0, 0.0), 2300, 9.0)
    assert "search" not in ds_.s and "hint_off" not in ds_.s and "the known way again" in "".join(logs_), logs_[-3:]
    assert ds_.s["hint_line"] == 1, "the line is chosen anew"
    ds_.s.update(hint_off=True, straight_fail=2)
    ds_.s.pop("pending", None)
    ds_.approach(17, box17, (20.0, -42.0, -6.2), (1.0, 0.0, 0.0), 2400, 9.5)
    assert ds_.s["search"] is kept_ and "search_kept" not in ds_.s and kept_["steps"] >= 40


@check
def search_jumps_when_blocked():
    """A search's blocked step is made once more with a jump from goal 43 on, then its edge is shut; before that goal it
    is shut at once. A known way's push that moved nothing is made again with a jump, before any goal."""
    for g_, jumps in ((43, 1), (16, 0)):
        d5, sent5, log5 = fighter([], face=-1, hints=0)
        d5.s.update({"goal": level3.GOALS.index(g_), "straight_fail": 2, "moved_once": True})
        for k in range(3):
            d5.approach(g_, FAR_BOX, ORIGIN, AHEAD, 1000 + 100 * k, 1.0 * k)
        assert sum("press a-button 4t" in l for l in sent5) == jumps, (g_, sent5)
        assert d5.s["search"]["failed"] == 2 - jumps, (g_, log5)
        if jumps:
            k = [i for i, l in enumerate(sent5) if "a-button" in l][0]
            assert sent5[k - 1].startswith("+0 stick left") and sent5[k] == "+3t press a-button 4t", sent5
            assert sent5[k + 1].endswith("t stick left 0 0") and any("again with a jump" in l for l in log5)
    # a known way's push that moved nothing is made again with a jump, before any goal
    dj, sentj, logj = fighter([], face=-1)
    dj.s.update({"goal": level3.GOALS.index(9), "moved_once": True})
    for k, x in enumerate((0.0, 1.0, 1.0)):
        dj.approach(9, FAR_BOX, (x, 0.0, 0.0), AHEAD, 1000 + 100 * k, 1.0 * k, ways={9: [(9.0, 0.0), (12.0, 0.0)]})
        assert sum("press a-button 4t" in l for l in sentj) == (k == 2), (k, sentj)


@check
def search_keeps_out_of_volumes_that_kill():
    """Those with a number whose bit is clear, on their floor; one that is off, and a volume without a
    number, are not kept out of."""
    drive = load_drive()
    d7, sent7, log7 = fighter([])
    rk = {watches.KILL_BITS[0]: 0xffffffff & ~(1 << 3), watches.KILL_BITS[1]: 0xffffffff}
    for n_, corner, k_ in ((5, (3.0, -1.0, -1.0), 3), (6, (-5.0, -1.0, -1.0), 40), (7, (0.0, 4.0, -1.0), 0xffff)):
        for field, v in zip(watches.BOX_FIELDS, ((1, 0, 0), (0, 0, 1), corner, (2, 2, 3))):
            rk[watches.box_spec(n_, field)] = struct.pack("<3f", *v)
        rk[watches.kill_spec(n_)] = k_
    d7.kills(100, rk, ORIGIN)
    assert [n_ for n_, _ in d7.s["kill"]] == [5] and "on now: 5" in log7[-1] and "6 (middle" in log7[-1], log7
    d7.kills(110, rk, ORIGIN)
    assert len(log7) == 1
    got7 = d7.new_search(ORIGIN)["avoid"]
    assert (4, 0) in got7 and (3, 1) in got7 and (0, 0) not in got7 and (-4, 0) not in got7 and (1, 5) not in got7, got7
    assert (4, 0) not in d7.new_search((0.0, 0.0, 6.0))["avoid"]
    rk[watches.KILL_BITS[0]] = 1 << 3
    d7.kills(120, rk, ORIGIN)
    assert d7.s["kill"] == [] and "on now: none" in log7[-1]
    assert all(w in drive.WATCHES for w in (watches.kill_spec(51),) + watches.KILL_BITS)


@check
def options_of_other_folders():
    """Every driver option that a program of another folder hands to run.py is one the driver has."""
    found = []
    for folder, _, names in os.walk(os.path.join(ROOT, "port")):
        if folder.startswith(HERE):
            continue
        for name in (name for name in names if name.endswith(".py")):
            with open(os.path.join(folder, name), errors="replace") as f:
                found += re.findall(r'"--drive-opt",\s*"(\w+=\w+)"', f.read())
    assert found and options.parse_opts(found), found


@check
def options_and_ways_file():
    """A file of ways in port/winplay's form: its ways replace the driver's, its avoid lines add to the option's. A
    wrong option is refused."""
    drive = load_drive()
    work = scratch()
    wf = os.path.join(work, "ways.txt")
    with open(wf, "w") as f:
        f.write("# made up\nlevel 52\nstart 1 2 3 4\nstand 28  1 1 -2\nway 12  1 2 -2  3 4 -2\n"
                "way 12  5 6 -2\nhold 13  global 21 not 0  most 600\nway 0  7 8 -4\navoid 0  9 9 1.5\n")
    ways, avoid = options.read_ways(wf)
    assert ways == {12: [(1, 2), (3, 4), (5, 6)], 0: [(7, 8)]} and avoid == [(9, 9, 1.5)], (ways, avoid)
    dw = drive.Driver(lambda l: None, lambda: "", lambda t: None, [], drive.parse_opts(["ways=" + wf]))
    assert dw.ways[12] == [(1, 2), (3, 4), (5, 6)] and dw.ways[13] == levels.WAYS[13]
    assert (9, 9, 1.5) in dw.o["avoid"] and options.DEFAULTS["avoid"][0] in dw.o["avoid"]
    # a way's place with a height: the nearest place counts the height 4 times
    dw.s["origin"], dw.s["fa"] = (0.0, 0.0, 0.0), 0.0
    assert dw.nearest_point([(0.0, 0.0, -3.0), (3.0, 0.0, -4.0)], (0.1, 0.0, -4.0)) == 1
    assert dw.nearest_point([(0.0, 0.0, -3.0), (3.0, 0.0, -4.0)], (0.1, 0.0, -3.1)) == 0
    assert dw.nearest_point([(0.0, 0.0), (3.0, 0.0, -4.0)], (0.1, 0.0, -4.0)) == 0
    with open(wf, "a") as f:
        f.write("way 7  1 2\n")
    for bad in (["ways=" + wf], ["ways=" + os.path.join(work, "none.txt")]):
        try:
            drive.parse_opts(bad)
            raise AssertionError("a bad way file was taken: %s" % bad)
        except (ValueError, OSError):
            pass
    for bad in (["nothing=1"], ["stand13=1"], ["avoid=1,2"], ["cell"]):
        try:
            drive.parse_opts(bad)
            raise AssertionError("a bad driver option was taken: %s" % bad)
        except ValueError:
            pass
