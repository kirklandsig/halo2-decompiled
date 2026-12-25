"""What is changed in a run's own copy of a gamepad script: the difficulty, the film before the title, and the parts
that the driver plays."""
import glob
import os
import re

# the campaign's difficulty screen: four entries, opened on the difficulty chosen last
# (src/profile_and_variant_screens.cpp), which is the second for a game with no preferences yet. A script's line that
# chooses there says so in its comment
DIFFICULTIES = ("easy", "normal", "heroic", "legendary")
DIFFICULTY_DEFAULT = 1
DIFFICULTY_LINE = "choose difficulty"
DIFFICULTY_LEAD = 8.0       # seconds before that line's press at which the moves to the entry begin

# With the player's film files the game begins with a film of 18.6 s (src/loading.cpp). It takes a button only once the
# game has read the menus' map, and a start pressed in it ends it without reaching the title. So a script played at its
# own seconds gets three taps of X before its title's start, which no screen there takes, and one that presses start
# earlier than FILM_TITLE has all its times in seconds moved on
FILM_FILES = os.path.join("*", "*.[bB][iI][kK]")            # (the port finds a file whatever the case of its name)
FILM_LINE, FILM_TITLE, FILM_TAPS = "title screen", 30.0, (20.0, 14.0, 8.0)

# the driver's own way through the menus (its menus option) for each script whose menus' presses it can make
MENU_SCRIPTS = {"campaign": "new", "campaign-timed": "new", "campaign-slow": "new", "tutorial": "new",
                "resume": "saved", "level-list": "levels", "split-campaign": "shared"}
# the words of those presses' comments that name the screen
MENU_NOTES = ("title screen", "choose profile", "profile name keyboard", "online sign-in offer", "main menu",
              "campaign options", "select level", "choose difficulty", "difficulty screen", "spare", "sign-in screen",
              "the new profile:", "lobby")

# the lines between these two are the driver's to replace, those after them are held until it gives them back; to a run
# without it both are comments
HAND_OVER, GIVEN_BACK = "# drive: hand over", "# drive: given back"

SECONDS_RE = re.compile(r"^\d+(\.\d+)?$")


def with_difficulty(text, name, opens_on=DIFFICULTY_DEFAULT):
    """The script's text with the moves to the difficulty screen's entry of that name before its press: taps of the
    direction pad from the entry OPENS_ON, a second apart. A script whose lines wait for the screen goes to a row by
    itself: there the row is changed."""
    if name not in DIFFICULTIES:
        raise ValueError("a difficulty is one of: %s" % ", ".join(DIFFICULTIES))
    entry, lines = DIFFICULTIES.index(name), text.split("\n")
    chooses = [i for i, l in enumerate(lines) if DIFFICULTY_LINE in l.partition("#")[2]]
    waiting = [i for i in chooses if lines[i].startswith("screen:")]
    if waiting:
        row, step = str(entry + 1), re.compile(r"^(screen:[^:\s]+)(?::\d+)?(\s+)(focus\s+\d+)?")
        for i in waiting:
            lines[i] = step.sub(lambda m: m.group(1) + (m.group(2) + "focus " + row if m.group(3) else ":" + row +
                                                        m.group(2)), lines[i], count=1)
        return "\n".join(lines)
    moves = entry - opens_on
    if not moves:
        return text
    for i in chooses:
        when = lines[i].split()[0]
        if SECONDS_RE.match(when):
            moved = ["%g    tap %s              # run.py --difficulty %s: the difficulty screen's entry %d of 4" % (
                float(when) - DIFFICULTY_LEAD + k, "dpad-up" if moves < 0 else "dpad-down", name, entry + 1)
                     for k in range(abs(moves))]
            return "\n".join(lines[:i] + moved + lines[i:])
    raise ValueError("no line of the script names the difficulty screen (%r in its comment, a time in seconds)" %
                     DIFFICULTY_LINE)


def film_files(data):
    """Whether the player's data folder has films, in a folder beside its maps."""
    return bool(data and glob.glob(os.path.join(glob.escape(data), FILM_FILES)))


def with_film(text):
    """The script's text with the taps that end the film, or as it is where no line of it, timed in seconds,
    names the title screen."""
    lines, first, move = text.split("\n"), None, 0.0
    for i, l in enumerate(lines):
        step, _, note = l.partition("#")
        m = re.match(r"^(\d+(?:\.\d+)?)(\s+)", step)
        if m is None or first is None and FILM_LINE not in note:
            continue
        second = float(m.group(1))
        if first is None:
            first, move = i, max(0.0, FILM_TITLE - second)
            start = second + move
        if move:
            lines[i] = ("%g" % (second + move)).ljust(len(m.group(0)) - 1) + " " + l[len(m.group(0)):]
    if first is None:
        return text
    taps = ["%-5g tap x-button            # run.py: ends the film before the title" % (start - t) for t in FILM_TAPS]
    return "\n".join(lines[:first] + taps + lines[first:])


def menu_cut(text):
    """(the text without the presses whose comments name a menu's screen, how many they were): lines timed in seconds,
    or waiting for the screen. Each is kept as a comment, so that the lines' numbers stay."""
    out, n = [], 0
    for l in text.split("\n"):
        step, _, note = l.partition("#")
        words = re.sub(r" pad [1-4] ", " ", step).split()
        if len(words) >= 3 and (SECONDS_RE.match(words[0]) or words[0].startswith(("screen:", "maybe:"))) and \
                words[1] in ("press", "tap", "focus") and \
                any(name in note for name in MENU_NOTES):
            l, n = "# by its screen: " + l, n + 1
        out.append(l)
    return "\n".join(out), n


def drive_cut(text):
    """(the followed script's first text, the held lines, how many the driver replaces). A script may hand over
    more than once: the lines after the first hand-over's end are held, those of each later one are left out of
    them, and its HAND_OVER line is kept, which tells the driver where its next part begins. ValueError where the
    markers do not alternate."""
    lines = text.split("\n")
    marks = [i for i, l in enumerate(lines) if l.strip().startswith(("# drive: hand", "# drive: given"))]
    if not marks:
        return text, [], 0
    begins = [lines[i].strip().startswith(HAND_OVER) for i in marks]
    if len(marks) % 2 or begins != [k % 2 == 0 for k in range(len(marks))]:
        raise ValueError("each hand-over line (%s) followed by its end (%s), in turn" % (HAND_OVER, GIVEN_BACK))

    def steps(a, b):
        return [l for l in lines[a:b] if l.split("#")[0].strip()]
    replaced, held = 0, []
    for k in range(0, len(marks), 2):
        a, b = marks[k], marks[k + 1]
        replaced += len(steps(a + 1, b))
        held += ([lines[a].strip()] if k else []) + steps(b + 1, marks[k + 2] if k + 2 < len(marks) else len(lines))
    return "\n".join(lines[:marks[0]]) + "\n", held, replaced
