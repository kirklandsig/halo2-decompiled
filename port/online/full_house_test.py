#!/usr/bin/env python3
r"""port/online/full_house_test.py: a full system link game: up to 16
players on 2 to 16 copies of the game, and somebody who leaves.

    python3 port/online/full_house_test.py --drive-d DIR --reuse                       # four copies, 16 players, 3 minutes
    python3 port/online/full_house_test.py --drive-d DIR --reuse --time-limit 480      # the game's own 8 minutes
    python3 port/online/full_house_test.py --drive-d DIR --reuse --scene client-leaves # in the game, and comes back
    python3 port/online/full_house_test.py --drive-d DIR --reuse --scene host-leaves   # in the game
    python3 port/online/full_house_test.py --drive-d DIR --reuse --scene lobby         # the host leaves in the lobby
    python3 port/online/full_house_test.py --drive-d DIR --reuse --scene sleeps        # a client's PC sleeps for a minute in the game
    python3 port/online/full_house_test.py --drive-d DIR --reuse --players 1 --scene boot --map-seconds 90    # a client kills its own team
    python3 port/online/full_house_test.py --drive-d DIR --reuse --scene host-leaves --map-seconds 60 --moves client,client2
    python3 port/online/full_house_test.py --drive-d DIR --reuse --copies 3 --players 2 --time-limit 60 --finds --map every
    python3 port/online/full_house_test.py --drive-d DIR --reuse --copies 16 --players 1
    python3 port/online/full_house_test.py --drive-d DIR --reuse --copies 2 --players 1
    python3 port/online/full_house_test.py --drive-d DIR --reuse --copies 16 --players 1 --voice --windows 4
    python3 port/online/full_house_test.py --drive-d DIR --reuse --windows host        # a Windows program leads
    python3 port/online/full_house_test.py --drive-d DIR --reuse --type flag           # or ball, juggernaut, hill, bomb, territories
    python3 port/online/full_house_test.py --drive-d DIR --reuse --players 2 --one-pc  # four copies on one PC
    python3 port/online/full_house_test.py --drive-d DIR --reuse --players 2 --map every --time-limit 75 --type flag --then hill,ball
    python3 port/online/full_house_test.py --drive-d DIR --reuse --players 2 --copies 8 --houses 2 --voice
    python3 port/online/full_house_test.py --drive-d DIR --reuse --players 2 --time-limit 90 --hits --delay 90 --loss 1 --far client3
    python3 port/online/full_house_test.py --drive-d DIR --reuse --players 2 --time-limit 120 --map NAME --drive
    python3 port/online/full_house_test.py --drive-d DIR --reuse --copies 3 --players 2 --time-limit 90 --voice --mute
    python3 port/online/full_house_test.py --drive-d DIR --reuse --copies 3 --players 1 --scene joins \
        --map-seconds 180 --delay 150 --loss 10      # no game: each client joins the lobby and leaves it, again and again

Start at main. It builds the program and starts this script again in a private network. There play starts the copies
(Copy), follows them to their end and judges them. same_games compares what the copies of one session wrote.

The program is full_house_test.cpp (its first comment says what each copy does). The copies run as
poor_network_test.py's do, each in a network of its own with that file's relay between them. It passes when every check of
every copy passes, no copy's transport stopped, and every copy that saw the game to its end shows the same results.
Only the last client's transport may stop and start again, in --scene sleeps and with --new-address.
--help has every option. docs/tests.md, "The full house test", explains most of them and, below them, what is compared.

A copy draws nothing, so four of them take less than one processor. Needs Linux with user namespaces, the ip and nsenter
commands, and the game's maps. HALO2_PORT_XBE names the player's executable, as for the other whole-game runs. Output:
build/port/TAG/full-house/ (--name)."""
import argparse
import json
import math
import os
import re
import shutil
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import full_house_compare as compare             # noqa: E402
import home_network_test as home                  # noqa: E402
import poor_network_test as poor                  # noqa: E402
import private_network                             # noqa: E402
import whole_game                                  # noqa: E402

# in the order of the KIND_ numbers of full_house_test_objective.h: the program gets a kind's place here
KINDS = ("slayer", "ball", "juggernaut", "hill", "flag", "bomb", "territories")
BY_TEAMS = KINDS[4:]
WITH_THINGS = ("ball", "flag", "bomb")
# A ready-made variant that goes to three or four wins is cut to so many rounds (start_the_game). Their overtime comes on top.
ROUNDS = 4
BOARD = ("all", "roofs")
WAYS = {"start": 0, "blow": 100, "grenade": 101, "beside": 102, "scope": 103, "needles": 104, "charged": 105,
        "pair": 106, "second": 107, "stick": 108}                # what the meetings of --hits are fought with, by full_house_test_hits.h's numbers
