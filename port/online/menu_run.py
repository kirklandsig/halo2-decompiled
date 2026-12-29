#!/usr/bin/env python3
"""port/online/menu_run.py: starts copies of the whole game and drives each through the menus by a scripted gamepad, on
the loopback network. For a copy with a plan, it reads the screens and lists from memory and presses when the screen
a press is for is there. A copy with a script file follows that script instead.

    python3 port/online/menu_run.py --tag T --drive-d DIR \
        --copy host=system-link-host --copy client=system-link-join --seconds 1000
    python3 port/online/menu_run.py --tag T --drive-d DIR --copy live=xbox-live
    python3 port/online/menu_run.py --tag T --drive-d DIR --copy one=SCRIPT-FILE
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from RUN/COPY --profile kept \
        --copy host=system-link-host-start --copy client=system-link-join --taps
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from RUN/COPY \
        --copy host=system-link-host-game-end --copy client=system-link-join-game-end \
        --copy client2=system-link-join-game-end --games 2 --game-seconds 45        # or --quit host, or --fight

docs/menu_run.md explains a run: what a copy is, the files it writes under build/port/TAG/menu-run/NAME/, kept drives,
profiles, a game to its end, guests, and Windows programs. menu_plans.py has the plans. The runner ends only the copies it
started, and never a Windows one: that ends itself.

Start at main, which makes the copies and starts them. During follow, ImageReaders.look reads each copy's screens
about once a second and Planner.step (menu_planner.py) moves its plan on. summary puts together the lines of summary.txt."""
import argparse
import glob
import os
import shutil
import signal
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.append(os.path.dirname(HERE))      # port/link.py
# (port/winplay/games.py makes plans of its own, and a Planner with one step more, from the names it finds here)
import menu_fight                                                                                           # noqa: E402
import whole_game                                                                                           # noqa: E402
from menu_copies import CACHE_SLOTS, LINK, ROOT, CacheSlots, Copy, DesktopCopy, FrameTimes, Watch, \
    profile_accounts, named_saves, snapshot                                                                 # noqa: E402
from menu_planner import Guests, Planner                                                                    # noqa: E402
from menu_plans import GAME_PLANS, GAME_SECONDS, HOST_GAME, JOIN_FAILURES, MOVE_WAIT, PLANS, QUIT_AFTER, QUIT_SECONDS, \
    QUIT_STAGGER, RESULTS_SECONDS, SETTLE, SIGN_IN_SCREEN, TO_MAIN_MENU, TO_SYSTEM_LINK, plan_of                # noqa: E402, F401
from menu_report import TIME_SIGNAL, WINDOWS_GRACE_SECONDS, summarise                                       # noqa: E402
from menu_screens import ALL_DATA_KINDS, LOBBY_SCREEN, RESULTS_SCREEN, SESSION_IN_GAME, SESSION_MANAGER, SESSION_MARK, \
    SESSION_OBJECT, SESSION_POST_GAME, SESSION_PRE_GAME, WINDOW_MANAGER, AccountList, ChoiceDialog, Names, PauseList, \
    ProfileList, Results, ResultsScreen, Screens, Session, first_data_addresses, image_symbols                # noqa: E402, F401

KILL_AFTER = 10                     # seconds from the time limit's signal to a Linux copy's end by force


# ---------------------------------------------------------------- the command line

