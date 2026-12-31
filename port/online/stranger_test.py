#!/usr/bin/env python3
"""port/online/stranger_test.py: a stranger on the network, against real
copies of the game: a host and a client in the lobby, or a host and two
clients in a whole match.

    python3 port/online/stranger_test.py --reuse                      # the lobby: every part, 45 seconds
    python3 port/online/stranger_test.py --reuse --only noise --rate 10000
    python3 port/online/stranger_test.py --reuse --only damage --seed 7
    python3 port/online/stranger_test.py --reuse --drive-d DIR        # a match: every part, about ten minutes
    python3 port/online/stranger_test.py --reuse --drive-d DIR --only names --windows client2

The parts run one after another in a private network (unshare), so nothing
leaves the machine. The stranger is one more base that the copies' broadcasts
reach.
- searches: in the lobby, check the host's replies to single and repeated searches,
  the limit on reply bytes per second, and recovery after the test. In a match,
  search without end, and check that limit.
- noise: the copies find each other and join while the stranger sends
  datagrams that are not the port's, --rate a second, to each in turn.
- names: whole messages about the session from a machine outside it, under its
  own name or a member's.
- damage: test the copies with damaged datagrams from outside the session.
- member: repeat the test with datagrams attributed to session members.
- turn: damaged datagrams with the number of a member's next one, which the
  game then reads in its place.
- silent: the host stands still for some seconds, and the stranger sends the
  messages of names. Nobody may choose another host for that.

Every copy must finish and print its check count. Of its checks must pass:
- in noise, in names, and in the searches and the damage of a match: all;
- in silent: all but those that compare the players' walks;
- in member, in turn, and in the damage of the lobby: none, since the join may
  fail or the session may end. In the lobby a damaged answer to a search is one
  more game in the client's list, and the client joins the first of them.
The searches of the lobby have checks of their own, on the host's answers.

In the lobby the copies are system_link_test.py's program, which has no map, so
the parts turn and silent are left out. A match (--drive-d) is a game of
system_link_game_test.py's with a host and two clients: they join, walk, shoot
and throw in a map, and go back to the lobby. All but the noise begins once
every copy has the map.

Needs Linux with user namespaces, and the whole game's link (port/link.py,
as system_link_test.py; --reuse takes an earlier one). With --windows one copy
of a match is a Windows program, under Wine, from a link with port/link.py
--windows. A match also needs HALO2_PORT_XBE, the player's executable.
Output: build/port/TAG/stranger/ or stranger-match/ (--name). Exit status 0
when every part passes.

Start at main. It builds the program and starts this file again in a private
network. There play runs the parts, each by one of three functions: match for
a part of a match, and for the lobby searches or pair. pair and match start the
copies and a Stranger beside them, whose act sends what the part says, and
judge tells how the copies ended."""
import argparse
import functools
import os
import random
import shutil
import signal
import socket
import struct
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.append(os.path.join(ROOT, "port"))
import home_network_test  # noqa: E402
import private_network  # noqa: E402
import test_settings  # noqa: E402  (port/test_settings.py)
import whole_game  # noqa: E402
from code_addresses import symbolize  # noqa: E402
from network_away_test import WALKS  # noqa: E402
# each part, with words of the checks that a copy may fail in it (ANY: every one)
ANY = ("",)
LOBBY_PARTS = {"searches": (), "noise": (), "names": (), "damage": ANY, "member": ANY}
MATCH_PARTS = {"searches": (), "noise": (), "names": (), "damage": (), "silent": WALKS, "member": ANY, "turn": ANY}
# The port's header in front of each datagram (struct port_net_frame, online_host.h): its size, what it begins with
# (PORT_NET_MAGIC), and the places in it. FOR_WHOM is the mark of the machine it is for, and SENDER the sender's machine
# address, which begins with the IPv4 address and has further on the machine's name, of which SENDER_NAME are four bytes of
# six.
HEADER = 60
MAGIC = b"por2"
KIND, NUMBER, FOR_WHOM, SENDER = 4, slice(8, 12), slice(12, 16), slice(16, 52)
SENDER_ADDRESS, SENDER_NAME = slice(16, 20), slice(26, 30)
PLAIN, SECURE = 1, 2                    # two kinds of datagrams
# the game's message types: a search, a host's answer, a request to join, a proposal of a new host
QUERY, ANSWER, JOIN, ELECTION = 2, 3, 8, 22
# the other types of messages about a session that the game takes by their sender's address (network_message_types.h), with
# the size of each once it is read (network_session_messages.h)
ABOUT_A_SESSION = {9: 16, 10: 12, 11: 8, 12: 8, 13: 8, 14: 8, 18: 8, ELECTION: 0xc8, 23: 0x34, 24: 0x1c}
# In bits: where a request to join names its session, after the bit that a message follows, its type, its size and the game's
# version; and where it names the machine that asks, after the session, a number and a party.
SESSION = 1 + 8 + 16 + 16
ASKER = SESSION + 3 * 64
NAMES = ("own", "kept", "plain", "whole")     # the ways of from_the_stranger to name a sender
STRANGER = bytes((127, 0, 0, 9))        # its address
GAME_PORTS = (1000, 1001, 1002, 1005, 1006)
BASES = {"host": 21000, "client": 22000, "client2": 24000}   # the copies' port bases
HOST, CLIENT, OWN = BASES["host"], BASES["client"], 23000    # OWN: the stranger's
MOST_PAYLOAD = 0x518                    # the longest datagram the game reads (network_link_send_packet 0x932f0)
ANSWER_BYTES_MOST = 50000               # a second, for a host that is searched without end
PAIR_SECONDS = 60
START_SECONDS, END_SECONDS = 150, 150   # a match: until every copy has the map, and after the last frame in it
STILL_FROM, STILL_FOR = 10, 8           # silent: when in the map the host's program stands still, and for how long
IPV4, UDP = 0x0800, 17                  # what a frame of the network card carries, and what its IP packet carries
IP_CARRIES, PORTS, DATAGRAM = 23, 34, 42    # the places in a frame of the second of these, of the two ports and of the datagram
CONNECTION_PORT = 1000                  # the game's port for what goes between members
MESSAGE_PORT = 1001                     # and for messages from anybody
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


