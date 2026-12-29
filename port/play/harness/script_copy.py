"""What is changed in a run's own copy of a gamepad script: the difficulty, the film before the title, and the parts
that the driver plays."""
import re

import game_copy

# The campaign's difficulty screen has four entries. It opens on the last choice for solo or squad play
# (profile_and_variant_screens.cpp). Both default to the second entry. A script's line that
# chooses there says so in its comment
DIFFICULTIES = ("easy", "normal", "heroic", "legendary")
DIFFICULTY_DEFAULT = 1
DIFFICULTY_LINE = "choose difficulty"
DIFFICULTY_LEAD = 8.0       # seconds before that line's press at which the moves to the entry begin

# The opening film lasts 18.6 s. During a map copy, it accepts a skip once the wait for the copy ends
# (src/maps/loading.cpp).
# Start can end the film before the title screen sees it. Tap X three times instead, then press
# Start at FILM_TITLE or later. FILM_TAPS gives the seconds before that press.
FILM_ENDING = ".bik"          # (the port finds a file whatever the case of its name)
FILM_LINE, FILM_TITLE, FILM_TAPS = "title screen", 30.0, (20.0, 14.0, 8.0)

# the driver's own way through the menus (its menus option) for each script whose menus' presses it can make
MENU_SCRIPTS = {"campaign": "new", "campaign-timed": "new", "campaign-slow": "new", "tutorial": "new",
                "resume": "saved", "level-list": "levels", "split-campaign": "shared"}
# the words of those presses' comments that name the screen
MENU_NOTES = (FILM_LINE, "choose profile", "profile name keyboard", "online sign-in offer", "main menu",
              "campaign options", "select level", DIFFICULTY_LINE, "difficulty screen", "spare", "sign-in screen",
              "the new profile:", "lobby")

# the lines between these two are the driver's to replace, those after them are held until it gives them back; to a run
# without it both are comments
HAND_OVER, GIVEN_BACK = "# drive: hand over", "# drive: given back"

SECONDS_RE = re.compile(r"^\d+(\.\d+)?$")


def with_difficulty(text, name, opens_on=DIFFICULTY_DEFAULT):
    """Select the named difficulty in the script. If any marked choice begins with "screen:",
    change the row number for every such choice and leave timed presses alone. Rows start at 1.
    Otherwise insert d-pad taps a second apart before the first marked press timed in seconds.
    The starting entry is opens_on, counting from 0."""
    if name not in DIFFICULTIES:
        raise ValueError("a difficulty is one of: %s" % ", ".join(DIFFICULTIES))
    entry, lines = DIFFICULTIES.index(name), text.split("\n")
    chooses = [i for i, l in enumerate(lines) if DIFFICULTY_LINE in l.partition("#")[2]]
    waiting = [i for i in chooses if lines[i].startswith("screen:")]
    if waiting:
        row, step = str(entry + 1), re.compile(r"^(screen:[^:\s]+)(?::\d+)?(\s+)(focus\s+\d+)?")

        def select_row(match):
            """Set the row in the focus action or, for a button press, in the screen wait."""
            screen, space, focus = match.groups()
            if focus:
                return screen + space + "focus " + row
            return screen + ":" + row + space

        for i in waiting:
            lines[i] = step.sub(select_row, lines[i], count=1)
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
    """Whether the player's copy of the game has films, in a folder beside its maps."""
    return bool(data) and any(name.lower().endswith(FILM_ENDING) for name in game_copy.files_one_folder_deep(data))


def with_film(text):
    """Insert the film taps before the first title step timed in seconds. If necessary, delay that step
    and all later absolute times in seconds. Leave the script alone if there is no such step."""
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
    """Comment out the menu steps the driver takes over, preserving line numbers.
    Return (edited text, number of steps commented out)."""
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
    """Return (text before the first hand-over, held lines, number of steps the driver replaces).
    Hold the steps after each GIVEN_BACK up to the next HAND_OVER. Keep later HAND_OVER markers
    so the driver knows when to take over again. Raise ValueError if the markers do not alternate."""
    lines = text.split("\n")
    marks = [i for i, l in enumerate(lines) if l.strip().startswith("# drive: ")]
    if not marks:
        return text, [], 0
    if len(marks) % 2 or not all(lines[i].strip().startswith(HAND_OVER) for i in marks[::2]) or \
            not all(lines[i].strip().startswith(GIVEN_BACK) for i in marks[1::2]):
        raise ValueError("each hand-over line (%s) followed by its end (%s), in turn" % (HAND_OVER, GIVEN_BACK))

    def steps(a, b):
        return [l for l in lines[a:b] if l.split("#")[0].strip()]
    replaced, held = 0, []
    for k in range(0, len(marks), 2):
        a, b = marks[k], marks[k + 1]
        replaced += len(steps(a + 1, b))
        held += ([lines[a].strip()] if k else []) + steps(b + 1, marks[k + 2] if k + 2 < len(marks) else len(lines))
    return "\n".join(lines[:marks[0]]) + "\n", held, replaced