def options():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", required=True, help="port/link.py's tag (build/port/TAG/image-run.elf)")
    ap.add_argument("--link", action="store_true", help="build the run image with port/link.py first")
    ap.add_argument("--link-arg", action="append", default=[], metavar="ARG", help="passed on to port/link.py")
    ap.add_argument("--drive-d", required=True, help="the user's copy of the game's maps folder (read only)")
    ap.add_argument("--copy", action="append", required=True, metavar="NAME=SCRIPT",
                    help="a copy and its gamepad script (repeatable)")
    ap.add_argument("--seconds", type=float, default=300, help="each copy's time limit")
    ap.add_argument("--frame-every", type=float, default=5, help="seconds between frame snapshots")
    ap.add_argument("--graphics", choices=("software", "vulkan"), default="software")
    ap.add_argument("--root-from", metavar="RUN[/COPY]",
                    help="start each copy with the drives of the copy of the same name in run RUN of the tag "
                         "(kept with --keep), so the maps it copied into the cache are there; with /COPY, "
                         "every copy starts with that copy's drives")
    ap.add_argument("--root-files", action="append", default=[], metavar="GLOB",
                    help="with --root-from, copy only the files that match GLOB (a path under the drives' "
                         "folder, for example z/cache*.map; repeatable)")
    ap.add_argument("--until-cached", metavar="SLOTS",
                    help="end the run once every copy's cache holds a finished copy in each of these slots "
                         "(for example 0,1,2,3; see CacheSlots)")
    ap.add_argument("--join-failures", type=int, default=JOIN_FAILURES, metavar="N",
                    help="the plan's join step stops at the Nth failed join (the main menu back with a "
                         "message; default %d); 1: no second try, the failure stays on the screen" % JOIN_FAILURES)
    ap.add_argument("--end-after-join", type=float, metavar="SECONDS",
                    help="end the run SECONDS after a copy's join step has ended (joined, or the plan "
                         "stopped in it), for runs that measure joins")
    ap.add_argument("--taps", action="store_true",
                    help="make every press of a plan a tap: down for one of the game's reads, which a hold "
                         "shorter than a frame is not sure to be")
    ap.add_argument("--last-stay", type=float, metavar="SECONDS",
                    help="the last wait of every plan, in place of the plan's own")
    ap.add_argument("--profile", choices=("any", "kept", "new"), default="any",
                    help="what a plan takes from the title's list of profiles: any (the default: the item in "
                         "focus, a saved profile of a kept drive or else a new one), kept (a saved profile: when "
                         "the name screen for a new one follows, back with B and the item under the first; the "
                         "plan stops when the drive has none) or new (a plan stops when a saved profile was "
                         "taken)")
    ap.add_argument("--profile-name", action="append", default=[], metavar="[COPY=]NAME",
                    help="take the saved profile named NAME from the title's list of profiles (every copy's, "
                         "or COPY's only; repeatable): the list is read from the copy's memory and the focus "
                         "moved onto it a tap at a time; the plan stops when no item has the name")
    ap.add_argument("--games", type=int, default=1, metavar="N",
                    help="the game-end plans (system-link-host-game-end, system-link-join-game-end): N games, "
                         "one after another, each to its end, the results and the lobby again (default 1)")
    ap.add_argument("--pause-look", action="store_true",
                    help="the game-end plans: 15 s into each game every joining copy opens its pause screen with "
                         "START, its pause list is read and noted, and B closes it with nothing chosen")
    ap.add_argument("--leave", action="append", default=[], metavar="COPY",
                    help="the game-end plans: the joining copy COPY leaves from the first game's results (B, "
                         "then the first choice of the dialog that asks) and its plan ends there (repeatable)")
    ap.add_argument("--quit", action="append", default=[], metavar="COPY",
                    help="the game-end plans: COPY quits the first game %d s into it from its pause list (the "
                         "quit item, then the first choice of the dialog that asks) and its plan ends there "
                         "(repeatable); when the host quits, each copy that stays opens its pause list %d s "
                         "later (%d s after one another) and ends the game when it leads the session now, then "
                         "taps B on the results and waits for the lobby" % (QUIT_SECONDS, QUIT_AFTER, QUIT_STAGGER))
    ap.add_argument("--review", action="store_true",
                    help="the game-end plans: after the last game, in the lobby, each copy opens the last game's "
                         "results again with the white button and closes them with B")
    ap.add_argument("--game-seconds", type=float, default=GAME_SECONDS, metavar="SECONDS",
                    help="the game-end plans: the seconds in the map before the host ends the game from the "
                         "pause screen (default %d)" % GAME_SECONDS)
    ap.add_argument("--fight", action="store_true",
                    help="the game-end plans: nobody opens a pause screen; each copy's player walks to the others "
                         "and fights them (menu_fight.py, on its gamepad alone) until the game ends by its own "
                         "rules, the score to win or the time limit")
    ap.add_argument("--fight-games", type=int, metavar="N",
                    help="with --fight: only the first N games; the host ends the others after --game-seconds")
    ap.add_argument("--guests", action="append", default=[], metavar="[COPY=]N",
                    help="the game-end plans: N guests (0 to 3) press START in the lobby of every copy, or of COPY, "
                         "each on a gamepad of its own, and play in the map (repeatable)")
    ap.add_argument("--make-guests", action="append", default=[], metavar="[COPY=]N",
                    help="the plans that go to system link: on the sign-in screen N more gamepads sign in, each with "
                         "a new profile, which the drive keeps (repeatable)")
    ap.add_argument("--map", type=int, default=0, metavar="N",
                    help="the game-end plans: before the first game the leader moves N items down the lobby's list "
                         "of maps")
    ap.add_argument("--type", type=int, default=0, metavar="N", help="and N items down its list of game types")
    ap.add_argument("--next-map", type=int, default=0, metavar="N",
                    help="the same before each game after the first, for the map")
    ap.add_argument("--next-type", type=int, default=0, metavar="N", help="and for the game type")
    ap.add_argument("--fight-copy", action="append", default=[], metavar="COPY",
                    help="with --fight: only COPY's player fires and strikes, the others walk to it (repeatable)")
    ap.add_argument("--watch", action="append", default=[], metavar="NAME[+OFFSET][->OFFSET2]:SIZE",
                    help="log a global's bytes (or, with ->OFFSET2, the bytes it points at) in each copy to "
                         "<copy>/watch.txt when they change")
    ap.add_argument("--name", default="run", help="the run's folder under menu-run/")
    ap.add_argument("--out", default=None, help="the run's folder (default build/port/TAG/menu-run/NAME)")
    ap.add_argument("--offline", action="store_true", help="the link down (PORT_ONLINE_ADDRESS=off)")
    ap.add_argument("--keep", action="store_true", help="keep the copies' console drives")
    ap.add_argument("--env", action="append", default=[], metavar="NAME=VALUE", help="more environment for every copy")
    ap.add_argument("--windows", action="store_true",
                    help="the copies as Windows programs under Wine: the tag's Windows image (port/link.py "
                         "--windows); no copy is signalled or stopped, each ends itself")
    ap.add_argument("--windows-copy", action="append", default=[], metavar="NAME",
                    help="the copy NAME as a Windows program under Wine, the others as POSIX programs "
                         "(repeatable): a mixed run")
    ap.add_argument("--windows-library", default="msvcrt", metavar="NAME",
                    help="with --windows: the C library DLL the image is linked against, msvcrt or ucrtbase "
                         "(default: msvcrt)")
    ap.add_argument("--windows-desktop", nargs="?", const="", default=None, metavar="WxH",
                    help="with --windows or --windows-copy: start each Windows copy on a desktop of Wine's own with "
                         "no display driver (port/link.py's --windows-desktop, whose size is the default), where the "
                         "program's window can open though nobody sees it")
    return ap.parse_args()