def bits_of_number(number, count):
    return [(number >> i) & 1 for i in range(count)]


def searches_of(search, count=None):
    """What a datagram with COUNT of a search in it carries after its header (default: as many as fit), and how many."""
    # that a message follows, its type and size, the version, the search's number
    bits = bits_of(search[HEADER:])[:1 + 8 + 16 + 16 + 64]
    count = count or (MOST_PAYLOAD * 8 - 1) // len(bits)
    return bytes_of(bits * count + [0]), count


def once_more(datagram):
    """The same datagram as one the receiver has not had: a new number in its header (online_sockets.cpp drops a repeat)."""
    return datagram[:NUMBER.start] + random.randbytes(4) + datagram[NUMBER.stop:]


def start(args, work, name, words, others, **settings):
    """Starts the copy of that name, its program with WORDS after its role and with SETTINGS beside the usual ones. Its
    broadcasts reach the OTHERS (bases)."""
    folder = os.path.join(work, name)
    os.makedirs(folder)
    env = whole_game.copy_environment(folder, "HALO2_PORT_XBE")
    env.update(settings, PORT_ONLINE_ADDRESS="127.0.0.1", PORT_ONLINE_PORT_BASE=str(BASES[name]),
               PORT_ONLINE_LINK_BASES=",".join(str(b) for b in others))
    command, before = [args.built, "host" if name == "host" else "client"] + words, None
    if name == args.windows:
        wine, before, _ = whole_game.wine_command()
        command = [wine, args.built_windows] + [whole_game.windows_path(w) if w.startswith("/") else w for w in command[1:]]
        whole_game.settings_for_windows(env, START_SECONDS + args.map_seconds + END_SECONDS)
        env["WINEPREFIX"] = args.wine_folder
    return whole_game.start_copy(command, folder, env, before)


def output_of(work, role):
    return whole_game.output_of(os.path.join(work, role))


def end(copy, seconds, on_windows=False):
    """Wait for the copy to finish and return its exit status, or
    'none in time' for one that whole_game.end_of had to stop. A Windows copy
    ends itself."""
    if on_windows:
        return whole_game.wait_windows(copy, seconds + whole_game.WINDOWS_GRACE_SECONDS)
    code = whole_game.end_of(copy, seconds)
    return code if isinstance(code, int) else "none in time"


