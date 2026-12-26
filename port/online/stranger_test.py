#!/usr/bin/env python3
"""port/online/stranger_test.py: a stranger on the network, against two real
copies of the game, a host and a client: in the lobby, or in a whole match.

    python3 port/online/stranger_test.py --reuse                      # the lobby: every part, 35 seconds
    python3 port/online/stranger_test.py --reuse --only noise --rate 10000
    python3 port/online/stranger_test.py --reuse --only damage --seed 7
    python3 port/online/stranger_test.py --reuse --drive-d DIR        # a match: every part, about six minutes

The parts run one after another in a private network (unshare), so nothing
leaves the machine. The stranger is one more base that the copies' broadcasts
reach.
- searches: check the host's replies to single and repeated searches,
  the limit on reply bytes per second, and recovery after the test.
- noise: the pair finds each other and joins while the stranger sends
  datagrams that are not the port's, --rate a second, half to each copy;
  every check of both must pass.
- damage: test the pair with damaged datagrams from outside the session.
- member: repeat the test with datagrams attributed to session members.
- turn: damaged datagrams with the number of a member's next one, which the
  game then reads in its place.
  In these three the join may fail or the session may end. Each copy must
  finish and print its check count.

In the lobby the copies are system_link_test.py's program, which has no map;
there is no turn then. A match (--drive-d) is a game of
system_link_game_test.py's: they join, walk, shoot and throw in a map, and go
back to the lobby. It has no searches, and all but the noise begins once both
have the map.

Needs Linux with user namespaces, and the whole game's link (port/link.py,
as system_link_test.py; --reuse takes an earlier one). A match also needs
HALO2_PORT_XBE, the player's executable. Output: build/port/TAG/stranger/ or
stranger-match/ (--name). Exit status 0 when every part passes."""
import argparse
import functools
import os
import random
import shutil
import socket
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.append(os.path.join(ROOT, "port"))
import private_network  # noqa: E402
import test_settings  # noqa: E402  (port/test_settings.py)
import whole_game  # noqa: E402
from system_link_game_test import symbolize  # noqa: E402
LOBBY_PARTS = ("searches", "noise", "damage", "member")
MATCH_PARTS = ("noise", "damage", "member", "turn")
HEADER = 60                             # PORT_NET_FRAME_SIZE (online_host.h)
PLAIN, SECURE = 1, 2                    # its kinds
QUERY, ANSWER = 2, 3                    # the game's message types: a search and a host's answer
GAME_PORTS = (1000, 1001, 1002, 1005, 1006)
HOST, CLIENT, OWN = 21000, 22000, 23000 # the bases: the two copies' and the stranger's
MOST_PAYLOAD = 0x518                    # the longest datagram the game reads (network_link_send_packet 0x932f0)
ANSWER_BYTES_MOST = 50000               # a second, for a host that is searched without end
PAIR_SECONDS = 60
START_SECONDS, END_SECONDS = 150, 150   # a match: until both have the map, and after the last frame in it
CONNECTION_PORT = 1000                  # the game's port for what goes between members
NEXT_ONES = 0.3                         # turn: how many of a member's datagrams the stranger follows with one of its own


def bits_of(data):
    return [(b >> i) & 1 for b in data for i in range(8)]


def bytes_of(bits):
    bits = bits + [0] * (-len(bits) % 8)
    return bytes(sum(bits[i + k] << k for k in range(8)) for i in range(0, len(bits), 8))


def message_type(datagram):
    """The type of a datagram's first message: 8 bits, after a bit that says one follows."""
    if len(datagram) <= HEADER + 1:
        return -1
    return ((datagram[HEADER] >> 1) | (datagram[HEADER + 1] << 7)) & 0xff


def once_more(datagram):
    """The same datagram as one the receiver has not had: a new number in its header (online_sockets.cpp drops a repeat)."""
    return datagram[:8] + random.randbytes(4) + datagram[12:]


def start(program, work, role, words, base, others, **settings):
    folder = os.path.join(work, role)
    os.makedirs(folder)
    env = whole_game.copy_environment(folder, "HALO2_PORT_XBE")
    env.update(settings, PORT_ONLINE_ADDRESS="127.0.0.1", PORT_ONLINE_PORT_BASE=str(base),
               PORT_ONLINE_LINK_BASES=",".join(str(b) for b in others))
    return whole_game.start_copy([program, role] + words, folder, env)


def output_of(work, role):
    return whole_game.output_of(os.path.join(work, role))


def end(copy, seconds):
    """Wait for the copy to finish and return its exit status. On timeout,
    terminate it and return 'none in time'."""
    try:
        return copy.wait(timeout=max(0.1, seconds))
    except subprocess.TimeoutExpired:
        copy.terminate()
        copy.wait()
        return "none in time"


