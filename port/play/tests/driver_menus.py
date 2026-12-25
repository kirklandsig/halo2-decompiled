"""The menus' and the films' presses."""
import json
import os
import re
import struct

from driver import menus, watches
from driver.levels import level7
from harness import script_copy
from tests.common import ROOT, capture, check, line, load_drive, scratch


@check
def driver_menus_by_their_screens():
    """The menus of a driven run: the script's presses that a menu's comment names are left out of its copy, and the
    driver makes each once its screen is up, the focus moved to the row wanted first, whatever row the list opens on."""
    drive = load_drive()
    for name, way in script_copy.MENU_SCRIPTS.items():
        text = open(os.path.join(ROOT, "port", "play", "scripts", name + ".txt"), encoding="ascii").read()
        cut, n = script_copy.menu_cut(text)
        assert n >= 5 and cut.count("\n") == text.count("\n") and way in menus.MENU_WAYS, name
        for a, b in zip(text.split("\n"), cut.split("\n")):
            assert a == b or b == "# by its screen: " + a and re.match(r"\d|screen:|maybe:", a), (name, a, b)
        assert not any(re.match(r"[^#\s]\S* +(press|tap|focus) .*(screen|menu|profile|options|level|difficulty|spare)",
                                l)
                       for l in cut.split("\n")), name
    assert script_copy.menu_cut("+4 tap a-button  # main menu\n5 stick left 0 1 # spare\n") == (
        "+4 tap a-button  # main menu\n5 stick left 0 1 # spare\n", 0)
    for asked, option in (([], "menus=new:heroic"), (["--menus", "timed"], None),
                          (["--drive-opt", "menus=levels"], "menus=levels")):
        code, text = capture(["--script", "campaign", "--name", "m", "--out",
                              os.path.join(scratch(), "menus-dry"), "--drive", "--difficulty", "heroic",
                              "--dry-run"] + asked)
        opts = json.loads(line(text, "settings: "))["drive"]["opts"]
        assert code == 0 and [o for o in opts if o.startswith("menus=")] == ([option] if option else []), (asked, opts)
    for bad in ("menus=other", "menus=new:hard", "menus=:easy"):
        try:
            drive.parse_opts([bad])
            raise AssertionError("taken: %s" % bad)
        except ValueError:
            pass
    assert drive.parse_opts(["menus=saved"])["menus"] == "saved" and drive.parse_opts([])["menus"] == ""

    class Menus(object):
        """Made-up menus: a press on a screen's wanted row leads to the next one; a press on another row, or on a screen
        that is not up yet, is kept in wrong."""

        def __init__(self, way, screens):
            self.sent, self.logs, self.wrong, self.screens, self.at = [], [], [], screens, 0
            self.d = drive.Driver(self.take, lambda: "", self.logs.append, opts=drive.parse_opts(["menus=" + way]))
            self.d.memory = self.memory
            self.row, self.up, self.sec = screens[0][1], 5.0, 0.0

        def take(self, lines):
            for l in lines:
                if " tap " not in l:
                    continue
                button, (screen, _, want, rows, press) = l.split()[-1], self.screens[self.at]
                self.sent.append((screen, button))
                if self.sec < self.up:
                    self.wrong.append((self.sec, l))
                elif button.startswith("dpad-"):
                    self.row = (self.row + (1 if button == "dpad-down" else -1)) % rows
                elif button != press or want is not None and self.row != want:
                    self.wrong.append((self.sec, l, self.row))
                else:
                    self.at, self.up = self.at + 1, self.sec + 9.0
                    if self.at < len(self.screens):
                        self.row = self.screens[self.at][1]

        def memory(self, address, size):
            # (the focused widget is a text whose parent is the list's item)
            if address == 0x1000:
                return struct.pack("<29I", *[5 if i == 1 else 0x2000 if i == 4 else 0 for i in range(29)])
            assert address == 0x2000 and size == 0x74
            return struct.pack("<29I", *[2 if i == 1 else 0x70000 + self.row if i == 28 else 0 for i in range(29)])

        def play(self, seconds):
            while self.sec < seconds and not self.d.s.get("menus_done"):
                self.sec += 0.25
                over = self.at >= len(self.screens)
                reads = {watches.GAME_STATE: watches.CAMPAIGN_STATE if over and self.sec > self.up
                         else watches.MENU_STATE}
                if not over and self.sec >= self.up:
                    reads[watches.MENU_READS[8]], reads[watches.MENU_READS[9]] = self.screens[self.at][0], 0x1000
                self.d.sample(self.sec, int(30 * self.sec), reads)

    A, START = "a-button", "start-button"
    new = [(0x9, 0, None, 1, START), (0xa, 1, 0, 3, A), (0xa7, 0, None, 1, START), (0x6, 3, 0, 5, A),
           (0xda, 0, 0, 2, A), (0xb, 0, None, 9, A), (0xc, 1, 0, 4, A)]
    m = Menus("new:easy", new)
    m.play(200.0)
    assert m.d.s.get("menus_done") and not m.wrong, (m.wrong, m.logs)
    assert [b for s, b in m.sent if s == 0x6] == ["dpad-up"] * 3 + [A] and \
            [b for s, b in m.sent if s == 0xc] == ["dpad-up", A]
    assert any("the campaign is on after 7 presses" in l for l in m.logs)
    m = Menus("saved", [new[0], (0xa, 0, 1, 2, A), (0x6, 0, 0, 5, A), (0xda, 0, 0, 2, A)])
    m.play(200.0)
    assert m.d.s.get("menus_done") and not m.wrong and [b for s, b in m.sent if s == 0xa] == ["dpad-down", A]
    # a press on the kept profile that made a new one: its name keyboard gets B, which leads to the title, and the
    # list then stays up longer
    B, kept = "b-button", (0xa, 1, 1, 2, A)
    for way, after in (("saved", [(0x6, 0, 0, 5, A), (0xda, 0, 0, 2, A)]),
                       ("levels:easy", [(0x6, 0, 0, 5, A), (0xda, 0, 1, 2, A), new[5]])):
        m = Menus(way, [new[0], kept, (0xa7, 0, None, 1, B), new[0], kept] + after)
        m.play(200.0)
        assert m.d.s.get("menus_done") and not m.wrong and m.sent[1:5] == [(0xa, A), (0xa7, B), (0x9, START),
                                                                           (0xa, A)], m.sent
        pressed = [float(l.split()[1]) for l in m.logs if "screen 0xa," in l or "screen 0xa7," in l]
        assert len(pressed) == 3 and pressed[2] - pressed[1] >= 9.0 + menus.MENU_LATE and \
                sum(", back:" in l for l in m.logs) == 1, m.logs
    m = Menus("levels:legendary", [new[0], (0xa, 1, 1, 2, A), new[3], (0xda, 0, 1, 2, A), (0xb, 4, None, 9, A),
                                   (0xc, 1, 3, 4, A)])
    m.play(200.0)
    assert m.d.s.get("menus_done") and not m.wrong and [b for s, b in m.sent if s == 0xc] == ["dpad-down"] * 2 + [A]
    # a press the game did not take is made again, not sooner than MENU_AGAIN; no option, no press
    m = Menus("new", [(0x6, 0, 1, 5, A)])
    m.play(5.0 + menus.MENU_SHOWN + menus.MENU_AGAIN + 1.0)
    assert [b for _, b in m.sent] == [A, A] and any("again (2)" in l for l in m.logs)
    m = Menus("new", new[:1])
    m.d.o["menus"] = ""
    m.play(60.0)
    assert not m.sent

    class Slow(Menus):
        """The same menus at so many seconds a frame: a frame takes one press from the lines sent, says that it is made,
        and only the frame after it shows what came of it."""

        def __init__(self, way, screens, frame):
            Menus.__init__(self, way, screens)
            self.lines, self.queue, self.frame, self.next, self.tick, self.shown, self.most = 0, [], frame, \
                    frame, 0, None, 0
            self.d.send_lines = self.queued
            self.d.made_line = 0

        def queued(self, lines):
            for l in lines:
                self.lines += 1
                self.queue.append((self.lines, l))
            self.most = max(self.most, sum(" tap " in l for _, l in self.queue))
            return self.lines

        def play(self, seconds):
            while self.sec < seconds and not self.d.s.get("menus_done"):
                self.sec += 1.0
                while self.next <= self.sec:
                    over = self.at >= len(self.screens)
                    self.shown = None if self.next < self.up else (over,
                                                                   None if over else self.screens[self.at][0], self.row)
                    while self.queue:
                        n, l = self.queue.pop(0)
                        self.d.made_line = n
                        if " tap " in l:
                            now, self.sec = self.sec, self.next
                            if not over:
                                self.take([l])
                            self.sec = now
                            break
                    self.next, self.tick = self.next + self.frame, self.tick + 12
                over, screen, row = self.shown or (False, None, None)
                reads = {watches.GAME_STATE: watches.CAMPAIGN_STATE if over else watches.MENU_STATE}
                if screen is not None:
                    reads[watches.MENU_READS[8]], reads[watches.MENU_READS[9]] = screen, 0x1000
                now, self.row = self.row, row if screen is not None else self.row
                self.d.sample(self.sec, 300 + self.tick, reads)
                self.row = now
    # frames of 2.6 s: one press waits at a time, and none lands on a screen it was not meant for
    for frame in (0.5, 2.6, 6.0):
        for way, screens in (("new:easy", new), ("saved", [new[0], (0xa, 0, 1, 3, A), (0x6, 0, 0, 5, A),
                                                           (0xda, 0, 0, 2, A)])):
            m = Slow(way, screens, frame)
            m.play(900.0)
            assert m.d.s.get("menus_done") and not m.wrong and m.most == 1, (frame, way, m.most, m.wrong, m.sent)
    m = Slow("saved", [new[0], (0xa, 0, 1, 3, A)], 2.6)
    m.d.menu_taken = lambda *a: True
    m.play(120.0)
    assert m.most > 1, "without the wait the taps pile up"
    # a press the runtime never reports is given up after MENU_LOST
    m = Slow("new", [(0x6, 0, 1, 5, A)], 1e9)
    m.shown = (False, 0x6, 0)
    m.play(menus.MENU_LOST + 30.0)
    assert [b for _, b in m.queue] == ["+0 tap a-button"] * 2, m.queue


