"""port/test_settings.py: the one rule of the port's test scripts for the
settings of whoever runs them.

A program of the port finds its drives, its data and its saves by settings
(HALO2_PORT_ROOT, HALO2_PORT_DRIVE_D and the others), and with no root it
takes the player's own folder. So a test script that hands its environment
on gives the caller's folders to what it starts, and one that hands on none
lets the program write among the player's saves. A script calls

    test_settings.own(OUT / "root")

first in its main. From then on

- none of the caller's settings of the port is in the script's environment,
  and none of the variables the port reads its folders and its gamepad maps
  from; what keep names stays;
- HALO2_PORT_ROOT names the folder given, the script's own, and so does it
  for every program that gets a copy of the environment;
- a program of the build folder that is started with no root, or with one
  outside the build folder and the system's temporary folder, is an error
  (NoRoot), whichever call starts it, under Wine too. A test that wants an
  environment with no other setting takes fresh()'s.

It sees what the script itself starts, not what a script it starts goes on
to start; that one gets the root with its environment.

It needs nothing else of the port, so each folder's tests load it alone:

    sys.path.insert(0, str(ROOT / "port"))
    import test_settings

Python 3's standard library only.
"""
import os
import pathlib
import sys
import tempfile

BUILD = pathlib.Path(__file__).resolve().parents[1] / "build"
ROOT_SETTING = "HALO2_PORT_ROOT"
# the port's settings, by how their names begin
PORT_SETTINGS = ("HALO2_PORT_", "PORT_")
# what the runtime's gamepad files read their maps from, and the folders the port has its drives in with no root
OTHER_SETTINGS = ("SDL_GAMECONTROLLERCONFIG", "SDL_GAMECONTROLLERCONFIG_FILE", "SDL_GAMECONTROLLER_IGNORE_DEVICES",
                  "SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "SDL_GAMECONTROLLER_USE_BUTTON_LABELS",
                  "XDG_DATA_HOME", "LOCALAPPDATA")
# programs that start the one named after them
STARTERS = ("wine", "strace", "setarch", "linux32", "timeout", "env", "nice", "setsid", "taskset", "stdbuf", "unshare",
            "nsenter")


class NoRoot(RuntimeError):
    """a program of the port started with no root of the test's own"""


def is_setting(name):
    return name.startswith(PORT_SETTINGS) or name in OTHER_SETTINGS


def without(environment=None, keep=()):
    """a copy of an environment (this script's) with no setting of the
    port's but those keep names; it has no root either"""
    return {name: value for name, value in (os.environ if environment is None else environment).items()
            if name in keep or not is_setting(name)}


def fresh(windows=False, **settings):
    """an environment for one program: this script's with no setting of the
    port's but the root own() was given, then the settings given here. With
    windows the root is named as a Windows program under Wine finds it"""
    root = ("Z:" if windows else "") + os.environ[ROOT_SETTING]
    return dict(dict(without(), **{ROOT_SETTING: root}), **settings)


def own(root, keep=(), rootless=()):
    """takes the caller's settings out of this script's environment, all but
    those keep names, makes root and names it, and has every start of a
    program checked from here on. rootless: the file names of programs whose
    start with no root is what the test is about, and which then use another
    folder than the player's (the drives beside check-pc.exe; the test's own
    HOME). The folder, as a path"""
    root = pathlib.Path(root).resolve()
    for name in set(os.environ) - set(without(keep=keep)):
        del os.environ[name]
    root.mkdir(parents=True, exist_ok=True)
    os.environ[ROOT_SETTING] = str(root)
    _rootless.update(name.lower() for name in rootless)
    if not _checked:
        _checked.append(True)
        sys.addaudithook(_check)
    return root


_checked = []
_rootless = set()


def _is_program(path):
    try:
        with open(path, "rb") as file:
            head = file.read(18)
    except OSError:
        return False
    return head[:2] == b"MZ" or head[:4] == b"\x7fELF" and head[16] in (2, 3)


def _inside(path, folder):
    return path == folder or folder in path.parents


def program(words, folder=None):
    """the program of the build folder a command starts, or None: its first
    word, or the word after a program that starts another"""
    words = [words] if isinstance(words, (str, bytes, os.PathLike)) else list(words)
    words = [os.fsdecode(word) for word in words]
    if not words:
        return None
    if not os.path.basename(words[0]).startswith(STARTERS):
        words = words[:1]
    for word in words:
        path = pathlib.Path(os.path.normpath(os.path.join(os.fsdecode(folder) if folder else os.getcwd(), word)))
        if _inside(path, BUILD) and path.is_file() and _is_program(path):
            return path
    return None


def fault(environment=None):
    """what is wrong with the root an environment (this script's) names, or None"""
    root = os.fspath((os.environ if environment is None else environment).get(ROOT_SETTING, ""))
    if not root:
        return "no %s" % ROOT_SETTING
    if root[1:2] == ":":
        root = root[2:].replace("\\", "/")      # as a Windows program under Wine is given it
    root = pathlib.Path(os.path.normpath(root))
    if not _inside(root, BUILD) and not _inside(root, pathlib.Path(tempfile.gettempdir()).resolve()):
        return "a %s outside the build folder" % ROOT_SETTING
    return None


def _check(event, details):
    if event != "subprocess.Popen":
        return
    _, words, folder, environment = details
    started = program(words, folder)
    if started is None:
        return
    if environment is not None:
        environment = {os.fsdecode(name): os.fsdecode(value) for name, value in environment.items()}
    if started.name.lower() in _rootless and not (os.environ if environment is None else environment).get(ROOT_SETTING):
        return
    wrong = fault(environment)
    if wrong:
        raise NoRoot("%s is started with %s: it would use the player's own folder (port/test_settings.py)" % (
            started.name, wrong))