def counted(option, specs, names):
    """{a copy's name: how many} of --guests or --make-guests."""
    counts = {}
    for spec in specs:
        name, eq, count = spec.rpartition("=")
        if eq and name not in names or count not in ("0", "1", "2", "3"):
            sys.exit("%s %s: [COPY=]N with a copy of the run and N from 0 to 3" % (option, spec))
        counts.update({name: int(count)} if eq else dict((n, int(count)) for n in names))
    return counts


def named_profiles(args, names):
    """{a copy's name, or None for every copy: the saved profile it takes}."""
    profiles = {}
    for spec in args.profile_name:
        name, eq, profile = spec.partition("=")
        if eq and name not in names:
            sys.exit("--profile-name %s=...: no copy of that name" % name)
        profiles[name if eq else None] = profile if eq else spec
    if profiles and args.profile == "new":
        sys.exit("--profile-name takes a saved profile; --profile new asks for a new one")
    return profiles


def check_options(args, scripts):
    """Ends the script when options do not go together. SCRIPTS: each copy's
    plan or script file, by its name."""
    for spec in args.copy:
        name, _, script = spec.partition("=")
        if not name or not script or not (script in PLANS or os.path.exists(script)):
            sys.exit("--copy %s: NAME=PLAN (%s) or NAME=SCRIPT with an existing script file"
                     % (spec, ", ".join(sorted(PLANS))))
    if len(scripts) < len(args.copy):
        sys.exit("--copy: two copies have one name")
    for option, named in (("--leave", args.leave), ("--quit", args.quit), ("--fight-copy", args.fight_copy),
                          ("--windows-copy", args.windows_copy)):
        for name in named:
            if name not in scripts:
                sys.exit("%s %s: no copy of that name" % (option, name))
    for name in args.leave:
        if name in args.quit:
            sys.exit("--quit %s: the copy is in --leave too" % name)
        if scripts[name] in GAME_PLANS and GAME_PLANS[scripts[name]][1] is HOST_GAME:
            sys.exit("--leave %s: a joining copy (the host's B on the results is the way back to the lobby)" % name)
    if args.games < 1:
        sys.exit("--games: 1 or more")
    if args.join_failures < 1:
        sys.exit("--join-failures: 1 or more")
    if args.fight_copy and not args.fight:
        sys.exit("--fight-copy goes with --fight")
    if args.fight and not any(script in GAME_PLANS for script in scripts.values()):
        sys.exit("--fight: no copy has a game-end plan (%s)" % ", ".join(sorted(GAME_PLANS)))
    if args.fight and args.pause_look:
        sys.exit("--pause-look opens the pause screen in the game; with --fight nobody does")
    if not os.path.isdir(args.drive_d):
        sys.exit("--drive-d: no such folder")


