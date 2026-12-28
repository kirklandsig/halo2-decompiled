"""Check the lists of driver state keys and their writers against the Python source.
One list belongs to the driver in driver/state.py. The other covers the extra keys used
by the Windows rules in winplay/driver_rules."""
import ast
import collections
import os

from driver import state
from tests.common import HERE, check
from winplay import driver_rules

NAMING = {"looks_again": 0, "since_when": 1}        # what keeps a tick under a key given to it, as which of its arguments
CHANGES = {"add", "append", "clear", "discard", "extend", "pop", "remove", "update"}    # what changes a value in place


def is_state(node):
    """Return True for the name s or any attribute named s, including self.s and d.s."""
    return isinstance(node, ast.Name) and node.id == "s" or isinstance(node, ast.Attribute) and node.attr == "s"


def text_of(node):
    """Return the value of a string literal or None for any other expression."""
    return node.value if isinstance(node, ast.Constant) and isinstance(node.value, str) else None


def key_of(node):
    """Return the string literal key in a state subscript or a call to get, pop or setdefault.
    Return None for other expressions or keys that are not string literals."""
    if isinstance(node, ast.Subscript):
        return text_of(node.slice) if is_state(node.value) else None
    called = node.func if isinstance(node, ast.Call) else None
    if isinstance(called, ast.Attribute) and called.attr in ("get", "pop", "setdefault") and is_state(called.value):
        return text_of(node.args[0])
    return None


def key_kept(node):
    """The key that a call of one of NAMING writes, None for any other expression."""
    called = node.func if isinstance(node, ast.Call) else None
    name = called.attr if isinstance(called, ast.Attribute) else called.id if isinstance(called, ast.Name) else None
    return text_of(node.args[NAMING[name]]) if name in NAMING else None


def keys_of(source):
    """(The keys of s that a file names, those of them it writes.) A change inside a value counts as writing its key."""
    named, written = set(), set()
    for node in ast.walk(ast.parse(source)):
        called = node.func if isinstance(node, ast.Call) else None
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
    """Check that listed covers exactly the state keys the source uses, names their writers
    and gives each key a meaning. Scan the Python files under folder and any extra files
    passed by keyword, with part names as keywords and paths as values.
    Exclude keys in others from the comparison of used and listed keys."""
    named, writers = set(), collections.defaultdict(set)
    for at, _, names in os.walk(folder):
        files.update((os.path.relpath(os.path.join(at, n), folder)[:-3].replace(os.sep, "."), os.path.join(at, n))
                     for n in names if n.endswith(".py"))
    for part, path in sorted(files.items()):
        with open(path, encoding="utf-8") as f:
            uses, writes = keys_of(f.read())
        named |= uses - set(others)
        for key in writes:
            writers[key].add(part)
    assert not named - set(listed), "not in the list: %s" % sorted(named - set(listed))
    assert not set(listed) - named, "listed, and used nowhere: %s" % sorted(set(listed) - named)
    wrong = {key: ", ".join(sorted(writers[key])) for key, (parts, _) in listed.items()
             if parts != ", ".join(sorted(writers[key]))}
    assert not wrong, "written by others than the list says: %s" % wrong
    assert all(meaning for _, meaning in listed.values())


@check
def the_state_is_listed():
    """Every key that the driver uses is in the list with the parts that write it, and no other is; the same for the keys
    that the rules for the Windows image add, which are none of the driver's."""
    assert state.new_state() == {} and not set(state.KEYS) & set(driver_rules.KEYS), set(state.KEYS) & set(driver_rules.KEYS)
    compare(state.KEYS, os.path.join(HERE, "driver"), drive=os.path.join(HERE, "drive.py"))
    compare(driver_rules.KEYS, os.path.dirname(driver_rules.__file__), others=state.KEYS)


@check
def a_use_of_the_state_is_found():
    """Check which uses of literal state keys count as reads or writes.
    Changing a stored value counts as a write. Removing a key with pop or del counts only
    as a use. Ignore keys in unrelated dictionaries and keys supplied by a variable."""
    source = 's["a"] = 1; self.s["b"].append(2); s.setdefault("c", []); s.update({"d": 1}, e=2); s.get("f"); "g" in s\n' \
             's["h"]["x"] = 3; s.pop("i"); t["j"] = 1; del s["k"]; d.s.get("l", {}).pop(3); s[name] = 2\n' \
             'self.looks_again("m", 5); since_when(s, "n", 1, 2)\n'
    assert keys_of('del s["outer"]["inner"]') == ({"outer"}, {"outer"})
    named, written = keys_of(source)
    assert (named, written) == (set("abcdefghiklmn"), set("abcdehlmn")), (named, written)
