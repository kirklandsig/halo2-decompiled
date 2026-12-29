"""A program under Wine: its settings, its desktop, its process and its end."""

import os
import re
import subprocess
import time

from .run_image import InterruptNotes


WINDOWS_INTERRUPT_WAIT = 30        # seconds a run is still waited for after Ctrl+C
WINDOWS_WAIT_STEP = 0.5            # windows_wait looks for a noted Ctrl+C this often
WINDOWS_DESKTOP_SIZE = "1920x1080"  # --windows-desktop's size when none is given
WINDOWS_DESKTOP_SIZE_RE = re.compile(r"^[1-9][0-9]{1,4}x[1-9][0-9]{1,4}$")
WINDOWS_DESKTOP_GRACE = 300        # seconds a desktop run's status is waited for past its time limit
WINDOWS_DESKTOP_STATUS_RE = re.compile(r"status (-?\d+)")
# a run on a desktop of its own must not find a display
WINDOWS_DESKTOP_UNSET = ("DISPLAY", "WAYLAND_DISPLAY")

# The settings that name a file of the PC, beside HALO2_PORT_DRIVE_<LETTER>. One given as a path becomes a path of Wine's
# drive Z:; a library named without a folder (SDL2.dll, system) stays as it is.
WINDOWS_PATH_SETTINGS = ("HALO2_PORT_GAMEPAD_SCRIPT", "HALO2_PORT_FRAME_FILE", "HALO2_PORT_XBE",
                         "HALO2_PORT_WINDOWS_PLACES_FILE", "HALO2_PORT_WINDOW_STATE_FILE",
                         "HALO2_PORT_WINDOW_MAP_FILE", "HALO2_PORT_WINDOW_KEY_SCRIPT",
                         "HALO2_PORT_WINDOW_LIBRARY")
WINDOWS_DRIVE_PREFIX = "HALO2_PORT_DRIVE_"
WINDOWS_FIND_EVERY = 0.5           # seconds between two searches for the Windows run's process
WINDOWS_MAP_SECTION_RE = re.compile(r"^[0-9a-f]{4}:[0-9a-f]{8}$")   # a map row's section:offset

# prctl's option that makes a process the parent of its orphaned descendants. On a desktop of its own the program is one, and
# a system may let a process read only its descendants' memory.
PR_SET_CHILD_SUBREAPER = 36


def windows_run_env(env):
    """The settings as the Windows program under Wine reads them, changed in place: its paths on drive Z:."""
    for name in list(env):
        if (name.startswith(WINDOWS_DRIVE_PREFIX) or name in WINDOWS_PATH_SETTINGS) and env[name].startswith("/"):
            env[name] = "Z:" + env[name]
    return env


def windows_image_process(image, marker):
    """(process id, base) of the program's Wine process: the one whose environment holds the marker, a NAME=VALUE of this run
    alone, and whose memory maps the image's file from its first byte. None when there is none. Wine starts it here or a
    few processes down."""
    real = os.path.realpath(str(image))
    want = marker.encode()
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            with open("/proc/%s/environ" % entry, "rb") as f:
                if want not in f.read().split(b"\0"):
                    continue
            with open("/proc/%s/maps" % entry) as f:
                for line in f:
                    parts = line.split(None, 5)
                    if len(parts) == 6 and int(parts[2], 16) == 0 and parts[5].rstrip("\n") == real:
                        return int(entry), int(parts[0].split("-")[0], 16)
        except (OSError, ValueError):
            continue
    return None


def child_subreaper(on):
    """Makes this process the parent of its orphaned descendants, or stops that; whether the system took it."""
    try:
        import ctypes
        prctl = ctypes.CDLL(None, use_errno=True).prctl
        return prctl(PR_SET_CHILD_SUBREAPER, 1 if on else 0, 0, 0, 0) == 0
    except (OSError, AttributeError, TypeError):
        return False


def windows_host_path(path):
    """A path of the PC as a Windows program under Wine names it."""
    return "Z:" + str(path).replace("/", "\\")


def windows_desktop_start(wine, image, rdir, size, name):
    """(the command, the batch file, its text) that start the program on a desktop of Wine's own with no display driver. A
    program started so has no output its starter can read, so the batch file sends it to stdout.txt and stderr.txt of the
    run's folder, and the status to status.txt. A percent sign in a path is doubled, as the batch file is read."""
    def quoted(path):
        return '"%s"' % windows_host_path(path).replace("%", "%%")
    batch = rdir / "start.bat"
    text = "\r\n".join([
        "@echo off",
        "cd /d " + quoted(rdir),
        "%s > %s 2> %s" % (quoted(image), quoted(rdir / "stdout.txt"), quoted(rdir / "stderr.txt")),
        "echo status %%errorlevel%% > %s" % quoted(rdir / "status.txt"),
    ]) + "\r\n"
    cmd = [wine, "explorer", "/desktop=%s,%s,null" % (name, size), "cmd", "/c", windows_host_path(batch)]
    return cmd, batch, text


def windows_desktop_status(text):
    """Return the program's exit status from text, what the batch file's status.txt holds, or None if there is none in it.
    The batch file writes a signed number. The result is all its 32 bits without a sign, such as 0xC000013A."""
    m = WINDOWS_DESKTOP_STATUS_RE.search(text or "")
    return int(m.group(1)) & 0xffffffff if m else None


def windows_wait(cmd, cwd, env, stdout, stderr, preexec_fn, each=None):
    """Start a Wine command, wait for its end and return (status, seconds).
    status is None where the command had not ended. seconds is the time from the start to the first Ctrl+C, or None
    without one. each, if given, is called at every step of the wait, and once after it.

    At Ctrl+C, which the program gets from the terminal too, it is waited for WINDOWS_INTERRUPT_WAIT seconds more, or until a
    second Ctrl+C. It is never stopped from here."""
    notes = InterruptNotes()
    noted = notes.times
    try:
        proc = subprocess.Popen(cmd, cwd=cwd, env=env, stdin=subprocess.DEVNULL, stdout=stdout, stderr=stderr,
                                preexec_fn=preexec_fn)
        t0 = time.monotonic()
        while True:
            try:
                status = proc.wait(WINDOWS_WAIT_STEP)
            except subprocess.TimeoutExpired:
                status = None
            at = max(0.0, noted[0] - t0) if noted else None
            if each is not None:
                each()
            if status is not None:
                return status, at
            if noted and (len(noted) > 1 or time.monotonic() - noted[0] > WINDOWS_INTERRUPT_WAIT):
                return None, at
    finally:
        notes.close()
