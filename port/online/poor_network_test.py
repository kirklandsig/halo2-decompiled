#!/usr/bin/env python3
"""port/online/poor_network_test.py: a system link game of two to four copies
over a network that delays, loses and swaps datagrams.

    python3 port/online/poor_network_test.py --drive-d DIR --reuse --delay 60 --loss 3         # one network
    python3 port/online/poor_network_test.py --drive-d DIR --reuse --delay 60 --loss 3 --copies 4
    python3 port/online/poor_network_test.py --drive-d DIR --reuse --grid                      # nine networks, one after another

The program is the system link game test's (system_link_game_test.cpp): a
host and its clients find each other, join, and walk their players in the
map; the host then ends the game. Each copy runs in a network of its own
(unshare), on a card of its own with an address set aside for documents, as
network_away_test.py's do. In place of a switch, a relay of this file's own
joins the cards: it reads each card's frames and hands them on, a broadcast
to every other card, after

- --delay milliseconds, more or less by up to --spread (a quarter of the
  delay without it), in the order they came. That is one way: an answer
  takes twice as long;
- losing --loss in a hundred, each card's copy of a broadcast on its own;
- holding --swap in a hundred (1 without it) back for 50 ms more, so that
  the next ones overtake them.

With --far all that is only on the ways to and from the copies it names; the
others are near each other, and nothing is lost between them.

The loss and the swap are for the copies' datagrams only: what the system
sends to find an address is delayed and nothing else. Nothing leaves the
machine. PORT_ONLINE_LAG makes a worse link too, inside the copy that
reads; here the copies and the system's sockets know nothing of it.

It says, for each client, how long the join took and how far its game had
each player from where the host had it at the same moment (the machine's
clock), and for each copy the bytes a second it sent in the map: the
game's own and all of it, with the port's header and the network's. It
passes when every join holds and nobody is thrown out: every member is
there after the game, and no copy's transport stopped. The checks of the
program that compare the players' walks are told and not judged: a delay
moves them apart by itself. relay.txt has what the relay did, and how late
it was itself.

Needs Linux with user namespaces, the ip and nsenter commands, and the
game's maps. HALO2_PORT_XBE names the player's executable, as for the other
whole-game runs. Output: build/port/TAG/poor-network/ (--name).

Start at main. It builds the program and starts this file again in a private
network. There, network makes the cards and starts the relay as a process of
its own (relay, class Relay), and play runs the copies and judges them.
full_house_test.py uses the relay and the measurements too, for up to 16
copies."""
import argparse
import array
import bisect
import heapq
import json
import os
import random
import select
import shutil
import signal
import socket
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import private_network                             # noqa: E402
import whole_game                                  # noqa: E402
from network_away_test import WALKS                # noqa: E402

NAMES = tuple(whole_game.copy_name(number) for number in range(16))
ADDRESS = "203.0.113.%d"
FIRST_PLACE = 11                                  # the last number of the first PC's address; the others follow it
HOME = "198.51.100.%d"                            # in_homes: the same last numbers in a home's own network, which is the same in each
VPN_MOST = 1280                                   # and the longest datagram their VPN carries
START_SECONDS = 150                               # from the start to the map, at most
END_SECONDS = 150                                 # from the last frame in the map to the end
SWAP_SECONDS = 0.05
GRID = [(delay, loss) for delay in (20, 60, 150) for loss in (1, 3, 10)]
IP_AND_UDP = 28                                   # the network's own bytes in front of a datagram
HEADER = 60                                       # the port's (PORT_NET_FRAME_SIZE, online_host.h)
SAMPLE_HEAD = 5                                   # the words in front of a copy's samples


# ---- the relay ----

