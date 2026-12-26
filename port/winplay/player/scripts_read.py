"""port/winplay/player/scripts_read.py: what a script thread's expression says that it waits for.

port/linker/scripts.py builds the expression tree in hs_expression(). Its nodes are
("call", function, evaluator, [arguments]), ("script", index, [arguments]), ("global", index),
("value", type, value) or ("...",) for a truncated or unreadable node."""

from winplay.player.common import LEVEL_GO_ON, LEVEL_SLEEP_UNTIL, LEVEL_VOLUME_TESTS

# Script function numbers. BLOCK returns the last argument's value, ALL requires every argument
# to be true, and NOT negates its argument.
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
    """Collect function numbers from nested "call" nodes. Stop at a "script" node."""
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
    """Decode a structure goal. "sN" gives (N, None), "sN/V" gives (N, V), and a group of
    ordinary volume goals gives (None, None)."""
    if not isinstance(group[0], str):
        return None, None
    to, _, by = group[0][1:].partition("/")
    return int(to), int(by) if by else None


def tested_volumes(expr, tests, turned=False):
    """Yields the trigger volumes an expression tests objects in, as (volume, negated) in order, including repeats.
    TESTS lists functions whose first argument is a volume. Each enclosing NOT flips the negation flag."""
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
    """Return the sorted volumes whose tests are all negated. The player waits outside those boxes."""
    got = list(tested_volumes(expr, tests))
    return sorted(set(v for v, _ in got) - set(v for v, turned in got if not turned))


def always_false(expr):
    """Checks whether an expression can only be false.
    Recognizes a false boolean constant, a block ending in such an expression, or an ALL with such an argument.
    Only the low byte of a boolean value counts."""
    if isinstance(expr, (tuple, list)) and expr and expr[0] == "value":
        return expr[1] == LEVEL_BOOLEAN and isinstance(expr[2], int) and not expr[2] & 0xff
    kind, function, args = parts(expr)
    if kind != "call" or not args:
        return False
    return always_false(args[-1]) if function == LEVEL_BLOCK else function == LEVEL_ALL and any(map(always_false, args))


def condition_never_true(expr):
    """Whether a wait's condition is always false. A timeout can still end the wait."""
    kind, function, args = parts(expr)
    return kind == "call" and function == LEVEL_SLEEP_UNTIL and bool(args) and always_false(args[0])
