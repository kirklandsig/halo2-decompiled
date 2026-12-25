"""port/winplay/tests/test_saves.py: saves asked for on the way, and which of the game's files are kept."""

import os

from winplay import paths, player_report, session
from winplay.player import saves, view, way_files
from winplay.tests.support import HERE, check, put_back, scratch_folder
from winplay.tests.level_worlds import LevelWorld, SaveWorld, answer_of, level_world_run


def save_run(at=(12,), limit=700.0, ask=None, resume=None, **world):
    """A SaveWorld played with saves before the volumes AT, or when the file ASK is there; or begun from a save (RESUME: the
    count of volumes of the way file's level): the world, the view answer, the names of the copies made."""
    copies, answers, begin = [], [], view.ViewAnswer.__init__

    class World(SaveWorld):
        def __init__(self, *a, **k):
            SaveWorld.__init__(self, *a, **dict(k, **world))

        def read(self):
            SaveWorld.read(self)
            answer = answers[-1] if answers else None
            if answer is not None and answer.level.keep_saves is None:
                answer.level.save_at, answer.level.save_ask = set(at), ask
                answer.level.keep_saves = lambda v: copies.append(v) or ("stand-in-%s" % v, 2)
                if resume is not None:
                    answer.phase = "waiting"

    def noted(self, *a, **k):
        begin(self, *a, **k)
        self.resume = resume
        answers.append(self)
    with put_back():
        view.ViewAnswer.__init__ = noted
        w, a = level_world_run(limit=limit, kind=World)
    return w, a, copies


@check
def level_saves():
    """Before the wait of a volume of --save-at is gone for the answer saves and quits the game through its pause screen,
    copies the profile's drives, goes back in by the menus and walks on, with no set back counted; a quit that does nothing
    is tried again, then left; and a file asks for one."""
    w, a, copies = save_run()
    s = a.level.summary()
    made = s["saves"][0]
    assert [p[0] for p in w.passed] == [9, 12] and w.quits == 1 and copies == [12] and not s["set back"] and \
        len(s["saves"]) == 1 and made["kept as"] == "stand-in-12" and made["files"] == 2 and \
        made["to"] < made["game time"] and made["why"] is None, (w.passed, copies, s["saves"])
    text = "\n".join(player_report.level_text(dict(s, rows=a.level.rows)))
    assert "The game was saved and quit at" in text and "kept as stand-in-12 (2 files)" in text, text
    w2, a2, copies = save_run(deaf=9)
    left = a2.level.summary()["saves"][0]
    assert [p[0] for p in w2.passed] == [9, 12] and w2.quits == saves.SAVE_TRIES and "not left" in left["why"] and \
        not copies, (w2.passed, w2.quits, left)
    with scratch_folder(prefix="winplay-ask-") as folder:
        ask = os.path.join(folder, session.SAVE_ASK)
        open(ask, "w").close()
        w3, a3, copies = save_run(at=(), ask=ask)
        assert not os.path.exists(ask) and copies == [None] and [p[0] for p in w3.passed] == [9, 12] and \
            a3.level.summary()["saves"][0]["volume"] is None, (copies, w3.passed, a3.level.saves)
    return "saved before volume 12 at %.0f s, on again at %.0f s, 12 passed at %.0f s" % (
        made["run second"], made["went on at"], w.passed[1][1])


@check
def level_save_fresh():
    """A save whose checkpoint is old waits for the first goal with a fresh one, and none is made without one."""
    lv = answer_of(LevelWorld([0.0, 0.0, 1.6], {}, (9,)))
    lv.save_at = {33}

    def due(checkpoint, now, volume):
        lv.watch_value = lambda spec: checkpoint if spec == saves.SAVE_CHECKPOINT else None
        lv.scripts.game_time = lambda: now
        return lv.save_due(volume)
    old = 1000 + saves.SAVE_AGE
    told = [due(1000, old + 30, 20), due(1000, old + 30, 33), due(1000, old + 60, 53), due(5000, 5100, 37), due(5000, 5100, 38)]
    assert told == [False, False, False, True, False] and any(
        "the save before volume 33 waits: the game's newest checkpoint is 31 s old" in r["what"] for r in lv.rows), told


@check
def saves_copied():
    """The copy of the saves: the profile's drives and no other, in place of an older copy."""
    with scratch_folder(prefix="winplay-ask-") as folder:
        root, kept = os.path.join(folder, "root"), os.path.join(folder, "kept")
        for path in ("root/u/a", "root/t/b/c", "root/z/d", "kept/u/old"):
            os.makedirs(os.path.dirname(os.path.join(folder, path)), exist_ok=True)
            open(os.path.join(folder, path), "w").close()
        assert paths.load_play().copy_saves(root, kept) == 2 and sorted(os.listdir(kept)) == ["t", "u"] and \
            os.listdir(os.path.join(kept, "u")) == ["a"], os.listdir(kept)


@check
def level_from_save():
    """A run from such a copy (--saves-from) begins the level answer as soon as that level is there, or, for a save of a level
    other than the way file's (30 trigger volumes, the file's 31), once it has been there a while; the menus alone (3) begin
    nothing."""
    for resume, begins in ((30, 60.0), (31, 60.0 + view.RESUME_OTHER)):
        w, a, _ = save_run(at=(), resume=resume, menu=60.0)
        first = a.level.hops[0]["read at"]
        assert [p[0] for p in w.passed] == [9, 12] and a.phase == "level" and a.level.problem is None and first >= begins and \
            not a.level.backs, (resume, w.passed, a.phase, a.level.problem, first)
    _, a, _ = save_run(at=(), resume=31, menu=1000.0, limit=120.0)
    assert a.phase == "waiting" and not a.level.hops, a.phase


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
