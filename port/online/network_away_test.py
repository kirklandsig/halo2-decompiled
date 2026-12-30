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
# Parts of the texts of the checks on the players' walks that can fail for no other reason than the network: those that
# compare the walks on two copies, and the client's own walk, which the host can set back (system_link_game_test_map.h).
# online_tools_test.py checks that each of them is still a part of such a text.
WALKS = ("sees each client's player walk", "client's player walks more than 1 across on the ground here",
         "has the players where the host has them", "has the walk the")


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


class Copies:
    """The two copies of the game, each on the network of its own that HOLDERS has by its name."""

    def __init__(self, args, program, work, holders):
        self.args, self.work, self.holders = args, work, holders
        self.exchange = os.path.join(work, "exchange")
        os.makedirs(self.exchange)
        self.folders, self.processes = {}, {}
        for number, name in enumerate(ADDRESSES):
            self.folders[name], self.processes[name] = whole_game.start_in_network(
                args, program, work, number, len(ADDRESSES), holders[name])

    def running(self):
        return all(process.poll() is None for process in self.processes.values())

    def loaded(self):
        """Whether both copies have the map loaded."""
        return all(os.path.exists(os.path.join(self.exchange, name + "-loaded")) for name in ADDRESSES)

    def wait_until_loaded(self):
        """Waits until both copies have the map loaded, START_SECONDS at the most, or until one has ended."""
        until = time.monotonic() + START_SECONDS
        while self.running() and not self.loaded() and time.monotonic() < until:
            time.sleep(0.2)

    def lose_network(self, name, how):
        """Takes a copy's network away for --away seconds, the way HOW says, and gives it back."""
        if how == "sleep":
            self.processes[name].send_signal(signal.SIGSTOP)      # the program itself (private_network.enter)
        if how == "cable":
            private_network.sh("ip link set %s-end down" % name)
        else:
            private_network.sh("ip link set card0 down; ip addr flush dev card0", self.holders[name])
        time.sleep(self.args.away)
        if how == "cable":
            private_network.sh("ip link set %s-end up" % name)
        else:
            private_network.sh("ip addr add %s dev card0; ip link set card0 up" % (CARD % ADDRESSES[name]), self.holders[name])
        if how == "sleep":
            self.processes[name].send_signal(signal.SIGCONT)

    def take_networks_away(self, in_map):
        """Takes the copies' networks away in turn, each time --every seconds after the last. IN_MAP: when both had the map.
        Ends 5 s and the length of a loss before the play does, or with a copy. Returns the losses, a line of text each,
        and writes them to away.txt."""
        losses = []
        # each turn: whose network, and which way it goes
        turns = [(name, how) for how in self.args.how.split(",") for name in ADDRESSES]
        while self.running() and self.loaded():
            due = self.args.every * (len(losses) + 1)
            # no loss that would end less than 5 s before the end of the play
            if due + self.args.away + 5 > self.args.map_seconds:
                break
            if time.monotonic() - in_map < due:
                time.sleep(0.2)
                continue
            name, how = turns[len(losses) % len(turns)]
            gone = time.monotonic()
            self.lose_network(name, how)
            losses.append("%.1f s in the map: the %s's %s, away for %.2f s" % (gone - in_map, name, how, time.monotonic() - gone))
            with open(os.path.join(self.work, "away.txt"), "a") as f:
                f.write(losses[-1] + "\n")
        return losses

    def judge(self, limit):
        """Waits for the copies' ends until LIMIT (time.monotonic) and tells how each ended. Returns whether both came to
        their end as --expect asks with their transport never stopped, and whether a transport was started again or
        stopped."""
        good, thrown_out = True, False
        for name, process in self.processes.items():
            code = whole_game.end_of(process, limit - time.monotonic())
            text = whole_game.output_of(self.folders[name])
            checks, failed, starts, stops = whole_game.ending_of(text)
            print("%s: exit %s; %s; the transport started %d time(s) and stopped %d" % (
                name, code, checks or "no end: " + text.strip()[-600:], starts, stops))
            for line in failed:
                print("  " + line)
            whole = code == 0
            if self.args.expect == "still-in" and code == 1 and checks:
                whole = all(any(words in line for words in WALKS) for line in failed)
            good = good and whole and starts == 1 and stops == 0
            thrown_out = thrown_out or starts > 1 or stops > 0
            if not self.args.keep_drives:
                shutil.rmtree(os.path.join(self.folders[name], "root"), ignore_errors=True)
        return good, thrown_out


def play_on(args, program, work, holders):
    """Plays the game on the networks that HOLDERS has by the copies' names, takes them away in turn and judges the copies.
    Returns what play returns."""
    copies = Copies(args, program, work, holders)
    copies.wait_until_loaded()
    in_map = time.monotonic()
    losses = copies.take_networks_away(in_map)
    good, thrown_out = copies.judge(in_map + args.map_seconds + END_SECONDS)
    print("the network went %d times, for %g s each: %s" % (
        len(losses), args.away, "; ".join(losses[:4]) + (" ..." if len(losses) > 4 else "")))
    if not losses:
        return 2
    return 0 if good else 1 if thrown_out else 2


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