@check
def driver_menus_for_two_and_more():
    """The way to a campaign for two on made-up screens: the second gamepad's own presses, those of a third and a
    fourth where they are asked for, the lobby switched to the campaign before its difficulty and its start, whichever
    press gets lost, at a slow frame rate too, and no press on a screen it is not meant for."""
    drive = load_drive()
    TITLE, LIST, KEYS, MAIN, SIGN, EDIT, LOBBY, SETUP, HARD, ASKS, LEVELS = 0x9, 0xa, 0xa7, 0x6, 0x1e, 0x26, 0xe, \
            0x17, 0xc, 0x7, 0xb

    class Two(object):
        def __init__(self, way, lose=(), frame=0.0, made=False, asks=False, more=()):
            self.asks, self.order, self.way = asks, 0, way
            self.d = drive.Driver(self.take, lambda: "", self.log, opts=drive.parse_opts(["menus=" + way] + list(more)))
            self.d.memory, self.logs, self.wrong, self.sent, self.n = self.memory, [], [], [], 0
            self.lose, self.frame, self.made, self.waits, self.lines = lose, frame, made, [], 0
            self.screen, self.row, self.who, self.sec, self.up = TITLE, None, 1, 0.0, 0.0
            self.players, self.campaign, self.level, self.on = set(), False, 1, None

        def log(self, text):
            self.logs.append(text)

        def take(self, lines):
            for l in lines:
                if " tap " in l:
                    self.waits.append((self.sec + self.frame, self.lines + 1, l))
                self.lines += 1
            return self.lines

        def to(self, screen, row=None, who=None):
            self.screen, self.row, self.who, self.up = screen, row, who or 1, self.sec + 0.4

        def press(self, l):
            pad, button, s = int(l.split()[2]) if " pad " in l else 1, l.split()[-1], self.screen
            self.n += 1
            self.sent.append((s, pad, button))
            if self.n in self.lose:
                return
            if self.sec < self.up:
                self.wrong.append((l, "too early", s))
            elif button in ("dpad-up", "dpad-down") and self.row is not None and pad == self.who and s != LOBBY:
                self.row = (self.row + (1 if button == "dpad-down" else -1)) % (
                    6 if s == MAIN else 13 if s == LEVELS else 4)
            elif s == LOBBY and button in ("dpad-left", "dpad-right") and pad == 1:
                self.row = 1 - self.row
            elif (s, button) == (TITLE, "start-button"):
                self.to(LIST, 0)
            elif s == LIST and button == "a-button" and pad == self.who and self.row == 0:
                self.to(KEYS, None, pad)
            elif s == LIST and button == "a-button" and pad == self.who and self.row == 1 and "kept" in self.way:
                self.players.add(pad)
                self.to(MAIN, 0) if pad == 1 else self.to(SIGN)
            elif s == KEYS and button == "start-button" and pad == self.who:
                self.players.add(pad)
                self.to(EDIT, 0, pad) if pad > 1 else self.to(ASKS, 0) if self.asks else self.to(MAIN, 0)
            # (a question on the way: a dialog, or the online sign-in)
            elif (s, button, pad) == (ASKS, "a-button", 1):
                self.to(MAIN, 0)
            elif (s, button, self.row) == (MAIN, "a-button", 2):
                self.to(SIGN)
            elif (s, button) == (SIGN, "a-button") and pad not in self.players:
                self.to(LIST, 0, pad)
            elif (s, button) == (EDIT, "b-button") and pad == self.who:
                self.to(SIGN)
            elif (s, button, pad) == (SIGN, "a-button", 1) and len(self.players) == self.d.o["players"]:
                self.to(LOBBY, 0)
            elif (s, button, self.row, pad) == (LOBBY, "a-button", 1, 1):
                self.to(SETUP, 0)
            elif (s, button, self.row) == (SETUP, "a-button", 3) and not self.campaign:
                self.campaign = True
                self.to(LOBBY, 1)
            elif (s, button, self.row) == (SETUP, "a-button", 0) and self.campaign:
                self.to(LEVELS, 2)
            elif (s, button) == (LEVELS, "a-button"):
                self.order = self.row
                self.to(LOBBY, 1)
            elif (s, button, self.row) == (SETUP, "a-button", 1) and self.campaign:
                self.to(HARD, 1)
            elif (s, button) == (HARD, "a-button"):
                self.level = self.row
                self.to(LOBBY, 1)
            elif (s, button, self.row, pad) == (LOBBY, "a-button", 0, 1) and self.campaign and self.on is None:
                self.on = self.sec + 11.0
            else:
                self.wrong.append((l, "row %s" % self.row, s))

        def memory(self, widget, size):
            # (a list's row is an item, type 2; the lobby's two entries are not)
            lobby = widget >= 0x2000
            return struct.pack("<2I", 0, 3 if lobby else 2) + bytes(8) + struct.pack("<I", 0) + bytes(0x70 - 0x14) + \
                    struct.pack("<I", 0 if lobby else widget - 0x1000)

        def play(self, most=400.0):
            while self.sec < most and not self.d.s.get("menus_done"):
                self.sec += 0.25
                for at, n, l in [w for w in self.waits if w[0] <= self.sec]:
                    self.press(l)
                    self.made_to = n
                self.waits = [w for w in self.waits if w[0] > self.sec]
                if self.made:
                    self.d.made_line = getattr(self, "made_to", 0)
                on = self.on is not None and self.sec >= self.on
                focus = 0 if self.row is None else (0x2000 if self.screen == LOBBY else 0x1000) + self.row
                reads = {watches.GAME_STATE: watches.CAMPAIGN_STATE if on else watches.MENU_STATE}
                if not on:
                    reads.update({watches.MENU_READS[8]: self.screen, watches.MENU_READS[9]: focus})
                self.d.menus(self.sec, 300 + int(self.sec * 30), reads)
            return self
    count = None
    for way, level in (("shared", 1), ("shared:easy", 0), ("shared:legendary", 3)):
        m = Two(way).play()
        assert m.d.s.get("menus_done") and not m.wrong and m.level == level and m.players == {1, 2}, \
                (way, m.wrong, m.sent, m.level)
        assert sum(1 for s, pad, _ in m.sent if pad == 2) == 4, m.sent
        count = len(m.sent)
        assert m.sec < 60.0, m.sec
    # three and four: the other gamepads sign in one after the other, with new profiles or with kept ones
    for players in (3, 4):
        for way in ("shared:easy", "shared-kept:easy"):
            m = Two(way, more=["players=%d" % players]).play()
            assert m.d.s.get("menus_done") and not m.wrong and m.players == set(range(1, players + 1)), \
                    (way, players, m.wrong, m.sent)
            assert [pad for s, pad, button in m.sent if s == SIGN] == list(range(2, players + 1)) + [1], m.sent
            assert any("the campaign for %d is on" % players in l for l in m.logs), m.logs
    for lost in range(1, count + 1):        # (each press lost once: it is made again)
        m = Two("shared:legendary", lose=(lost,)).play()
        assert m.d.s.get("menus_done") and not m.wrong and m.level == 3, (lost, m.wrong, m.sent[-6:], m.level)
    # another level than the first, by the lobby's own list: the one of the goal the run is to begin with
    for goal, order, way in ((1079, 1, "shared:easy"), (level7.GOALS[0], 4, "shared"), (6011, 6, "shared:easy"),
                             ("down10a", 7, "shared"), (12048, 12, "shared:easy")):
        m = Two(way, more=["resume=%s" % goal]).play()
        assert m.d.s.get("menus_done") and not m.wrong and m.order == order and \
                m.level == (0 if "easy" in way else 1), (goal, m.order, m.wrong, m.sent)
        many = len(m.sent)
    for lost in range(10, many + 1):
        m = Two("shared:easy", lose=(lost,), more=["resume=12048"]).play()
        assert m.d.s.get("menus_done") and not m.wrong and (m.order, m.level) == (12, 0), \
                (lost, m.order, m.wrong, m.sent[-8:])
    # two kept profiles: each the list's second row, no name keyboard, none of the new profile's screens
    for more, order in (([], 0), (["resume=6011"], 6)):
        m = Two("shared-kept:easy", more=more).play()
        assert m.d.s.get("menus_done") and not m.wrong and (m.order, m.level) == (order, 0) and m.players == {1, 2}, \
                (m.wrong, m.sent)
        assert not {KEYS, EDIT} & {s for s, _, _ in m.sent}, m.sent
        for lost in range(1, len(m.sent) + 1):
            again = Two("shared-kept:easy", lose=(lost,), more=more).play()
            assert again.d.s.get("menus_done") and not again.wrong and again.order == order, \
                    (lost, again.wrong, again.sent[-6:])
    assert [menus.shared_row(g) for g in (-1, 28, 5008, "over15")] == [None, 0, 5, 12]
    m = Two("shared:easy", lose=(4,), asks=True).play()      # (its first press lost)
    assert m.d.s.get("menus_done") and not m.wrong and m.level == 0 and [s for s, _, _ in m.sent].count(ASKS) == 2, \
            (m.wrong, m.sent)
    m = Two("shared:easy", frame=2.6, made=True).play()
    assert m.d.s.get("menus_done") and not m.wrong and m.level == 0, (m.wrong, m.sent)


