"""Read the port's settings table and the player's settings file from Python.
settings.c describes the file format and which values take precedence.

    import settings
    settings.get("HALO2_PORT_DRIVE_D")          the effective value, or None for the built-in default
    settings.get(name, env, root)               use the game's environment and its fallback saves folder

    python3 port/runtime/settings.py [FILE]     lists parsed values and line errors, without checking the size limit
"""

import ast
import os
import pathlib
import re
import sys

TABLE = pathlib.Path(__file__).resolve().parent / "settings_table.h"
FILE_SETTING, FIRST_SETTING, FILE_NAME = "HALO2_PORT_SETTINGS_FILE", "HALO2_PORT_FILE_FIRST", "settings.txt"
MOST = 1024 * 1024      # the longest settings file read() accepts, in bytes
ADDRESS_LIMIT = 16
DRIVE = re.compile(r"HALO2_PORT_DRIVE_[A-Z]")
CALL = re.compile(r"^(GROUP|GROUP_VARIABLES|GROUP_OUTSIDE|ROW|SETTING)\((.*)\)$", re.M)


class Setting:
    """One SETTING line of settings_table.h, which explains takes (the values
    allowed) and usual (the value the game uses by itself). in_file is true
    if the player's settings file may set it.
    """
    def __init__(self, name, takes, usual, in_file):
        self.name, self.takes, self.usual, self.in_file = name, takes, usual, in_file


def table(text=None):
    """Read settings_table.h or the supplied text. Return a list of groups.
    Each group is (title, folders, allowed_in_file, rows).
    Each row is (description, list of Setting objects).
    """
    groups = []
    for kind, words in CALL.findall(TABLE.read_text(encoding="ascii") if text is None else text):
        words = ast.literal_eval("(%s,)" % words)
        if kind.startswith("GROUP"):
            groups.append((words[0], words[1], kind == "GROUP", []))
            continue
        _, _, in_file, rows = groups[-1]
        if kind == "ROW":
            rows.append((words[0], []))
        else:
            _, settings = rows[-1]
            settings.append(Setting(*words, in_file))
    return groups


def known(groups=None):
    """{name: Setting}"""
    return {setting.name: setting
            for group in (table() if groups is None else groups)
            for _, row in group[3]
            for setting in row}


def lookup(name, names):
    """Return the named Setting or None. names is a result of known().
    An unlisted drive letter uses the first drive setting in the table.
    """
    if name not in names and DRIVE.fullmatch(name):
        return next((setting for key, setting in names.items() if DRIVE.fullmatch(key)), None)
    return names.get(name)


def in_range(form, value):
    """Check an inclusive low..high range. A point in the lower bound
    allows a decimal value. Missing bounds default to 0 and 4294967295.
    """
    low, high = form.split("..")
    if not re.fullmatch(r"(?=.*[0-9])[0-9]*\.?[0-9]*" if "." in low else r"[0-9]+", value, re.A):
        return False
    return float(low or 0) <= float(value) <= (float(high) if high else 4294967295.0)


def is_address(value):
    """Accept an IPv4 address without leading zeros. Reject 0.0.0.0."""
    parts = value.split(".")
    return len(parts) == 4 and all(
        re.fullmatch(r"0|[1-9][0-9]{0,2}", part, re.A) and int(part) < 256
        for part in parts) and any(
        part != "0" for part in parts)


def takes(forms, value):
    """whether the table allows a value: False, True, or "path" for the name of a file or folder"""
    for form in forms.split("|"):
        if form == "*":
            return True
        if form in ("file", "folder"):
            return "path"
        if form == "address":
            good = is_address(value)
        elif form == "addresses":
            named = [part.strip(" \t") for part in value.split(",")]
            good = not value.startswith((" ", "\t")) and len(named) <= ADDRESS_LIMIT and all(map(is_address, named))
        elif ".." not in form:
            good = form == value
        else:
            # A form with two ranges allows an optional second number after a comma.
            first, comma, second = value.partition(",")
            ranges = form.split(",")
            good = in_range(ranges[0], first) and (
                not comma or (len(ranges) > 1 and in_range(ranges[1], second)))
        if good:
            return True
    return False


def text_of(data):
    """Decode a file's bytes as the game does: UTF-8 with or without a byte order mark, or UTF-16 with one. A byte that
    is not UTF-8 becomes a lone surrogate, as Python has it in the names of Linux's files."""
    if data[:2] in (b"\xff\xfe", b"\xfe\xff"):
        return data[: len(data) & ~1].decode("utf-16", "surrogatepass")
    return data[3 if data[:3] == b"\xef\xbb\xbf" else 0:].decode("utf-8", "surrogateescape")


