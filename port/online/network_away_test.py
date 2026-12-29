#!/usr/bin/env python3
"""port/online/network_away_test.py: a system link game of two copies whose
network is taken away for a moment again and again, on both sides in turn;
nobody may be thrown out.

    python3 port/online/network_away_test.py --drive-d DIR --reuse              # about a minute and a half
    python3 port/online/network_away_test.py --drive-d DIR --reuse --map-seconds 3600 --every 180   # an hour
    python3 port/online/network_away_test.py --drive-d DIR --reuse --away 8 --every 16 --map-seconds 85 --expect still-in
    python3 port/online/network_away_test.py --drive-d DIR --reuse --away 40 --every 10 --map-seconds 65 --expect thrown-out
    python3 port/online/network_away_test.py --drive-d DIR --reuse --how sleep --away 4 --every 12 --expect still-in
    python3 port/online/network_away_test.py --drive-d DIR --reuse --how address --second-card --away 20 --every 5 --map-seconds 60

The program is the system link game test's (system_link_game_test.cpp,
built from port/link.py's whole-game link as system_link_game_test.py
builds it): a host and a client find each other, join, and walk their
players in the map; the host then ends the game, and both go back to the
lobby. Here each copy runs in a network of its own (unshare), on a card of
its own with an address set aside for documents, and a switch joins the
two, so they play as two PCs do: the default port base, the port's own
choice of card, real broadcasts. Nothing leaves the machine.

While the players are in the map, every --every seconds one copy, the host
first, loses its network for --away seconds: the cable (the switch's end
of it goes down: the card stays up without a carrier and keeps its
address), and the next time round the address (the card goes down and its
address with it, as a wireless network's does while it changes its
station). --how names the ways it goes, in turn; there is one more, sleep:
the program stands still as well, as when the PC sleeps for so long. With
--second-card each PC has another card on the same switch, which stays up:
the game then has to go on by that one, for as long as the first is away.

It passes when every check of both copies passes (the players where the
other copy has them, both members there after the game) and neither copy's
transport stopped before its end. While the network is away for many
seconds the two copies cannot have the players in the same places:
--expect still-in leaves the checks that compare the players' walks out,
and asks for the rest. --expect thrown-out is the other way round: a
copy's transport must have stopped. Needs Linux with user namespaces, the ip
and nsenter commands, and the game's maps. HALO2_PORT_XBE names the
player's executable, as for the other whole-game runs. Output:
build/port/TAG/network-away/ (--name for another folder there): each
copy's output.txt, and away.txt, the times the network went."""
import argparse
import os
import shutil
import signal
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.append(os.path.join(ROOT, "port"))
import private_network  # noqa: E402
import test_settings  # noqa: E402  (port/test_settings.py)
import whole_game  # noqa: E402
ADDRESSES = {"host": "203.0.113.11", "client": "203.0.113.12"}
SECOND = {"host": "203.0.113.21", "client": "203.0.113.22"}    # --second-card
CARD = "%s/26 brd 203.0.113.63"
START_SECONDS = 150                     # from the start to the map, at most
END_SECONDS = 150                       # from the last frame in the map to the end
# parts of the texts of the checks that compare the players' walks on the two copies (system_link_game_test_map.h)
WALKS = ("player walk with that client's stick", "player walks on the client's ground", "has the players where the host has them",
         "has the walk the")