ETH_P_ALL = 3
SO_TIMESTAMPNS = 35                               # when the system had the frame, not when we read it
PACKET_OUTGOING = 4                               # our own
IPV4, ARP = b"\x08\x00", b"\x08\x06"
UDP = 17
# the places in a frame: whom it is for (the lowest bit of its first byte: everybody), who sent it, and what it carries
FOR_WHOM, FROM_WHOM, CARRIES = slice(0, 6), slice(6, 12), slice(12, 14)
# in a frame with an IP packet: its header, whose first byte has in the low half its length in words of four bytes, the two
# bytes that have a piece's place in the whole (PIECE_PLACE, 0 in the first), and what the packet carries
IP_HEADER, PIECE, PIECE_PLACE, IP_CARRIES = 14, slice(20, 22), 0x1fff, 23
UDP_SIZE, UDP_SUM, UDP_HEADER = 4, 6, 8           # in the UDP header, of 8 bytes: its size and its check sum, two bytes each


class Relay:
    """The network between the copies: each has a card whose other end is here,
    and a frame that comes from one goes to the others, later or never as the
    options say."""

    def __init__(self, args, names):
        self.args, self.names = args, names
        self.cards = {self.open_card(name): name for name in names}
        self.ends = {name: s for s, name in self.cards.items()}
        self.far = args.far.split(",") if args.far else names
        self.dice = random.Random(args.seed)
        self.owners = {}                          # {a card's hardware address: whose it is}
        # a way is a pair of names: the copy that a frame comes from and the one it goes to
        self.waiting = []                         # (when it is due, its number, its way, the frame, whether it is a datagram)
        self.last = {}                            # for each way: when its last frame is due, which no later one overtakes
        self.number = 0
        self.newest = {}                          # for each way: the number of the newest frame handed on
        self.late = []
        self.done = {"came": 0, "handed on": 0, "lost": 0, "held back": 0, "overtaken": 0}
        self.seconds = {name: {} for name in names}     # for each card and second: how many datagrams, and their bytes

    @staticmethod
    def open_card(name):
        s = socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(ETH_P_ALL))
        s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4000000)
        s.setsockopt(socket.SOL_SOCKET, SO_TIMESTAMPNS, 1)
        s.bind((name + "-end", ETH_P_ALL))
        s.setblocking(False)
        return s

    def run(self, ending):
        """Reads the cards' frames and hands each one on when it is due, until
        ENDING, the list that relay's signal handler adds to, has something in it."""
        while not ending:
            now = time.time()
            while self.waiting and self.waiting[0][0] <= now:
                self.hand_on(now)
            rest = max(0.0, min(0.2, self.waiting[0][0] - now)) if self.waiting else 0.2
            for s in select.select(list(self.cards), [], [], rest)[0]:
                self.read(s)

    def hand_on(self, now):
        due, number, way, frame, datagram = heapq.heappop(self.waiting)
        try:
            self.ends[way[1]].send(frame)
        except OSError:
            pass
        if datagram:
            self.late.append(now - due)
            self.done["handed on"] += 1
            self.done["overtaken"] += number < self.newest.get(way, -1)
            self.newest[way] = max(number, self.newest.get(way, -1))

    def read(self, s):
        """All the frames that have come from a card."""
        while True:
            try:
                frame, extra, _, where = s.recvmsg(2048, 64)
            except (BlockingIOError, InterruptedError):
                return
            if where[2] == PACKET_OUTGOING:
                continue
            came = time.time()
            for level, kind, data in extra:
                if level == socket.SOL_SOCKET and kind == SO_TIMESTAMPNS:
                    whole, part = struct.unpack("ll", data[:struct.calcsize("ll")])
                    came = whole + part / 1e9
            if frame[CARRIES] in (IPV4, ARP):     # and not the system's own talk of other kinds
                self.take(self.cards[s], came, frame)

    def take(self, source, came, frame):
        """Counts a frame that came from the card of SOURCE and sends it on its way to whom it is for."""
        self.owners[frame[FROM_WHOM]] = source
        everybody = frame[FOR_WHOM][0] & 1
        datagram = frame[CARRIES] == IPV4 and frame[IP_CARRIES] == UDP
        # (of one that is sent in pieces the first has the header, and the others are data from there on)
        if datagram and not struct.unpack("!H", frame[PIECE])[0] & PIECE_PLACE:
            udp = IP_HEADER + (frame[IP_HEADER] & 15) * 4
            size, = struct.unpack_from("!H", frame, udp + UDP_SIZE)
            # no check sum: the system leaves it to the card, and there is none
            frame = frame[:udp + UDP_SUM] + b"\0\0" + frame[udp + UDP_SUM + 2:]
            row = self.seconds[source].setdefault(int(came), [0, 0])
            row[0] += 1
            row[1] += size - UDP_HEADER
        for name in self.names if everybody else [self.owners.get(frame[FOR_WHOM])]:
            if name is not None and name != source:
                self.send((source, name), came, frame, datagram)

    def send(self, way, came, frame, datagram):
        """Apply the delay for this route, drop the frame or delay it long enough for later frames to pass it."""
        args, dice = self.args, self.dice
        poor = way[0] in self.far or way[1] in self.far
        self.number += 1
        self.done["came"] += datagram
        if datagram and poor and dice.random() < args.loss / 100.0:
            self.done["lost"] += 1
            return
        due = came + (max(0.0, args.delay + dice.uniform(-args.spread, args.spread)) / 1000.0 if poor else 0.0)
        due = max(due, self.last.get(way, 0))
        if datagram and poor and dice.random() < args.swap / 100.0:
            self.done["held back"] += 1
            due += SWAP_SECONDS
        else:
            self.last[way] = due
        heapq.heappush(self.waiting, (due, self.number, way, frame, datagram))

    def report(self):
        """What it did."""
        late = sorted(self.late)
        self.done["late, ms: the middle, 99 of 100, the most"] = \
            [round(1000 * late[int(len(late) * p)], 2) for p in (0.5, 0.99)] + [round(1000 * late[-1], 2)] if late else []
        return {"did": self.done, "seconds": self.seconds}


