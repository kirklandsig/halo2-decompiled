"""Check how the driver navigates menus for one or more players and skips films that accept a button press.
Start with menus_by_their_screens for single-player navigation. The shared campaign tests start
at shared_menus. The film tests start at film_told_by_its_flags."""
import json
import os
import re

from driver import menus, watches
from driver.levels import level7
from driver.menus import DIFFICULTIES, KEYBOARD, LEVEL_LIST, MAIN_MENU, NEW_PROFILE, PROFILES, SIGN_IN, TITLE
from driver.pace import TICKS_PER_SECOND
from harness import script_copy
from tests.common import a_driver, capture, check, check_bad_options, line, load_drive, scratch, script_text
from tests.menu_worlds import (A, B, FIFTH_FOCUS, FIFTH_SCREEN, FIRST_MENU_TICK, QUESTION, START, Screens,
                               SharedScreens, SlowScreens)

OPTIONS = 0xda              # the campaign's options
# Each screen gives its ID, opening row, requested row (None accepts any row), row count and button to advance.
AT_TITLE, NEW, NAME = (TITLE, 0, None, 1, START), (PROFILES, 1, 0, 3, A), (KEYBOARD, 0, None, 1, START)
AT_LEVELS, AT_DIFFICULTY = (LEVEL_LIST, 0, None, 9, A), (DIFFICULTIES, 1, 0, 4, A)
AT_MAIN, AT_MAIN_ROW_3 = (MAIN_MENU, 0, 0, 5, A), (MAIN_MENU, 3, 0, 5, A)
GOES_ON, TO_LEVELS = (OPTIONS, 0, 0, 2, A), (OPTIONS, 0, 1, 2, A)
NEW_WAY = [AT_TITLE, NEW, NAME, AT_MAIN_ROW_3, GOES_ON, AT_LEVELS, AT_DIFFICULTY]


@check
def menu_lines_cut():
    """Comment out menu commands identified by their comments, preserving line numbers. Leave relative
    times and stick movements alone."""
    for name, way in script_copy.MENU_SCRIPTS.items():
        text = script_text(name)
        cut, n = script_copy.menu_cut(text)
        assert n >= 5 and cut.count("\n") == text.count("\n") and way in menus.MENU_WAYS, name
        for a, b in zip(text.split("\n"), cut.split("\n")):
            assert a == b or b == "# by its screen: " + a and re.match(r"\d|screen:|maybe:", a), (name, a, b)
        left = re.compile(r"[^#\s]\S* +(press|tap|focus) .*(screen|menu|profile|options|level|difficulty|spare)")
        assert not any(left.match(l) for l in cut.split("\n")), name
    text = "+4 tap a-button  # main menu\n5 stick left 0 1 # spare\n"
    assert script_copy.menu_cut(text) == (text, 0)


@check
def menu_option():
    """For a script in MENU_SCRIPTS, run.py tells the driver the way unless --menus timed or a menus= option
    says otherwise. The driver refuses an unknown way or difficulty."""
    out = os.path.join(scratch(), "menus-dry")
    for asked, option in (([], "menus=new:heroic"), (["--menus", "timed"], None),
                          (["--drive-opt", "menus=levels"], "menus=levels")):
        code, text = capture(["--script", "campaign", "--name", "m", "--out", out, "--drive", "--difficulty", "heroic",
                              "--dry-run"] + asked)
        given = json.loads(line(text, "settings: "))["drive"]["opts"]
        assert code == 0 and [o for o in given if o.startswith("menus=")] == ([option] if option else []), given
    drive = load_drive()
    check_bad_options(("menus=other", "menus=new:hard", "menus=:easy"))
    assert drive.parse_opts(["menus=saved"])["menus"] == "saved" and drive.parse_opts([])["menus"] == ""


@check
def menus_by_their_screens():
    """For a new profile, a kept one's saved game and its level list, move the focus to the requested row
    before selecting. Leave the level list on its opening row."""
    m = Screens("new:easy", NEW_WAY).play(200.0)
    assert m.done() and not m.wrong, (m.wrong, m.logs)
    assert m.presses(MAIN_MENU) == ["dpad-up"] * 3 + [A] and m.presses(DIFFICULTIES) == ["dpad-up", A], m.sent
    assert any("the campaign is on after 7 presses" in l for l in m.logs)
    m = Screens("saved", [AT_TITLE, (PROFILES, 0, 1, 2, A), AT_MAIN, GOES_ON]).play(200.0)
    assert m.done() and not m.wrong and m.presses(PROFILES) == ["dpad-down", A], m.sent
    m = Screens("levels:legendary", [AT_TITLE, (PROFILES, 1, 1, 2, A), AT_MAIN_ROW_3, TO_LEVELS,
                                     (LEVEL_LIST, 4, None, 9, A), (DIFFICULTIES, 1, 3, 4, A)]).play(200.0)
    assert m.done() and not m.wrong and m.presses(DIFFICULTIES) == ["dpad-down"] * 2 + [A], m.sent
    m = Screens("new", [AT_TITLE])
    m.d.o["menus"] = ""
    assert not m.play(60.0).sent, "a press without the option"