def play(args, program, work):
    """Makes the network and runs the two copies on it. Returns 0 when the
    network went at least once, both copies passed as --expect asks and
    neither's transport stopped, 1 when the network went and a copy's transport
    stopped or started again, 2 for anything else."""
    private_network.sh("ip link set lo up; ip link add switch0 type bridge; ip link set switch0 up")
    holders = {}
    try:
        for name in ADDRESSES:
            holders[name] = private_network.start()
            private_network.sh("ip link add %s-end type veth peer name %s-card; ip link set %s-end master switch0 up; "
               "ip link set %s-card netns %d" % (name, name, name, name, holders[name].pid))
            private_network.sh("ip link set %s-card name card0; ip addr add %s dev card0; ip link set card0 up"
               % (name, CARD % ADDRESSES[name]), holders[name])
            if args.second_card:
                private_network.sh("ip link add %s-end2 type veth peer name card1 netns %d; ip link set %s-end2 master switch0 up"
                   % (name, holders[name].pid, name))
                private_network.sh("ip addr add %s dev card1; ip link set card1 up" % (CARD % SECOND[name]), holders[name])
        return play_on(args, program, work, holders)
    finally:
        private_network.end(holders.values())


def play_on(args, program, work, holders):
    """Starts both copies, waits until they have the map loaded, takes their
    networks away in turn, then waits for their ends and judges what they
    wrote. HOLDERS: each copy's network, by its name. Returns what play returns."""
    exchange = os.path.join(work, "exchange")
    os.makedirs(exchange)
    copies = []
    for name in ("host", "client"):
        folder = os.path.join(work, name)
        os.makedirs(folder)
        env = whole_game.copy_environment(folder, "HALO2_PORT_XBE")
        env.update(HALO2_PORT_DRIVE_D=os.path.abspath(args.drive_d), PORT_ONLINE_TRACE="1",
                   PORT_TEST_MAP_SECONDS=str(args.map_seconds), PORT_TEST_MEMBERS="2", PORT_TEST_SECOND_GAME="0",
                   PORT_TEST_TIME_LIMIT="0",    # none: the variant's own would end an hour's game after 8 minutes
                   PORT_TEST_CLIENT="0" if name == "host" else "1")
        words = ["host", exchange, "0", args.map] if name == "host" else ["client", exchange]
        copies.append((name, folder, whole_game.start_copy(private_network.enter(holders[name]) + [program] + words, folder, env)))

    def running():
        return all(p.poll() is None for _, _, p in copies)

    began = time.monotonic()
    while running() and time.monotonic() - began < START_SECONDS and \
            not all(os.path.exists(os.path.join(exchange, name + "-loaded")) for name in ADDRESSES):
        time.sleep(0.2)
    in_map = time.monotonic()
    away = []
    # each turn: whose network, and which way it goes
    turns = [(name, how) for how in args.how.split(",") for name in ADDRESSES]
    process = {name: copy for name, _, copy in copies}
    while running() and all(os.path.exists(os.path.join(exchange, name + "-loaded")) for name in ADDRESSES):
        due = args.every * (len(away) + 1)
        # no loss that would end less than 5 s before the end of the play
        if due + args.away + 5 > args.map_seconds:
            break
        if time.monotonic() - in_map < due:
            time.sleep(0.2)
            continue
        name, how = turns[len(away) % len(turns)]
        gone = time.monotonic()
        if how == "sleep":
            process[name].send_signal(signal.SIGSTOP)      # the program itself (private_network.enter)
        if how == "cable":
            private_network.sh("ip link set %s-end down" % name)
        else:
            private_network.sh("ip link set card0 down; ip addr flush dev card0", holders[name])
        time.sleep(args.away)
        if how == "cable":
            private_network.sh("ip link set %s-end up" % name)
        else:
            private_network.sh("ip addr add %s dev card0; ip link set card0 up" % (CARD % ADDRESSES[name]), holders[name])
        if how == "sleep":
            process[name].send_signal(signal.SIGCONT)
        away.append("%.1f s in the map: the %s's %s, away for %.2f s" % (gone - in_map, name, how, time.monotonic() - gone))
        with open(os.path.join(work, "away.txt"), "a") as f:
            f.write(away[-1] + "\n")
    limit = in_map + args.map_seconds + END_SECONDS
    good, thrown_out = bool(away), False
    for name, folder, copy in copies:
        code = whole_game.end_of(copy, limit - time.monotonic())
        text = whole_game.output_of(folder)
        # the transport's starts and stops (PORT_ONLINE_TRACE's lines)
        starts, stops = (text.count("port online: call %s " % call) for call in ("XOnlineStartup", "XOnlineCleanup"))
        checks = [l for l in text.splitlines() if l.endswith("checks pass")]
        print("%s: exit %s; %s; the transport started %d time(s) and stopped %d" % (
            name, code, checks[-1] if checks else "no end: " + text.strip()[-600:], starts, stops))
        failed = [l for l in text.splitlines() if l.startswith("FAIL")]
        for line in failed:
            print("  " + line)
        whole = code == 0
        if args.expect == "still-in" and code == 1 and checks:
            whole = all(any(w in l for w in WALKS) for l in failed)
        good = good and whole and starts == 1 and stops == 0
        thrown_out = thrown_out or starts > 1 or stops > 0
        if not args.keep_drives:
            shutil.rmtree(os.path.join(folder, "root"), ignore_errors=True)
    print("the network went %d times, for %g s each: %s" % (len(away), args.away, "; ".join(away[:4]) + (" ..." if len(away) > 4 else "")))
    return 0 if good else 1 if away and thrown_out else 2


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", default="online-system-link", help="link.py's output folder (default: online-system-link)")
    ap.add_argument("--jobs", default="8", help="link.py's --jobs (default: 8)")
    ap.add_argument("--reuse", action="store_true", help="use an earlier link.py build of the same tag")
    ap.add_argument("--name", default="network-away", help="the run's folder under the tag's (default: network-away)")
    ap.add_argument("--drive-d", default=os.environ.get("HALO2_PORT_DRIVE_D"), metavar="DIR",
                    help="the folder with the game's maps/ (default: HALO2_PORT_DRIVE_D)")
    ap.add_argument("--map", default=None, help="the map's name (default: the first multiplayer map there)")
    ap.add_argument("--map-seconds", type=int, default=45, metavar="S", help="how long the game is played (default: 45)")
    ap.add_argument("--every", type=float, default=8.0, metavar="S", help="the seconds from one loss to the next (default: 8)")
    ap.add_argument("--away", type=float, default=1.0, metavar="S", help="how long the network stays away (default: 1)")
    ap.add_argument("--how", default="cable,address", metavar="WAY,WAY", help="cable, address, sleep (default: cable,address)")
    ap.add_argument("--second-card", action="store_true", help="each PC has another card on the switch, which stays up")
    ap.add_argument("--expect", choices=("nobody-out", "still-in", "thrown-out"), default="nobody-out",
                    help="still-in: the players' walks may differ; thrown-out: a copy's transport has to stop")
    ap.add_argument("--keep-drives", action="store_true", help="keep each copy's drives")
    ap.add_argument("--built", default=None, help=argparse.SUPPRESS)      # inside the network: the program
    args = ap.parse_args()
    if not set(args.how.split(",")) <= {"cable", "address", "sleep"}:
        ap.error("--how takes cable, address and sleep")
    test_settings.own(os.path.join(ROOT, "build", "port", "online-root"), keep=("HALO2_PORT_XBE",))
    if not args.drive_d or not os.path.isdir(os.path.join(args.drive_d, "maps")):
        sys.exit("--drive-d (or HALO2_PORT_DRIVE_D) must name a folder with the game's maps/")
    args.map = args.map or whole_game.first_multiplayer_map(os.path.join(args.drive_d, "maps"))
    work = os.path.join(ROOT, "build", "port", args.tag, args.name)
    if args.built:
        return play(args, args.built, work)
    program = whole_game.build_quietly(args, work, "network away test", "system_link_game_test.cpp")
    if program is None:
        return 1
    status = private_network.start_again(__file__, ["--built", program, "--drive-d", args.drive_d])
    if args.expect == "thrown-out":
        status = 0 if status == 1 else 1
    print("network away test (%s): %s" % (args.expect, "pass" if status == 0 else "FAIL"))
    return status


if __name__ == "__main__":
    sys.exit(main())