def relay(args, names, out):
    """Hands the frames on until it is told to end (SIGTERM), then writes
    what it did to out."""
    network, ending = Relay(args, names), []
    signal.signal(signal.SIGTERM, lambda *_: ending.append(1))
    print("ready", flush=True)
    network.run(ending)
    with open(out, "w") as f:
        json.dump(network.report(), f)


# ---- what the copies had ----

def samples_of(path, slots=4):
    """A copy's samples (system_link_game_test_walk.h's s_host_samples, or
    full_house_test.cpp's with 16 slots): for each player, the times and
    the places."""
    with open(path, "rb") as f:
        words = array.array("i", f.read())
    count = words[0]
    reals = array.array("f", words.tobytes())
    players = {}
    for k in range(count):
        # a sample: the game time, the clock, a bit for each player that has a unit, a word not read here,
        # and then three reals for the place of each slot's player
        at = SAMPLE_HEAD + k * (4 + 3 * slots)
        clock, units = words[at + 1] & 0xffffffff, words[at + 2]
        for i in range(slots):
            if units >> i & 1:
                places = players.setdefault(i, ([], []))
                places[0].append(clock)
                places[1].append(tuple(reals[at + 4 + i * 3:at + 7 + i * 3]))
    return players


def place_at(places, clock):
    """Where a player was at a time, between its two samples round it; None
    when they are more than a fifth of a second apart."""
    times, where = places
    k = bisect.bisect_left(times, clock)
    if k == 0 or k == len(times) or times[k] - times[k - 1] > 200:
        return None
    part = (clock - times[k - 1]) / max(1, times[k] - times[k - 1])
    return [a + (b - a) * part for a, b in zip(where[k - 1], where[k])]


def apart(mine, theirs, shift=0):
    """How far apart two copies have a player: at each of one's samples, the
    distance from where the other had it shift ms before."""
    out = []
    for clock, place in zip(*mine):
        other = place_at(theirs, clock - shift)
        if other:
            out.append(sum((a - b) ** 2 for a, b in zip(place, other)) ** 0.5)
    return sorted(out)