@check
def menus_back_from_a_new_profile():
    """If selecting a saved profile opens the name keyboard, press B to return to the title. On the next
    attempt, wait longer for the profile list to settle."""
    kept = (PROFILES, 1, 1, 2, A)
    screens = tuple("screen 0x%x," % screen for screen in (PROFILES, KEYBOARD))
    for way, after in (("saved", [AT_MAIN, GOES_ON]), ("levels:easy", [AT_MAIN, TO_LEVELS, AT_LEVELS])):
        m = Screens(way, [AT_TITLE, kept, (KEYBOARD, 0, None, 1, B), AT_TITLE, kept] + after).play(200.0)
        assert m.done() and not m.wrong, (m.wrong, m.logs)
        assert m.sent[1:5] == [(PROFILES, A), (KEYBOARD, B), (TITLE, START), (PROFILES, A)], m.sent
        pressed = [float(l.split()[1]) for l in m.logs if any(screen in l for screen in screens)]
        assert len(pressed) == 3 and pressed[2] - pressed[1] >= Screens.TRANSITION + menus.MENU_LATE, m.logs
        assert sum(", back:" in l for l in m.logs) == 1, m.logs


@check
def menus_press_again():
    """A press the game did not take is made again, not sooner than MENU_AGAIN."""
    m = Screens("new", [(MAIN_MENU, 0, 1, 5, A)])
    first_display = m.up
    m.play(first_display + menus.MENU_SHOWN + menus.MENU_AGAIN + 1.0)
    assert m.presses(MAIN_MENU) == [A, A] and any("again (2)" in l for l in m.logs), m.logs


@check
def menus_at_slow_frames():
    """Even at six seconds a frame, one press waits at a time and none lands on a screen it was not meant for.
    Without the wait for the last one they pile up. One the runtime never tells of is given up after MENU_LOST."""
    saved = [AT_TITLE, (PROFILES, 0, 1, 3, A), AT_MAIN, GOES_ON]
    for frame in (0.5, 2.6, 6.0):
        for way, screens in (("new:easy", NEW_WAY), ("saved", saved)):
            m = SlowScreens(way, screens, frame).play(900.0)
            assert m.done() and not m.wrong and m.most == 1, (frame, way, m.most, m.wrong, m.sent)
    m = SlowScreens("saved", saved[:2], 2.6)
    m.d.menu_taken = lambda *a: True
    assert m.play(120.0).most > 1, "without the wait the taps pile up"
    # (the next frame never comes, so the screen stays up and no press is ever reported)
    m = SlowScreens("new", [(MAIN_MENU, 0, 1, 5, A)], 1e9)
    m.shown = (False, MAIN_MENU, 0)
    m.play(menus.MENU_LOST + 30.0)
    assert [l for _, l in m.queue] == ["+0 tap a-button"] * 2, m.queue


# ---- the way of two to four players


@check
def shared_menus():
    """The way to a campaign for two: the second gamepad's own four presses, and the lobby switched to the campaign
    before its difficulty and its start."""
    for way, difficulty in (("shared", 1), ("shared:easy", 0), ("shared:legendary", 3)):
        m = SharedScreens(way).play()
        assert m.through() and m.difficulty_row == difficulty, (way, m.wrong, m.sent)
        assert m.players == {1, 2} and m.sec < 60.0, (way, m.wrong, m.sent)
        assert sum(pad == 2 for _, pad, _ in m.sent) == 4, m.sent


def each_press_lost(way, wanted, first=1, more=()):
    """Replay the menu sequence once per press from first onward, dropping that press. Check that each
    run still selects wanted, the pair (campaign level row, difficulty row)."""
    m = SharedScreens(way, more=more).play()
    for lost in range(first, len(m.sent) + 1):
        m = SharedScreens(way, lose=(lost,), more=more).play()
        assert m.through() and (m.level_row, m.difficulty_row) == wanted, (
            lost, m.level_row, m.difficulty_row, m.wrong, m.sent[-8:])


@check
def shared_menus_with_lost_presses():
    each_press_lost("shared:legendary", (0, 3))