@check
def driver_passes_the_film():
    """A film in front of the screens: no menu press is made while it plays, a button of the driver's own ends it only
    where the game takes one, and the screen under it counts as up from its end. Past the menus (the film at the
    campaign's end) nothing is pressed."""
    drive = load_drive()
    state, flags, movie = watches.FILM_READS
    assert set(watches.FILM_READS) <= set(drive.WATCHES)
    for begun, over, bits, handle, wanted in ((0, 1, 0x1c6, 0x5000, None), (1, 1, 0x1c6, 0, None),
                                              (1, 1, 0x1c6, 0x5000, "may end"), (1, 0, 0x3c6, 0x5000, "goes on"),
                                              (1, 1, 0x3c6, 0x5000, "may end"), (1, 0, 0xe, 0x5000, "may end"),
                                              (1, 1, 0x40c, 0x5000, "goes on")):
        got = watches.read_film({state: begun | over << 24, flags: bits, movie: handle})
        assert got == wanted, (begun, over, bits, handle, got)
    assert watches.read_film({}) is None and watches.read_film({state: 0x01000001, flags: 2, movie: None}) is None

    def play(bits, read_at, length, way="new", done=False):
        """A film from the start on, its map read at second read_at; the title under it. What was sent, and when."""
        sent, logs = [], []
        d = drive.Driver(lambda lines: sent.append((now[0], [l for l in lines if l.startswith("+")])),
                         lambda: "", logs.append, opts=drive.parse_opts(["menus=" + way] if way else []))
        d.memory = lambda address, size: None
        if done:
            d.s["menus_done"] = True
        now, ends = [0.0], [length]
        while now[0] < ends[0] + 10.0:
            now[0] += 0.25
            reads = {watches.GAME_STATE: watches.MENU_STATE, watches.MENU_READS[8]: 0x9, watches.MENU_READS[9]: 0}
            if now[0] < ends[0]:
                reads.update({state: 1 | (now[0] >= read_at) << 24, flags: bits, movie: 0x5000})
            n = len(sent)
            d.sample(now[0], 300 + int(30 * now[0]), reads)
            if len(sent) > n and sent[-1][1] == ["+0 tap x-button"] and now[0] >= read_at and bits & 2:
                ends[0] = min(ends[0], now[0] + 0.5)
        return [(t, l) for t, ls in sent for l in ls], ends[0], logs
    X, START = "+0 tap x-button", "+0 tap start-button"
    sent, end, logs = play(0x3c6, 5.0, 18.6)
    assert [l for _, l in sent] == [X, START] and 5.0 <= sent[0][0] < 5.5 and end < 6.0, (sent, end)
    assert end + menus.MENU_SHOWN <= sent[1][0] < end + menus.MENU_SHOWN + 1.0, (sent, end)
    assert any("no button ends it" in l for l in logs) and any("a button may end it" in l for l in logs) and \
        any("the film is over after" in l for l in logs), logs
    # one that takes no button, or whose map is never read before its end, plays out; the title's start comes after it
    for bits, read_at in ((0x3c6, 99.0), (0x40c, 0.0)):
        sent, end, _ = play(bits, read_at, 18.6)
        assert [l for _, l in sent] == [START] and sent[0][0] >= 18.6 + menus.MENU_SHOWN, sent
    # the next tap waits until the game has read the last one
    for made, taps in ((0, 1), (99, 5)):
        d = drive.Driver(lambda lines: 1, lambda: "", lambda text: None, opts=drive.parse_opts(["menus=new"]))
        d.made_line = made
        for k in range(20):
            d.pass_film(0.5 * k, {state: 1 | 1 << 24, flags: 2, movie: 0x5000})
        assert d.s["film"]["presses"] == taps, (made, d.s["film"])
    # and nothing is pressed once the menus are behind, or without the menus by their screens
    assert play(0xe, 0.0, 6.0, done=True)[0] == [] and play(0xe, 0.0, 6.0, way="")[0] == []
