"""Read the routes and rules for a level from a way file in ways/.

Start with read_ways(). It uses LINES to find the function for each keyword.
complete() supplies empty entries for missing kinds of lines.

Each line begins with a keyword. A # begins a comment. V and W are trigger volume numbers and G is a script global.
Unless the line specifies another frame, X Y Z are relative to the start frame, with X forward, Y left and Z up.

  level N                       the level it is for, by its count of trigger volumes
  start X Y Z DEGREES           world origin and heading of the start frame. Defaults to the first settled player view
                                and unit center. With --saves-from, the first way file must have a start line.

  goals V V/W sN sN/V ..        pursue these goals in order. V/W accepts either volume. sN means reach structure N.
                                sN/V requires the change to N through volume V.
                                A structure is the part of the level that is loaded. See structures.py.
  once V ..                     skip goal V once the player passes it or a later volume goal
  over V  global G is|not N ..  leave goal V out while the tests succeed, even if a script still asks for it
                                Both rules apply only when the file lists goals.
  hold V  global G is|not N ..  [most SECONDS]
                                stand until the tests succeed, the wait disappears or the time limit expires
  after V  global G is|not N ..  [most SECONDS]
                                defer V until the tests succeed or time runs out. Pursue other eligible waits meanwhile.
                                Ignore this rule for a recorded pass of V. Before the first pass after loading a save,
                                also ignore it if a linked onward way is within WAY_JOIN and closer than V's own way.
  onward V W [SECONDS]          start toward W this many seconds into the stand after V. The default is 40 seconds.
                                Zero can start the way inside V or when the wait passes if entry goes unseen.
                                With goals, after six seconds without a target the player can also try a nearby
                                onward way whose delay is zero.

  way V  X Y Z  X Y Z ..        the places to walk through to volume V
  or V N  X Y Z ..              its Nth other way, taken when a door on the way before it stays shut
  jump V X Y Z                  the leg to this place is a crouched jump from the place before it
  leap V X Y Z [RUN]            run from the previous place and jump after covering distance RUN
  run V                         run toward V, bypassing fights and retreats where possible
  dash V                        run and keep the move stick held between pushes when possible
  rest V X Y Z                  pause here on a run to let the shield recharge. A hit or a nearby enemy can end the pause.
  avoid V X Y R                 the search excludes cells within R of (X, Y); the planner charges extra for steps there
  hole X Y Z R                  steer around a hole at height Z if the first step sets the move stick to at least
                                HOLE_STICK_MIN without an explicit time
  edges V ..                    treat ground away from known paths as unsafe on the way to V and during the stand after it

  stand V X Y Z                 where the player stands after V's wait has passed
  look V X Y Z                  where to look while "after" delays V and no hunt or walk takes priority,
                                or at "stand V" with "edges V" and no "onward" from V
  stay V X Y Z                  where the unit waits for a shut door on the way to V
  cover V X0 X1 Y0 Y1 [Z0 Z1]  X Y Z ..
                                from inside that box a retreat can follow these places toward cover
  use V X Y Z                   a switch that V's wait is for
  press V X Y Z                 a switch beside the way to V, pressed on the way past it
  cut V [global G is|not N ..] A/B ..  and  blade V X Y Z ..
                                objects A to strike down before V, each beside object B; and where the blades for it lie
  board V X Y Z ..  and  fly V X Y Z ..
                                where the vehicles stand that the way to V is flown in; and the flight's places
  deck V X0 Y0 Z0 X1 Y1 Z1      lower and upper corners of the box that counts as on board, in the carrier's frame
  deck V WORD X Y Z ..          places in that same moving frame. WORD is one of DECK_LINES.
                                Each deck needs a box, a "post" to fight from and a way "down" to V. See deck.py."""

import os

from winplay.player.common import WAY_LEAP_RUN

HOLD_MOST = 900.0               # seconds a hold lasts at most when its line does not say
WAY_ONWARD = 40.0               # seconds of a stand before a way on is walked, when its line does not say
DECK_LINES = ("post", "down", "call", "roof", "off", "hide", "face", "foot")