@check
def shared_menus_for_three_and_four():
    """The other gamepads sign in one after the other, with new profiles or with kept ones."""
    for players in (3, 4):
        for way in ("shared:easy", "shared-kept:easy"):
            m = SharedScreens(way, more=["players=%d" % players]).play()
            assert m.through() and m.players == set(range(1, players + 1)), (way, players, m.wrong, m.sent)
            assert [pad for s, pad, _ in m.sent if s == SIGN_IN] == [*range(2, players + 1), 1], m.sent
            assert any("the campaign for %d is on" % players in l for l in m.logs), m.logs


@check
def shared_menus_to_a_later_level():
    """Another level than the first, by the lobby's own list: the one of the goal the run is to begin with."""
    for goal, level_row, way in ((1079, 1, "shared:easy"), (level7.GOALS[0], 4, "shared"), (6011, 6, "shared:easy"),
                                 ("down10a", 7, "shared"), (12048, 12, "shared:easy")):
        m = SharedScreens(way, more=["resume=%s" % goal]).play()
        assert m.through() and (m.level_row, m.difficulty_row) == (level_row, 0 if "easy" in way else 1), (
            goal, m.level_row, m.wrong)
    each_press_lost("shared:easy", (12, 0), first=10, more=["resume=12048"])
    assert [menus.shared_row(g) for g in (-1, 28, 5008, "over15")] == [None, 0, 5, 12]


@check
def shared_menus_with_kept_profiles():
    """Two kept profiles: each the list's second row, no name keyboard, none of the new profile's screens."""
    for more, level_row in (([], 0), (["resume=6011"], 6)):
        m = SharedScreens("shared-kept:easy", more=more).play()
        assert m.through() and (m.level_row, m.difficulty_row) == (level_row, 0) and m.players == {1, 2}, (
            m.wrong, m.sent)
        assert not {KEYBOARD, NEW_PROFILE} & {s for s, _, _ in m.sent}, m.sent
        each_press_lost("shared-kept:easy", (level_row, 0), more=more)


@check
def shared_menus_asked_and_slow():
    """The way leads through a dialog whose first press, the fourth of the run, is lost. It also works at frames of
    2.6 s."""
    m = SharedScreens("shared:easy", lose=(4,), asks=True).play()
    assert m.through() and m.difficulty_row == 0 and [s for s, _, _ in m.sent].count(QUESTION) == 2, (m.wrong, m.sent)
    m = SharedScreens("shared:easy", frame=2.6, made=True).play()
    assert m.through() and m.difficulty_row == 0, (m.wrong, m.sent)


# ---- films

STATE, FLAGS, MOVIE = watches.FILM_READS
PLAYS, MAP_READ = 1, 1 << 24            # the film state's first byte and its last
BUTTON_SKIP, HIDES_LOADING = 0x2, 0x100
# Keep the other bits in the sample flags to check that the driver ignores them.
LOAD_FILM = BUTTON_SKIP | HIDES_LOADING | 0xc4
LOAD_FILM_WITH_EXTRA_BIT = LOAD_FILM | 0x200
SKIPPABLE_FILM, UNSKIPPABLE_FILM = BUTTON_SKIP | 0xc, 0x40c


def film(bits, handle=0x5000, begun=PLAYS, read=0):
    """Return the watch readings of a film with these flag bits.
    A handle of 0 means no film, and None one that is not read. begun is PLAYS or 0. read is MAP_READ once the
    map behind the film is loaded, else 0."""
    return {STATE: begun | read, FLAGS: bits, MOVIE: handle}


@check
def film_told_by_its_flags():
    """Whether a film plays, and whether the game would let a button end it now."""
    assert set(watches.FILM_READS) <= set(load_drive().WATCHES)
    for reads, wanted in (
            (film(LOAD_FILM, begun=0, read=MAP_READ), None), (film(LOAD_FILM, 0, read=MAP_READ), None),
            (film(LOAD_FILM, read=MAP_READ), "may end"), (film(LOAD_FILM_WITH_EXTRA_BIT), "goes on"),
            (film(LOAD_FILM_WITH_EXTRA_BIT, read=MAP_READ), "may end"), (film(SKIPPABLE_FILM), "may end"),
            (film(UNSKIPPABLE_FILM, read=MAP_READ), "goes on"), ({}, None),
            (film(BUTTON_SKIP, None, read=MAP_READ), None)):
        assert watches.read_film(reads) == wanted, (reads, wanted)


