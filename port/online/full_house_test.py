#!/usr/bin/env python3
r"""port/online/full_house_test.py: a full system link game: up to 16
players on 2 to 16 copies of the game, and somebody who leaves.

    python3 port/online/full_house_test.py --drive-d DIR --reuse                       # four copies, 16 players, 3 minutes
    python3 port/online/full_house_test.py --drive-d DIR --reuse --time-limit 480      # the game's own 8 minutes
    python3 port/online/full_house_test.py --drive-d DIR --reuse --scene client-leaves # in the game, and comes back
    python3 port/online/full_house_test.py --drive-d DIR --reuse --scene host-leaves   # in the game
    python3 port/online/full_house_test.py --drive-d DIR --reuse --scene lobby         # the host leaves in the lobby
    python3 port/online/full_house_test.py --drive-d DIR --reuse --scene sleeps        # a client's PC sleeps for a minute in the game
    python3 port/online/full_house_test.py --drive-d DIR --reuse --copies 16 --players 1
    python3 port/online/full_house_test.py --drive-d DIR --reuse --copies 2 --players 1
    python3 port/online/full_house_test.py --drive-d DIR --reuse --copies 3 --players 1 --scene joins \
        --map-seconds 180 --delay 150 --loss 10      # no game: each client joins the lobby and leaves it, again and again

The program is full_house_test.cpp (its head says what each copy does);
the copies run as poor_network_test.py's do, each in a network of its own
with that file's relay between them, which delays and loses nothing unless
asked to (--delay, --loss, --swap). It passes when every check of every
copy passes, no copy's transport stopped, and every copy that saw the game
to its end shows the same results: each player's identifier, name, score,
place, numbers, medals, and whom it killed how often. (In the scene in which a PC sleeps its
transport may stop and start.) It also says what each copy sent a second
in the map, how fast each copy's game ran, how far the copies had the
players from where the host had them, and the most memory each copy held.

A copy draws nothing, so four of them take less than one processor. Needs
Linux with user namespaces, the ip and nsenter commands, and the game's
maps. HALO2_PORT_XBE names the player's executable, as for the other
whole-game runs. Output: build/port/TAG/full-house/ (--name)."""
import argparse
import itertools
import os
import re
import shutil
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import network_away_test as away                  # noqa: E402
import poor_network_test as poor                  # noqa: E402

SCENES = ("whole", "client-leaves", "host-leaves", "lobby", "joins", "sleeps")
START_SECONDS = 300                               # from the start to the map, at most
END_SECONDS = 420                                 # from the end of the first play in the map to the end


def same_results(exchange, names, players):
    """Whether these copies hold the same results of the game; says who
    has what."""
    held = {}
    for name in names:
        try:
            with open(os.path.join(exchange, name + "-results")) as f:
                held[name] = f.read().splitlines()
        except OSError:
            print("  %s has no results" % name)
    if not held:
        return False
    first = next(iter(held))
    scores = [re.search(r" score (\S*) place (-?\d+) numbers (-?\d+) (-?\d+) (-?\d+) ", line) for line in held[first]]
    print("  the results, a player's score and its row's numbers: " + ", ".join("%s (%s %s %s)" % m.group(1, 3, 4, 5) for m in scores if m))
    good = len(held) == len(names)
    for name, lines in held.items():
        other = [(a, b) for a, b in itertools.zip_longest(held[first], lines, fillvalue="(nothing)") if a != b]
        good = good and not other
        for a, b in other[:4]:
            print("  %s has: %s\n  %s has: %s" % (first, a[:300], name, b[:300]))
    rows = sum(l.startswith("player ") for l in held[first])
    print("  the results of %d copies: %s, %d players" % (len(held), "the same" if good else "NOT the same", rows))
    return good and rows >= players


