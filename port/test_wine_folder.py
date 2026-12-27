"""port/test_wine_folder.py: a Wine folder (prefix) of a test's own.

Wine's programs in one folder share a server and what it knows of the
display. As a program starts there, the display reads no size to the
others for a moment. So a test that looks at windows takes a folder of
its own, and no other program on the PC changes its answers.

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
        waits.stdout.read(1)        # (it asks for a key: the services are there)
        try:
            yield
        finally:
            waits.stdin.close()