# in the order of the SCENE_ numbers of full_house_test.cpp: the program gets a scene's place here
SCENES = ("whole", "client-leaves", "host-leaves", "lobby", "joins", "sleeps", "boot")
FIRST_PLACE, PLACES = poor.FIRST_PLACE, 48        # the last numbers of the PCs' addresses: the first, and how many there are
NEXT_PLACE = 16                                   # from a PC's address to its next one: no other PC has had that, up to 16 copies
MOVE_SECONDS = 20                                 # --moves: from one change of addresses to the next
START_SECONDS = 300                               # from the start to the map, at most
END_SECONDS = 420                                 # from the end of the first play in the map to the end
GAMES = 16                                        # one after another, at most
ANOTHER_SECONDS = 150                             # the lobby, the map's loading and the results of each game after it


def windows_names(asked, names):
    """The copies that --windows names, in the order of NAMES. The list is empty without --windows.
    None when a word of it is neither a copy's name nor a number of the last clients."""
    chosen = set()
    for word in asked.split(",") if asked else ():
        if word.isdigit() and 0 < int(word) < len(names):
            chosen.update(names[-int(word):])
        elif word in names:
            chosen.add(word)
        else:
            return None
    return [name for name in names if name in chosen]


def take_display_away(prefix):
    """Gives the programs of a copied Wine prefix Wine's driver without a
    display: they can open a window, and nobody sees it."""
    with open(os.path.join(prefix, "user.reg"), "r+", encoding="utf-8", errors="surrogateescape", newline="") as f:
        if '"Graphics"="null"' not in f.read():
            f.write('\n[Software\\\\Wine\\\\Drivers]\n"Graphics"="null"\n')


def wine_layer(base, folder):
    """Mounts a Wine prefix for one copy of the game and returns its path. It is
    a layer in FOLDER over BASE, the copied prefix of the user that all Windows
    copies share. In a mount namespace of the test's own, so the mounts go with it."""
    for part in ("own", "work", "prefix"):
        os.makedirs(os.path.join(folder, part))
    subprocess.run(["mount", "-t", "overlay", "overlay", "-o", "userxattr,lowerdir=%s,upperdir=%s,workdir=%s" % (
        base, os.path.join(folder, "own"), os.path.join(folder, "work")), os.path.join(folder, "prefix")], check=True)
    return os.path.join(folder, "prefix")


def frames_lost(percent, packets=15, frames=5):
    """the most frames of a turn of talk in the lobby (15 datagrams of five
    frames each) that a network losing so many in a hundred takes away, but
    for once in ten thousand turns"""
    p, most, left = percent / 100.0, -1, 1.0
    while left > 1e-4:
        most += 1
        left -= math.comb(packets, most) * p ** most * (1 - p) ** (packets - most)
    return most * frames


def without(drive, lacks, folder):
    """A folder with links to everything of the player's folder but one map."""
    os.makedirs(os.path.join(folder, "maps"))
    for part in ("", "maps"):
        for name in os.listdir(os.path.join(drive, part)):
            if name != "maps" and name.lower() != lacks + ".map":
                os.symlink(os.path.abspath(os.path.join(drive, part, name)), os.path.join(folder, part, name))
    return folder


