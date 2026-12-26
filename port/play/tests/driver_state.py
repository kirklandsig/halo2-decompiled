"""The list of what the driver keeps of its run (driver/state.py), against the code that reads and writes it."""
import ast
import collections
import os

from driver import state
from tests.common import HERE, check

CHANGES = {"add", "append", "clear", "discard", "extend", "pop", "remove", "update"}    # what changes a value in place


def is_state(node):
    """Whether the expression is s, self.s or d.s."""
    return isinstance(node, ast.Name) and node.id == "s" or isinstance(node, ast.Attribute) and node.attr == "s"


def text_of(node):
    """The text that the expression is, None for any other."""
    return node.value if isinstance(node, ast.Constant) and isinstance(node.value, str) else None


def key_of(node):
    """The key whose value the expression reads: s["key"], s.get("key") or s.setdefault("key"); None for any other."""
    if isinstance(node, ast.Subscript):
        return text_of(node.slice) if is_state(node.value) else None
    called = node.func if isinstance(node, ast.Call) else None
    if isinstance(called, ast.Attribute) and called.attr in ("get", "pop", "setdefault") and is_state(called.value):
        return text_of(node.args[0])
    return None


def keys_of(source):
    """(The keys of s that a file names, those of them it writes.) A change inside a value counts as writing its key."""
    named, written = set(), set()
    for node in ast.walk(ast.parse(source)):
        called = node.func if isinstance(node, ast.Call) else None
        named.add(key_of(node))
        if isinstance(node, ast.Compare) and is_state(node.comparators[0]):
            named.add(text_of(node.left))
        if isinstance(node, ast.Subscript) and isinstance(node.ctx, (ast.Store, ast.Del)):
            written |= {key_of(node.value)} | ({key_of(node)} if isinstance(node.ctx, ast.Store) else set())
        if isinstance(called, ast.Attribute):
            if called.attr == "setdefault":
                written.add(key_of(node))
            if called.attr in CHANGES:
                written.add(key_of(called.value))
            if called.attr == "update" and is_state(called.value):
                written |= {word.arg for word in node.keywords}
                written |= {text_of(key) for given in node.args if isinstance(given, ast.Dict) for key in given.keys}
    return (named | written) - {None}, written - {None}


@check
def the_state_is_listed():
    """Every key that the driver uses is in the list with the parts that write it, and no other is."""
    folder, named, writers = os.path.join(HERE, "driver"), set(), collections.defaultdict(set)
    files = {"drive": os.path.join(HERE, "drive.py")}
    for at, _, names in os.walk(folder):
        files.update((os.path.relpath(os.path.join(at, n), folder)[:-3].replace(os.sep, "."), os.path.join(at, n))
                     for n in names if n.endswith(".py"))
    for part, path in sorted(files.items()):
        with open(path, encoding="utf-8") as f:
            uses, writes = keys_of(f.read())
        named |= uses
        for key in writes:
            writers[key].add(part)
    assert not named - set(state.KEYS), "not in the list: %s" % sorted(named - set(state.KEYS))
    assert not set(state.KEYS) - named, "listed, and used nowhere: %s" % sorted(set(state.KEYS) - named)
    wrong = {key: ", ".join(sorted(writers[key])) for key, (parts, _) in state.KEYS.items()
             if parts != ", ".join(sorted(writers[key]))}
    assert not wrong, "written by others than the list says: %s" % wrong
    assert all(meaning for _, meaning in state.KEYS.values()) and state.new_state() == {}


@check
def a_use_of_the_state_is_found():
    """Each way of reading and writing a key is seen, and what is not the state is not."""
    source = 's["a"] = 1; self.s["b"].append(2); s.setdefault("c", []); s.update({"d": 1}, e=2); s.get("f"); "g" in s\n' \
             's["h"]["x"] = 3; s.pop("i"); t["j"] = 1; del s["k"]; d.s.get("l", {}).pop(3); s[name] = 2\n'
    named, written = keys_of(source)
    assert (named, written) == (set("abcdefghikl"), set("abcdehl")), (named, written)
