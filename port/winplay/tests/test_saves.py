"""port/winplay/tests/test_saves.py: saves asked for on the way, and which of the game's files are kept."""

import os

from winplay import paths, player_report, session
from winplay.player import saves, view, way_files
from winplay.tests.support import HERE, check, put_back, scratch_folder
from winplay.tests.level_worlds import SaveWorld, level_world_run


@check
def level_saves():
    """Before the wait of a volume of --save-at is gone for the answer saves and quits the game through its pause screen,
    copies the profile's drives, goes back in by the menus and walks on, with no set back counted; a quit that does nothing
    is tried again, then left; a file asks for one; and a run from such a copy (--saves-from) begins the level answer as soon
    as that level is there."""
    copies = []

    def go(at=(12,), limit=700.0, ask=None, resume=None, **world):
        made = []

        class World(SaveWorld):
            def __init__(self, *a, **k):
                SaveWorld.__init__(self, *a, **dict(k, **world))
                made.append(self)

            def read(self):
                SaveWorld.read(self)
                answer = answers[-1] if answers else None
                if answer is not None and answer.level.keep_saves is None:
                    answer.level.save_at, answer.level.save_ask = set(at), ask
                    answer.level.keep_saves = lambda v: copies.append(v) or ("stand-in-%s" % v, 2)
                    if resume is not None:
                        answer.phase = "waiting"
        answers = []
        begin = view.ViewAnswer.__init__

        def noted(self, *a, **k):
            begin(self, *a, **k)
            self.resume = resume
            answers.append(self)
        with put_back():
            view.ViewAnswer.__init__ = noted
            return level_world_run(limit=limit, kind=World)
    w, a = go()
    s = a.level.summary()
    assert [p[0] for p in w.passed] == [9, 12] and w.quits == 1 and copies == [12] and not s["set back"] and \
        len(s["saves"]) == 1 and s["saves"][0]["kept as"] == "stand-in-12" and s["saves"][0]["files"] == 2 and \
        s["saves"][0]["to"] < s["saves"][0]["game time"] and s["saves"][0]["why"] is None, (w.passed, copies, s["saves"])
    text = "\n".join(player_report.level_text(dict(s, rows=a.level.rows)))
    assert "The game was saved and quit at" in text and "kept as stand-in-12 (2 files)" in text, text
    # a save whose checkpoint is old waits for the first goal with a fresh one, and none is made without one
    ask_for = lambda old, now, vol: (lv.scripts.__class__, setattr(lv, "watch_value", lambda spec: old if spec == saves.SAVE_CHECKPOINT
                                                                   else None), setattr(lv, "scripts", type("S", (), {
                                                                       "game_time": lambda self: now})()), lv.save_due(vol))[-1]
    lv = a.level
    lv.saves, lv.save_at, lv.save_dues = [], {33}, []
    keep_scripts = lv.scripts
    told = [ask_for(1000, 1000 + saves.SAVE_AGE + 30, 20), ask_for(1000, 1000 + saves.SAVE_AGE + 30, 33),
            ask_for(1000, 1000 + saves.SAVE_AGE + 60, 53), ask_for(5000, 5100, 37), ask_for(5000, 5100, 38)]
    lv.scripts = keep_scripts
    assert told == [False, False, False, True, False] and any(
        "the save before volume 33 waits: the game's newest checkpoint is 31 s old" in r["what"] for r in lv.rows), told
    w2, a2 = go(deaf=9)
    s2 = a2.level.summary()["saves"]
    assert [p[0] for p in w2.passed] == [9, 12] and w2.quits == saves.SAVE_TRIES and "not left" in s2[0]["why"] and \
        copies == [12], (w2.passed, w2.quits, s2)
    with scratch_folder(prefix="winplay-ask-") as folder:
        ask = os.path.join(folder, session.SAVE_ASK)
        open(ask, "w").close()
        w3, a3 = go(at=(), ask=ask)
        assert not os.path.exists(ask) and copies == [12, None] and [p[0] for p in w3.passed] == [9, 12] and \
            a3.level.summary()["saves"][0]["volume"] is None, (copies, w3.passed, a3.level.saves)
        # the copy itself: the profile's drives and no other, in place of an older copy
        for path in ("root/u/a", "root/t/b/c", "root/z/d", "kept/u/old"):
            os.makedirs(os.path.dirname(os.path.join(folder, path)), exist_ok=True)
            open(os.path.join(folder, path), "w").close()
        assert paths.load_play().copy_saves(os.path.join(folder, "root"), os.path.join(folder, "kept")) == 2 and \
            sorted(os.listdir(os.path.join(folder, "kept"))) == ["t", "u"] and \
            os.listdir(os.path.join(folder, "kept", "u")) == ["a"], os.listdir(folder)
    w4, a4 = go(at=(), resume=30, menu=60.0)
    assert [p[0] for p in w4.passed] == [9, 12] and a4.phase == "level" and a4.level.problem is None and \
        a4.level.hops[0]["read at"] >= 60.0 and not a4.level.backs, (w4.passed, a4.phase, a4.level.problem)
    # A save of a level other than the way file's (30 trigger volumes, the file's 31): begun once that level has been there a
    # while; the menus (3) alone begin nothing
    w5, a5 = go(at=(), resume=31, menu=60.0)
    assert [p[0] for p in w5.passed] == [9, 12] and a5.phase == "level" and \
        a5.level.hops[0]["read at"] >= 60.0 + view.RESUME_OTHER, (w5.passed, a5.phase, a5.level.hops)
    w6, a6 = go(at=(), resume=31, menu=1000.0, limit=120.0)
    assert a6.phase == "waiting" and not a6.level.hops, a6.phase
    return "saved before volume 12 at %.0f s, on again at %.0f s, 12 passed at %.0f s; begun from a save: 9 from %.0f s" % (
        s["saves"][0]["run second"], s["saves"][0]["went on at"], w.passed[1][1], a4.level.hops[0]["read at"])


@check
def level_kept_files():
    """Every way file kept in ways/ reads, each for a level of its own; a volume that a rule names (a place to stand, edges,
    a wait too early, something to strike, a flight) is one the file leads to or has among its goals; and a flight has the
    place of its vehicle."""
    folder, levels, places = os.path.join(HERE, "ways"), {}, 0
    for name in sorted(n for n in os.listdir(folder) if n.endswith(".txt")):
        got = way_files.read_ways(os.path.join(folder, name))
        assert got["level"] is not None and got["level"] not in levels, (name, got["level"], levels)
        levels[got["level"]] = name
        known = set(got["ways"]) | {v for g in got.get("goals") or [] for v in g} | set(got["flies"])
        for rule in ("stands", "edges", "afters", "cuts", "blades", "flies", "boards", "holds"):
            lost = [v for v in got.get(rule) or () if v not in known]
            assert not lost or not got.get("goals"), (name, rule, lost)       # (without goals any volume may be asked for)
        assert set(got["flies"]) <= set(got["boards"]) and set(got["cuts"]) <= set(got["blades"]), name
        places += sum(len(q) for q in got["ways"].values())
    assert len(levels) >= 6, levels
    return "%d files, %d places" % (len(levels), places)
