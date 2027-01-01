"""port/test_wine_folder.py: a Wine folder (prefix) of a test's own.

Programs in the same Wine prefix share a server and its display information.
When one program starts, the others may briefly get no display size from
the server. A window test uses its own prefix to avoid sharing that
server with programs in the caller's prefix.

It needs nothing else of the port, as test_settings.py beside it.
Python 3's standard library only.
"""
import contextlib
import os
import pathlib
import shutil
import subprocess


def callers_prefix():
    """Return the caller's Wine prefix as a Path.
    Use WINEPREFIX if set and nonempty. Otherwise use ~/.wine."""
    return pathlib.Path(os.environ.get("WINEPREFIX") or os.path.expanduser("~/.wine"))


def own_prefix(source, destination):
    """Replace the destination folder with a Wine prefix for one test and return its path.
    The test has its own copy of the source registry and its own Wine server.
    A link lets it share the source prefix's drive C:."""
    source, destination = pathlib.Path(source), pathlib.Path(destination)
    shutil.rmtree(destination, ignore_errors=True)
    (destination / "dosdevices").mkdir(parents=True)
    for name in ("system.reg", "user.reg", "userdef.reg", ".update-timestamp"):
        shutil.copy2(source / name, destination / name)
    (destination / "drive_c").symlink_to((source / "drive_c").resolve())
    (destination / "dosdevices" / "c:").symlink_to("../drive_c")
    (destination / "dosdevices" / "z:").symlink_to("/")
    return destination


@contextlib.contextmanager
def kept_up(wine, env):
    """Keep the Wine server for the prefix in env running throughout the test.
    Restarting the server also starts Windows services. These extra programs
    can change the display readings."""
    with subprocess.Popen([wine, "cmd", "/c", "pause"], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL) as waits:
        waits.stdout.read(1)        # Wait for the start of the prompt for a key.
        try:
            yield
        finally:
            waits.stdin.close()