def desktop_link(args):
    """port/link.py's module, for Windows copies on a desktop of their own;
    None when none is asked for."""
    if args.windows_desktop is None:
        return None
    import link
    args.windows_desktop = args.windows_desktop or link.WINDOWS_DESKTOP_SIZE
    if not (args.windows or args.windows_copy):
        sys.exit("--windows-desktop: only a Windows copy has one (--windows or --windows-copy NAME)")
    if not link.WINDOWS_DESKTOP_SIZE_RE.match(args.windows_desktop):
        sys.exit("--windows-desktop %s: a size as WxH, %s for one" % (args.windows_desktop, link.WINDOWS_DESKTOP_SIZE))
    return link


# ---------------------------------------------------------------- before the copies start

def image_files(args, on_windows, names):
    """The images the run needs, built if they are not there: by kind, False a
    Linux copy's and True a Windows copy's."""
    folder = os.path.join(ROOT, "build", "port", args.tag)
    run_image = os.path.join(folder, "image-run.elf")
    images = {}
    if any(n not in on_windows for n in names):
        images[False] = run_image
    if on_windows:
        images[True] = os.path.join(folder, "windows", "image-%s.exe" % args.windows_library)
    if args.link or not all(os.path.exists(i) for i in images.values()):
        cmd = [sys.executable, LINK, "--tag", args.tag, "--compiler", "clang", "--online-native"] + \
            (["--windows"] if on_windows else []) + (["--reuse"] if os.path.exists(run_image) else []) + list(args.link_arg)
        print("link:", " ".join(cmd), flush=True)
        if subprocess.run(cmd, cwd=ROOT).returncode or not all(os.path.exists(i) for i in images.values()):
            sys.exit("the %s was not built" % " and the ".join(
                "Windows image" if k else "run image" for k, i in sorted(images.items()) if not os.path.exists(i)))
    if on_windows and not os.path.exists(os.path.splitext(images[True])[0] + ".map"):
        sys.exit("--windows: no map file beside %s (the names come from it)" % images[True])
    return images


def run_folder(args):
    """The run's folder, made afresh."""
    folder = os.path.abspath(args.out) if args.out else os.path.join(ROOT, "build", "port", args.tag, "menu-run", args.name)
    if args.root_from and os.path.normpath(os.path.join(folder, "..", args.root_from.partition("/")[0])) == folder:
        sys.exit("--root-from names this run's own folder, which a run empties first")
    if os.path.exists(folder):
        shutil.rmtree(folder)
    os.makedirs(folder)
    return folder


def make_drives(args, name, folder):
    """The copy's drives in its folder: empty, or those a kept run left.
    Copies of the maps may still be incomplete."""
    root = os.path.join(folder, "root")
    if not args.root_from:
        os.makedirs(root)
        return
    run, _, one = args.root_from.partition("/")
    seed = os.path.join(folder, "..", "..", run, one or name, "root")
    if not os.path.isdir(seed):
        sys.exit("--root-from %s: no %s (a run kept with --keep, with a copy of this name)" % (args.root_from, seed))
    if not args.root_files:
        shutil.copytree(seed, root, symlinks=True)
        print("  %s: drives from run %s" % (name, args.root_from), flush=True)
        return
    os.makedirs(root)
    picked = sorted(set(p for g in args.root_files for p in glob.glob(os.path.join(seed, g)) if os.path.isfile(p)))
    for p in picked:
        to = os.path.join(root, os.path.relpath(p, seed))
        os.makedirs(os.path.dirname(to), exist_ok=True)
        shutil.copy2(p, to)
    print("  %s: %d files of %s's drives (%s)" % (name, len(picked), args.root_from,
                                                ", ".join(os.path.relpath(p, seed) for p in picked)), flush=True)


def make_copy(args, name, scripts, folder, guests, made_guests):
    """A copy with its folder, its drives, and its plan or its script."""
    os.makedirs(os.path.join(folder, "frames"))
    make_drives(args, name, folder)
    script = scripts[name]
    if script in PLANS:
        c = Copy(name, None, folder)
        c.guests, c.made_guests = guests.get(name, 0), made_guests.get(name, 0)
        c.planner = Planner(c, plan_of(name, scripts, args, guests, c.made_guests), os.path.join(folder, "pad.txt"))
        open(c.planner.pad_file, "w").close()
    else:
        shutil.copy(script, os.path.join(folder, "gamepad-script.txt"))
        c = Copy(name, os.path.join(folder, "gamepad-script.txt"), folder)
    c.named_saves = named_saves(os.path.join(folder, "root"))
    c.profiles_start = profile_accounts(os.path.join(folder, "root"))
    if args.root_from:
        print("  %s: %d save%s with a name on its drives" % (name, c.named_saves, "" if c.named_saves == 1 else "s"),
              flush=True)
    return c