def searches(program, work, args):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4000000)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    s.bind(("0.0.0.0", OWN + 1001))
    s.settimeout(0.05)

    def heard(seconds):
        until, got = time.time() + seconds, []
        while time.time() < until:
            try:
                got.append(s.recvfrom(4096)[0])
            except socket.timeout:
                pass
        return got

    exchange = os.path.join(work, "exchange")
    os.makedirs(exchange)
    host = start(program, work, "host", [exchange], HOST, [CLIENT, OWN])
    until = time.time() + PAIR_SECONDS
    while not os.path.exists(os.path.join(exchange, "summary.bin")):
        if host.poll() is not None or time.time() > until:
            end(host, 0)
            print("  FAIL: the host does not host: " + output_of(work, "host")[-500:])
            return False
        time.sleep(0.05)
    # a client whose searches reach the stranger, not the host
    client = start(program, work, "client", [exchange], CLIENT, [OWN])
    search = None
    while search is None and client.poll() is None:
        search = next((d for d in heard(0.3) if message_type(d) == QUERY), None)
    client.terminate()                   # by itself it would tell the host that it is done
    client.wait()
    if search is None:
        end(host, 0)
        print("  FAIL: the client does not search")
        return False
    bits = bits_of(search[HEADER:])
    one_search = 1 + 8 + 16 + 16 + 64    # that a message follows, its type and size, the version, the search's number

    def answers(payload, seconds=1.0):
        heard(0.05)
        s.sendto(once_more(search[:HEADER]) + payload, ("127.0.0.1", HOST + 1001))
        return sum(len(d) for d in heard(seconds) if message_type(d) == ANSWER)

    good = True

    def check(ok, what):
        nonlocal good
        good = good and ok
        print("  %s: %s" % ("ok  " if ok else "FAIL", what))

    one, three = answers(search[HEADER:]), answers(bytes_of(bits[:one_search] * 3 + [0]))
    print("  one search of %d bytes: %d bytes of answer; three in one datagram: %d bytes" % (len(search), one, three))
    check(one > 0 and three >= 2 * one, "the host answers each search in a datagram")
    most = (MOST_PAYLOAD * 8 - 1) // one_search
    payload = bytes_of(bits[:one_search] * most + [0])
    time.sleep(2)
    heard(0.1)
    sent = total = 0
    began = time.time()
    while time.time() - began < 3:
        s.sendto(once_more(search[:HEADER]) + payload, ("127.0.0.1", HOST + 1001))
        sent += 1
        total += sum(len(d) for d in heard(0.02) if message_type(d) == ANSWER)
    print("  %d searches in each datagram, %d datagrams in 3 s (%.0f KB a second): %.0f KB of answers a second"
          % (most, sent, sent * (HEADER + len(payload)) / 3000.0, total / 3000.0))
    check(total / 3 < ANSWER_BYTES_MOST, "a stranger cannot fill the network with the host's answers")
    time.sleep(2)
    check(answers(search[HEADER:]) == one, "afterwards a search is answered as before")
    with open(os.path.join(exchange, "done"), "w") as f:
        f.write("done")
    end(host, 20)
    return good


def damaged(datagram, inside):
    """Return a copy of the datagram with randomly chosen damage, possibly
    none. The inside flag selects the member case. Either case can change
    the header."""
    d = bytearray(once_more(datagram) if random.random() < 0.8 else datagram)
    if not inside:                       # its own address, or a made-up one
        d[16:20] = d[26:30] = bytes((127, 0, 0, 9)) if random.random() < 0.7 else random.randbytes(4)
    how = random.randrange(8)
    if how == 0:
        d = d[:random.randrange(len(d))]
    elif how == 1:
        d += random.randbytes(random.randrange(1, 900))
    elif how in (2, 3, 4) and len(d) > HEADER:
        for _ in range(random.choice((1, 1, 2, 8, 40))):
            at = random.randrange(HEADER, len(d) if how < 4 else min(len(d), HEADER + 12))
            d[at] = random.choice((0, 0xff, random.randrange(256), d[at] ^ (1 << random.randrange(8))))
    elif how == 5:
        d[random.randrange(HEADER)] = random.randrange(256)
    elif how == 6:
        d[HEADER:] = bytes([random.randrange(256) | 1]) + random.randbytes(random.randrange(1, 1100))
    return bytes(d)                      # Case 7 makes no further changes.


