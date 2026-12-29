"""Check how scripts select a campaign difficulty, how the game remembers it and how the run reports it."""
import argparse
import json
import os
import struct

from harness import folders, outcome, report, script_copy
from tests.common import capture, check, check_rejected, line, refused, scratch, script_text

BY_SECONDS = ("campaign-timed", "campaign-slow", "tutorial")        # timed scripts used in these checks
INDEXED_DIFFICULTIES = tuple(enumerate(script_copy.DIFFICULTIES))


def for_difficulty(text):
    """The lines of a script that are for the difficulty screen."""
    return [l for l in text.split("\n") if script_copy.DIFFICULTY_LINE in l.partition("#")[2]]


@check
def difficulty_by_its_screen():
    """A script that waits for the screen selects the requested row directly, whatever the initial focus."""
    text = script_text("campaign")
    for goal, name in INDEXED_DIFFICULTIES:
        for opens, _ in INDEXED_DIFFICULTIES:
            got = script_copy.with_difficulty(text, name, opens)
            row = str(goal + 1)
            assert [l.split()[:3] for l in for_difficulty(got)] == [
                ["screen:0xc", "focus", row], ["screen:0xc:" + row, "tap", "a-button"]], got
            assert (got == text) == (name == "normal") and got.count("\n") == text.count("\n"), name


def find_timed_choice(text, name, opens=script_copy.DIFFICULTY_DEFAULT):
    """Return the script lines for difficulty NAME and the new index of the original difficulty press."""
    press = for_difficulty(text)[0]
    lines = script_copy.with_difficulty(text, name, opens).split("\n")
    return lines, lines.index(press)


@check
def difficulty_by_taps():
    """Timed scripts move from the default difficulty, normal, with direction pad taps one second apart.
    Selecting normal needs no taps."""
    for script in BY_SECONDS:
        text = script_text(script)
        assert script_copy.with_difficulty(text, "normal") == text
        for name, way, n in (("easy", "dpad-up", 1), ("heroic", "dpad-down", 1), ("legendary", "dpad-down", 2)):
            got, i = find_timed_choice(text, name)
            first = float(got[i].split()[0]) - script_copy.DIFFICULTY_LEAD
            assert len(got) == len(text.split("\n")) + n
            for k, words in enumerate(l.split() for l in got[i - n:i]):
                assert float(words[0]) == first + k and words[1:3] == ["tap", way], words


@check
def difficulty_from_the_one_chosen_last():
    """The screen opens on the difficulty chosen last: the taps go from there to the one asked for."""
    for script in BY_SECONDS:
        text = script_text(script)
        for opens, _ in INDEXED_DIFFICULTIES:
            for goal, name in INDEXED_DIFFICULTIES:
                got, i = find_timed_choice(text, name, opens)
                taps = got[i - abs(goal - opens):i]
                at = opens + sum({"dpad-up": -1, "dpad-down": 1}[l.split()[2]] for l in taps)
                assert at == goal and len(got) == len(text.split("\n")) + len(taps), (opens, name, taps)


@check
def difficulty_refused():
    """Check that with_difficulty rejects an unknown difficulty and a request to change the difficulty
    in a script with no difficulty screen.
    Check that run.py rejects a difficulty request without a script."""
    bad = (("1 press a-button 8  # the title\n", "easy"), ("180 press a-button  # choose difficulty\n", "hard"))
    check_rejected(lambda pair: script_copy.with_difficulty(*pair), bad)
    refused(["--name", "none", "--out", os.path.join(scratch(), "difficulty"), "--dry-run", "--difficulty", "easy"])


class KeptCache:
    """A kept cache with made-up preferences of the game."""

    def __init__(self, name):
        self.out = os.path.join(scratch(), name)
        self.folder = os.path.join(self.out, "cache", "remembers")
        os.makedirs(os.path.join(self.folder, "z"))

    def write(self, where, difficulty, size=folders.PREFERENCES_SIZE):
        data = bytearray(size)
        struct.pack_into("<i", data, folders.PREFERENCES_DIFFICULTY, difficulty)
        with open(os.path.join(self.folder, *where), "wb") as f:
            f.write(data)

    def opens_on(self, **given):
        """Estimate the zero-based difficulty index the next run opens on with these options."""
        options = dict(out=self.out, cache="remembers", saves_from=None, forget_preferences=False,
                       freeze_preferences=False)
        return folders.remembered_difficulty(argparse.Namespace(**dict(options, **given)))