class ImageReaders:
    """Read the copies that share one executable. Linux and Windows
    programs have separate symbol addresses."""

    def __init__(self, image, watched, frame_samples):
        self.image = image
        self.screens = Screens(image)
        self.profiles, self.accounts, self.pause, self.choice, self.review = [
            reader(self.screens) for reader in (ProfileList, AccountList, PauseList, ChoiceDialog, ResultsScreen)]
        self.session, self.results = Session(image), Results(image)
        self.watch = Watch(image, watched) if watched else None
        self.frame_times = FrameTimes(image, frame_samples)

    def connect_planner(self, copy, copies, profile_name):
        """Give the planner its memory readers, the names of joining peers and its requested profile."""
        p = copy.planner
        p.read_list = lambda: self.profiles.read(copy)
        p.read_accounts = lambda: self.accounts.read(copy)
        p.read_pause = lambda: self.pause.read(copy)
        p.read_choice = lambda: self.choice.read(copy)
        p.read_review = lambda: self.review.read(copy)
        p.read_session_details = lambda: self.session.read_session_details(copy)
        p.peers = [o.name for o in copies if o is not copy and o.planner and any(step[0] == "join" for step in o.planner.steps)]
        p.profile_name = profile_name

    def look(self, copy, t, history):
        """Notes what the copy shows now. HISTORY: {copy's name: {screen, or a
        plan's mark "=...": since when}}."""
        if self.watch is not None:
            self.watch.look(copy, t)
        self.frame_times.look(copy, t)
        self.session.look(copy, t, history)
        self.session.log_session_details(copy, t)
        shown = self.screens.read(copy)
        if shown is None:
            return
        if not copy.screen_log or copy.screen_log[-1][1] != shown:
            copy.screen_log.append((t, shown))
        self.results.look(copy, t, shown)
        seen = history.setdefault(copy.name, {})
        for name in list(seen):
            if name not in shown and not name.startswith("="):
                del seen[name]
        for name in shown:
            seen.setdefault(name, t)


def is_windows_copy(copy):
    """Return the key for the copy's image and readers, True for Windows and False for Linux."""
    return copy.windows is not None


def fight_log(copy):
    """Where a copy's Fighter writes what it notes, as it happens:
    <copy>/fight.txt."""
    path = os.path.join(copy.folder, "fight.txt")

    def log(t, text):
        with open(path, "a") as f:
            f.write("%8.1f %s\n" % (t, text))
    return log


def make_fighters(args, copies, readers):
    """A player for each copy that fights (menu_fight.py). Its own thread
    checks for new gamepad reads and decides whether to steer."""
    fighting = [c for c in copies if c.planner and ("fight",) in c.planner.steps]
    if not fighting:
        return
    symbols = {windows: first_data_addresses(reader.image, menu_fight.SYMBOLS, ALL_DATA_KINDS)
               for windows, reader in readers.items()}
    for found in symbols.values():
        lacks = [n for n in menu_fight.SYMBOLS if n not in found]
        if lacks:
            sys.exit("--fight: the image has no %s" % ", ".join(lacks))
    for c in fighting:
        c.fighter = menu_fight.Fighter(c, symbols[is_windows_copy(c)], c.planner.pad_file, log=fight_log(c),
                                      fires=not args.fight_copy or c.name in args.fight_copy)


# ---------------------------------------------------------------- the start

