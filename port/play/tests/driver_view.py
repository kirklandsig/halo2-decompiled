"""The view outside a fight, the game's pace, and how often the driver looks."""
import os

from driver.levels import level3
from tests.common import AHEAD, ORIGIN, Skip, check, facing, fighter, load_drive


def pushes(sent):
    """The pushes of the look stick among the lines, as (side, up)."""
    return [tuple(map(float, l.split()[3:5])) for l in sent if " stick right " in l and not l.endswith(" 0 0")]


@check
def view_faces_the_way():
    """The walk turns the view its own way from goal 46 on, then goes: not before that goal, nor when the view is near
    it, and by three pushes at the most. Before a jump, close, to within 5 degrees, by up to six."""
    d, sent, _ = fighter([])
    assert not d.face((-5.0, 0.0), ORIGIN, AHEAD, 100) and not sent
    d.s["goal"] = level3.GOALS.index(2)
    assert not d.face((5.0, 3.0), ORIGIN, AHEAD, 100) and not sent
    assert d.face((-5.0, 0.5), ORIGIN, AHEAD, 100) and pushes(sent)[0][0] < -0.9, sent
    n = d.s["turn"]["n"]
    assert d.face((-5.0, 0.5), ORIGIN, facing(20), 101) and len(sent) == 2                      # (still turning)
    assert not d.face((-5.0, 0.5), ORIGIN, facing(150), 102 + n) and d.s["faced"] == 0
    assert [d.face((-5.0, 0.5), ORIGIN, AHEAD, 1000 + 100 * k) for k in range(4)] == [True] * 3 + [False]
    assert d.face((5.0, 0.0), ORIGIN, facing(0, 40), 2000) and pushes(sent)[-1][1] < -0.3, sent[-2:]
    for off, close, turned in ((-9, False, 0), (4, True, 0), (-9, True, 6)):
        d, sent, _ = fighter([])
        d.s["goal"] = level3.GOALS.index(39)
        assert [d.face((5.0, 0.0), ORIGIN, facing(off), 1000 + 100 * k, close) for k in range(7)] == [True] * turned + [
                False] * (7 - turned), off


@check
def view_on_the_floor():
    """In a long stand the view goes down once, and level again before the walk; not within 300 ticks of a hit.
    On the walk before the face goal it is down with no enemy within 12, level with one within 9, and no step
    is made while it turns."""
    d, sent, log = fighter([])
    d.rest(facing(0, 0), 1000)
    assert len(sent) == 2 and pushes(sent)[0][1] < -0.9, sent
    d.rest(facing(0, -30), 1001)
    assert len(sent) == 2
    d.rest(facing(0, -65), 1017)
    assert len(sent) == 2 and "tilted from 0 to -65 degrees (wanted -60) in 17 ticks and 1 pushes" in log[-1], log
    d.rest(facing(0, -65), 1030)
    assert len(sent) == 2 and d.s["rested"]
    assert not d.risen(facing(0, -65), 1040) and pushes(sent)[1][1] > 0.9, sent
    # (too far: put right by the next)
    assert not d.risen(facing(0, 35), 1060) and pushes(sent)[2][1] < -0.3, sent
    assert d.risen(facing(0, 2), 1070) and d.risen(facing(0, 2), 1080) and len(sent) == 6, sent
    d.s["hit_at"] = 1100
    d.rest(facing(0, 0), 1200)
    assert len(sent) == 6, sent
    d, sent, _ = fighter([(40, 6, 3, (11.0, 0.0, 0.0))])
    assert not d.quiet(ORIGIN, facing(0, 0), 1000) and not sent
    d.s["actors"] = [(40, 6, 3, (13.0, 0.0, 0.0)), (41, 2, 2, (3.0, 0.0, 0.0))]
    assert d.quiet(ORIGIN, facing(0, 0), 1010) and pushes(sent)[0][1] < 0.0, sent
    assert not d.quiet(ORIGIN, facing(0, -65), 1030) and len(sent) == 2
    d.s["actors"] = [(40, 6, 3, (8.0, 0.0, 0.0))]
    assert d.quiet(ORIGIN, facing(0, -65), 1040) and pushes(sent)[1][1] > 0.0, sent
    assert not d.quiet(ORIGIN, facing(0, 3), 1060) and "rested" not in d.s
    d.s["goal"], d.s["actors"] = level3.GOALS.index(46), []
    assert not d.quiet(ORIGIN, facing(0, 3), 1300) and len(sent) == 4, sent


@check
def view_after_a_set_back():
    """A push down that was made in a later game time, the level set back since, is made again."""
    d, sent, _ = fighter([])
    d.rest(facing(0, 0), 5000)
    d.rest(facing(0, 0), 1000)
    assert len(pushes(sent)) == 2 and d.s["tilt"]["t0"] == 1000 and d.s["tilt"]["k"] == 1, sent