def as_the_next(datagram):
    """A member's datagram with the number that its next one will have, or None if it has no number.
    Behind two bytes for the size there is a bit that says whether it has one, then the number's lowest eight bits, and
    seven that say how many before it still wait for an answer (c_network_acknowledgement_stream::read_packet 0x96360)."""
    head = int.from_bytes(datagram[HEADER + 2:HEADER + 4], "little")
    if len(datagram) < HEADER + 8 or not head & 1:
        return None
    number, back = (head >> 1) + 1 & 0xff, min((head >> 9) + 1, 0x7f)
    return datagram[:HEADER + 2] + (1 | number << 1 | back << 9).to_bytes(2, "little") + datagram[HEADER + 4:]


def damaged_behind_the_number(datagram):
    """The datagram with a few bits changed, or with everything changed from some place on."""
    d = bytearray(once_more(datagram))
    start = random.randrange(HEADER + 4, len(d))
    if random.random() < 0.3:
        d[start:] = random.randbytes(len(d) - start)
    else:
        for _ in range(random.choice((1, 1, 2, 4, 16))):
            d[random.randrange(HEADER + 4, len(d))] ^= 1 << random.randrange(8)
    return bytes(d)


class Stranger:
    """Hears what the two copies send each other on this private network's loopback card, and sends what its PART says."""

    def __init__(self, part, rate):
        self.part, self.rate = part, rate
        self.tap = socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(0x0800))
        self.tap.setblocking(False)
        self.s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.s.bind(("127.0.0.1" if part in ("member", "turn") else "127.0.0.9", 0))
        self.own_port = self.s.getsockname()[1]
        self.places = [port + base for port in GAME_PORTS for base in (HOST, CLIENT)]
        self.kept = {}                  # by place, kind and size: the newest of the pair's datagrams
        self.seen = self.sent = 0
        self.began = None               # when it sent its first

    def listen(self):
        """The pair's datagrams since the last time, as (the port each went to, its bytes)."""
        heard = []
        while True:
            try:
                frame = self.tap.recv(4096)
            except BlockingIOError:
                return heard
            if len(frame) < 14 + 28 + HEADER or frame[23] != 17:
                continue
            source, port = struct.unpack(">HH", frame[34:38])
            datagram = frame[42:]
            if datagram[:4] != b"por2" or source == self.own_port or port not in self.places:
                continue
            self.seen += 1
            kind = (port, datagram[4], len(datagram) // 64)
            self.kept[kind] = (self.kept.get(kind, []) + [datagram])[-20:]
            heard.append((port, datagram))

    def send(self, datagram, port):
        self.s.sendto(datagram, ("127.0.0.1", port))
        self.sent += 1

    def act(self):
        """Listens, and sends what is due."""
        heard = self.listen()
        self.began = self.began or time.time()
        due = int((time.time() - self.began) * self.rate) - self.sent
        if self.part == "noise":
            for _ in range(min(60, due)):
                self.send(b"noise" * 12, (HOST, CLIENT)[self.sent & 1] + CONNECTION_PORT)
        elif self.part == "turn":
            for port, datagram in heard:
                following = as_the_next(datagram) if port in (HOST + CONNECTION_PORT, CLIENT + CONNECTION_PORT) else None
                if following and random.random() < NEXT_ONES:
                    self.send(damaged_behind_the_number(following), port)
        elif self.kept:
            for _ in range(min(20, due)):
                kind = random.choice(list(self.kept))
                port = random.choice(self.places) if random.random() < 0.2 else kind[0]
                self.send(damaged(random.choice(self.kept[kind]), self.part == "member"), port)


def running(copies):
    return any(copy.poll() is None for _, copy in copies)


def pair(program, work, args, part):
    """The copies find each other and join, and have no map."""
    exchange = os.path.join(work, "exchange")
    os.makedirs(exchange)
    copies = [("host", start(program, work, "host", [exchange, "join"], HOST, [CLIENT, OWN])),
              ("client", start(program, work, "client", [exchange, "join"], CLIENT, [HOST, OWN]))]
    stranger, began = Stranger(part, args.rate), time.time()
    while running(copies) and time.time() - began < PAIR_SECONDS:
        stranger.act()
        time.sleep(0.002)
    return judge(program, work, args, copies, stranger, part == "noise")


def match(program, work, args, part):
    """The copies play a game of system_link_game_test.cpp's, from the lobby to the lobby."""
    exchange = os.path.join(work, "exchange")
    os.makedirs(exchange)
    settings = dict(HALO2_PORT_DRIVE_D=os.path.abspath(args.drive_d), PORT_TEST_MEMBERS="2", PORT_TEST_ACTIONS="1",
                    PORT_TEST_MAP_SECONDS=str(args.map_seconds), PORT_TEST_SECOND_GAME="0")
    copies = [("host", start(program, work, "host", [exchange, "0", args.map], HOST, [CLIENT, OWN], **settings)),
              ("client", start(program, work, "client", [exchange], CLIENT, [HOST, OWN], **settings))]
    stranger, in_the_map = Stranger(part, args.rate), False
    until = time.time() + START_SECONDS + args.map_seconds + END_SECONDS
    while running(copies) and time.time() < until:
        in_the_map = in_the_map or all(os.path.exists(os.path.join(exchange, name + "-loaded")) for name, _ in copies)
        if in_the_map or part == "noise":
            stranger.act()
        else:
            stranger.listen()
        time.sleep(0.002)
    if not in_the_map:
        print("  FAIL: the copies did not both get to the map")
    return judge(program, work, args, copies, stranger, part == "noise") and in_the_map


def judge(program, work, args, copies, stranger, every_check):
    """Tells how the copies ended. Good is when the stranger sent something and each copy came to its end, with
    EVERY_CHECK when all of its checks passed too."""
    good = stranger.sent > 0
    for name, copy in copies:
        code = end(copy, 0.1)
        text = output_of(work, name)
        lines = text.splitlines()
        # Exit 1 with a check count means the test finished with failed checks.
        finished = code in (0, 1) and any("checks pass" in l for l in lines)
        good = good and finished and (code == 0 or not every_check)
        print("  %s: exit %s; %s" % (name, code, next(l for l in reversed(lines) if "checks pass" in l) if finished else
                                     "stopped: " + text[-400:]))
        if every_check:
            for l in lines:
                if l.startswith("FAIL"):
                    print("    " + l)
        print(symbolize(program, text), end="")
    print("  the pair's own datagrams: %d; the stranger's: %d, seed %d" % (stranger.seen, stranger.sent, args.seed))
    return good


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", default="online-system-link", help="link.py's output folder (default: online-system-link)")
    ap.add_argument("--name", default=None, help="the run's folder under the tag's (default: stranger, or stranger-match); "
                    "runs side by side need one each")
    ap.add_argument("--jobs", default="8", help="link.py's --jobs (default: 8)")
    ap.add_argument("--reuse", action="store_true", help="use an earlier link.py build of the same tag")
    ap.add_argument("--drive-d", default=None, metavar="DIR", help="play a match: the folder with the game's maps/")
    ap.add_argument("--map", default=None, help="a match's map (default: the first multiplayer map there)")
    ap.add_argument("--map-seconds", type=int, default=40, metavar="S", help="how long a match is played (default: 40)")
    ap.add_argument("--only", default=None, metavar="PART,PART", help="these parts alone: %s; of a match: %s" % (
        ", ".join(LOBBY_PARTS), ", ".join(MATCH_PARTS)))
    ap.add_argument("--rate", type=int, default=5000, metavar="N", help="the stranger's datagrams a second (default: 5000)")
    ap.add_argument("--seed", type=int, default=None, help="the damage's random numbers (printed with each run)")
    ap.add_argument("--built", default=None, help=argparse.SUPPRESS)     # inside the private network: the program
    args = ap.parse_args()
    if args.drive_d and not os.path.isdir(os.path.join(args.drive_d, "maps")):
        ap.error("--drive-d must name a folder with the game's maps/")
    test_settings.own(os.path.join(ROOT, "build", "port", "online-root"), keep=("HALO2_PORT_XBE",))
    all_parts = MATCH_PARTS if args.drive_d else LOBBY_PARTS
    parts = args.only.split(",") if args.only else list(all_parts)
    for part in parts:
        if part not in all_parts:
            sys.exit("no such part: " + part)
    if args.seed is None:
        args.seed = random.randrange(1 << 30)
    out = os.path.join(ROOT, "build", "port", args.tag, args.name or ("stranger-match" if args.drive_d else "stranger"))
    if args.built:
        return play(args, parts, out)
    if args.drive_d:
        args.map = args.map or whole_game.first_multiplayer_map(os.path.join(args.drive_d, "maps"))
    source = "system_link_game_test.cpp" if args.drive_d else "system_link_test.cpp"
    program = whole_game.build_quietly(args, out, "stranger test", source)
    if program is None:
        return 1
    return private_network.start_again(__file__, ["--built", program, "--seed", str(args.seed)] +
                                       (["--map", args.map] if args.drive_d else []))


def play(args, parts, out):
    """The parts, inside the private network."""
    private_network.sh("ip link set lo up")
    failed = []
    for part in parts:
        print(part)
        random.seed(args.seed)
        work = os.path.join(out, part)
        run = searches if part == "searches" else functools.partial(match if args.drive_d else pair, part=part)
        if not run(args.built, work, args):
            failed.append(part)
        for role in ("host", "client"):
            shutil.rmtree(os.path.join(work, role, "root"), ignore_errors=True)
        print("%s: %s" % (part, "FAILS" if part in failed else "passes"), flush=True)
    print("stranger test: %d of %d parts pass" % (len(parts) - len(failed), len(parts)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