def behind(mine, theirs):
    """By how many ms one copy's picture of a player follows the other's (less
    than 0: is ahead of it), and how far apart the two are then, at 95 of 100
    samples. It is the shift with the smallest mean distance, of every 50 ms
    from 600 ahead to 600 behind and then of every 10 ms round the best."""
    def left(shift):
        d = apart(mine, theirs, shift)
        return sum(d) / len(d) if d else 1e9
    best = min(range(-600, 601, 50), key=left)
    best = min(range(best - 40, best + 41, 10), key=left)
    d = apart(mine, theirs, best)
    return best, d[int(len(d) * 0.95)] if d else 0.0


# ---- a run ----

def in_homes(number, count):
    """The commands for a PC at a home of its own, whose card to the relay is a
    VPN's that joins the PCs one by one: an address alone in its network, a way to
    each other PC's, and no broadcast. The homes' own networks look alike."""
    return "; ".join(["ip link add home0 type dummy; ip addr add %s/24 brd + dev home0; ip link set home0 up; "
                      "ip route add default dev home0; ip addr add %s/32 dev card0; ip link set card0 mtu %d up" % (
                          HOME % (FIRST_PLACE + number), ADDRESS % (FIRST_PLACE + number), VPN_MOST)] +
                     ["ip route add %s/32 dev card0" % (ADDRESS % (FIRST_PLACE + other)) for other in range(count) if other != number])


def network(args, names, work, run, vpn=False):
    """Makes a network for each of the names, starts the relay between them
    (args.delay, spread, loss, swap, seed and far), calls run(holders, between)
    and returns what it returns, the exit status. HOLDERS: {name: the process
    that holds its network} (private_network.start); BETWEEN: the relay's
    process, which writes its account to work/relay.json at its end. With vpn
    each name is at a home of its own (in_homes). The networks end with run,
    and so does the relay if it still goes."""
    private_network.sh("ip link set lo up")
    holders, between = {}, None
    try:
        for number, name in enumerate(names):
            holders[name] = private_network.start()
            private_network.sh("ip link add %s-end type veth peer name %s-card; ip link set %s-end up promisc on; ip link set %s-card netns %d"
                    % (name, name, name, name, holders[name].pid))
            private_network.sh("ip link set %s-card name card0; " % name + (
                in_homes(number, len(names)) if vpn else
                "ip addr add %s/26 brd 203.0.113.63 dev card0; ip link set card0 up" % (ADDRESS % (FIRST_PLACE + number))), holders[name])
        between = subprocess.Popen(
            [sys.executable, os.path.abspath(__file__), "--relay", os.path.join(work, "relay.json"), "--copies", str(len(names)),
             "--delay", str(args.delay), "--spread", str(args.spread), "--loss", str(args.loss), "--swap", str(args.swap)] +
            (["--seed", str(args.seed)] if args.seed is not None else []) + (["--far", args.far] if args.far else []), stdout=subprocess.PIPE)
        if between.stdout.readline().strip() != b"ready":
            sys.exit("poor network test: the relay did not start")
        return run(holders, between)
    finally:
        if between and between.poll() is None:
            between.terminate()
            between.wait()
        private_network.end(holders.values())


def ended(between, work):
    """Ends the relay, writes what it did to relay.txt, prints that and
    returns its whole account (relay.json)."""
    between.terminate()
    between.wait()
    with open(os.path.join(work, "relay.json")) as f:
        relayed = json.load(f)
    with open(os.path.join(work, "relay.txt"), "w") as f:
        f.write("".join("%s: %s\n" % pair for pair in relayed["did"].items()))
    print("  the relay: " + ", ".join("%s %s" % pair for pair in relayed["did"].items()))
    return relayed


