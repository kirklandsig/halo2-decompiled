"""port/winplay/player/scripts_read.py: what a script thread's expression says that it waits for.

An expression has the form port/link.py's reader gives it: ("call", function, evaluator, [arguments]), ("script", index,
[arguments]), ("global", index), ("value", type, value) or ("...",) where it was cut off."""

from winplay.player.common import LEVEL_GO_ON, LEVEL_SLEEP_UNTIL, LEVEL_VOLUME_TESTS

# the script functions, by their numbers: one that runs its arguments in turn, its value the last one's; one that is true when
# all of its arguments are; one that turns its argument over
LEVEL_BLOCK, LEVEL_ALL, LEVEL_NOT = 0, 5, 25
LEVEL_BOOLEAN = 5               # the script type of a boolean constant
SCRIPT_GLOBAL = "g_hs_global_values->0x44->0x%x:i32"


def script_global_spec(index):
    """The watch of a script global's value."""
    return SCRIPT_GLOBAL % (0x20ec + 8 * index)


def parts(expr):
    """(an expression's kind, its function or index, its arguments); (None, None, ()) for one that runs nothing."""
    if not isinstance(expr, (tuple, list)) or not expr or expr[0] not in ("call", "script"):
        return None, None, ()
    return expr[0], expr[1], expr[-1] or ()


def expr_calls(expr):
    """The script functions that an expression calls."""
    kind, function, args = parts(expr)
    got = {function} if kind == "call" else set()
    return got.union(*(expr_calls(a) for a in args)) if kind == "call" else got


def structure_wanted(expr):
    """The index a wait compares the level's structure index with: the constant beside a call of a LEVEL_GO_ON function; or
    None."""
    kind, _, args = parts(expr)
    if kind != "call":
        return None
    if any(parts(a)[0] == "call" and parts(a)[1] in LEVEL_GO_ON for a in args):
        for a in args:
            if a and a[0] == "value" and isinstance(a[2], int):
                return a[2] & 0xffff
    return next((got for got in map(structure_wanted, args) if got is not None), None)


def structure_goal(group):
    """What a goal of a way file's "goals" line asks of the level's structure: (structure, the volume that is to bring it or
    None) for "sN" and "sN/V"; (None, None) for a goal of volumes."""
    if not isinstance(group[0], str):
        return None, None
    to, _, by = group[0][1:].partition("/")
    return int(to), int(by) if by else None


def tested_volumes(expr, tests, turned=False):
    """The trigger volumes that an expression tests objects in, in the order met: [(volume, whether the test stands under an
    odd number of nots)]. TESTS: the functions that do, whose first argument is the volume."""
    kind, function, args = parts(expr)
    if kind == "call" and function in tests and args and args[0][0] == "value":
        yield args[0][2] & 0xffff, turned
    if kind == "call" and function == LEVEL_NOT:
        turned = not turned
    for a in args:
        yield from tested_volumes(a, tests, turned)


def volume_tests(expr, tests=LEVEL_VOLUME_TESTS):
    """Those volumes, each once."""
    return list(dict.fromkeys(v for v, _ in tested_volumes(expr, tests)))


def volumes_out(expr, tests=LEVEL_VOLUME_TESTS):
    """Those whose every test stands under an odd number of nots: a wait on them asks the player to be out of the box."""
    got = list(tested_volumes(expr, tests))
    return sorted(set(v for v, _ in got) - set(v for v, turned in got if not turned))


def always_false(expr):
    """Whether an expression can only give false."""
    if isinstance(expr, (tuple, list)) and expr and expr[0] == "value":
        return expr[1] == LEVEL_BOOLEAN and isinstance(expr[2], int) and not expr[2] & 0xff
    kind, function, args = parts(expr)
    if kind != "call" or not args:
        return False
    return always_false(args[-1]) if function == LEVEL_BLOCK else function == LEVEL_ALL and any(map(always_false, args))


def never_ends(expr):
    """Whether a wait can never pass, for what it waits for is always false: a script that looks after a volume for ever."""
    kind, function, args = parts(expr)
    return kind == "call" and function == LEVEL_SLEEP_UNTIL and bool(args) and always_false(args[0])