def environment(args, copy, base, others):
    """The copy's settings, and nothing of the runner's own window. BASE: its
    ports; OTHERS: the other copies'."""
    env = dict(os.environ, LC_ALL="C", LANG="C", HALO2_PORT_ROOT=os.path.join(copy.folder, "root"),
               HALO2_PORT_DRIVE_D=os.path.abspath(args.drive_d), HALO2_PORT_GAMEPADS="0",
               HALO2_PORT_FRAME_FILE=os.path.join(copy.folder, "frame.bmp"), PORT_ONLINE_TRACE="1",
               PORT_ONLINE_ADDRESS="off" if args.offline else "127.0.0.1", PORT_ONLINE_PORT_BASE=str(base))
    # No window on a real display by default. --env can restore these settings.
    for k in [k for k in env if k.startswith("HALO2_PORT_WINDOW") or k in (
            "DISPLAY", "WAYLAND_DISPLAY", "PORT_ONLINE_BROADCAST", "PORT_ONLINE_LINK_BASES", "PORT_ONLINE_MENU_PAD",
            "HALO2_PORT_FRAME_NUMBER", "HALO2_PORT_GAMEPAD_SCRIPT")]:
        del env[k]
    if args.root_from:
        env["HALO2_PORT_KEEP_COPIES"] = "1"         # (a start else takes the copy of the menu's map away)
    if copy.planner:
        env["PORT_ONLINE_MENU_PAD"] = copy.planner.pad_file
    else:
        env["HALO2_PORT_GAMEPAD_SCRIPT"] = copy.script
    if others:
        env["PORT_ONLINE_LINK_BASES"] = ",".join(str(b) for b in others)
    if args.graphics == "vulkan":
        env["HALO2_PORT_GRAPHICS"] = "vulkan"
    env.update((k, v) for k, _, v in (e.partition("=") for e in args.env))
    if is_windows_copy(copy):
        whole_game.settings_for_windows(env, args.seconds)
    with open(os.path.join(copy.folder, "environment.txt"), "w") as f:
        f.write("".join("%s=%s\n" % (k, env[k]) for k in sorted(env) if k.startswith(("HALO2_PORT_", "PORT_ONLINE_"))))
    return env


def start_copy(args, copy, env, start, wine, link, number):
    """Starts the copy's program and a thread that takes its standard error.
    WINE: (its command, what a child does before it) for a Windows copy; LINK:
    desktop_link's module."""
    more = dict(cwd=copy.folder, stdin=subprocess.DEVNULL, env=env)
    with open(os.path.join(copy.folder, "stdout.txt"), "wb") as stdout:
        if not is_windows_copy(copy):
            copy.proc = subprocess.Popen([copy.image], stdout=stdout, stderr=subprocess.PIPE, **more)
            follow, source, kind = copy.reader, copy.proc.stderr, ""
        elif link is None:
            # the standard error in a file, not a pipe (a service of Wine's may outlive the copy and hold a pipe open)
            source = os.path.join(copy.folder, "stderr-wine.txt")
            with open(source, "wb") as stderr:
                copy.proc = subprocess.Popen([wine[0], copy.image], stdout=stdout, stderr=stderr, preexec_fn=wine[1], **more)
            follow, kind = copy.follower, " (a Windows program, under Wine)"
        else:
            copy.proc = DesktopCopy(link, wine[0], copy.image, os.path.join(copy.folder, "windows-desktop"),
                                    args.windows_desktop, "halo2-port-menu-%d-%d" % (os.getpid(), number), env, wine[1])
            follow, source = copy.follower, copy.proc.stderr
            kind = " (Wine, for a Windows program on a desktop of its own, %s)" % args.windows_desktop
    copy.thread = threading.Thread(target=follow, args=(source, start), daemon=True)
    copy.thread.start()
    print("copy %s: pid %d%s, port base %s, others %s" % (
        copy.name, copy.proc.pid, kind, env["PORT_ONLINE_PORT_BASE"], env.get("PORT_ONLINE_LINK_BASES") or "none"), flush=True)


def guests_play(copy, history):
    """Whether the guests of a copy play now: its session is in the game and no
    screen is up. Guests sit out steps to end or quit the game or inspect the
    pause list. During a fight they play only from its start until it ends.
    The step alone cannot tell us this. A joining copy's usual plan waits for
    the results from the game's first second."""
    if (SESSION_MARK % SESSION_IN_GAME) not in history.get(copy.name, {}) or not copy.screen_log or copy.screen_log[-1][1]:
        return False
    p = copy.planner
    step = p.steps[p.index][0] if p.index < len(p.steps) else None
    if step == "fight":
        return p.game_since is not None and bool(copy.fighter.games) and not copy.fighter.games[-1]["ended"]
    return step not in ("end-game", "end-if-leader", "quit-game", "pause-look")


# ---------------------------------------------------------------- the run

def why_to_end(args, copies, cache, wanted_slots, asked, t):
    """Return the reason for ending early, or None. At second t, check the plans,
    the slots requested by --until-cached, joins and any signals in asked."""
    planned = [c for c in copies if c.planner]
    if planned and len(planned) == len(copies) and all(
            c.planner.no_steps_left() and t >= c.planner.wait_until for c in planned):
        return "every plan is done"
    if wanted_slots and all(cache.holds(c, wanted_slots) for c in copies):
        return "every copy's cache holds slots %s" % args.until_cached
    joins = [c.planner.join_ended for c in planned if c.planner.join_ended is not None]
    if args.end_after_join is not None and joins and t >= min(joins) + args.end_after_join:
        return "a join step ended at %.0f s" % min(joins)
    return "the runner was asked to end (signal %d)" % asked[0] if asked else None