ON_Z, FROZEN = ("z", "Preferences.dat"), ("preferences.kept",)


@check
def difficulty_a_kept_cache_remembers():
    """Check that the run estimates the opening difficulty from the saved value, clamped to 0 through 3.
    Missing preferences or a file of the wrong size give normal. The run skips the version and signature checks.
    Check which file the run uses when it forgets or freezes the
    preferences or starts from kept saves."""
    cache = KeptCache("remembered")
    assert cache.opens_on() == 1 and cache.opens_on(cache=None) == 1
    for value, want in ((0, 0), (1, 1), (2, 2), (3, 3), (9, 3), (-4, 0)):
        cache.write(ON_Z, value)
        assert cache.opens_on() == want, value
    cache.write(ON_Z, 3)
    assert cache.opens_on(forget_preferences=True) == 1 and cache.opens_on(saves_from="kept") == 1
    assert cache.opens_on(freeze_preferences=True) == 3
    assert cache.opens_on(saves_from="kept", freeze_preferences=True) == 3
    cache.write(FROZEN, 2)
    assert cache.opens_on() == 3 and cache.opens_on(freeze_preferences=True) == 2
    frozen = os.path.join(cache.folder, *FROZEN)
    os.rename(frozen, frozen + ".old")
    os.symlink(frozen + ".old", frozen)
    assert cache.opens_on(freeze_preferences=True) == 3, "ignore a link to a saved copy"
    cache.write(ON_Z, 3, folders.PREFERENCES_SIZE - 8)
    assert cache.opens_on() == 1, "a file the game would not take"


def dry(out, name, *words):
    """A dry run on a difficulty: (its settings, its command's words)."""
    code, text = capture(["--name", name, "--seconds", "90", "--out", out, "--dry-run"] + list(words))
    assert code == 0, text
    return json.loads(line(text, "settings: ")), line(text, "command: ").split()


@check
def difficulty_in_a_dry_run():
    """The run plays its own copy of the script, with a driver or without one; a dry run writes none."""
    out = os.path.join(scratch(), "difficulty-dry")
    settings, words = dry(out, "plain", "--script", "campaign", "--difficulty", "legendary")
    copy = os.path.join(out, "plain", "script.txt")
    assert settings["difficulty"] == "legendary" and words[words.index("--pad-script") + 1] == copy
    assert not os.path.exists(copy), "a dry run writes no file"
    settings, _ = dry(out, "driven", "--script", "tutorial", "--drive", "--difficulty", "easy")
    assert settings["difficulty"] == "easy"


@check
def difficulty_told_in_the_report():
    """The report names the estimated opening difficulty if it differs from normal.
    It flags a difference between the difficulty the driver records and the one requested."""
    cache = KeptCache("told")
    cache.write(ON_Z, 3)
    settings, _ = dry(cache.out, "told", "--script", "tutorial", "--cache", "remembers", "--difficulty", "easy")
    assert settings["difficulty_opens"] == 3
    settings["drive"] = {"opts": []}
    text = report.report_text(settings, {"difficulty_played": 3, "driver": []}, [])
    assert "NOT the one asked for (easy)" in text and "opens on legendary" in text, text
    assert "NOT the one" not in report.report_text(settings, {"difficulty_played": 0, "driver": []}, [])


@check
def difficulty_the_game_played():
    """outcome.played_difficulty gives the difficulty that the driver read last before a level's play began: not the
    menus' (normal), nor one read during play. It gives None where no play began."""
    log = os.path.join(scratch(), "difficulty.log")
    reads = "%s: the game's difficulty reads %d (0 easy, ...)"
    menus, chosen = reads % ("0.2 s tick 0", 1), reads % ("189.0 s tick 4", 3)
    begins, later = "669.1 s: the play begins (tick 1, was 7064)", reads % ("700.0 s tick 9", 1)
    for lines, want in (([], None), ([menus], None), ([menus, chosen, begins, later], 3)):
        with open(log, "w") as f:
            f.write("".join("drive: %s\n" % l for l in lines))
        assert outcome.played_difficulty(log) == want, (lines, want)
