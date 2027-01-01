"""Check the lists of driver state keys and their writers against the Python source.
One list belongs to the driver in driver/state.py. The other covers the extra keys used
by the Windows rules in winplay/driver_rules."""
import ast
import collections
import os

from driver import state
from tests.common import HERE, check, scratch
from winplay import driver_rules

NAMING = {"looks_again": 0, "since_when": 1}        # {who writes the key passed to it: the index of that argument}
CHANGES = {"add", "append", "clear", "discard", "extend", "pop", "remove", "update"}    # what changes a value in place


def is_state(node):
    """Return True for the name s or any attribute named s, including self.s and d.s."""
    return isinstance(node, ast.Name) and node.id == "s" or isinstance(node, ast.Attribute) and node.attr == "s"


def text_of(node):
    """Return the value of a string literal or None for any other expression."""
    return node.value if isinstance(node, ast.Constant) and isinstance(node.value, str) else None


def called_function(node):
    """Return the expression being called, or None for a node other than a call."""
    return node.func if isinstance(node, ast.Call) else None


def key_of(node):
    """Return the string literal key in a state subscript or a call to get, pop or setdefault.
    Return None for other expressions or keys that are not string literals."""
    if isinstance(node, ast.Subscript):
        return text_of(node.slice) if is_state(node.value) else None
    called = called_function(node)
    if isinstance(called, ast.Attribute) and called.attr in ("get", "pop", "setdefault") and is_state(called.value):
        return text_of(node.args[0])
    return None


def key_kept(node):
    """The literal key argument of a call named in NAMING, or None if the scan finds no such key."""
    called = called_function(node)
    name = called.attr if isinstance(called, ast.Attribute) else called.id if isinstance(called, ast.Name) else None
    return text_of(node.args[NAMING[name]]) if name in NAMING else None


def keys_of(source):
    """(The keys of s that a file names, those of them it writes.) A direct subscript assignment or deletion
    inside a stored value counts as writing its key, as does a direct call to a method in CHANGES.
    The scan does not follow local names for stored values."""
    named, written = set(), set()
    for node in ast.walk(ast.parse(source)):
        called = called_function(node)
        named.add(key_of(node))
        written.add(key_kept(node))
        if isinstance(node, ast.Compare) and is_state(node.comparators[0]):
            named.add(text_of(node.left))
        if isinstance(node, ast.Subscript) and isinstance(node.ctx, (ast.Store, ast.Del)):
            written.add(key_of(node.value))
            if isinstance(node.ctx, ast.Store):
                written.add(key_of(node))
        if isinstance(called, ast.Attribute):
            if called.attr == "setdefault":
                written.add(key_of(node))
            if called.attr in CHANGES:
                written.add(key_of(called.value))
            if called.attr == "update" and is_state(called.value):
                written |= {word.arg for word in node.keywords}
                written |= {text_of(key) for given in node.args if isinstance(given, ast.Dict) for key in given.keys}
    return (named | written) - {None}, written - {None}


def compare(listed, folder, others=(), **files):
    """Check that listed covers exactly the state keys the scan finds, names their writers
    and gives each key a meaning. Scan the Python files under folder and any extra files
    passed by keyword, with part names as keywords and paths as values.
    Exclude keys in others from the comparison of used and listed keys."""
    named, writers = set(), collections.defaultdict(set)
    excluded = set(others)
    for at, _, names in os.walk(folder):
        files.update((os.path.relpath(os.path.join(at, n), folder)[:-3].replace(os.sep, "."), os.path.join(at, n))
                     for n in names if n.endswith(".py"))
    for part, path in sorted(files.items()):
        with open(path, encoding="utf-8") as f:
            uses, writes = keys_of(f.read())
        named |= uses - excluded
        for key in writes:
            writers[key].add(part)
    missing = named - listed.keys()
    unused = listed.keys() - named
    assert not missing, "not in the list: %s" % sorted(missing)
    assert not unused, "listed, and used nowhere: %s" % sorted(unused)
    wrong = {}
    for key, (parts, _) in listed.items():
        actual = ", ".join(sorted(writers[key]))
        if actual != parts:
            wrong[key] = actual
    assert not wrong, "written by others than the list says: %s" % wrong
    assert all(meaning for _, meaning in listed.values())


def check_wrong_writers():
    """Check that a mismatch names all actual writers in order and leaves matching keys out."""
    for part in ("walk", "fight"):
        with open(os.path.join(scratch(), part + ".py"), "w") as f:
            f.write('s["goal"] = 1\ns.get("tick")\n')
    try:
        compare({"goal": ("walk", "target"), "tick": ("", "time")}, scratch())
    except AssertionError as error:
        assert str(error) == "written by others than the list says: {'goal': 'fight, walk'}", error
    else:
        raise AssertionError("missing writer accepted")


@check
def the_state_is_listed():
    """Check that the list matches the driver keys and writers the scan finds. The same check covers the keys
    that the rules for the Windows image add, which are none of the driver's."""
    shared = state.KEYS.keys() & driver_rules.KEYS.keys()
    assert state.new_state() == {} and not shared, shared
    compare(state.KEYS, os.path.join(HERE, "driver"), drive=os.path.join(HERE, "drive.py"))
    compare(driver_rules.KEYS, os.path.dirname(driver_rules.__file__), others=state.KEYS)
    check_wrong_writers()


@check
def a_use_of_the_state_is_found():
    """Check which uses of literal state keys count as reads or writes.
    Direct changes such as appending to a stored list count as writes. Removing a key with pop or del counts only
    as a use. Ignore subscripts on t and keys supplied by a variable."""
    source = 's["a"] = 1; self.s["b"].append(2); s.setdefault("c", []); s.update({"d": 1}, e=2); s.get("f"); "g" in s\n' \
             's["h"]["x"] = 3; s.pop("i"); t["j"] = 1; del s["k"]; d.s.get("l", {}).pop(3); s[name] = 2\n' \
             'self.looks_again("m", 5); since_when(s, "n", 1, 2)\n'
    assert keys_of('del s["outer"]["inner"]') == ({"outer"}, {"outer"})
    named, written = keys_of(source)
    assert (named, written) == (set("abcdefghiklmn"), set("abcdehlmn")), (named, written)
