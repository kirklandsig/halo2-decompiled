"""The view outside a fight, the game's pace, and how often the driver looks."""
import os

from driver.enemies import Actor
from driver.levels import level3
from driver.pace import PaceSample
from tests.common import AHEAD, ORIGIN, Skip, check, facing, fighter, load_drive


def pushes(sent):
    """The pushes of the look stick among the lines, as (side, up)."""
    return [tuple(map(float, l.split()[3:5])) for l in sent if " stick right " in l and not l.endswith(" 0 0")]


@check
def view_faces_the_way():
    """From goal 46 onward, turn toward the walking direction before moving if the view is far enough off.
    Allow three pushes, or six with close=True to align within 5 degrees before a jump."""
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
        assert [d.face((5.0, 0.0), ORIGIN, facing(off), 1000 + 100 * k, close)
                for k in range(7)] == [True] * turned + [False] * (7 - turned), off


@check
def view_on_the_floor():
    """At rest, look down once and level the view before walking. A hit delays looking down for 300 ticks.
    Before goal 46, look down while walking if enemies are more than about 12 units away. Look up when
    one comes within 9. Pause the walk while the view turns."""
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

    d, sent, _ = fighter([Actor(40, 6, 3, (11.0, 0.0, 0.0))])
    assert not d.quiet(ORIGIN, facing(0, 0), 1000) and not sent
    d.s["actors"] = [Actor(40, 6, 3, (13.0, 0.0, 0.0)), Actor(41, 2, 2, (3.0, 0.0, 0.0))]
    assert d.quiet(ORIGIN, facing(0, 0), 1010) and pushes(sent)[0][1] < 0.0, sent
    assert not d.quiet(ORIGIN, facing(0, -65), 1030) and len(sent) == 2
    d.s["actors"] = [Actor(40, 6, 3, (8.0, 0.0, 0.0))]
    assert d.quiet(ORIGIN, facing(0, -65), 1040) and pushes(sent)[1][1] > 0.0, sent
    assert not d.quiet(ORIGIN, facing(0, 3), 1060) and "rested" not in d.s
    d.s["goal"], d.s["actors"] = level3.GOALS.index(46), []
    assert not d.quiet(ORIGIN, facing(0, 3), 1300) and len(sent) == 4, sent


@check
def view_after_a_set_back():
    """When the game returns to an earlier tick, start the downward turn again."""
    d, sent, _ = fighter([])
    d.rest(facing(0, 0), 5000)
    d.rest(facing(0, 0), 1000)
    assert len(pushes(sent)) == 2 and d.s["tilt"]["t0"] == 1000 and d.s["tilt"]["k"] == 1, sent


@check
def view_pace():
    """Use the faster of the one-second and four-second tick rates so a stall soon stops affecting the
    estimate. With no usable readings, assume 8 ticks per second."""
    d, _, _ = fighter([])
    assert d.ticks_a_second() == 8.0
    d.s["pace_samples"] = [PaceSample(10.0 + k, 1000 + 30 * k) for k in range(6)]
    assert d.ticks_a_second() == 30.0
    steps = [PaceSample(10.0 + 0.25 * k, 1000 + 7 * k) for k in range(40)]
    last, tick = steps[-1]
    d.s["pace_samples"] = steps + [PaceSample(last + 5.0, tick + 9)]
    assert d.ticks_a_second() < 28.0
    d.s["pace_samples"] += [PaceSample(last + 5.0 + 0.25 * k, tick + 9 + 7 * k) for k in range(1, 6)]
    assert d.ticks_a_second() == 28.0


@check
def stale_view_samples():
    """A set back cancels an unfinished tilt. A slow view older than a minute needs a fresh measurement."""
    d, sent, logs = fighter([])
    assert d.tilt(-60.0, AHEAD, 500)
    assert not d.tilt(0.0, AHEAD, 400) and "tilt" not in d.s and not logs
    assert len(sent) == 2
    d.pid = 1
    d.thread_times = lambda: {"game": (4.0, 1.0)}
    for second in (10.0, 71.0):
        assert not d.slow_view(second, 500, 1.0, ORIGIN, AHEAD)
        assert d.s["slow"]["at"] == second and "a slow view" in logs[-1]
    assert d.slow_view(91.0, 520, 1.0, ORIGIN, AHEAD) and "slow" not in d.s


@check
def slow_view_is_told():
    """Log the slow view's direction and read the thread times. After 20 seconds, log how long the threads
    ran and waited, then turn the view away."""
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
    """Sample more often during a fight, soon after a hit or while the unit runs for it. The run's configured interval is always the
    shortest allowed, even when it exceeds the usual limit for a fight."""
    drive = load_drive()
    d = drive.Driver(lambda l: None, lambda: "", lambda t: None)
    d.sampler = type("Sampler", (), {"every": 0.5})()
    for state, tick, want in (({}, 100, 1.0), ({"fight": {"on": True}}, 200, 0.5), ({"fight": {}}, 300, 1.0),
                               ({"hit_at": 290}, 400, 0.5), ({"hit_at": 290}, 500, 1.0), ({}, None, 1.0),
                               ({"rush": 600}, 600, 0.5)):
        d.s.update(state)
        d.sample_rate(tick)
        assert d.sampler.every == want, (state, tick, d.sampler.every)
    # Outside a fight, aim for 10 game ticks between samples, capped at one second.
    for pace, own, want in ((30, 0.12, 1.0 / 3.0), (5, 0.12, 1.0), (60, 0.25, 0.25)):
        d = drive.Driver(lambda l: None, lambda: "", lambda t: None, [], drive.parse_opts([]))
        d.sampler = type("Sampler", (), {"every": own})()
        d.s["pace_samples"] = [PaceSample(k * 0.5, int(k * 0.5 * pace)) for k in range(10)]
        d.sample_rate(500)
        assert abs(d.sampler.every - want) < 0.02, (pace, own, d.sampler.every)
    # In a fight, aim for 4 ticks, capped at 0.4 seconds. Use the configured interval until the first pace sample.
    for pace, want in ((40, 0.12), (30, 4.0 / 30.0), (16, 0.25), (3, 0.4), (None, 0.12)):
        d = drive.Driver(lambda l: None, lambda: "", lambda t: None, [], drive.parse_opts([]))
        d.sampler = type("Sampler", (), {"every": 0.12})()
        d.s["fight"] = {"on": True}
        if pace:
            d.s["pace_samples"] = [PaceSample(k * 0.5, int(k * 0.5 * pace)) for k in range(10)]
        d.sample_rate(500)
        assert abs(d.sampler.every - want) < 0.02, (pace, d.sampler.every)