def sent(relayed, name, start, end):
    """What a copy sent a second between two times: the datagrams, the
    game's own bytes, all of them, and the most in one second."""
    rows = [row for second, row in relayed["seconds"][name].items() if start <= int(second) < end]
    n = max(1.0, end - start)
    datagrams, payload = sum(r[0] for r in rows) / n, sum(r[1] for r in rows) / n
    return datagrams, payload - datagrams * HEADER, payload + datagrams * IP_AND_UDP, max([r[1] + r[0] * IP_AND_UDP for r in rows] or [0])


SENT = "%.1f datagrams a second, %.0f bytes a second of the game's, %.0f in all; the most in a second %d"


def play(args, program, work, names, holders, between):
    """Runs a copy for each name in its holder's network, judges how each ended,
    and tells what it sent and how far its players were from where the host had
    them. Returns 0 when all got to the map and every copy passes, or 1.
    BETWEEN: the relay's process, which this ends."""
    exchange = os.path.join(work, "exchange")
    os.makedirs(exchange)
    copies = []
    for number, name in enumerate(names):
        folder, copy = whole_game.start_in_network(args, program, work, number, len(names), holders[name],
                                                   "PORT_ONLINE_TRACE_PACKETS", PORT_TEST_KEEP_SAMPLES="1")
        copies.append((name, folder, copy))

    def running():
        return all(p.poll() is None for _, _, p in copies)

    def loaded():
        return all(os.path.exists(os.path.join(exchange, name + "-loaded")) for name in names)

    began = time.monotonic()
    while running() and not loaded() and time.monotonic() - began < START_SECONDS:
        time.sleep(0.2)
    in_map = time.time() if loaded() else None
    limit = time.monotonic() + args.map_seconds + END_SECONDS
    good = in_map is not None
    print("%d copies, %g ms (+-%g) each way, %g in 100 lost, %g in 100 held back; load %.0f" % (
        len(names), args.delay, args.spread, args.loss, args.swap, os.getloadavg()[0]))
    texts = {}
    for name, folder, copy in copies:
        code = whole_game.end_of(copy, limit - time.monotonic())
        text = texts[name] = whole_game.output_of(folder)
        checks, failed, starts, stops = whole_game.ending_of(text)
        judged = [l for l in failed if not any(w in l for w in WALKS)]
        whole = bool(checks) and code in (0, 1) and not judged and starts == 1 and stops == 0
        good = good and whole
        print("  %s: %s%s%s" % (name, checks.split(") ", 1)[-1] if checks else "no end, exit %s: %s" % (code, text.strip()[-400:]),
                                "" if starts == 1 and stops == 0 else "; the transport started %d time(s) and stopped %d" % (starts, stops),
                                "; the walks differ in %d" % (len(failed) - len(judged)) if len(failed) > len(judged) else ""))
        for line in judged:
            print("    " + line)
        if not args.keep_drives:
            shutil.rmtree(os.path.join(folder, "root"), ignore_errors=True)
    relayed = ended(between, work)
    for name in names[1:]:
        joined = [l for l in texts[name].splitlines() if "the join ended with" in l]
        print("  %s: %s" % (name, joined[-1].split(") ", 1)[-1] if joined else "no join"))
    if in_map:
        for name in names:
            print("  %s sent in the map: %s" % (name, SENT % sent(relayed, name, int(in_map) + 2, int(in_map) + args.map_seconds - 2)))
    host_samples = os.path.join(exchange, "host-samples")
    for number, name in enumerate(names[1:], 1):
        own = [l for l in texts[name].splitlines() if "this copy's own player is" in l]
        own = int(own[-1].split("player is ")[1].split()[0]) if own else -1
        mine = os.path.join(exchange, name + "-samples")
        if not (os.path.exists(host_samples) and os.path.exists(mine)):
            continue
        theirs, mine = samples_of(host_samples), samples_of(mine)
        for player in sorted(set(theirs) & set(mine)):
            d = apart(mine[player], theirs[player])
            if not d:
                continue
            shift, rest = behind(mine[player], theirs[player])
            print("  %s has player %d%s from where the host has it: %.2f in the middle, %.2f at 95 of 100, %.2f at most; "
                  "%d ms %s, then %.2f at 95 of 100" % (
                      name, player, " (its own)" if player == own else "", d[len(d) // 2], d[int(len(d) * 0.95)], d[-1],
                      abs(shift), "behind" if shift >= 0 else "ahead", rest))
    print("poor network test: %s" % ("pass" if good else "FAIL"), flush=True)
    return 0 if good else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", default="online-system-link", help="link.py's output folder (default: online-system-link)")
    ap.add_argument("--jobs", default="8", help="link.py's --jobs (default: 8)")
    ap.add_argument("--reuse", action="store_true", help="use an earlier link.py build of the same tag")
    ap.add_argument("--name", default="poor-network", help="the run's folder under the tag's (default: poor-network)")
    ap.add_argument("--drive-d", default=os.environ.get("HALO2_PORT_DRIVE_D"), metavar="DIR",
                    help="the folder with the game's maps/ (default: HALO2_PORT_DRIVE_D)")
    ap.add_argument("--map", default=None, help="the map's name (default: the first multiplayer map there)")
    ap.add_argument("--map-seconds", type=int, default=30, metavar="S", help="how long the game is played (default: 30)")
    ap.add_argument("--copies", type=int, default=2, choices=range(2, 17), metavar="N",
                    help="the host and its clients: 2 to 4 (default: 2); more for full_house_test.py's relay")
    ap.add_argument("--delay", type=float, default=60, metavar="MS", help="one way (default: 60)")
    ap.add_argument("--spread", type=float, default=None, metavar="MS", help="more or less by so much (default: a quarter of the delay)")
    ap.add_argument("--loss", type=float, default=3, metavar="PERCENT", help="(default: 3)")
    ap.add_argument("--swap", type=float, default=1, metavar="PERCENT", help="(default: 1)")
    ap.add_argument("--far", default="", metavar="COPY,COPY", help="only what goes to or comes from these copies is late or lost "
                    "(default: everybody's)")
    ap.add_argument("--seed", type=int, default=None, help="the relay's dice (default: other ones each time)")
    ap.add_argument("--grid", action="store_true", help="20, 60 and 150 ms, each with 1, 3 and 10 in 100 lost")
    ap.add_argument("--keep-drives", action="store_true", help="keep each copy's drives")
    ap.add_argument("--built", default=None, help=argparse.SUPPRESS)      # inside the network: the program
    ap.add_argument("--relay", default=None, help=argparse.SUPPRESS)      # the relay itself: its output
    args = ap.parse_args()
    if args.spread is None:
        args.spread = args.delay / 4
    if set(args.far.split(",") if args.far else ()) - set(NAMES[:args.copies]):
        ap.error("--far takes host, client, client2 and so on")
    if args.relay:
        return relay(args, NAMES[:args.copies], args.relay)
    if not args.drive_d or not os.path.isdir(os.path.join(args.drive_d, "maps")):
        sys.exit("--drive-d (or HALO2_PORT_DRIVE_D) must name a folder with the game's maps/")
    args.map = args.map or whole_game.first_multiplayer_map(os.path.join(args.drive_d, "maps"))
    work = os.path.join(whole_game.ROOT, "build", "port", args.tag, args.name)
    if args.built:
        work, names = os.path.join(work, "run"), NAMES[:args.copies]
        return network(args, names, work, lambda holders, between: play(args, args.built, work, names, holders, between))
    program = whole_game.build_quietly(args, work, "poor network test", "system_link_game_test.cpp")
    if program is None:
        return 1
    status = 0
    for delay, loss in GRID if args.grid else [(args.delay, args.loss)]:
        shutil.rmtree(os.path.join(work, "run"), ignore_errors=True)
        os.makedirs(os.path.join(work, "run"))
        status |= private_network.start_again(__file__, ["--built", program, "--delay", str(delay), "--loss", str(loss)])
    return 1 if status else 0


if __name__ == "__main__":
    sys.exit(main())
