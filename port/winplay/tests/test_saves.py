"""Test saves, resumes and profile copies, and check the campaign's way files.

Start with level_saves for the save cycle and level_kept_files for the levels and rules in the way files."""

import os

from winplay import paths, session
from winplay.player import saves, view, way_files
from winplay.tests.support import HERE, check, put_back, scratch_folder
from winplay.tests.worlds import TICKS_PER_SECOND, level_report_text
from winplay.tests.level_worlds import LevelWorld, SaveWorld, answer_of, level_world_run


def save_run(at=(12,), limit=700.0, ask=None, resume=None, **world):
    """Run SaveWorld with saves requested before the volumes in at or by the file ask.
    Set resume to the way file's trigger volume count to start from a save.
    Return the world, the view answer and the volume numbers passed to the stand-in copier (None for a file request)."""
    copies, answer = [], None
    original_init = view.ViewAnswer.__init__

    def record_save(volume):
        """Record the request and return the profile name and file count for this save."""
        copies.append(volume)
        return "stand-in-%s" % volume, 2

    class World(SaveWorld):
        def __init__(self, *a, **k):
            SaveWorld.__init__(self, *a, **dict(k, **world))

        def read(self):
            SaveWorld.read(self)
            if answer is not None and answer.level.keep_saves is None:
                answer.level.save_at, answer.level.save_ask = set(at), ask
                answer.level.keep_saves = record_save
                if resume is not None:
                    answer.phase = "waiting"

    def init_and_keep(self, *a, **k):
        """Keep the view answer so World.read can install the save requests when play begins."""
        nonlocal answer
        original_init(self, *a, **k)
        self.resume = resume
        answer = self

    with put_back():
        view.ViewAnswer.__init__ = init_and_keep
        w, a = level_world_run(limit=limit, kind=World)
    return w, a, copies


@check
def level_saves():
    """Before approaching a --save-at volume, save and quit, copy the profile drives and resume through the menus.
    The return to the checkpoint is noted as a save, not as a set back. Also check the retry limit for an ignored quit
    and a save requested by file."""
    w, a, copies = save_run()
    s = a.level.summary()
    made = s["saves"][0]
    assert w.passed_waits() == [9, 12] and w.quits == 1 and copies == [12] and not s["set back"] and \
        len(s["saves"]) == 1 and made["kept as"] == "stand-in-12" and made["files"] == 2 and \
        made["to"] < made["game time"] and made["why"] is None, (w.passed, copies, s["saves"])
    text = level_report_text(s, a.level.rows)
    assert "The game was saved and quit at" in text and "kept as stand-in-12 (2 files)" in text, text
    w2, a2, copies = save_run(deaf=saves.SAVE_TRIES)
    left = a2.level.summary()["saves"][0]
    assert w2.passed_waits() == [9, 12] and w2.quits == saves.SAVE_TRIES and "not left" in left["why"] and \
        not copies, (w2.passed, w2.quits, left)
    with scratch_folder(prefix="winplay-ask-") as folder:
        ask = os.path.join(folder, session.SAVE_ASK)
        open(ask, "w").close()
        w3, a3, copies = save_run(at=(), ask=ask)
        assert not os.path.exists(ask) and copies == [None] and w3.passed_waits() == [9, 12] and \
            a3.level.summary()["saves"][0]["volume"] is None, (copies, w3.passed, a3.level.saves)
    return "saved before volume 12 at %.0f s, on again at %.0f s, 12 passed at %.0f s" % (
        made["run second"], made["went on at"], w.passed[1][1])


@check
def level_save_fresh():
    """Keep a save request pending while the checkpoint is too old. Honour it once at the first fresh checkpoint."""
    lv = answer_of(LevelWorld([0.0, 0.0, 1.6], {}, (9,)))
    lv.save_at = {33}

    def due(checkpoint, now, volume):
        lv.watch_value = lambda spec: checkpoint if spec == saves.SAVE_CHECKPOINT else None
        lv.scripts.game_time = lambda: now
        return lv.save_due(volume)
    old = 1000 + saves.SAVE_AGE
    told = [due(1000, old + TICKS_PER_SECOND, 20), due(1000, old + TICKS_PER_SECOND, 33),
            due(1000, old + 2 * TICKS_PER_SECOND, 53),
            due(5000, 5100, 37), due(5000, 5100, 38)]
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
    """Checks how early --saves-from starts playing the saved level. Play begins no earlier than the level's
    arrival if the trigger volume count matches the way file's, or RESUME_OTHER seconds later if it differs.
    The menus alone never start play."""
    for resume, begins in ((30, 60.0), (31, 60.0 + view.RESUME_OTHER)):
        w, a, _ = save_run(at=(), resume=resume, menu=60.0)
        first = a.level.hops[0]["read at"]
        assert w.passed_waits() == [9, 12] and a.phase == "level" and a.level.problem is None and first >= begins and \
            not a.level.backs, (resume, w.passed, a.phase, a.level.problem, first)
    _, a, _ = save_run(at=(), resume=31, menu=1000.0, limit=120.0)
    assert a.phase == "waiting" and not a.level.hops, a.phase


@check
def level_kept_files():
    """Check that each way file parses and names a distinct level. In files with goals, the rules below
    must refer to a way, goal or flight. Every flight needs a boarding point and every cut needs a blade."""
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
