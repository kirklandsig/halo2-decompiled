"""The game source's own class name for each screen's number."""
import re

from runner import ROOT
from runner.source_numbers import game_files, source_in_numbers

# the screen bases: each takes the screen id first; a class whose own constructor takes `long screen_id` first and
# passes it on first to a screen base is one too (the profile settings screens' c_profile_setting_screen)
SCREEN_BASES = ("c_ui_screen", "c_screen_with_menu", "c_dialog_screen")
SCREEN_CTOR_RE = re.compile(r"\b(\w+)::\1\s*\(([^)]*)\)\s*:\s*(\w+)\s*\(\s*([^,()]+(?:\([^()]*\))?)\s*,", re.S)
# a file that makes a screen has one of these words; only such files are read with their numbers written out, since that
# takes its time
SCREEN_WORDS = SCREEN_BASES + ("screen_id", "parameters->channel")
# a load procedure that passes a number to the constructor after the parameters: the id only when that constructor's
# fourth parameter is the screen id (the maps and game types screens'; the playlist and emblem screens take a mode
# there)
SCREEN_NEW_RE = re.compile(
    r"new\s+(\w+)\s*\(\s*parameters->channel\s*,\s*parameters->window_slot\s*,\s*parameters->user_flags\s*,"
    r"\s*(\d+)\s*[,)]")
# a load procedure that passes the id first (the custom game profile screen's: new c_custom_game_profile_screen(0xf,
# parameters->channel, ...))
SCREEN_NEW_FIRST_RE = re.compile(r"new\s+(\w+)\s*\(\s*(\d+)\s*,\s*parameters->channel\s*,"
                                 r"\s*parameters->window_slot\s*,")
# a load procedure that sets the id after the constructor (the variant category options screen's: new
# c_variant_category_options_screen(...), then screen->screen_id = 0xde), in the same procedure
SCREEN_SET_RE = re.compile(r"\b(\w+)\s*\*\s*screen\s*=\s*new\s+\1\s*\([^;]*;(?:(?!\n\}).)*?"
                           r"screen->screen_id\s*=\s*(\d+)\s*;", re.S)
# a constructor that gives its screen another id for another window
SCREEN_OWN_RE = re.compile(r"\n(\w+)::\1\([^{;]*\{(?:(?!\n\}).)*?\n\t+set_screen_id\((\d+)\);", re.S)
# a constructor that passes the base an inline function of its mode (the emblem screens':
# emblem_screen_id(emblem_part)); that function's cases give the ids, read from its body (`screen_id = 0x31;` ...)
SCREEN_ID_FUNC_RE = r"\b(?:long|int)\s+%s\s*\([^)]*\)\s*\{(.*?)\n\}"
SCREEN_ID_SET_RE = re.compile(r"\bscreen_id\s*=\s*(\d+)\s*;")
NUMBER_RE = re.compile(r"^(0x[0-9a-fA-F]+|\d+)$")


def screen_texts(root):
    """The text of each source file that makes a screen, with its named numbers written out."""
    out = []
    for name, path in game_files(root).items():
        if not name.endswith(".cpp"):
            continue
        with open(path, errors="replace") as f:
            text = f.read()
        if any(word in text for word in SCREEN_WORDS):
            out.append(source_in_numbers(name, root))
    return out


def screen_constructors(texts):
    """Return the class, parameters, first initializer name and its first argument for each matching constructor.
    The pattern looks for a constructor definition with an initializer list. The first initializer must have
    a comma after its first argument."""
    return [(m.group(1), [p.strip() for p in m.group(2).split(",")], m.group(3), m.group(4).strip())
            for text in texts for m in SCREEN_CTOR_RE.finditer(text)]


def screen_bases(constructors):
    """Return the set of screen base classes. Start with SCREEN_BASES. Add each class whose constructor takes
    screen_id as its first parameter and passes it as the first argument to a known screen base.
    Repeat until no more classes qualify."""
    bases, more = set(), set(SCREEN_BASES)
    while more:
        bases |= more
        more = set(cls for cls, params, base, first in constructors
                   if base in bases and params[0].split()[-1:] == ["screen_id"] and first == "screen_id") - bases
    return bases


def ids_given_to_bases(texts, constructors):
    """(id, class) for each constructor that gives a screen base a number, or an inline function of its mode."""
    bases = screen_bases(constructors)
    for cls, _, base, first in constructors:
        call = re.match(r"^(\w+)\s*\(", first)
        if base in bases and NUMBER_RE.match(first):
            yield first, cls
        elif base in bases and call:
            function = re.compile(SCREEN_ID_FUNC_RE % re.escape(call.group(1)), re.S)
            body = next((m.group(1) for m in map(function.search, texts) if m), "")
            yield from ((screen_id, cls) for screen_id in SCREEN_ID_SET_RE.findall(body))


def ids_given_later(texts, constructors):
    """(id, class) for each load procedure that gives a constructor the id or assigns it directly to screen->screen_id,
    and each constructor that sets another one for another window (the pause screen's stick and button layouts)."""
    takes_it_fourth = set(cls for cls, params, _, _ in constructors
                          if len(params) > 3 and params[3].split()[-1:] == ["screen_id"])
    for text in texts:
        # (the plain words first: most files have none, and the patterns are slow over the whole source)
        if "parameters->channel" in text:
            yield from ((m.group(2), m.group(1)) for m in SCREEN_NEW_RE.finditer(text) if m.group(1) in takes_it_fourth)
            yield from ((m.group(2), m.group(1)) for m in SCREEN_NEW_FIRST_RE.finditer(text))
        if "screen->screen_id" in text:
            yield from ((m.group(2), m.group(1)) for m in SCREEN_SET_RE.finditer(text))
        if "\tset_screen_id(" in text:
            yield from ((m.group(2), m.group(1)) for m in SCREEN_OWN_RE.finditer(text))


def screen_names(root=ROOT):
    """Screen id -> the game source's class names for it. An id may be a number there or have a name."""
    texts, names = screen_texts(root), {}
    constructors = screen_constructors(texts)
    for ids in (ids_given_to_bases, ids_given_later):
        for screen_id, cls in ids(texts, constructors):
            names.setdefault(int(screen_id), set()).add(cls)
    return {screen_id: "/".join(sorted(classes)) for screen_id, classes in names.items()}