class Searcher:
    """The stranger's socket at its own base, where the host's answers to searches come."""

    def __init__(self):
        self.s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4000000)
        self.s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        self.s.bind(("0.0.0.0", OWN + MESSAGE_PORT))
        self.s.settimeout(0.05)

    def heard(self, seconds):
        """What comes in that time."""
        until, got = time.time() + seconds, []
        while time.time() < until:
            try:
                got.append(self.s.recvfrom(4096)[0])
            except socket.timeout:
                pass
        return got

    def answered(self, seconds):
        """The bytes of the answers that come in that time."""
        return sum(len(d) for d in self.heard(seconds) if message_type(d) == ANSWER)

    def ask(self, header, payload):
        self.s.sendto(once_more(header) + payload, ("127.0.0.1", HOST + MESSAGE_PORT))

    def ask_once(self, header, payload):
        """The bytes of the answers to one datagram."""
        self.heard(0.05)
        self.ask(header, payload)
        return self.answered(1.0)

    def ask_without_end(self, header, payload, seconds):
        """A datagram after the other: how many, and the bytes of the answers."""
        sent = total = 0
        began = time.time()
        while time.time() - began < seconds:
            self.ask(header, payload)
            sent += 1
            total += self.answered(0.02)
        return sent, total


def search_of_a_client(args, work, exchange, searcher):
    """A real client's datagram that searches for games, or None. The client's searches reach the stranger, not the host."""
    client, search = start(args, work, "client", [exchange], [OWN]), None
    while search is None and client.poll() is None:
        search = next((d for d in searcher.heard(0.3) if message_type(d) == QUERY), None)
    client.terminate()                   # by itself it would tell the host that it is done
    client.wait()
    return search


def ask_the_host(searcher, search):
    """The host's answers to one search, to three in one datagram, to as many as fit again and again, and to one after
    that; whether they are as they should be."""
    header, one_search = search[:HEADER], search[HEADER:]
    one, three = searcher.ask_once(header, one_search), searcher.ask_once(header, searches_of(search, 3)[0])
    print("  one search of %d bytes: %d bytes of answer; three in one datagram: %d bytes" % (len(search), one, three))
    (payload, most), seconds = searches_of(search), 3
    time.sleep(2)
    searcher.heard(0.1)
    sent, total = searcher.ask_without_end(header, payload, seconds)
    print("  %d searches in each datagram, %d datagrams in %d s (%.0f KB a second): %.0f KB of answers a second"
          % (most, sent, seconds, sent * (HEADER + len(payload)) / 1000 / seconds, total / 1000 / seconds))
    time.sleep(2)
    checks = ((one > 0 and three >= 2 * one, "the host answers each search in a datagram"),
              (total / seconds < ANSWER_BYTES_MOST, "a stranger cannot fill the network with the host's answers"),
              (searcher.ask_once(header, one_search) == one, "afterwards a search is answered as before"))
    for good, what in checks:
        print("  %s: %s" % ("ok  " if good else "FAIL", what))
    return all(good for good, _ in checks)


def searches(args, work):
    """The host waits in its lobby, and the stranger searches for games."""
    searcher, exchange = Searcher(), os.path.join(work, "exchange")
    os.makedirs(exchange)
    host = start(args, work, "host", [exchange], [CLIENT, OWN])
    until = time.time() + PAIR_SECONDS
    while not os.path.exists(os.path.join(exchange, "summary.bin")):
        if host.poll() is not None or time.time() > until:
            end(host, 0)
            print("  FAIL: the host does not host: " + output_of(work, "host")[-500:])
            return False
        time.sleep(0.05)
    search = search_of_a_client(args, work, exchange, searcher)
    if search is None:
        end(host, 0)
        print("  FAIL: the client does not search")
        return False
    good = ask_the_host(searcher, search)
    with open(os.path.join(exchange, "done"), "w") as f:
        f.write("done")
    end(host, 20)
    return good


def damaged(datagram, inside):
    """Return a copy of the datagram with randomly chosen damage, possibly
    none. It is cut short, made longer, has some bytes changed after the
    header (anywhere, or among the first twelve), has a byte of the header
    changed, or has made-up bytes in place of everything after the header.
    With inside, the sender's address and name stay the member's. Without it,
    the stranger's address or a made-up one takes the place of both."""
    d = bytearray(once_more(datagram) if random.random() < 0.8 else datagram)
    if not inside:                       # its own address, or a made-up one
        d[SENDER_ADDRESS] = d[SENDER_NAME] = STRANGER if random.random() < 0.7 else random.randbytes(4)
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
    After the two size bytes comes a bit that says whether it has one, then the number's lowest eight bits, and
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