@check
def view_pace():
    """The game's pace over the last seconds of the run, after a stall over the last one alone; 8
    where it is not known."""
    d, _, _ = fighter([])
    assert d.ticks_a_second() == 8.0
    d.s["pace"] = [(10.0 + k, 1000 + 30 * k) for k in range(6)]
    assert d.ticks_a_second() == 30.0
    steps = [(10.0 + 0.25 * k, 1000 + 7 * k) for k in range(40)]
    last, tick = steps[-1]
    d.s["pace"] = steps + [(last + 5.0, tick + 9)]
    assert d.ticks_a_second() < 28.0
    d.s["pace"] += [(last + 5.0 + 0.25 * k, tick + 9 + 7 * k) for k in range(1, 6)]
    assert d.ticks_a_second() == 28.0


@check
def slow_view_is_told():
    """A view that is slow to draw: its direction and the threads' times go to the log, the same again 20 seconds later,
    then it is turned away."""
    drive, logs, sent = load_drive(), [], []
    d = drive.Driver(sent.extend, lambda: "", logs.append, [], drive.parse_opts([]))
    d.pid = os.getpid()
    if not d.thread_times():
        raise Skip("no times of threads on this system")
    for k in range(12):
        d.pace(100.0 + 5.0 * k, 1000 + k, (1.0, 2.0, 3.0), (0.0, 1.0, 0.0))
        assert bool(sent) == (k >= 8), (k, logs, sent)
    for words, l in zip(("a slow view", "waited", "turned away"), logs):
        assert words in l, logs
    assert "facing 90.0 degrees round" in logs[0], logs


@check
def slow_view_is_turned_away():
    """Once in 30 seconds; not in a game at its usual pace, nor for the ticks lost by a set back."""
    drive, sent = load_drive(), []
    d = drive.Driver(sent.extend, lambda: "", lambda t: None, [], drive.parse_opts([]))
    assert not any(d.pace(100.0 + k, 5000 + 10 * k) for k in range(40)) and not sent
    turned = [d.pace(140.0 + k, 5400 + k) for k in range(50)]
    assert turned.count(True) == 2 and turned.index(True) >= 14, turned
    assert sent == ["+0 stick right 0.75 0", "+12t stick right 0 0"] * 2, sent
    assert not any(d.pace(300.0 + k, 9000 + 20 * k - (300 if k >= 10 else 0)) for k in range(24))


@check
def sampling_interval():
    """The run's own interval in a fight and soon after a hit, a second otherwise, or 10 of the game's ticks at its
    pace; in a fight 4 of them at the least, 0.4 s at the most."""
    drive = load_drive()
    d = drive.Driver(lambda l: None, lambda: "", lambda t: None)
    d.sampler = type("Sampler", (), {"every": 0.5})()
    for state, tick, want in (({}, 100, 1.0), ({"fight": {"on": True}}, 200, 0.5), ({"fight": {}}, 300, 1.0),
                               ({"hit_at": 290}, 400, 0.5), ({"hit_at": 290}, 500, 1.0), ({}, None, 1.0)):
        d.s.update(state)
        d.sample_rate(tick)
        assert d.sampler.every == want, (state, tick, d.sampler.every)
    # (or 10 of the game's ticks at its pace, never under the run's own interval)
    for pace, own, want in ((30, 0.12, 1.0 / 3.0), (5, 0.12, 1.0), (60, 0.25, 0.25)):
        d = drive.Driver(lambda l: None, lambda: "", lambda t: None, [], drive.parse_opts([]))
        d.sampler = type("Sampler", (), {"every": own})()
        d.s["pace"] = [(k * 0.5, int(k * 0.5 * pace)) for k in range(10)]
        d.sample_rate(500)
        assert abs(d.sampler.every - want) < 0.02, (pace, own, d.sampler.every)
    # (and in a fight 4 of its ticks at the least, 0.4 s at the most; its own interval while the pace is unread)
    for pace, want in ((40, 0.12), (30, 4.0 / 30.0), (16, 0.25), (3, 0.4), (None, 0.12)):
        d = drive.Driver(lambda l: None, lambda: "", lambda t: None, [], drive.parse_opts([]))
        d.sampler = type("Sampler", (), {"every": 0.12})()
        d.s["fight"] = {"on": True}
        if pace:
            d.s["pace"] = [(k * 0.5, int(k * 0.5 * pace)) for k in range(10)]
        d.sample_rate(500)
        assert abs(d.sampler.every - want) < 0.02, (pace, d.sampler.every)