def play_film(bits, read_at, length, way="new", done=False):
    """Simulate a film over the title screen. The map finishes loading at read_at seconds and the film
    lasts length seconds unless skipped. Return (timestamped commands, actual end time, log)."""
    drive, now, end, sent, logs = load_drive(), 0.0, length, [], []
    d = drive.Driver(lambda lines: sent.extend((now, l) for l in lines if l.startswith("+")), lambda: "", logs.append,
                     opts=drive.parse_opts(["menus=" + way] if way else []))
    d.memory = lambda address, size: None
    if done:
        d.s["menus_done"] = True
    while now < end + 10.0:
        now += 0.25
        reads = {watches.GAME_STATE: watches.MENU_STATE, FIFTH_SCREEN: TITLE, FIFTH_FOCUS: 0}
        if now < end:
            reads.update(film(bits, read=MAP_READ if now >= read_at else 0))
        before = len(sent)
        d.sample(now, FIRST_MENU_TICK + int(TICKS_PER_SECOND * now), reads)
        if [l for _, l in sent[before:]] == ["+0 tap x-button"] and now >= read_at and bits & BUTTON_SKIP:
            end = min(end, now + 0.5)
    return sent, end, logs


@check
def film_ended():
    """No menu press is made while a film plays. The driver taps X once loading finishes, and the film ends
    half a second later. The title under it counts as up from its end."""
    sent, end, logs = play_film(LOAD_FILM_WITH_EXTRA_BIT, 5.0, 18.6)
    assert [l for _, l in sent] == ["+0 tap x-button", "+0 tap start-button"], sent
    assert 5.0 <= sent[0][0] < 5.5 and end < 6.0, (sent, end)
    assert end + menus.MENU_SHOWN <= sent[1][0] < end + menus.MENU_SHOWN + 1.0, (sent, end)
    for words in ("no button ends it", "a button may end it", "the film is over after"):
        assert any(words in l for l in logs), (words, logs)


@check
def film_that_takes_no_button():
    """One that never takes one, or whose map is not read before its end, plays out; the title's start comes after."""
    for bits, read_at in ((LOAD_FILM_WITH_EXTRA_BIT, 99.0), (UNSKIPPABLE_FILM, 0.0)):
        sent, _, _ = play_film(bits, read_at, 18.6)
        assert [l for _, l in sent] == ["+0 tap start-button"] and sent[0][0] >= 18.6 + menus.MENU_SHOWN, sent


@check
def film_taps_wait():
    """With line numbers available, the driver waits for the game to read a film skip tap before sending another.
    An unreported tap expires after MENU_LOST seconds. These samples end before that limit.
    The driver sends no taps after the menus are done, as at the end of the campaign, or when
    navigation by screen is off."""
    for made, taps in ((0, 1), (99, 5)):
        drive = load_drive()
        d = drive.Driver(lambda lines: 1, lambda: "", lambda text: None, opts=drive.parse_opts(["menus=new"]))
        d.made_line = made
        for k in range(20):
            d.pass_film(0.5 * k, film(BUTTON_SKIP, read=MAP_READ))
        assert d.s["film"]["presses"] == taps, (made, d.s["film"])
    assert play_film(SKIPPABLE_FILM, 0.0, 6.0, done=True)[0] == []
    assert play_film(SKIPPABLE_FILM, 0.0, 6.0, way="")[0] == []


@check
def unreadable_profile_row():
    """Both menus wait for focus. Only a solo player tries one blind step down to a saved profile."""
    reads = {watches.GAME_STATE: watches.MENU_STATE, watches.MENU_READS[0]: PROFILES}
    for way, button in (("saved", "dpad-down"), ("shared-kept", "a-button")):
        d, sent, _ = a_driver(["menus=" + way])
        d.press_menus(0, FIRST_MENU_TICK, reads)
        d.press_menus(menus.ROW_WAIT - 0.1, 400, reads)
        assert not sent
        d.press_menus(menus.ROW_WAIT, 410, reads)
        assert sent == ["+0 tap " + button], sent


@check
def menu_report_samples():
    """A new tap waits for its own first tick, even after an unreadable tick."""
    from tests.common import sample_orders

    def replay(ticks):
        d = menus.Menus()
        d.log = lambda line: None
        m = dict(line=1, at=-1e9, screen=menus.WAIT, row_at=-1e9, presses=1, tries=0, since=0, moves=0)
        reads = {watches.MENU_READS[0]: menus.WAIT, watches.GAME_STATE: watches.MENU_STATE}
        d.send = lambda commands: m["presses"]
        for second, tick in enumerate(ticks, 21):
            d.made_line = m.get("line")
            if d.made_line == 2:
                fresh = dict(line=2, at=m["at"])
                assert d.menu_taken(m, second, tick) == d.menu_taken(fresh, second, tick)
                return None
            d.press_alone(m, second, tick, reads, "saved", "")
        return second, tuple(sorted(m.items()))
    sample_orders((None, 500, 501), 4, replay)