def play(args, program, work, names, holders, between):
    exchange = os.path.join(work, "exchange")
    os.makedirs(exchange)
    copies, most = [], {}
    map_id = "0"
    for number, name in enumerate(names):
        folder = os.path.join(work, name)
        os.makedirs(folder)
        env = {k: v for k, v in os.environ.items()
               if not k.startswith(("PORT_ONLINE", "PORT_TEST", "HALO2_PORT_")) and k not in ("DISPLAY", "WAYLAND_DISPLAY")}
        if os.environ.get("HALO2_PORT_XBE"):
            env["HALO2_PORT_XBE"] = os.environ["HALO2_PORT_XBE"]
        env.update(LC_ALL="C", HALO2_PORT_ROOT=os.path.join(folder, "root"), HALO2_PORT_GAMEPADS="0",
                   HALO2_PORT_DRIVE_D=os.path.abspath(args.drive_d), PORT_ONLINE_TRACE="1",
                   PORT_TEST_MEMBERS=str(len(names)), PORT_TEST_CLIENT=str(number), PORT_TEST_LOCAL=str(args.players),
                   PORT_TEST_SCENE=str(SCENES.index(args.scene)), PORT_TEST_MAP_SECONDS=str(args.map_seconds),
                   PORT_TEST_TIME_LIMIT=str(args.time_limit if args.scene == "whole" else 0))
        env["PORT_TEST_REST"] = str(int(args.rest * 1000))
        if args.trace:
            env["PORT_ONLINE_TRACE_PACKETS"] = "1"
        with open(os.path.join(folder, "output.txt"), "w") as output:
            copies.append((name, folder, subprocess.Popen(
                ["nsenter", "--net=/proc/%d/ns/net" % holders[name].pid, "--", program,
                 "host" if number == 0 else "client", exchange, map_id, args.map],
                cwd=folder, env=env, stdout=output, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)))

    def look():
        """The most memory each copy held."""
        for name, _, copy in copies:
            try:
                with open("/proc/%d/status" % copy.pid) as f:
                    most[name] = max(most.get(name, 0), int(re.search(r"VmHWM:\s+(\d+)", f.read()).group(1)) // 1024)
            except (OSError, AttributeError):
                pass

    def text(folder):
        return away.text_of(folder)

    def sleep():
        """The last client's PC sleeps: its program stands still and its
        card is down, then both go on, the card first."""
        name, _, copy = copies[-1]
        inside = holders[name]
        # nsenter became the program itself: it is this process
        copy.send_signal(signal.SIGSTOP)
        away.sh("ip link set card0 down; ip addr flush dev card0", inside)
        time.sleep(args.sleep)
        away.sh("ip addr add %s/26 brd 203.0.113.63 dev card0; ip link set card0 up" % (poor.ADDRESS % (10 + len(names))), inside)
        copy.send_signal(signal.SIGCONT)

    played = args.time_limit if args.scene == "whole" else args.map_seconds
    limit = time.monotonic() + START_SECONDS + played + END_SECONDS
    in_map, slept = None, args.scene != "sleeps"
    while any(copy.poll() is None for _, _, copy in copies) and time.monotonic() < limit:
        look()
        if in_map is None and all("into the map: there" in text(folder) for name, folder, _ in copies
                                  if not (args.scene == "lobby" and name == "host")):
            in_map = time.time()
        if not slept and os.path.exists(os.path.join(exchange, names[-1] + "-tired")):
            slept = True
            sleep()
        time.sleep(0.5)
    print("%d copies with %d player(s) each, scene %s; load %.0f" % (len(names), args.players, args.scene, os.getloadavg()[0]))
    good = in_map is not None or args.scene == "joins"
    for name, folder, copy in copies:
        if copy.poll() is None:
            copy.terminate()
        code = copy.wait()
        words = text(folder)
        starts, stops = (words.count("port online: call %s " % call) for call in ("XOnlineStartup", "XOnlineCleanup"))
        checks = [l for l in words.splitlines() if l.endswith("checks pass")]
        failed = [l for l in words.splitlines() if l.startswith("FAIL")]
        if args.scene == "sleeps" and name == names[-1] and starts > 1:
            print("  %s: its transport stopped and started again %d time(s)" % (name, stops))
            starts, stops = 1, 0
        good = good and bool(checks) and code == 0 and starts == 1 and stops == 0
        print("  %s: %s%s; %d MB at most" % (
            name, checks[-1].split(") ", 1)[-1] if checks else "no end, exit %s: %s" % (code, words.strip()[-600:]),
            "" if starts == 1 and stops == 0 else "; the transport started %d time(s) and stopped %d" % (starts, stops),
            most.get(name, 0)))
        for line in failed + [l for l in words.splitlines() if re.search(r"\) played for |noticed after|\) slept for |after waking: |\) joins: |\) try \d+ .* ended with (?!2 )", l)]:
            print("    " + line.split(") ", 1)[-1] if line not in failed else "    " + line)
        if not args.keep_drives:
            shutil.rmtree(os.path.join(folder, "root"), ignore_errors=True)
    relayed = poor.ended(between, work)
    if in_map:
        for name in names:
            print("  %s sent in the map: %s" % (name, poor.SENT % poor.sent(relayed, name, int(in_map) + 2, int(in_map) + min(played, 600) - 2)))
    first = os.path.join(exchange, "host-samples")
    for name in names[1:]:
        mine = os.path.join(exchange, name + "-samples")
        if not (args.scene == "whole" and os.path.exists(first) and os.path.exists(mine)):
            continue
        theirs, here = poor.samples_of(first, 16), poor.samples_of(mine, 16)
        apart = sorted(d for player in set(theirs) & set(here) for d in poor.apart(here[player], theirs[player]))
        if apart:
            print("  %s has the %d players from where the host has them: %.2f in the middle, %.2f at 95 of 100, %.2f at most" % (
                name, len(set(theirs) & set(here)), apart[len(apart) // 2], apart[int(len(apart) * 0.95)], apart[-1]))
    if args.scene != "joins":
        good = same_results(exchange, [n for n in names if not (n == "host" and args.scene in ("host-leaves", "lobby"))],
                            (len(names) - (args.scene in ("host-leaves", "lobby"))) * args.players) and good
    print("full house test: %s" % ("pass" if good else "FAIL"), flush=True)
    return 0 if good else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", default="online-system-link", help="link.py's output folder (default: online-system-link)")
    ap.add_argument("--jobs", default="8", help="link.py's --jobs (default: 8)")
    ap.add_argument("--reuse", action="store_true", help="use an earlier link.py build of the same tag")
    ap.add_argument("--name", default="full-house", help="the run's folder under the tag's (default: full-house)")
    ap.add_argument("--drive-d", default=os.environ.get("HALO2_PORT_DRIVE_D"), metavar="DIR",
                    help="the folder with the game's maps/ (default: HALO2_PORT_DRIVE_D)")
    ap.add_argument("--map", default=None, help="the map's name (default: the first multiplayer map there)")
    ap.add_argument("--scene", choices=SCENES, default="whole", help="who leaves, and when (default: nobody)")
    ap.add_argument("--copies", type=int, default=4, choices=range(2, 17), metavar="N", help="the host and its clients, 2 to 16 (default: 4)")
    ap.add_argument("--players", type=int, default=4, choices=(1, 2, 3, 4), help="the players of each copy, 16 in all at most (default: 4)")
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
    ap.add_argument("--trace", action="store_true", help="a line for each datagram in each copy's output.txt")
    ap.add_argument("--keep-drives", action="store_true", help="keep each copy's drives")
    ap.add_argument("--built", default=None, help=argparse.SUPPRESS)      # inside the network: the program
    args = ap.parse_args()
    if args.copies * args.players > 16:
        ap.error("a session takes 16 players at most")
    if args.spread is None:
        args.spread = args.delay / 4
    if not args.drive_d or not os.path.isdir(os.path.join(args.drive_d, "maps")):
        sys.exit("--drive-d (or HALO2_PORT_DRIVE_D) must name a folder with the game's maps/")
    args.map = args.map or away.load("online_system_link_game_test", "system_link_game_test.py").first_multiplayer_map(
        os.path.join(args.drive_d, "maps"))
    work = os.path.join(away.ROOT, "build", "port", args.tag, args.name)
    if args.built:
        work, names = os.path.join(work, "run"), poor.NAMES[:args.copies]
        return poor.network(args, names, work, lambda holders, between: play(args, args.built, work, names, holders, between))
    program = away.build(args, work, "full house test", "full_house_test.cpp")
    if program is None:
        return 1
    os.makedirs(os.path.join(work, "run"))
    return subprocess.run(["unshare", "-Urn", sys.executable, os.path.abspath(__file__), "--built", program] + sys.argv[1:]).returncode


if __name__ == "__main__":
    sys.exit(main())
