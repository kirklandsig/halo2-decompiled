"""A game's variant: where each of its settings is, and their values."""
import struct

from runner.facts import VARIANT_ENGINE

VARIANT_AT, VARIANT_SIZE = 0x13c, 0x130                 # the variant in the game options
# The numbers are the game's own for its settings. docs/measuring.md says what most of them do ("How a game ends"),
# docs/screens.md which menu page has each one. 0x1 to 0x9 are the game types' scores to win.
# game_variant_set_setting's table: where each setting a menu offers is in the variant (and NOT_OFFERED's):
# "bit" (of a long), "long", "word" or "byte". A type's own settings share
# the words from +0xf0, so a setting is looked at for its own type only
NUMBER_FIELDS = dict([(i, ("long", 0x50)) for i in range(1, 10)] + [(0x4b + i, ("byte", 0xcc + i)) for i in range(9)] +
                     [(0x0, ("long", 0x4c)), (0xa, ("long", 0x54)), (0x5a, ("long", 0x78)), (0x10, ("long", 0x7c)),
                      (0x11, ("long", 0x80)), (0x12, ("long", 0x84)), (0x13, ("long", 0x88)), (0x17, ("long", 0xa4)),
                      (0x19, ("long", 0xa8)), (0x1a, ("long", 0xac)), (0x57, ("byte", 0xd5)), (0x59, ("byte", 0xd6)),
                      (0x5e, ("byte", 0xd7)), (0x4a, ("word", 0xf0)), (0x62, ("word", 0xf2)), (0x2c, ("word", 0xf6)),
                      (0x2d, ("word", 0xf8)), (0x2f, ("word", 0xfa)), (0x3f, ("word", 0x108)),
                      (0x5f, ("word", 0x10a))] +
                     [(i, ("word", 0xf4)) for i in (0x28, 0x2b, 0x60, 0x63)] +
                     [(i, ("long", 0xf4)) for i in (0x36, 0x3d)] + [(i, ("long", 0xf8)) for i in (0x37, 0x40)] +
                     [(i, ("long", 0xfc)) for i in (0x38, 0x41)] + [(i, ("long", 0x100)) for i in (0x3a, 0x43)] +
                     [(i, ("long", 0x104)) for i in (0x32, 0x3b)])
# (those that are one bit of a long: of the flags every type has, and of the type's own)
FLAG_FIELDS = dict((i, ("bit", 0x48, bit)) for i, bit in (
    (0xb, 3), (0xc, 4), (0x14, 1), (0x15, 2), (0x16, 6), (0x18, 7), (0x54, 8), (0x55, 9), (0x56, 10), (0x58, 11),
    (0x68, 12), (0x69, 13), (0x6f, 14), (0x5b, 0)))
TYPE_FLAG_FIELDS = dict((i, ("bit", 0xf0, bit)) for bit, those in enumerate((
    (0x1c, 0x26, 0x2e, 0x49), (0x1d, 0x27, 0x33, 0x3c, 0x47, 0x64), (0x1e, 0x29, 0x34, 0x48, 0x5c, 0x66),
    (0x2a, 0x35, 0x3e, 0x44, 0x67), (0x39, 0x42, 0x45, 0x65), (0x46, 0x61), (0x6a, 0x6c, 0x6d), (0x6b, 0x6e)))
    for i in those)
FIELDS = {**NUMBER_FIELDS, **FLAG_FIELDS, **TYPE_FLAG_FIELDS}
# SHARED covers the player, vehicle, and weapons and equipment pages. COMMON adds the other common settings.
# OFFERED adds the settings specific to each engine, including its score limit and team options. Its keys are the game
# types: 1 Capture the Flag, 2 Slayer, 3 Oddball, 4 King, 7 Juggernaut, 8 Territories, 9 Assault (named in game.py).
SHARED = (0x5a, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x68, 0x69, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f, 0x51, 0x52, 0x59, 0x5e,
          0x58, 0x53, 0x57, 0x56, 0x54, 0x55)
COMMON = SHARED + (0x0, 0xa, 0xb, 0xc, 0x18, 0x19, 0x1a)
OFFERED = {2: (0x2, 0x1c, 0x1d, 0x1e, 0x5b, 0x17, 0x16, 0x6f),
           1: (0x1, 0x32, 0x33, 0x35, 0x34, 0x36, 0x37, 0x38, 0x6a, 0x6b, 0x39, 0x3a, 0x16, 0x6f),
           3: (0x3, 0x2b, 0x2c, 0x2d, 0x66, 0x64, 0x2e, 0x2f, 0x5b, 0x17, 0x16, 0x6f),
           4: (0x4, 0x26, 0x28, 0x27, 0x29, 0x2a, 0x65, 0x5b, 0x17, 0x16, 0x6f),
           7: (0x7, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x60, 0x6c),
           8: (0x8, 0x4a, 0x62, 0x63, 0x16, 0x6f),
           9: (0x9, 0x3b, 0x43, 0x3c, 0x5c, 0x3d, 0x3f, 0x61, 0x40, 0x41, 0x6d, 0x6e, 0x42, 0x16, 0x6f)}
# what a type has and keeps, though no menu offers it: the initial bomb fuse in seconds
# Zero starts the fuse at 10 seconds. Each second the game caps the time left at the longer of
# 5 seconds and the objective reset time.
NOT_OFFERED = {9: (0x5f,)}


def engine_of(raw):
    """Return the game type from the full variant bytes."""
    return struct.unpack_from("<i", raw, VARIANT_ENGINE)[0]


def variant_values(raw):
    """Each setting a variant's type offers and its value, from its bytes."""
    out = {}
    for setting in COMMON + OFFERED.get(engine_of(raw), ()):
        kind, at = FIELDS[setting][:2]
        value, = struct.unpack_from({"bit": "<I", "long": "<i", "word": "<h", "byte": "<B"}[kind], raw, at)
        out[setting] = value >> FIELDS[setting][2] & 1 if kind == "bit" else value
    return out


def values_of(text):
    """Decode a saved hex reading. It starts at the engine field, so pad the omitted header before reading offsets."""
    return variant_values(bytes(VARIANT_ENGINE) + bytes.fromhex(text))