def way_name(volume, aim=None):
    """What a way leads to, in words. A planned way without a volume leads to its AIM, or to an enemy if it names none."""
    return aim or "an enemy" if volume is None else "volume %d" % volume


def complete(ways):
    """WAYS with an empty entry for each kind of line it does not have."""
    got = {"level": None, "start": None, "goals": [], "covers": [], "holes": []}
    got.update((name, set()) for name in ("once", "edges", "runs", "dashes"))
    got.update((name, {}) for name in ("ways", "ors", "jumps", "leaps", "rests", "avoid", "holds", "afters", "overs", "onwards",
                                       "stands", "looks", "stays", "uses", "presses", "cuts", "blades", "boards", "flies",
                                       "decks"))
    got.update(ways)
    return got


def whole_number(word):
    """Read an integer with an optional trailing colon, as in "way 7: 1 2 3".
    On "or" and "onward" lines only the second number accepts a colon. The first uses int() directly."""
    return int(word.rstrip(":"))


def places(words):
    """Words as places, three numbers each, one place at least."""
    if not words or len(words) % 3:
        raise ValueError
    numbers = [float(w) for w in words]
    return [numbers[k:k + 3] for k in range(0, len(numbers), 3)]


def place(words):
    one, = places(words)
    return one


def tests(words):
    """(The tests of script globals that WORDS begin with, the words after them)"""
    got = []
    while words and words[0] == "global":
        number, how, value = words[1:4]
        if how not in ("is", "not"):
            raise ValueError
        got.append((int(number), how, int(value)))
        words = words[4:]
    return got, words


# ---- a function for each kind of line, called with what was read so far and the words after the first

def level_line(got, words):
    got["level"], = [int(w) for w in words]


def start_line(got, words):
    x, y, z, degrees = [float(w) for w in words]
    got["start"] = (x, y, z, degrees)


def goals_line(got, words):
    if not words:
        raise ValueError
    for word in words:
        if word[0] == "s":
            numbers = [int(v) for v in word[1:].split("/", 1)]
            got["goals"].append(["s" + "/".join(map(str, numbers))])
        else:
            got["goals"].append([int(v) for v in word.split("/")])


def volumes_line(name):
    def line(got, words):
        if not words:
            raise ValueError
        got[name].update(whole_number(w) for w in words)
    return line


def run_line(got, words):
    vol, = words
    got["runs"].add(whole_number(vol))


def dash_line(got, words):
    run_line(got, words)
    got["dashes"].add(whole_number(words[0]))


def many_line(name):
    """A line with one place or more for a volume, and there may be several such lines."""
    def line(got, words):
        got[name].setdefault(whole_number(words[0]), []).extend(places(words[1:]))
    return line


def one_line(name):
    """A line with one place for a volume. Several such lines for a volume add up."""
    def line(got, words):
        got[name].setdefault(whole_number(words[0]), []).append(place(words[1:]))
    return line


def only_line(name):
    """A line with the only place of its kind for a volume. A later line for that volume replaces it."""
    def line(got, words):
        got[name][whole_number(words[0])] = place(words[1:])
    return line


def leap_line(got, words):
    run, = [float(w) for w in words[4:]] or [WAY_LEAP_RUN]
    got["leaps"].setdefault(whole_number(words[0]), []).append((place(words[1:4]), run))


def or_line(got, words):
    ways = got["ors"].setdefault(int(words[0]), [])
    number = whole_number(words[1])
    if not 1 <= number <= len(ways) + 1:
        raise ValueError
    if number > len(ways):
        ways.append([])
    ways[number - 1].extend(places(words[2:]))


def avoid_line(got, words):
    vol, x, y, radius = words
    got["avoid"].setdefault(whole_number(vol), []).append((float(x), float(y), float(radius)))


def hole_line(got, words):
    x, y, z, radius = [float(w) for w in words]
    got["holes"].append((x, y, z, radius))