def same_games(args, exchange, names):
    """Whether the copies of one session agree about all its games, by the lists that they wrote into EXCHANGE
    (full_house_compare.py). NAMES: the session's copies, the host first.
    Left out are a host that left and a copy that was booted. In the boot scene exactly one copy has to be booted. The joins
    scene has no game to compare. How far each client had the players of a whole game from where the host had them is told
    and not judged."""
    good, first = True, os.path.join(exchange, "host-samples")
    for name in names[1:]:
        mine = os.path.join(exchange, name + "-samples")
        if not (args.scene == "whole" and os.path.exists(first) and os.path.exists(mine)):
            continue
        theirs, here = poor.samples_of(first, 16), poor.samples_of(mine, 16)
        apart = sorted(d for player in set(theirs) & set(here) for d in poor.apart(here[player], theirs[player]))
        if apart:
            print("  %s has the %d players from where the host has them: %.2f in the middle, %.2f at 95 of 100, %.2f at most" % (
                name, len(set(theirs) & set(here)), apart[len(apart) // 2], apart[int(len(apart) * 0.95)], apart[-1]))
    if args.scene == "joins":
        return good
    if args.scene in ("host-leaves", "lobby"):
        names = names[1:]
    elif args.scene == "boot":
        booted = [name for name in names if os.path.exists(os.path.join(exchange, name + "-booted"))]
        print("  booted for killing its own team: %s" % (", ".join(booted) or "nobody"))
        good, names = good and len(booted) == 1, [name for name in names if name not in booted]
    for number, kind in enumerate(args.kinds, 1):
        later = "-%d" % number if number > 1 else ""
        if number > 1:
            print("  game %d%s:" % (number, ", " + kind if kind != "slayer" else ""))
        if kind != "slayer":
            good = compare.same_objective(exchange, names, kind, later) and good
        if compare.kind_of(kind) in WITH_THINGS:
            good = compare.same_places(exchange, names, later) and good
        if args.board or args.drive:
            good = compare.same_objective(exchange, names, "who sits in which vehicle", later, "-rides") and good
        if args.hits:
            print("  fought with: %s" % args.ways[number - 1])
            good = compare.same_hits(exchange, names, args.far.split(","), later, args.ways[number - 1]) and good
        good = compare.same_looks(exchange, names, later, args.finds) and good
        good = compare.same_words(exchange, names, later) and good
        good = compare.same_jumps(exchange, names, later) and good
        good = compare.same_world(exchange, names, later) and good
        good = compare.same_results(exchange, names, len(names) * args.players, later) and good
    compare.messages_that_came(exchange, names)
    return good


def settings(args, name, number, each, folder, on_windows):
    """Gives the environment that a copy starts with, but for what a Windows copy needs.
    With --lacks it also makes the last client's folder without the first map.
    NUMBER: its place among all copies; EACH: the copies of a session."""
    numbers = {"MEMBERS": each, "CLIENT": number % each, "LOCAL": args.players, "HOUSES": args.houses, "SCENE": SCENES.index(args.scene),
               "MAP_SECONDS": args.map_seconds, "TIME_LIMIT": args.time_limit if args.scene == "whole" else 0, "REST": args.rest * 1000,
               "SWITCH": args.switch, "BOARD": BOARD.index(args.board) + 1 if args.board else 0, "HITS": args.hits is not None,
               "DRIVE": args.drive, "FINDS": args.finds}
    for game, kind in enumerate(args.kinds, 1):
        later = game if game > 1 else ""
        numbers["VARIANT%s" % later] = KINDS.index(compare.kind_of(kind))
        numbers["PRESET%s" % later] = kind.partition(":")[2] or 0
        if args.ways:
            numbers["WAY%s" % later] = WAYS.get(args.ways[game - 1], args.ways[game - 1])
    if name in args.slow:
        numbers["SLOW"] = args.slow[name]
    if args.lacks:
        numbers["LACKS"] = 1
    if args.voice:
        numbers.update(MUTE=args.mute, VOICE=1, VOICE_LOST=frames_lost(args.loss))
    env = whole_game.copy_environment(folder, "HALO2_PORT_XBE")
    env.update(("PORT_TEST_" + key, str(int(value))) for key, value in numbers.items())
    env.update(HALO2_PORT_DRIVE_D=os.path.abspath(args.drive_d), PORT_ONLINE_TRACE="1")
    if args.lacks and number % each == each - 1:
        env["HALO2_PORT_DRIVE_D"] = without(args.drive_d, args.map.partition("/")[2].split(",")[0], os.path.join(folder, "d"))
    if args.trace:
        env["PORT_ONLINE_TRACE_PACKETS"] = "1"
    if args.voice:
        env["PORT_ONLINE_HEADSET"] = "0"
    if args.vpn and number % each:
        env["PORT_ONLINE_BROADCAST"] = poor.ADDRESS % (FIRST_PLACE + number - number % each)      # its session's host
    if name in args.mouse:
        env.update(HALO2_PORT_WINDOW="1", HALO2_PORT_WINDOW_MOUSE_AIM="1", HALO2_PORT_WINDOW_PLAYER="first")
        if not on_windows:
            env.update(HALO2_PORT_WINDOW_DRIVER="offscreen", HALO2_PORT_WINDOW_RENDERER="surface")
    return env


class Copy:
    """A copy of the game on a PC of its own (or, with --one-pc, beside the others)."""

    def __init__(self, args, work, name, number, each, holder, on_windows):
        self.name, self.number, self.each, self.holder, self.on_windows = name, number, each, holder, on_windows
        self.folder = os.path.join(work, name)
        self.place = FIRST_PLACE + number         # the last number of its PC's address
        self.memory = 0                           # the most it held, in MB
        self.wine_folder = None

    def start(self, args, programs, exchange, seconds, wine):
        """Starts its program in its PC's network, in a folder of its own, and keeps it in self.process.
        A Windows copy gets its Wine prefix first.
        EXCHANGE: its session's folder; SECONDS: the run's, by which a Windows copy
        ends itself; WINE: Wine's command and what the child does before it (the first two
        results of whole_game.wine_command), or None when no copy runs under Wine."""
        os.makedirs(self.folder)
        env, program = settings(args, self.name, self.number, self.each, self.folder, self.on_windows), [programs.get("posix")]
        if self.on_windows:
            self.wine_folder = wine_layer(args.wine_base, os.path.join(os.path.dirname(self.folder), "wine", self.name))
            program, exchange = [wine[0], programs["windows"]], whole_game.windows_path(exchange)
            whole_game.settings_for_windows(env, seconds)
            env["WINEPREFIX"] = self.wine_folder
        words = ["client" if self.number % self.each else "host", exchange, whole_game.MAP_ID, args.map]
        self.process = whole_game.start_copy(private_network.enter(self.holder) + program + words, self.folder, env,
                                             wine[1] if self.on_windows else None)

    def text(self):
        return whole_game.output_of(self.folder)

    def look(self):
        """Notes the most memory it held."""
        try:
            with open("/proc/%d/status" % self.process.pid) as f:
                self.memory = max(self.memory, int(re.search(r"VmHWM:\s+(\d+)", f.read()).group(1)) // 1024)
        except (OSError, AttributeError):
            pass

    def lose_network(self):
        private_network.sh("ip link set card0 down; ip addr flush dev card0", self.holder)

    def get_network(self):
        private_network.sh("ip addr add %s/26 brd 203.0.113.63 dev card0; ip link set card0 up" % (poor.ADDRESS % self.place), self.holder)

    def sleep(self, seconds):
        """Its PC sleeps: its program stands still and its card is down, then both go
        on, the card first."""
        self.process.send_signal(signal.SIGSTOP)
        self.lose_network()
        time.sleep(seconds)
        self.get_network()
        self.process.send_signal(signal.SIGCONT)

    def judge(self, may_restart):
        """Tells how it ended and what it said of the game: whether every check passed
        and its transport never stopped (MAY_RESTART: its PC lost its network, so it may have)."""
        if self.process.poll() is None and self.on_windows:
            code = whole_game.wait_windows(self.process, whole_game.WINDOWS_GRACE_SECONDS)
        else:
            if self.process.poll() is None:
                self.process.terminate()
            code = self.process.wait()
        words = self.text()
        checks, failed, starts, stops = whole_game.ending_of(words)
        if may_restart and starts > 1:
            print("  %s: its transport stopped and started again %d time(s)" % (self.name, stops))
            starts, stops = 1, 0
        steady = starts == 1 and stops == 0
        print("  %s: %s%s; %d MB at most" % (
            self.name, checks.split(") ", 1)[-1] if checks else "no end, exit %s: %s" % (code, words.strip()[-600:]),
            "" if steady else "; the transport started %d time(s) and stopped %d" % (starts, stops), self.memory))
        for line in failed:
            print("    " + line)
        for line in words.splitlines():
            if re.search(TOLD, line):
                print("    " + line.split(") ", 1)[-1])
        return bool(checks) and code == 0 and steady

    def leave(self, keep_drives):
        """Takes away what the run needs no more."""
        if not keep_drives:
            shutil.rmtree(os.path.join(self.folder, "root"), ignore_errors=True)
        if self.wine_folder:
            # its server outlives the program by some seconds; this waits for its own end and stops nothing
            subprocess.run(["wineserver", "-w"], env=dict(os.environ, WINEPREFIX=self.wine_folder), timeout=90)
            subprocess.run(["umount", self.wine_folder], check=False)


# what is shown of a copy's output, besides its failures. Of the tries to join, only those
# that did not end with 2, which is a join that held
TOLD = (r"\) played for |noticed after|\) the kind of game|\) the objective: |\) slept for |after waking: |\) voice in the |"
        r"\) muting with guests|\) voice turn |\) joins: |\) try \d+ .* ended with (?!2 )")


def change_addresses(copies):
    """Takes the network of all these copies' PCs away and gives it back after three seconds, with the next address for each
    PC (NEXT_PLACE). So it is when PCs go from the cable to the wireless network, or when their router gives them other
    addresses."""
    for copy in copies:
        copy.lose_network()
    time.sleep(3)
    for copy in copies:
        copy.place = FIRST_PLACE + (copy.place - FIRST_PLACE + NEXT_PLACE) % PLACES
        copy.get_network()


def happenings(args, copies, exchange):
    """What happens to the copies' PCs, in turn. For each, two functions: whether it is time for it, from the time when all
    were in the map (None: not yet); and what happens."""
    last = copies[-1]

    def told(sign):
        return lambda in_map: os.path.exists(os.path.join(exchange, sign))

    def moves(turn):
        return (lambda in_map: in_map and time.time() - in_map > MOVE_SECONDS * (turn + 0.5),
                lambda: change_addresses([copy for copy in copies if args.moves.count(copy.name) > turn]))

    if args.scene == "sleeps":
        return [(told(last.name + "-tired"), lambda: last.sleep(args.sleep))]
    if args.new_address:
        return [(told("host-one-less"), lambda: change_addresses([last]))]
    return [moves(turn) for turn in range(times_moved(args))]


def follow(args, copies, exchange, limit):
    """Waits until every copy has ended, or until time.monotonic() comes to LIMIT. Gives the
    time.time() when all were in the map, or None. In the lobby scene the host does not count:
    it leaves before. Meanwhile it notes the memory of each copy and does to the copies' PCs
    what is due (happenings)."""
    in_map, to_come = None, happenings(args, copies, exchange)
    while any(copy.process.poll() is None for copy in copies) and time.monotonic() < limit:
        for copy in copies:
            copy.look()
        if in_map is None and all("into the map: there" in copy.text() for copy in copies
                                  if not (args.scene == "lobby" and copy.name == "host")):
            in_map = time.time()
        if to_come and to_come[0][0](in_map):
            to_come.pop(0)[1]()
        time.sleep(0.5)
    return in_map


def heard_somebody(args, copies, each):
    """--voice: tells how many turns of talk were heard; whether there were enough."""
    def turns(said):
        return sum(int(n) for copy in copies for n in re.findall(said + r" (\d+)", copy.text()))

    near = turns("surely in reach in")
    print("  voice: %d turns on all copies with a talker surely in reach%s" % (near, "" if near else ": nobody met anybody for long"))
    if compare.kind_of(args.type) in BY_TEAMS:
        radio = turns("never near was heard in")
        # on a small map nobody may talk from far away; a radio that does not work fails a copy's own check of the turn
        print("  voice: %d turns heard by radio alone, from a talker of the team who was never near%s" % (
            radio, "" if radio else ": nobody talked from out of reach, so this run does not show it"))
    # few players may never meet on a large map
    return near > 0 or each < 8


def own_ports(copies):
    """--one-pc: tells which ports each copy took; whether no two took the same."""
    others = [re.search(r"this copy takes (\d+) to", copy.text()) for copy in copies]
    # a copy that says nothing has the usual ports, from 31000 on
    first = [m.group(1) if m else "31000" for m in others]
    print("  one PC: the copies took the ports from " + ", ".join(first))
    return len(set(first)) == len(copies)


def play(args, programs, work, names, holders, between):
    """Plays the games on the networks that HOLDERS hold and judges them: the
    exit status. BETWEEN: the relay's process (poor_network_test.network)."""
    each = len(names) // args.houses
    # One folder for each session. In each the copies' files have the first names (host, client and so on):
    # a program takes its name from its place in its session, not from its name here.
    exchanges = [os.path.join(work, "exchange%s" % (house or "")) for house in range(args.houses)]
    for folder in exchanges:
        os.makedirs(folder)
    windows_copies = windows_names(args.windows, names)
    wine = whole_game.wine_command()[:2] if windows_copies else None
    played = args.time_limit if args.scene == "whole" else args.map_seconds
    # a ready-made variant may be played in rounds, each with its own time
    seconds = START_SECONDS + END_SECONDS + (len(args.kinds) - 1) * ANOTHER_SECONDS + sum(
        played * (ROUNDS if ":" in kind else 1) for kind in args.kinds)
    copies = [Copy(args, work, name, number, each, holders["host" if args.one_pc else name], name in windows_copies)
              for number, name in enumerate(names)]
    for copy in copies:
        copy.start(args, programs, exchanges[copy.number // each], seconds, wine)
    in_map = follow(args, copies, exchanges[0], time.monotonic() + seconds)
    print("%d copies with %d player(s) each, scene %s%s%s; load %.0f" % (
        len(names), args.players, args.scene, ", " + args.type if args.type != "slayer" else "",
        ", Windows: " + ", ".join(windows_copies) if windows_copies else "", os.getloadavg()[0]))
    good = in_map is not None or args.scene == "joins"
    for copy in copies:
        good = copy.judge(may_restart=(args.scene == "sleeps" or args.new_address) and copy is copies[-1]) and good
    if args.voice and args.scene != "joins":
        good = heard_somebody(args, copies, each) and good
    for copy in copies:
        copy.leave(args.keep_drives)
    # here and not later: a layer's own work folder is closed to everybody but this namespace's root
    shutil.rmtree(os.path.join(work, "wine"), ignore_errors=True)
    relayed = poor.ended(between, work)
    if args.one_pc:
        good = own_ports(copies) and good
    elif in_map:
        # from 2 s after all were in the map to 2 s before the end of the play, or of its first ten minutes
        for name in names:
            print("  %s sent in the map: %s" % (name, poor.SENT % poor.sent(relayed, name, int(in_map) + 2, int(in_map) + min(played, 600) - 2)))
    for house, exchange in enumerate(exchanges):
        if args.houses > 1:
            print("  session %d, %s:" % (house + 1, ", ".join(names[house * each:(house + 1) * each])))
        good = same_games(args, exchange, poor.NAMES[:each]) and good
    print("full house test: %s" % ("pass" if good else "FAIL"), flush=True)
    return 0 if good else 1


def options():
    """The parser of this script's options, and what it read."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", default="online-system-link", help="link.py's output folder (default: online-system-link)")
    ap.add_argument("--jobs", default="8", help="link.py's --jobs (default: 8)")
    ap.add_argument("--reuse", action="store_true", help="use an earlier link.py build of the same tag")
    ap.add_argument("--name", default="full-house", help="the run's folder under the tag's (default: full-house)")
    ap.add_argument("--drive-d", default=os.environ.get("HALO2_PORT_DRIVE_D"), metavar="DIR",
                    help="the folder with the game's maps/ (default: HALO2_PORT_DRIVE_D)")
    ap.add_argument("--map", default=None, metavar="NAME,NAME", help="the map's name, or one for each game, or \"every\": "
                    "a game on each multiplayer map there (default: the first of them)")
    ap.add_argument("--scene", choices=SCENES, default="whole", help="who leaves, and when, or is booted (default: nobody)")
    ap.add_argument("--type", default="slayer", metavar="KIND", help="the kind of game: %s; KIND:N is the N-th of the "
                    "game's own ready-made variants of it, from 1 (default: slayer)" % ", ".join(KINDS))
    ap.add_argument("--then", default="", metavar="KIND,KIND", help="games of these kinds after the first, by the same people (default: none)")
    ap.add_argument("--copies", type=int, default=4, choices=range(2, 17), metavar="N", help="the host and its clients, 2 to 16 (default: 4)")
    ap.add_argument("--houses", type=int, default=1, metavar="N", help="so many sessions on the one network at once, each with "
                    "as many of the copies and a game of its own (default: 1)")
    ap.add_argument("--players", type=int, default=4, choices=(1, 2, 3, 4), help="the players of each copy, 16 in all at most (default: 4)")
    ap.add_argument("--new-address", action="store_true", help="--scene client-leaves: its PC has another address when it comes back")
    ap.add_argument("--moves", default="", metavar="COPY,COPY", help="in the first game the PCs of these copies get other addresses, all "
                    "at the same moment, and once more %d seconds later for each time that a copy is named again" % MOVE_SECONDS)
    ap.add_argument("--sleep", type=float, default=60, metavar="S", help="--scene sleeps: how long the PC sleeps (default: 60)")
    ap.add_argument("--time-limit", type=int, default=180, metavar="S", help="the game's own end, for --scene whole (default: 180)")
    ap.add_argument("--map-seconds", type=int, default=30, metavar="S", help="the play before somebody leaves, or how long --scene joins goes on (default: 30)")
    ap.add_argument("--rest", type=float, default=12, metavar="S",
                    help="--scene joins: from one try to the next; where a leaver's last word is lost, the host keeps "
                    "its channel for some seconds, and a join meanwhile fails (default: 12)")
    ap.add_argument("--delay", type=float, default=0, metavar="MS", help="one way (default: 0)")
    ap.add_argument("--spread", type=float, default=None, metavar="MS", help="more or less by so much (default: a quarter of the delay)")
    ap.add_argument("--loss", type=float, default=0, metavar="PERCENT", help="(default: 0)")
    ap.add_argument("--swap", type=float, default=0, metavar="PERCENT", help="(default: 0)")
    ap.add_argument("--seed", type=int, default=None, help="the relay's dice (default: other ones each time)")
    ap.add_argument("--far", default="", metavar="COPY,COPY", help="only what goes to or comes from these copies is late or lost, "
                    "the others are near each other (default: everybody's)")
    ap.add_argument("--slow", default="", metavar="COPY:MS,COPY:MS", help="each frame of these copies takes so many milliseconds longer, as on "
                    "a PC that is slow at drawing: 70 leaves about ten a second")
    ap.add_argument("--hits", nargs="?", const="start", metavar="WAY,WAY", help="players of two copies meet again and again, and one fires at the "
                    "other: how long until a hit counts; slayer, and nobody else shoots. A game for each way it names: start (the weapon the "
                    "kind of game gives, the default), blow, grenade, beside and scope (shots that hit only by the game's help with the "
                    "aim), needles and charged (shots beside that fly after the other), pair and second (a weapon in each hand, "
                    "and both fire, or only the second hand's), stick (grenades that stick to who is hit), or the "
                    "number of a weapon in the game's own setting, 3 to 18")
    ap.add_argument("--mouse", default="", metavar="COPY,COPY", help="with --hits: the first player of these copies aims with the mouse itself, "
                    "in a window that nobody sees")
    ap.add_argument("--finds", action="store_true", help="players are put where second weapons and power-ups lie, and take them; slayer")
    ap.add_argument("--drive", action="store_true", help="players take vehicles and drive at each other at full speed, on a map that has some")
    ap.add_argument("--trace", action="store_true", help="a line for each datagram in each copy's output.txt")
    ap.add_argument("--voice", action="store_true", help="the first player of every copy has a headset, and they all talk")
    ap.add_argument("--mute", action="store_true", help="with --voice and two players a copy or more: the first client's player mutes the "
                    "host's, then its guest does, and the headsets and speakers have to go by it")
    ap.add_argument("--windows", default="", metavar="COPY,COPY|N", help="these copies are Windows programs, under Wine (default: none)")
    ap.add_argument("--lacks", action="store_true", help="the last client's folder lacks the first map of --map: the lobby has "
                    "to say so, and everybody plays on the next one")
    ap.add_argument("--board", nargs="?", const="all", choices=BOARD, help="players take vehicles from each other, and turn over those that "
                    "lie on their roofs (\"roofs\": only that), on a map that has some; nobody shoots")
    ap.add_argument("--switch", action="store_true", help="a player uses the map's switch, on a map that has one: in each game one of "
                    "the next copy's, the first client's in the first")
    ap.add_argument("--one-pc", action="store_true",
                    help="every copy runs on the same PC, four at most, with no setting but its own folder (default: a PC each)")
    ap.add_argument("--vpn", action="store_true",
                    help="every copy's PC is at a home of its own, and a VPN joins them one by one (default: one network)")
    ap.add_argument("--keep-drives", action="store_true", help="keep each copy's drives")
    ap.add_argument("--built", default=None, help=argparse.SUPPRESS)      # inside the network: the program
    return ap, ap.parse_args()


def times_moved(args):
    """--moves: how often the copy that is named most often gets another address."""
    return max(map(args.moves.count, args.moves), default=0)


def check_options(ap, args):
    """Refuses options that do not go together, and works out what follows from
    them: the kind of each game (args.kinds), how each is fought (args.ways), and the map's name as the copies take it.
    It also changes options in place: args.slow becomes {copy: its milliseconds, as text}, args.mouse and
    args.moves become lists of copies, and args.spread is a quarter of the delay where none is given."""
    names = poor.NAMES[:args.copies]
    if args.copies % args.houses or args.copies // args.houses < 2 or args.copies // args.houses * args.players > 16:
        ap.error("a session takes 2 copies at least and 16 players at most, and --houses as many copies each")
    if args.houses > 1 and (args.scene != "whole" or args.one_pc):
        ap.error("--houses goes with whole games, and a PC for each copy")
    windows_copies = windows_names(args.windows, names)
    if windows_copies is None:
        ap.error("--windows takes host, client, client2 and so on, or how many of the last clients")
    if args.scene == "sleeps" and names[-1] in windows_copies:
        ap.error("--scene sleeps stops the last client's program, and no Windows copy is ever stopped")
    if set(args.far.split(",") if args.far else ()) - set(names):
        ap.error("--far takes host, client, client2 and so on")
    slow = [one.partition(":")[::2] for one in args.slow.split(",") if one]
    if any(name not in names or not ms.isdigit() or int(ms) > 1000 for name, ms in slow):
        ap.error("--slow takes host, client, client2 and so on, each with a colon and 1000 milliseconds at most")
    args.slow = dict(slow)
    if args.mute and (not args.voice or args.players < 2):
        ap.error("--mute goes with --voice and two players a copy")
    args.ways = args.hits.split(",") if args.hits else []
    if args.hits and (args.type != "slayer" or args.then or args.board or args.drive):
        ap.error("--hits goes with games of slayer, and no vehicles")
    args.mouse = args.mouse.split(",") if args.mouse else []
    if args.mouse and (not args.hits or set(args.mouse) - set(names)):
        ap.error("--mouse goes with --hits, and takes host, client, client2 and so on")
    if any(way not in WAYS and not (way.isdigit() and 3 <= int(way) <= 18) for way in args.ways):
        ap.error("--hits takes %s, and numbers from 3 to 18" % ", ".join(WAYS))
    if args.finds and (args.type != "slayer" or args.then or args.hits or args.board or args.drive):
        ap.error("--finds goes with games of slayer alone")
    if args.drive and args.board:
        ap.error("--drive and --board move the same vehicles: one of them")
    if compare.kind_of(args.type) != "slayer" and args.scene not in ("whole", "client-leaves", "host-leaves"):
        ap.error("--type goes with a game that is played, and nobody asleep")
    if args.scene == "boot" and (args.copies not in (4, 6, 8) or args.players > 1 or args.houses > 1 or args.map_seconds < 90):
        ap.error("--scene boot takes 4, 6 or 8 copies with a player each, in two teams, and --map-seconds of 90 or more")
    if args.vpn and (args.one_pc or args.scene == "sleeps"):
        ap.error("--vpn goes with a PC for each copy, and nobody asleep")
    if args.one_pc and (args.copies > 4 or args.scene == "sleeps"):
        ap.error("--one-pc takes four copies at most, and the PC stays awake")
    if args.new_address and (args.scene != "client-leaves" or args.vpn or args.one_pc):
        ap.error("--new-address goes with --scene client-leaves, and a PC on one network for each copy")
    args.moves = args.moves.split(",") if args.moves else []
    if args.moves and (args.scene not in ("whole", "host-leaves") or args.vpn or args.one_pc or args.houses > 1 or set(args.moves) - set(names)):
        ap.error("--moves takes host, client, client2 and so on, in one session with a PC on one network for each, which is whole or loses its host")
    if args.moves and (args.time_limit if args.scene == "whole" else args.map_seconds) < MOVE_SECONDS * (times_moved(args) + 1):
        ap.error("--moves takes a game of %d seconds or more" % (MOVE_SECONDS * (times_moved(args) + 1)))
    if args.spread is None:
        args.spread = args.delay / 4
    if not args.drive_d or not os.path.isdir(os.path.join(args.drive_d, "maps")):
        sys.exit("--drive-d (or HALO2_PORT_DRIVE_D) must name a folder with the game's maps/")
    there = whole_game.multiplayer_maps(os.path.join(args.drive_d, "maps"))
    if args.map == "every":
        args.map = ",".join(there)
    maps, kinds = args.map.split(",") if args.map else [], [args.type] + (args.then.split(",") if args.then else [])
    if args.lacks and (len(maps) < 2 or args.scene != "whole"):
        ap.error("--lacks takes a --map of two maps or more, and a whole game")
    games = max(len(maps) - args.lacks, len(kinds), len(args.ways))
    args.kinds = [kinds[i % len(kinds)] for i in range(games)]
    args.ways = [args.ways[i % len(args.ways)] for i in range(games if args.ways else 0)]
    if any(not re.fullmatch("(%s)(:[1-9][0-9]?)?" % "|".join(KINDS), kind) for kind in kinds) or games > GAMES or games > 1 and args.scene != "whole":
        ap.error("--type takes one of %s, or one of them and :N; --then and --map up to %d games, after a whole one" % (", ".join(KINDS), GAMES))
    if len(maps) > 1 or args.scene == "boot" or any(compare.kind_of(kind) in BY_TEAMS or ":" in kind for kind in kinds):
        args.map = "tables/" + args.map if args.map else "tables"      # the program finds the map in the game's level tables, which say how many teams it takes
    args.map = args.map or there[0]


def build(args, work):
    """The programs that the copies need, by the system; None when one is not built."""
    programs, windows_copies = {}, windows_names(args.windows, poor.NAMES[:args.copies])
    if windows_copies:
        wine, _, why_not = whole_game.wine_command()
        if not wine:
            sys.exit("full house test: Wine cannot be used: %s" % why_not)
        home.copy_wine_folder(args.wine_base)
        take_display_away(args.wine_base)
        programs["windows"] = whole_game.build_quietly(args, os.path.join(work, "program-windows"), "full house test",
                                                       "full_house_test.cpp", windows=True)
    if len(windows_copies) < args.copies:
        programs["posix"] = whole_game.build_quietly(args, os.path.join(work, "program"), "full house test", "full_house_test.cpp")
    return None if None in programs.values() else programs


def main():
    ap, args = options()
    check_options(ap, args)
    work = os.path.join(whole_game.ROOT, "build", "port", args.tag, args.name)
    args.wine_base = os.path.join(whole_game.ROOT, "build", "port", args.tag, "full-house-wine")
    if args.built:
        work, names, programs = os.path.join(work, "run"), poor.NAMES[:args.copies], json.loads(args.built)
        return poor.network(args, names, work, lambda holders, between: play(args, programs, work, names, holders, between), args.vpn)
    programs = build(args, work)
    if programs is None:
        return 1
    shutil.rmtree(os.path.join(work, "run"), ignore_errors=True)
    os.makedirs(os.path.join(work, "run"))
    return private_network.start_again(__file__, ["--built", json.dumps(programs)], mounts=True)


if __name__ == "__main__":
    sys.exit(main())