def from_the_stranger(header, name):
    """A member's header, for whichever copy reads it. NAME: as it is ('whole'), or with the stranger's address as its sender's,
    under the member's name ('kept'), under the stranger's own ('own'), or as one that belongs to no session ('plain')."""
    d = bytearray(once_more(header))
    d[FOR_WHOM] = bytes(4)
    if name != "whole":
        d[SENDER_ADDRESS] = STRANGER
    if name == "own":
        d[SENDER_NAME] = STRANGER
    elif name == "plain":
        d[KIND] = PLAIN
    return bytes(d)


def request_again(request, name):
    """A member's request to join, from the stranger. Under the member's name the request says the same address as the header."""
    bits = bits_of(request[HEADER:])
    if name == "kept":
        bits[ASKER:ASKER + 32] = bits_of(STRANGER)
    return from_the_stranger(request[:HEADER], name) + bytes_of(bits)


def made_up(request, header, name, host):
    """Another whole message about the session that REQUEST is for. HEADER: a member's, to be sent under NAME; HOST: the host's
    address, which a proposal of a new host has to name as the last one's."""
    kind = random.choice(list(ABOUT_A_SESSION))
    size = ABOUT_A_SESSION[kind]
    session = bits_of(request[HEADER:])[SESSION:SESSION + 64]
    body = [random.randrange(2)] + [0] * (8 * size)     # the first reason or kind that there is, or none
    if kind == ELECTION:
        body[:8 * len(host)] = bits_of(host)
    return from_the_stranger(header, name) + bytes_of(
        [1] + bits_of_number(kind, 8) + bits_of_number(size, 16) + session + body)