def follow(args, copies, readers, cache, wanted_slots, asked, start):
    """Looks at the copies and moves their plans on, until every copy has ended,
    the time is up or there is a reason to end before that: (the run's second
    then, that reason or None)."""
    history = {}
    for number, c in enumerate(copies):
        if c.fighter:
            threading.Thread(target=c.fighter.run, args=(start, c.proc), daemon=True).start()
        if c.guests:
            Guests(c, lambda c=c: guests_play(c, history), number).start()
    next_look, next_frame, next_note = start + 1, start + args.frame_every, start + 60
    while any(c.proc.poll() is None for c in copies):
        now = time.time()
        if now >= next_look:
            running = [c for c in copies if c.proc.poll() is None]
            for c in running:
                cache.look(c, now - start)
                readers[is_windows_copy(c)].look(c, now - start, history)
            for c in running:
                if c.planner and c.proc.poll() is None:
                    c.planner.step(now - start, c.screen_log[-1][1] if c.screen_log else None, history)
            next_look = now + 1
        why = why_to_end(args, copies, cache, wanted_slots, asked, now - start)
        if why or now - start >= args.seconds:
            if why:
                print("  %.0f s: %s" % (now - start, why), flush=True)
            end_copies(copies, start + args.seconds, early=why is not None)
            return now - start, why
        if now >= next_frame:
            for c in copies:
                snapshot(c, start)
            next_frame = now + args.frame_every
        if now >= next_note:
            print("  %.0f s: %s" % (now - start, ", ".join(
                "%s %s, %d frames" % (c.name, "running" if c.proc.poll() is None else "ended", c.snapshots_kept)
                for c in copies)), flush=True)
            next_note = now + 60
        time.sleep(0.25)
    return time.time() - start, None


def end_copies(copies, limit, early):
    """Ends the copies and waits for them. A Linux copy gets the time limit's
    signal, and is killed if it still runs KILL_AFTER seconds later. No Windows
    copy is signaled or stopped. When the run ends EARLY each one with a pad is
    asked to end itself. Each Windows copy starts its own timer at startup if
    the duration rounds down to at least one second. The runner waits for
    Windows copies to exit until at most WINDOWS_GRACE_SECONDS after its
    own deadline (LIMIT, by the clock)."""
    for c in copies:
        if c.proc.poll() is None:
            c.signalled = True
            if not is_windows_copy(c):
                c.proc.send_signal(TIME_SIGNAL)
            elif early and not c.ask_end():
                print("  copy %s has no pad file: it runs to its time limit" % c.name, flush=True)
    for of_wine, until in ((False, time.time() + KILL_AFTER), (True, limit + WINDOWS_GRACE_SECONDS)):
        waited = [c for c in copies if is_windows_copy(c) == of_wine]
        while time.time() < until and any(c.proc.poll() is None for c in waited):
            time.sleep(0.2)
        if not of_wine:
            for c in waited:
                if c.proc.poll() is None:
                    c.proc.kill()


def summary(args, copies, readers, cache, run_dir, ended, why, seconds):
    """The lines of summary.txt. The run ENDED at that second. WHY gives the
    stopping reason the runner found, or None if the time limit alone ended
    the run or all copies exited on their own. SECONDS includes the time
    spent waiting for copies."""
    on_windows = [c.name for c in copies if is_windows_copy(c)]
    if not on_windows:
        programs = ""
    elif len(on_windows) == len(copies):
        programs = " (Windows programs under Wine, %s.dll)" % args.windows_library
    else:
        programs = " (%s: Windows program%s under Wine, %s.dll; the rest Linux programs)" % (
            ", ".join(on_windows), "" if len(on_windows) == 1 else "s", args.windows_library)
    lines = ["menu run %s: tag %s, %d copies%s, %s graphics%s, %s, limit %d s, %.1f s in all" % (
        os.path.basename(run_dir), args.tag, len(copies), programs, args.graphics,
        "" if args.windows_desktop is None else ", each Windows copy on a desktop of its own with no display (%s)" % args.windows_desktop,
        "link down" if args.offline else "loopback network", args.seconds, seconds)]
    if args.root_from:
        lines.append("drives from run %s%s" % (args.root_from, " (files %s)" % ", ".join(args.root_files)
                                                if args.root_files else ""))
    if why:
        lines.append("ended at %.0f s: %s" % (ended, why))
    names = {windows: Names(reader.image) for windows, reader in readers.items()}
    for c in copies:
        cache.look(c, seconds)
        windows = is_windows_copy(c)
        lines += summarise(c, names[windows], ended)
        others = [o.name for o in copies if o is not c]
        lines += readers[windows].frame_times.lines(
            c.name, [join + (others,) for join in (c.planner.join_windows if c.planner else [])])
        held = cache.log.get(c.name, [])
        lines.append("  map cache slots (each change: the map its finished copy holds): %d" % len(held))
        lines += ["    %7.1f s  slot %d: %s" % (t, slot, name or "(none)") for t, slot, name in held]
    return lines


