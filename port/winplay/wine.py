"""port/winplay/wine.py: Wine for the runs: a prefix of the harness's own, and the environment the program starts in.

The user's own prefixes are never used. The harness's is outside the checkout, for a prefix links a drive to the whole disk
and a file search of the checkout would follow that; it holds a mark, and only a folder with the mark is ever deleted. No
command has a display, so no window can open on the user's screen."""

import ctypes
import os
import shutil
import socket
import subprocess
import time

from winplay.image import Stopped, no_display, own_environment, stop_group
from winplay.paths import ROOT, wine_path

PREFIX_SETTING = "HALO2_PORT_WINPLAY_PREFIX"
PREFIX_MARK = "winplay-prefix.txt"      # the file that says the harness made a prefix
PREFIX_SETTLE = 60              # seconds a new prefix's registry files may take to appear
FILE_CHANNEL = "+file"          # Wine's debug channel for the file trace; nothing a file holds is in it
NEW_THREADS_SETTING = "HALO2_PORT_WINDOWS_NEW_THREADS"      # the start-up writes a line for each thread that begins or ends
LOADER_SETTING = "HALO2_PORT_XBE"       # the player's own executable, for port/library's loader
ADDR_NO_RANDOMIZE = 0x0040000
# The game's network ports; port/online adds a base to each. The harness has PORT_BASE_COUNT bases to choose from, the first
# PORT_BASE_FIRST and each PORT_BASE_STEP after the one before. All their ports are below those a Linux host gives out by itself
PORT_BASE_SETTING, PORT_NUMBERS = "PORT_ONLINE_PORT_BASE", range(1000, 1007)
PORT_BASE_FIRST, PORT_BASE_STEP, PORT_BASE_COUNT = 21000, 10, 900


# ---- the prefix

def default_prefix():
    """The folder the setting names, or one in the user's cache folder."""
    named = os.environ.get(PREFIX_SETTING)
    if named:
        return os.path.abspath(named)
    cache = os.environ.get("XDG_CACHE_HOME") or os.path.join(os.path.expanduser("~"), ".cache")
    return os.path.join(cache, "halo2-port-winplay", "prefix")


def checkout_folders(root=ROOT):
    """This checkout's folder, and the main checkout's when this is a linked work tree of it."""
    folders = [os.path.realpath(root)]
    try:
        with open(os.path.join(root, ".git")) as f:
            line = f.readline().strip()
    except OSError:
        return folders
    if line.startswith("gitdir:"):
        git_dir = os.path.realpath(os.path.join(root, line[len("gitdir:"):].strip()))
        cut = git_dir.find(os.sep + ".git" + os.sep)
        if cut > 0 and git_dir[:cut] not in folders:
            folders.append(git_dir[:cut])
    return folders


def prefix_problem(prefix, root=ROOT):
    """Why a folder may not be the harness's prefix, or None. It may be one that is not there yet, an empty one, or one with
    the mark."""
    real, home = os.path.realpath(prefix), os.path.expanduser("~")
    if any((real + os.sep).startswith(folder + os.sep) for folder in checkout_folders(root)):
        return "the Wine prefix has to be outside the checkout (it links a drive to the whole disk); the default is a folder in " \
               "the user's cache folder, and %s names another" % PREFIX_SETTING
    if real in (os.path.realpath(home), os.sep):
        return "the Wine prefix has to be a folder of its own"
    if real == os.path.realpath(os.path.join(home, ".wine")):
        return "the Wine prefix may not be Wine's default one, which is the user's"
    if os.path.lexists(real) and not os.path.isdir(real):
        return "the Wine prefix has to be a folder"
    if os.path.isdir(real) and os.listdir(real) and not os.path.isfile(os.path.join(real, PREFIX_MARK)):
        return "the folder named as the Wine prefix was not made by this harness (it holds no %s): the user's own prefixes are " \
               "never used" % PREFIX_MARK
    return None


def mark_prefix(prefix):
    """Make the prefix's folder and put the mark in it, each only if it is not there yet."""
    os.makedirs(prefix, exist_ok=True)
    mark = os.path.join(prefix, PREFIX_MARK)
    if not os.path.isfile(mark):
        with open(mark, "w") as f:
            f.write("A Wine prefix made by port/winplay/run.py for its own runs of the game's Windows image.\n"
                    "run.py --delete-prefix deletes it; the next run makes it again.\n")


def server_folders(prefix):
    """Where Wine's server may keep its socket while it runs in a prefix, by the prefix folder's device and file numbers:
    Wine as its makers ship it uses /tmp, some systems' own Wine the user's run folder."""
    try:
        st = os.stat(prefix)
    except OSError:
        return []
    user = os.getuid()
    places = ["/tmp/.wine-%d" % user, "/run/user/%d/wine" % user]
    if os.environ.get("XDG_RUNTIME_DIR"):
        places.append(os.path.join(os.environ["XDG_RUNTIME_DIR"], "wine"))
    return [os.path.join(place, "server-%x-%x" % (st.st_dev, st.st_ino)) for place in dict.fromkeys(places)]


def server_running(prefix):
    return any(os.path.exists(os.path.join(folder, "socket")) for folder in server_folders(prefix))


