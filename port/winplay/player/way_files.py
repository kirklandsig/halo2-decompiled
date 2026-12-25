"""port/winplay/player/way_files.py: way files, what is known of a level before it is walked (ways/ has them).

A level's places do not move, so a way that has once been walked is kept, as places, and walked again. A file is lines of
these kinds; # begins a comment. V and W are trigger volumes, by their number in the level, X Y Z a place in the player's
start frame (X forward along the way the player first looks, Y to the left, Z up, from the unit's centre), G a script global:

  level N                       the level it is for, by its count of trigger volumes
  start X Y Z DEGREES           the player's start in the world, and the way it looks; without it, the run's first settled read

  goals V V/W sN sN/V ..        the volumes the story leads through, in order; V/W: any of them; sN: the level's structure N come
                                to; sN/V: come to in volume V. Only these are gone for then, by their order
  once V ..                     a goal gone for once, whichever script asks for it again
  over V  global G is|not N ..  a goal that is past once the globals read so, though a script asks for it
  hold V  global G is|not N ..  [most SECONDS]
                                the walk to V does not begin before the globals read so; the player stands
  after V  global G is|not N ..  [most SECONDS]
                                V is not gone for before the globals read so, but other waits are
  onward V W [SECONDS]          the way to W is walked in the stand after V's wait has passed, after so many seconds; with 0 it
                                begins in V's box

  way V  X Y Z  X Y Z ..        the places to walk through to volume V
  or V N  X Y Z ..              its Nth other way, taken when a door on the way before it stays shut
  jump V X Y Z                  the leg to this place is a crouched jump from the place before it
  leap V X Y Z [RUN]            the leg to it is a run from the place before it, with a jump after RUN of it: over a gap
  run V                         its way is run: no stop, no fight but with what is in the way, no retreat
  dash V                        the same, with the stick kept over from push to push
  rest V X Y Z                  a place of a run way where the unit stands until its shield is whole
  avoid V X Y R                 for the search and the planner nothing within R of (X, Y) can be walked
  hole X Y Z R                  a hole in a floor of height Z: a push that would lead over it is turned to pass it by
  edges V ..                    on the way to V, and in the stand after it, there is nothing beside the floor

  stand V X Y Z                 where the player stands after V's wait has passed
  look V X Y Z                  what the view is kept on while V's wait is too early
  stay V X Y Z                  where the unit waits for a shut door on the way to V
  cover V X0 X1 Y0 Y1 [Z0 Z1]  X Y Z ..
                                from inside that box a retreat goes by these places to the last, which is out of sight
  use V X Y Z                   a switch that V's wait is for
  press V X Y Z                 a switch beside the way to V, pressed on the way past it
  cut V [global G is|not N ..] A/B ..  and  blade V X Y Z ..
                                objects A to strike down before V, each beside object B; and where the blades for it lie
  board V X Y Z ..  and  fly V X Y Z ..
                                where the vehicles stand that the way to V is flown in; and the flight's places
  deck V X0 X1 Y0 Y1 Z0 Z1  and  deck V WORD X Y Z ..
                                V lies on board of a great object: the box in its frame that counts as on board, and places
                                there (DECK_LINES): where to fight from, the way down into V, where to call those below from,
                                the roof a hurt unit goes to, and so on (deck.py)"""

import os

from winplay.player.common import WAY_LEAP_RUN

HOLD_MOST = 900.0               # seconds a hold lasts at most when its line does not say
WAY_ONWARD = 40.0               # seconds of a stand before a way on is walked, when its line does not say
DECK_LINES = ("post", "down", "call", "roof", "off", "hide", "face", "foot")


def way_name(volume):
    """What a way leads to, in words: a planned way to an enemy has no volume."""
    return "an enemy" if volume is None else "volume %d" % volume


def complete(ways):
    """WAYS with an empty entry for each kind of line it does not have."""
    got = {"level": None, "start": None, "goals": [], "covers": [], "holes": []}
    got.update((name, set()) for name in ("once", "edges", "runs", "dashes"))
    got.update((name, {}) for name in ("ways", "ors", "jumps", "leaps", "rests", "avoid", "holds", "afters", "overs", "onwards",
                                       "stands", "looks", "stays", "uses", "presses", "cuts", "blades", "boards", "flies",
                                       "decks"))
    got.update(ways)
    return got


def volume(word):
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
    for w in words:
        got["goals"].append(["s" + "/".join(str(int(v)) for v in w[1:].split("/", 1))] if w[0] == "s" else
                            [int(v) for v in w.split("/")])


def volumes_line(name):
    def line(got, words):
        if not words:
            raise ValueError
        got[name].update(volume(w) for w in words)
    return line


def run_line(got, words):
    vol, = words
    got["runs"].add(volume(vol))


def dash_line(got, words):
    run_line(got, words)
    got["dashes"].add(volume(words[0]))


def many_line(name):
    """A line with one place or more for a volume, and there may be several such lines."""
    def line(got, words):
        got[name].setdefault(volume(words[0]), []).extend(places(words[1:]))
    return line


def one_line(name):
    """A line with one place for a volume."""
    def line(got, words):
        got[name].setdefault(volume(words[0]), []).append(place(words[1:]))
    return line


def only_line(name):
    """The one place of its kind for a volume."""
    def line(got, words):
        got[name][volume(words[0])] = place(words[1:])
    return line


def leap_line(got, words):
    run, = [float(w) for w in words[4:]] or [WAY_LEAP_RUN]
    got["leaps"].setdefault(volume(words[0]), []).append((place(words[1:4]), run))


def or_line(got, words):
    ways, number = got["ors"].setdefault(int(words[0]), []), volume(words[1])
    if not 1 <= number <= len(ways) + 1:
        raise ValueError
    if number > len(ways):
        ways.append([])
    ways[number - 1].extend(places(words[2:]))


def avoid_line(got, words):
    vol, x, y, radius = words
    got["avoid"].setdefault(volume(vol), []).append((float(x), float(y), float(radius)))


def hole_line(got, words):
    x, y, z, radius = [float(w) for w in words]
    got["holes"].append((x, y, z, radius))


def cover_line(got, words):
    vol, words = volume(words[0]), words[1:]
    size = 4 if len(words) % 3 == 1 else 6
    if len(words) < size + 3:
        raise ValueError
    got["covers"].append({"volume": vol, "box": [float(w) for w in words[:size]], "places": places(words[size:])})


def onward_line(got, words):
    if len(words) not in (2, 3):
        raise ValueError
    got["onwards"][int(words[0])] = (volume(words[1]), float(words[2]) if len(words) == 3 else WAY_ONWARD)


def rule_line(name):
    """A line with tests of script globals, and the most seconds they are waited for."""
    def line(got, words):
        rule = got[name].setdefault(volume(words[0]), {"tests": [], "most": HOLD_MOST})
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
    cut = got["cuts"].setdefault(volume(words[0]), {"tests": [], "things": []})
    asked, words = tests(words[1:])
    cut["tests"] += asked
    cut["things"] += [(int(a), int(b)) for a, b in (w.split("/") for w in words)]
    if not cut["things"]:
        raise ValueError


def deck_line(got, words):
    deck, words = got["decks"].setdefault(volume(words[0]), {}), words[1:]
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
    """A way file as {kind: what its lines say}: a dictionary by volume, a set of volumes, or a list, as complete() has them;
    "file" and "path" are where it is from, "changed" when it was last written. ValueError for what is no way file."""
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
    return got
