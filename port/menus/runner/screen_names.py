"""The game source's own class name for each screen's number."""
import glob
import os
import re

from runner import GAME_SOURCE
from runner.source_numbers import source_in_numbers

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
# a constructor that passes the base an inline function of its mode (the emblem screens': emblem_screen_id(mode)); that
# function's cases give the ids, read from its body (`screen_id = 0x31;` ...)
SCREEN_ID_FUNC_RE = r"\b(?:long|int)\s+%s\s*\([^)]*\)\s*\{(.*?)\n\}"
SCREEN_ID_SET_RE = re.compile(r"\bscreen_id\s*=\s*(\d+)\s*;")
NUMBER_RE = re.compile(r"^(0x[0-9a-fA-F]+|\d+)$")


def screen_names(src=GAME_SOURCE):
    """Screen id -> the game source's class names for it: each screen's constructor passes its id to a screen base (or
    an inline function of its mode that gives it), or its load procedure passes the id to the constructor (after the
    parameters where the constructor takes the screen id there, or first), or sets it on the screen it made. An id may
    be a number there or have a name."""
    texts = []
    for path in sorted(glob.glob(os.path.join(src, "*.cpp"))):
        with open(path, errors="replace") as f:
            text = f.read()
        if any(word in text for word in SCREEN_WORDS):
            texts.append(source_in_numbers(path))
    ctors = []
    for text in texts:
        for m in SCREEN_CTOR_RE.finditer(text):
            params = [p.strip() for p in m.group(2).split(",")]
            ctors.append((m.group(1), params, m.group(3), m.group(4).strip(), text))
    bases = set(SCREEN_BASES)
    grew = True
    while grew:
        grew = False
        for cls, params, base, first, _ in ctors:
            if (cls not in bases and base in bases and params and params[0].split()[-1:] == ["screen_id"]
                    and first == "screen_id"):
                bases.add(cls)
                grew = True
    id_fourth = set(cls for cls, params, _, _, _ in ctors
                    if len(params) > 3 and params[3].split()[-1:] == ["screen_id"])
    names = {}

    def add(sid, cls):
        names.setdefault(int(sid), set()).add(cls)
    for cls, params, base, first, text in ctors:
        if base not in bases:
            continue
        if NUMBER_RE.match(first):
            add(first, cls)
            continue
        call = re.match(r"^(\w+)\s*\(", first)
        if call:
            for body in [m.group(1) for t in texts
                         for m in re.finditer(SCREEN_ID_FUNC_RE % re.escape(call.group(1)), t, re.S)][:1]:
                for sid in SCREEN_ID_SET_RE.findall(body):
                    add(sid, cls)
    # the plain words first: most files have none, and the patterns are slow over the whole source
    for text in texts:
        if "parameters->channel" in text:
            for m in SCREEN_NEW_RE.finditer(text):
                if m.group(1) in id_fourth:
                    add(m.group(2), m.group(1))
            for m in SCREEN_NEW_FIRST_RE.finditer(text):
                add(m.group(2), m.group(1))
        if "screen->screen_id" in text:
            for m in SCREEN_SET_RE.finditer(text):
                add(m.group(2), m.group(1))
        # a constructor that gives itself another id in another window (the pause screen's stick and button layouts)
        if "\tset_screen_id(" in text:
            for m in SCREEN_OWN_RE.finditer(text):
                add(m.group(2), m.group(1))
    return dict((k, "/".join(sorted(v))) for k, v in names.items())