def tidy(copies, keep):
    """Takes the last frame's file away, and the drives unless they are kept.
    Leaves both alone for a Windows copy that is still running."""
    for c in copies:
        if is_windows_copy(c) and c.status is None:
            continue              # still running: its files are its own until it ends
        for f in (os.path.join(c.folder, "frame.bmp"), os.path.join(c.folder, "frame.bmp.txt")):
            if os.path.exists(f):
                os.unlink(f)
        if not keep:
            shutil.rmtree(os.path.join(c.folder, "root"), ignore_errors=True)


def main():
    args = options()
    scripts = dict(spec.partition("=")[::2] for spec in args.copy)
    link = desktop_link(args)
    check_options(args, scripts)
    profiles = named_profiles(args, scripts)
    guests, made_guests = counted("--guests", args.guests, scripts), counted("--make-guests", args.make_guests, scripts)
    wanted_slots = [int(s, 0) for s in args.until_cached.split(",")] if args.until_cached else None
    if wanted_slots and not set(wanted_slots).issubset(slot for _, slot in CACHE_SLOTS):
        sys.exit("--until-cached: slots 0 to 5")
    Planner.taps, Planner.profile_want = args.taps, args.profile
    Planner.failures_allowed, Planner.game_seconds = args.join_failures, args.game_seconds

    on_windows = set(scripts) if args.windows else set(args.windows_copy)
    images = image_files(args, on_windows, scripts)
    wine, preferred = None, 0
    if on_windows:
        # only a prefix that needs no update: no Wine service is started here
        command, no_randomisation, why_not = whole_game.wine_command()
        if not command:
            sys.exit("--windows: not run under Wine: %s" % why_not)
        wine, preferred = (command, no_randomisation), image_symbols(images[True])[1]
    run_dir = run_folder(args)
    copies = []
    for name in scripts:
        c = make_copy(args, name, scripts, os.path.join(run_dir, name), guests, made_guests)
        c.image = images[name in on_windows]
        if name in on_windows:
            c.windows = (c.image, preferred)
        copies.append(c)
    frame_samples = {}                  # of every copy together, so that a join's lines can name the other copies' frames
    readers = {windows: ImageReaders(image, args.watch, frame_samples) for windows, image in images.items()}
    for c in copies:
        if c.planner:
            reader = readers[is_windows_copy(c)]
            if reader.screens.manager is None:
                sys.exit("the image has no %s: the plans cannot see the screens" % WINDOW_MANAGER)
            reader.connect_planner(c, copies, profiles.get(c.name, profiles.get(None)))
    make_fighters(args, copies, readers)

    asked = []                          # a TERM or INT signal to the runner: the run ends as at its time limit
    for number in (signal.SIGTERM, signal.SIGINT):
        signal.signal(number, lambda number, frame: asked.append(number))
    bases = []
    for _ in copies:
        bases.append(whole_game.free_base(bases))
    if link is not None:
        # the program is an orphan a few processes down: the runner its parent,
        # since a host may let a process read only its descendants' memory
        link.child_subreaper(True)
    start = time.time()
    for number, c in enumerate(copies):
        env = environment(args, c, bases[number], bases[:number] + bases[number + 1:])
        start_copy(args, c, env, start, wine, link, number)
    cache = CacheSlots()
    ended, why = follow(args, copies, readers, cache, wanted_slots, asked, start)
    for c in copies:
        # a Windows copy still running is left to end itself (status None)
        c.status = c.proc.poll() if is_windows_copy(c) else c.proc.wait()
        snapshot(c, start)
    for c in copies:
        c.thread.join(5)
    text = "\n".join(summary(args, copies, readers, cache, run_dir, ended, why, time.time() - start)) + "\n"
    tidy(copies, args.keep)
    with open(os.path.join(run_dir, "summary.txt"), "w") as f:
        f.write(text)
    print(text, end="")


if __name__ == "__main__":
    main()