def parse(data, path, names=None, home=None):
    """Parse the bytes of the settings file at path. Resolve relative paths
    beside that file. Outside Windows, expand ~ and ~/ using home if supplied
    or the current user's home folder otherwise. Pass the result of known()
    as names to reuse a settings table.

    Return (values, errors), where values maps names to strings and errors
    contains (line number, message) pairs. An empty or invalid value for
    a recognized setting clears its earlier value. A malformed line
    leaves earlier values alone.
    """
    names = known() if names is None else names
    values, wrong = {}, []
    for number, line in enumerate(re.split("\r\n|\r|\n", text_of(data)), 1):
        line = line.strip(" \t")
        if not line or line.startswith("#"):
            continue
        found = re.fullmatch(r"([A-Z0-9_]+)[ \t]*=[ \t]*([^\0]*)", line, re.S)
        if not found:
            wrong.append((number, "no NAME = value line"))
            continue
        name, value = found.groups()
        if len(value) >= 2 and value[0] == value[-1] and value[0] in "\"'":
            value = value[1:-1]
        setting = lookup(name, names)
        if setting is None or not setting.in_file:
            wrong.append((number, "%s is no setting for this file" % name))
            continue
        good = takes(setting.takes, value) if value else False
        if value and not good:
            wrong.append((number, "%s = %s cannot be used" % (name, value)))
        if good == "path":
            if re.match(r"~(/|$)", value) and os.name != "nt":
                value = (home or os.path.expanduser("~")) + value[1:]
            elif not (value.startswith("/") or (os.name == "nt" and re.match(r"\\|.:", value))):
                value = os.path.join(os.path.dirname(path), value)
        # Keep the first occurrence's position if a later line sets a cleared name again.
        values[name] = value if good else None
    return {name: value for name, value in values.items() if value is not None}, wrong


def own_root(env):
    """the usual saves folder, using . on Windows without LOCALAPPDATA"""
    if os.name == "nt":
        return os.path.join(env.get("LOCALAPPDATA") or ".", "halo2-port")
    shares = env.get("XDG_DATA_HOME") or ""
    return os.path.join(shares if shares.startswith("/") else os.path.join(
        env.get("HOME") or os.path.expanduser("~"), ".local", "share"), "halo2-port")


def settings_path(env=None, root=None):
    """Return the settings path for this environment, or None if the file is disabled.
    Without an explicit location or LOCALAPPDATA on Windows, Python uses the
    current directory. The game tries the user's folder and the program folder first.
    """
    env = os.environ if env is None else env
    named = env.get(FILE_SETTING)
    return None if named == "0" else named or os.path.join(
        env.get("HALO2_PORT_ROOT") or root or own_root(env), FILE_NAME)


def read(env=None, root=None):
    """Return {name: value} from the settings file of a game started with this environment.
    Return an empty dictionary if the file is turned off, missing, longer
    than MOST or cannot be opened or read. An error while checking the
    file's size can raise OSError.
    """
    env = os.environ if env is None else env
    path = settings_path(env, root)
    if not path or not os.path.isfile(path) or os.path.getsize(path) > MOST:
        return {}
    try:
        with open(path, "rb") as file:
            return parse(file.read(), path, home=env.get("HOME"))[0]
    except OSError:
        return {}


def get(name, env=None, root=None):
    """Return the environment value, then the file value, or None if neither is set.
    The file takes precedence for names in HALO2_PORT_FILE_FIRST and for
    HALO2_PORT_DRIVE_D=ask.
    """
    env = os.environ if env is None else env
    given = env.get(name)
    if given and name not in re.split("[^A-Z0-9_]+", env.get(FIRST_SETTING, "")) and (name, given) != (
            "HALO2_PORT_DRIVE_D", "ask"):
        return given
    return read(env, root).get(name) or given or None


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else settings_path()
    if not path or not os.path.isfile(path):
        print("there is no settings file %s" % (path or "(%s=0)" % FILE_SETTING))
        return 1
    with open(path, "rb") as file:
        values, wrong = parse(file.read(), path)
    for name, value in sorted(values.items()):
        print("%s = %s" % (name, value))
    for number, what in wrong:
        print("line %d: %s" % (number, what), file=sys.stderr)
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