class Stranger:
    """Hears what the COPIES (names) send each other on this private network's loopback card, and sends what its PART says."""

    def __init__(self, part, rate, copies):
        self.part, self.rate, self.copies = part, rate, copies
        self.tap = socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(IPV4))
        self.tap.setblocking(False)
        self.s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.s.bind(("127.0.0.1" if part in ("member", "turn") else socket.inet_ntoa(STRANGER), 0))
        self.own_port = self.s.getsockname()[1]
        self.places = {BASES[name] + port: name for name in copies for port in GAME_PORTS}
        self.kept = {}                  # by place, kind and size: the newest of the copies' datagrams
        self.request = None             # a client's to join
        self.search = None              # a client's, made to carry as many searches as fit
        self.answered = 0               # the bytes of the host's answers to searches that came to the stranger's base
        self.headers = {}               # by copy: the header of the newest datagram that it sent under a session's key
        self.seen = self.sent = 0
        self.began = None               # when it sent its first

    def listen(self):
        """The copies' datagrams since the last time, as (the port each went to, its bytes)."""
        heard = []
        while True:
            try:
                frame = self.tap.recv(4096)
            except BlockingIOError:
                return heard
            if len(frame) < DATAGRAM + HEADER or frame[IP_CARRIES] != UDP:
                continue
            source, port = struct.unpack(">HH", frame[PORTS:PORTS + 4])
            datagram = frame[DATAGRAM:]
            if datagram[:len(MAGIC)] != MAGIC or source not in self.places:
                continue
            if port == OWN + MESSAGE_PORT and self.began and message_type(datagram) == ANSWER:
                self.answered += len(datagram)
            if port not in self.places:
                continue
            self.seen += 1
            kind = (port, datagram[KIND], len(datagram) // 64)
            self.kept[kind] = (self.kept.get(kind, []) + [datagram])[-20:]
            if datagram[KIND] == SECURE:
                self.headers[self.places[source]] = datagram[:HEADER]
                if port == HOST + MESSAGE_PORT and message_type(datagram) == JOIN:
                    self.request = datagram
            elif not self.search and message_type(datagram) == QUERY:
                self.search = from_the_stranger(datagram[:HEADER], "plain") + searches_of(datagram)[0]
            heard.append((port, datagram))

    def send(self, datagram, port):
        self.s.sendto(datagram, ("127.0.0.1", port))
        self.sent += 1

    def send_a_message(self):
        """One whole message about the session: for one member and under the name of another, or a client's request to join.
        Nobody can tell a host that stands still from a stranger in its name, so silent leaves the host's name out."""
        to, name = random.choice(self.copies), random.choice(NAMES)
        if to == "host" and random.random() < 0.5:
            message = request_again(self.request, name)
        else:
            others = [copy for copy in self.copies if copy != to and (copy != "host" or self.part != "silent")]
            header = self.headers[random.choice(others)]
            message = made_up(self.request, header, name, self.headers["host"][SENDER])
        self.send(message, BASES[to] + MESSAGE_PORT)

    def act(self):
        """Listens, and sends what is due: some tens at a time, so that it goes on listening."""
        heard = self.listen()
        self.began = self.began or time.time()
        due = int((time.time() - self.began) * self.rate) - self.sent
        if self.part == "noise":
            for _ in range(min(60, due)):
                self.send(b"noise" * 12, BASES[self.copies[self.sent % len(self.copies)]] + CONNECTION_PORT)
        elif self.part == "searches":
            for _ in range(min(20, due) if self.search else 0):
                self.send(once_more(self.search), BASES[self.copies[self.sent % len(self.copies)]] + MESSAGE_PORT)
        elif self.part == "turn":
            for port, datagram in heard:
                following = as_the_next(datagram) if port - BASES[self.places[port]] == CONNECTION_PORT else None
                if following and random.random() < NEXT_ONES:
                    self.send(damaged_behind_the_number(following), port)
        elif self.part in ("names", "silent"):
            for _ in range(min(20, due) if self.request and len(self.headers) == len(self.copies) else 0):
                self.send_a_message()
        elif self.kept:                 # damage and member
            for _ in range(min(20, due)):
                kind = random.choice(list(self.kept))
                port = random.choice(list(self.places)) if random.random() < 0.2 else kind[0]
                self.send(damaged(random.choice(self.kept[kind]), self.part == "member"), port)


def running(copies):
    return any(copy.poll() is None for copy in copies.values())


def pair(args, work, part):
    """A host and a client find each other and join, and have no map."""
    exchange = os.path.join(work, "exchange")
    os.makedirs(exchange)
    copies = {"host": start(args, work, "host", [exchange, "join"], [CLIENT, OWN]),
              "client": start(args, work, "client", [exchange, "join"], [HOST, OWN])}
    stranger, began = Stranger(part, args.rate, list(copies)), time.time()
    while running(copies) and time.time() - began < PAIR_SECONDS:
        stranger.act()
        time.sleep(0.002)
    return judge(args, work, copies, stranger, LOBBY_PARTS[part])


def match(args, work, part):
    """A host and two clients play a game of system_link_game_test.cpp's, from the lobby to the lobby."""
    exchange = os.path.join(work, "exchange")
    os.makedirs(exchange)
    settings = dict(HALO2_PORT_DRIVE_D=os.path.abspath(args.drive_d), PORT_TEST_MEMBERS=str(len(BASES)), PORT_TEST_ACTIONS="1",
                    PORT_TEST_MAP_SECONDS=str(args.map_seconds), PORT_TEST_SECOND_GAME="0")
    copies = {}
    for number, name in enumerate(BASES):
        copies[name] = start(args, work, name, [exchange] + ([whole_game.MAP_ID, args.map] if name == "host" else []),
                             [base for other, base in BASES.items() if other != name] + [OWN],
                             PORT_TEST_CLIENT=str(number), **settings)
    stranger, in_the_map = Stranger(part, args.rate, list(copies)), None    # when every copy had the map
    until = time.time() + START_SECONDS + args.map_seconds + END_SECONDS
    while running(copies) and time.time() < until:
        if in_the_map is None and all(os.path.exists(os.path.join(exchange, name + "-loaded")) for name in copies):
            in_the_map = time.time()
            if part == "silent":
                for seconds, what in ((STILL_FROM, signal.SIGSTOP), (STILL_FROM + STILL_FOR, signal.SIGCONT)):
                    threading.Timer(seconds, copies["host"].send_signal, (what,)).start()
        if part == "noise" or in_the_map and (part != "silent" or time.time() - in_the_map > STILL_FROM):
            stranger.act()
        else:
            stranger.listen()
        time.sleep(0.002)
    if in_the_map is None:
        print("  FAIL: not every copy got to the map")
    good = part != "searches" or few_answers(stranger, time.time() - (stranger.began or 0))
    return judge(args, work, copies, stranger, MATCH_PARTS[part]) and in_the_map is not None and good


def few_answers(stranger, seconds):
    """Tells what the host answered to the stranger's searches; whether it did, and not so much that it fills the network."""
    a_second = stranger.answered / seconds
    good = 0 < a_second < ANSWER_BYTES_MOST
    print("  %s: %.0f KB of answers a second to %.0f datagrams full of searches a second" % (
        "ok  " if good else "FAIL", a_second / 1000, stranger.sent / seconds))
    return good


def judge(args, work, copies, stranger, may_fail):
    """Tells how the copies ended. Returns whether the stranger sent something and each copy came to its end with no
    failed check but those that MAY_FAIL."""
    good = stranger.sent > 0
    for name, copy in copies.items():
        code = end(copy, 0.1, name == args.windows)
        text = output_of(work, name)
        lines = text.splitlines()
        # Exit 1 with a check count means the test finished with failed checks.
        finished = code in (0, 1) and any("checks pass" in l for l in lines)
        wrong = [l for l in lines if l.startswith("FAIL") and not any(words in l for words in may_fail)]
        good = good and finished and not wrong
        print("  %s: exit %s; %s" % (name, code, next(l for l in reversed(lines) if "checks pass" in l) if finished else
                                     "stopped: " + text[-400:]))
        for l in wrong:
            print("    " + l)
        print(symbolize(args.built_windows if name == args.windows else args.built, text), end="")
    print("  the copies' own datagrams: %d; the stranger's: %d, seed %d" % (stranger.seen, stranger.sent, args.seed))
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
    ap.add_argument("--windows", choices=tuple(BASES), default=None, help="this copy of a match is a Windows program, under Wine")
    # inside the private network: the programs
    ap.add_argument("--built", default=None, help=argparse.SUPPRESS)
    ap.add_argument("--built-windows", default=None, help=argparse.SUPPRESS)
    args = ap.parse_args()
    if args.drive_d and not os.path.isdir(os.path.join(args.drive_d, "maps")):
        ap.error("--drive-d must name a folder with the game's maps/")
    if args.windows and not args.drive_d:
        ap.error("--windows is for a match (--drive-d)")
    test_settings.own(os.path.join(ROOT, "build", "port", "online-root"), keep=("HALO2_PORT_XBE",))
    all_parts = MATCH_PARTS if args.drive_d else LOBBY_PARTS
    if args.windows == "host":           # silent stops the host's program, and no Windows copy is ever stopped
        all_parts = {part: may_fail for part, may_fail in all_parts.items() if part != "silent"}
    parts = args.only.split(",") if args.only else list(all_parts)
    for part in parts:
        if part not in all_parts:
            sys.exit("no such part: " + part)
    if args.seed is None:
        args.seed = random.randrange(1 << 30)
    out = os.path.join(ROOT, "build", "port", args.tag, args.name or ("stranger-match" if args.drive_d else "stranger"))
    args.wine_folder = out + "-wine"
    if args.built:
        return play(args, parts, out)
    if args.drive_d:
        args.map = args.map or whole_game.first_multiplayer_map(os.path.join(args.drive_d, "maps"))
    source = "system_link_game_test.cpp" if args.drive_d else "system_link_test.cpp"
    more = ["--built", whole_game.build_quietly(args, out, "stranger test", source), "--seed", str(args.seed)]
    if args.drive_d:
        more += ["--map", args.map]
    if args.windows:
        wine, _, why_not = whole_game.wine_command()
        if not wine:
            sys.exit("stranger test: Wine cannot be used: %s" % why_not)
        home_network_test.copy_wine_folder(args.wine_folder)
        more += ["--built-windows", whole_game.build_quietly(args, os.path.join(out, "windows"), "stranger test", source,
                                                             windows=True)]
    return 1 if None in more else private_network.start_again(__file__, more)


def play(args, parts, out):
    """Runs PARTS one after another inside the private network, each in a folder of its own under OUT, and tells which pass.
    Returns the exit status: 0 when all do, else 1."""
    private_network.sh("ip link set lo up")
    failed = []
    for part in parts:
        print(part)
        random.seed(args.seed)
        work = os.path.join(out, part)
        if args.drive_d:
            run = functools.partial(match, part=part)
        else:
            run = searches if part == "searches" else functools.partial(pair, part=part)
        if not run(args, work):
            failed.append(part)
        for name in BASES:
            shutil.rmtree(os.path.join(work, name, "root"), ignore_errors=True)
        print("%s: %s" % (part, "FAILS" if part in failed else "passes"), flush=True)
    if args.windows:
        # Wine's server outlives the program by some seconds, and another run needs one in its own network
        subprocess.run(["wineserver", "-w"], env=dict(os.environ, WINEPREFIX=args.wine_folder), timeout=90)
    print("stranger test: %d of %d parts pass" % (len(parts) - len(failed), len(parts)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