def delete_prefix(prefix, wait=60):
    """Delete the harness's prefix and the folders Wine's server had for it. Return (True, its megabytes) or (False, why not).
    The megabytes are 0.0 when there was no prefix, or only an empty folder. Wine's server ends by itself a few seconds after
    its last program; that is waited for, WAIT seconds at most, and no server is ever stopped from here."""
    real = os.path.realpath(prefix)
    if not os.path.isdir(real):
        return True, 0.0
    problem = prefix_problem(real)
    if problem:
        return False, problem
    if not os.path.isfile(os.path.join(real, PREFIX_MARK)):
        os.rmdir(real)                  # (an empty folder)
        return True, 0.0
    until = time.time() + wait
    while server_running(real):
        if time.time() >= until:
            return False, "a Wine server is still running in the prefix (a run is going, or has just ended)"
        time.sleep(1)
    size, folders = 0, server_folders(real)
    for base, _, names in os.walk(real):
        for name in names:
            try:
                size += os.lstat(os.path.join(base, name)).st_size
            except OSError:
                pass
    shutil.rmtree(real)
    for folder in folders:
        shutil.rmtree(folder, ignore_errors=True)
    return True, size / 1e6


def prefix_made(prefix):
    return os.path.isdir(os.path.join(prefix, "drive_c")) and os.path.exists(os.path.join(prefix, "system.reg"))


def ensure_prefix(wine, prefix, log_path, limit=900):
    """Make the prefix if it is not there. Return None, or why it could not be made.
    Wine sets a new one up by itself the first time a program runs in it, here one that does nothing."""
    if prefix_made(prefix):
        return None
    mark_prefix(prefix)
    with open(log_path, "w") as log:
        proc = subprocess.Popen([wine, "cmd", "/c", "exit"], cwd=prefix, env=wine_environment(prefix), stdin=subprocess.DEVNULL,
                                stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
        try:
            proc.wait(limit)
        except subprocess.TimeoutExpired:
            stop_group(proc)
            return "Wine did not finish setting the prefix up in %d s" % limit
        except (KeyboardInterrupt, Stopped):
            stop_group(proc)
            raise
    # (Wine's server writes the registry files as it ends, some seconds after the command)
    until = time.time() + PREFIX_SETTLE
    while not prefix_made(prefix) and time.time() < until:
        time.sleep(0.5)
    return None if prefix_made(prefix) else "Wine made no prefix (see %s)" % os.path.relpath(log_path, ROOT)


# ---- the program's environment

def wine_version(wine):
    try:
        return subprocess.run([wine, "--version"], capture_output=True, text=True, timeout=60,
                              env=no_display(dict(os.environ))).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return "?"


def wine_environment(prefix, debug="-all"):
    """The environment of every Wine command: the harness's prefix, no display, no debug channel unless asked, Wine's
    first-run downloads and menu entries off."""
    return dict(own_environment(), WINEPREFIX=os.path.abspath(prefix), WINEDEBUG=debug, LC_ALL="C",
                WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d")


def wine_channels(args):
    """Wine's debug channels for a run: those of --wine-debug, and with --trace-files the file channel too."""
    if args.trace and FILE_CHANNEL not in args.wine_debug.split(","):
        return args.wine_debug + "," + FILE_CHANNEL
    return args.wine_debug


def port_base():
    """Return a base for the game's network ports whose ports are all free on this computer at the moment, or
    PORT_BASE_FIRST if no base is free. A second copy of the port with the same base can neither host nor see a game.
    Where the search begins goes by the process, since two runs started together find the same ports free."""
    for k in range(PORT_BASE_COUNT):
        base, held = PORT_BASE_FIRST + PORT_BASE_STEP * ((os.getpid() + k) % PORT_BASE_COUNT), []
        try:
            for port in PORT_NUMBERS:
                held.append(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
                held[-1].bind(("", base + port))
            return base
        except OSError:
            continue
        finally:
            for sock in held:
                sock.close()
    return PORT_BASE_FIRST


def run_environment(args, prefix, root, script, frame_file, side=None):
    """The program's environment: Wine's, and the port's settings with every host path spelled for Wine's drive Z:. The
    settings of --env win over the harness's own. A base for the network ports is chosen only when neither --env nor the
    caller's environment gives one. ROOT: the folder of the run's writable drives; SIDE (--xbe-beside): the run's drive d:,
    where the loader has to find the executable by itself, so that its setting is left out."""
    env = wine_environment(prefix, wine_channels(args))
    env.update({"HALO2_PORT_ROOT": wine_path(root), "HALO2_PORT_WINDOWS_SECONDS": "%d" % max(1, int(round(args.seconds)))})
    if args.data:
        env["HALO2_PORT_DRIVE_D"] = wine_path(side or args.data)
    if args.xbe and not side:
        env[LOADER_SETTING] = wine_path(args.xbe)
    if args.new_threads:
        env[NEW_THREADS_SETTING] = "1"
    if args.graphics == "vulkan":
        env["HALO2_PORT_GRAPHICS"] = "vulkan"
    if script:
        env["HALO2_PORT_GAMEPAD_SCRIPT"] = wine_path(script)
    if frame_file:
        env["HALO2_PORT_FRAME_FILE"] = wine_path(frame_file)
        if args.exact_frame:
            env["HALO2_PORT_FRAME_NUMBER"] = str(args.frames[0])
    env.update(setting.partition("=")[::2] for setting in args.env)
    if not env.get(PORT_BASE_SETTING):
        env[PORT_BASE_SETTING] = str(port_base())
    return env


def no_randomisation():
    """Turn the host's address randomization off for this process, so that two runs have their memory at the same addresses.
    Give it to Popen as preexec_fn: it then runs in the program's process, before Wine starts. If the host refuses, nothing
    changes and nothing is said. personality(0xffffffff) only asks for the present flags and changes nothing."""
    try:
        libc = ctypes.CDLL(None, use_errno=True)
        persona = libc.personality(0xffffffff)
        if persona != -1:
            libc.personality(persona | ADDR_NO_RANDOMIZE)
    except (OSError, AttributeError):
        pass
