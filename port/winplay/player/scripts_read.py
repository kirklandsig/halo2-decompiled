"""port/winplay/player/scripts_read.py: what a script thread's expression says that it waits for.

port/linker/scripts.py builds the expression tree in hs_expression(). Its nodes are
("call", function, evaluator, [arguments]), ("script", index, [arguments]), ("global", index),
("value", type, value) or ("...",) for a truncated or unreadable node."""

from winplay.player.common import LEVEL_GO_ON, LEVEL_SLEEP_UNTIL, LEVEL_VOLUME_TESTS

# Script function numbers. BLOCK returns the last argument's value, ALL requires every argument
# to be true, and NOT negates its argument.
LEVEL_BLOCK, LEVEL_ALL, LEVEL_NOT = 0, 5, 25
LEVEL_BOOLEAN = 5               # the script type of a boolean constant
GLOBAL_VALUE_OFFSET = 0x20ec    # first value in the script globals' data
GLOBAL_SLOT_SIZE = 8            # bytes between values
SCRIPT_GLOBAL = "g_hs_global_values->0x44->0x%x:i32"


def script_global_spec(index):
    """The watch of a script global's value."""
    return SCRIPT_GLOBAL % (GLOBAL_VALUE_OFFSET + GLOBAL_SLOT_SIZE * index)


def parts(expr):
    """(an expression's kind, its function or index, its arguments); (None, None, ()) for one that runs nothing."""
    if not isinstance(expr, (tuple, list)) or not expr or expr[0] not in ("call", "script"):
        return None, None, ()
    kind, number, *_, arguments = expr
    return kind, number, arguments or ()


def constant(expr):
    """(A constant's type, its value); (None, None) for any other expression."""
    kind, *more = expr if isinstance(expr, (tuple, list)) and expr else (None,)
    return tuple(more) if kind == "value" else (None, None)


def expr_calls(expr):
    """Collect function numbers from nested "call" nodes. Stop at a "script" node."""
    kind, function, args = parts(expr)
    if kind != "call":
        return set()
    return {function}.union(*(expr_calls(a) for a in args))


def is_structure_wait(chain, expr):
    """Return True for a sleep-until thread whose expression reads the current structure index."""
    return LEVEL_SLEEP_UNTIL in chain and not expr_calls(expr).isdisjoint(LEVEL_GO_ON)


def structure_wanted(expr):
    """The index a wait compares the level's structure index with: the constant beside a call of a LEVEL_GO_ON function; or
    None."""
    kind, _, args = parts(expr)
    if kind != "call":
        return None
    if any(called == "call" and number in LEVEL_GO_ON for called, number, _ in map(parts, args)):
        for _, value in map(constant, args):
            if isinstance(value, int):
                return value & 0xffff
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
    _, volume = constant(args[0]) if args else (None, None)
    if kind == "call" and function in tests and volume is not None:
        yield volume & 0xffff, turned
    if kind == "call" and function == LEVEL_NOT:
        turned = not turned
    for a in args:
        yield from tested_volumes(a, tests, turned)


def volume_tests(expr, tests=LEVEL_VOLUME_TESTS):
    """Return the volumes tested by the expression in order of first appearance."""
    return list(dict.fromkeys(v for v, _ in tested_volumes(expr, tests)))


def volumes_out(expr, tests=LEVEL_VOLUME_TESTS):
    """Return the sorted volumes whose tests are all negated. The player waits outside those boxes."""
    got = list(tested_volumes(expr, tests))
    return sorted(set(v for v, _ in got) - set(v for v, turned in got if not turned))


def always_false(expr):
    """Checks whether an expression can only be false.
    Recognizes a false boolean constant, a block ending in such an expression, or an ALL with such an argument.
    Only the low byte of a boolean value counts."""
    kind_of_value, value = constant(expr)
    if kind_of_value is not None:
        return kind_of_value == LEVEL_BOOLEAN and isinstance(value, int) and not value & 0xff
    kind, function, args = parts(expr)
    if kind != "call" or not args:
        return False
    return always_false(args[-1]) if function == LEVEL_BLOCK else function == LEVEL_ALL and any(map(always_false, args))


def condition_never_true(expr):
    """Whether a wait's condition is always false. A timeout can still end the wait."""
    kind, function, args = parts(expr)
    return kind == "call" and function == LEVEL_SLEEP_UNTIL and bool(args) and always_false(args[0])
