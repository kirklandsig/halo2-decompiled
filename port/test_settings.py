# This helper isolates test folders. For tests of settings.txt see port/runtime/settings_test.py.
"""port/test_settings.py: keep tests out of the player's folders.

The port reads its drive and save locations from the environment. With
no HALO2_PORT_ROOT it uses the player's own folder. A test script
sets up its own folder with

    test_settings.own(OUT / "root")

This clears the caller's port, folder and gamepad settings except those
listed in keep. It sets HALO2_PORT_ROOT to the test's folder. Child
processes inherit that root unless given another environment. Use
fresh() for a copy with only the root among the port's settings.

An audit hook checks Windows and Linux binaries in the build folder
named directly in subprocess commands or after a recognized starter
such as Wine. It skips scripts. It raises NoRoot if
the root lies outside both the build and temporary folders, or if the
root is missing and the program is not listed in rootless.

The hook checks only this script's launches. A child script needs its
own hook to check what it starts.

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
# SDL's gamepad settings and the folders the port uses for its drives with no root
OTHER_SETTINGS = ("SDL_GAMECONTROLLERCONFIG", "SDL_GAMECONTROLLERCONFIG_FILE", "SDL_GAMECONTROLLER_IGNORE_DEVICES",
                  "SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "SDL_GAMECONTROLLER_USE_BUTTON_LABELS",
                  "XDG_DATA_HOME", "LOCALAPPDATA")
# File name prefixes that make program look beyond the first word.
STARTERS = ("wine", "strace", "setarch", "linux32", "timeout", "env", "nice", "setsid", "taskset", "stdbuf", "unshare",
            "nsenter")


class NoRoot(RuntimeError):
    """a program of the port would start with a missing or misplaced root"""


def is_setting(name):
    return name.startswith(PORT_SETTINGS) or name in OTHER_SETTINGS


def without(environment=None, keep=()):
    """Copy environment (default os.environ), removing all settings
    recognized by is_setting except those listed in keep. This removes
    HALO2_PORT_ROOT too unless keep includes it."""
    return {name: value for name, value in (os.environ if environment is None else environment).items()
            if name in keep or not is_setting(name)}


def fresh(windows=False, **settings):
    """Returns an environment for one program with the test's root and
    the supplied settings in place of the caller's port settings.
    With windows=True, prefixes the test's root with Wine's Z: drive.
    A supplied root overrides the result."""
    root = ("Z:" if windows else "") + os.environ[ROOT_SETTING]
    return {**without(), ROOT_SETTING: root, **settings}


def own(root, keep=(), rootless=()):
    """Clear inherited settings except those in keep, create root and set
    HALO2_PORT_ROOT even if listed in keep. Install the launch check
    and return the absolute Path.

    rootless adds program file names allowed to run without a root.
    Earlier calls' names remain allowed.
    A test that names a program there has to give its saves another place,
    such as a private HOME or the drives beside check-pc.exe."""
    global _hook_installed
    root = pathlib.Path(root).resolve()
    for name in list(os.environ):
        if is_setting(name) and name not in keep:
            del os.environ[name]
    root.mkdir(parents=True, exist_ok=True)
    os.environ[ROOT_SETTING] = str(root)
    _rootless.update(name.lower() for name in rootless)
    if not _hook_installed:
        _hook_installed = True
        sys.addaudithook(_check)
    return root


_hook_installed = False
_rootless = set()


ELF_TYPE_OFFSET = 16
ET_EXEC, ET_DYN = 2, 3


def _is_program(path):
    """Recognize Windows and Linux programs by their file headers.
    The low byte of the little-endian ELF type admits executables and
    shared objects, including position-independent executables."""
    try:
        with open(path, "rb") as file:
            head = file.read(ELF_TYPE_OFFSET + 2)
    except OSError:
        return False
    if head.startswith(b"MZ"):
        return True
    return head.startswith(b"\x7fELF") and len(head) > ELF_TYPE_OFFSET and head[ELF_TYPE_OFFSET] in (ET_EXEC, ET_DYN)


def _inside(path, folder):
    return path == folder or folder in path.parents


def program(words, folder=None):
    """Returns the first file under BUILD that it recognizes as a program among the words it checks, or None.
    Resolves paths relative to folder or the current directory and looks
    past the first word only if its file name begins with an entry in STARTERS."""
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
    """Return an error message if the test root is missing or outside both
    the build and temporary folders. Return None otherwise.
    By default, check this script's environment."""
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