def cover_line(got, words):
    vol, words = whole_number(words[0]), words[1:]
    # Each following place takes three words. Four bounds leave a remainder of one, six leave none.
    size = 4 if len(words) % 3 == 1 else 6
    if len(words) < size + 3:
        raise ValueError
    got["covers"].append({"volume": vol, "box": [float(w) for w in words[:size]], "places": places(words[size:])})


def onward_line(got, words):
    if len(words) not in (2, 3):
        raise ValueError
    got["onwards"][int(words[0])] = (whole_number(words[1]), float(words[2]) if len(words) == 3 else WAY_ONWARD)


def rule_line(name):
    """A line with tests of script globals and a time limit. Only hold and after use the time limit."""
    def line(got, words):
        rule = got[name].setdefault(whole_number(words[0]), {"tests": [], "most": HOLD_MOST})
        words = words[1:]
        while words:
            if words[0] == "most":
                rule["most"], words = float(words[1]), words[2:]
                continue
            asked, left = tests(words)
            if not asked:
                raise ValueError
            rule["tests"] += asked
            words = left
        if not rule["tests"]:
            raise ValueError
    return line


def cut_line(got, words):
    cut = got["cuts"].setdefault(whole_number(words[0]), {"tests": [], "things": []})
    asked, words = tests(words[1:])
    cut["tests"] += asked
    cut["things"] += [(int(a), int(b)) for a, b in (w.split("/") for w in words)]
    if not cut["things"]:
        raise ValueError


def deck_line(got, words):
    deck, words = got["decks"].setdefault(whole_number(words[0]), {}), words[1:]
    if words[0] in DECK_LINES:
        deck.setdefault(words[0], []).extend(places(words[1:]))
    elif len(words) == 6:
        deck["box"] = [float(w) for w in words]
    else:
        raise ValueError


LINES = {"level": level_line, "start": start_line, "goals": goals_line, "once": volumes_line("once"),
         "edges": volumes_line("edges"), "over": rule_line("overs"), "hold": rule_line("holds"), "after": rule_line("afters"),
         "onward": onward_line, "way": many_line("ways"), "or": or_line, "jump": one_line("jumps"), "leap": leap_line,
         "run": run_line, "dash": dash_line, "rest": one_line("rests"), "avoid": avoid_line, "hole": hole_line,
         "stand": only_line("stands"), "look": only_line("looks"), "stay": only_line("stays"), "cover": cover_line,
         "use": one_line("uses"), "press": one_line("presses"), "cut": cut_line, "blade": many_line("blades"),
         "board": many_line("boards"), "fly": many_line("flies"), "deck": deck_line}


def read_ways(path):
    """Parse PATH into the entries defined by complete(). Raise ValueError for invalid lines or missing required lines.
    The result also records the file name, absolute path and modification time in nanoseconds."""
    name = os.path.basename(path)
    got = complete({"file": name, "path": os.path.abspath(path), "changed": os.stat(path).st_mtime_ns})
    with open(path, encoding="utf-8") as f:
        for number, line in enumerate(f, 1):
            words = line.split("#", 1)[0].replace(",", " ").replace(";", " ").split()
            if not words:
                continue
            try:
                LINES[words[0]](got, words[1:])
            except (KeyError, ValueError, IndexError):
                raise ValueError("line %d of %s is no line of a way file: %s" % (number, name, line.strip()[:80]))
    if any(vol not in got["blades"] for vol in got["cuts"]):
        raise ValueError("%s: a volume's cut line without a blade line" % name)
    if any(vol not in got["boards"] for vol in got["flies"]) or any(vol not in got["ways"] for vol in got["ors"]):
        raise ValueError("%s: a volume's fly line without a board line, or its or line without a way" % name)
    for vol, deck in got["decks"].items():
        if any(k not in deck for k in ("box", "post", "down")):
            raise ValueError("%s: volume %d's deck lines lack its box, its post or its way down" % (name, vol))
        if len(deck["down"]) < 2:
            raise ValueError("%s: volume %d's way down needs at least two points" % (name, vol))
    return got
