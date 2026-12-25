#!/usr/bin/env python3
"""port/online/stranger_test.py: a stranger on the network, against real
copies of the game (system_link_test.py's program: a host, or a host and a
client that joins it).

    python3 port/online/stranger_test.py --reuse                      # every part, 35 seconds
    python3 port/online/stranger_test.py --reuse --only noise --rate 10000
    python3 port/online/stranger_test.py --reuse --only damage --seed 7

The parts, one after another, in a private network (unshare), so nothing
leaves the machine; the stranger is one more base the copies' broadcasts
reach:
- searches: a client's own search is caught and sent to the host, once and
  then as many times over as one datagram holds; the host's answers, which
  go to everyone, must stay few.
- noise: the pair finds each other and joins while the stranger sends
  datagrams that are not the port's, --rate a second, half to each copy;
  every check of both must pass.
- damage: the same pair while the stranger sends damaged copies of all the
  two send each other, from its own address and from made-up ones, to both
  copies and every port. The stranger has the session's key, which the game
  announces, so it may join or spoil the join ("What a stranger on the
  network can send" in README.md); no copy may stop or hang.
- member: as damage, but in the members' own names and from their address:
  the session may end, no copy may stop.

Needs Linux with user namespaces, and the whole game's link (port/link.py,
as system_link_test.py; --reuse takes an earlier one). Output:
build/port/TAG/stranger/. Exit status 0 when every part passes."""
import argparse
import importlib.util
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
sys.path.append(os.path.join(ROOT, "port"))
import test_settings  # noqa: E402  (port/test_settings.py)
PARTS = ("searches", "noise", "damage", "member")
HEADER = 60                             # PORT_NET_FRAME_SIZE (online_host.h)
PLAIN, SECURE = 1, 2                    # its kinds
QUERY, ANSWER = 2, 3                    # the game's message types: a search and a host's answer
GAME_PORTS = (1000, 1001, 1002, 1005, 1006)
HOST, CLIENT, OWN = 21000, 22000, 23000 # the bases: the two copies' and the stranger's
MOST_PAYLOAD = 0x518                    # the longest datagram the game reads (network_link_send_packet 0x932f0)
ANSWER_BYTES_MOST = 50000               # a second, for a host that is searched without end
PAIR_SECONDS = 60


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


def start(program, work, role, words, base, others):
    folder = os.path.join(work, role)
    os.makedirs(folder)
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("PORT_ONLINE", "HALO2_PORT_")) and k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    env.update(PORT_ONLINE_ADDRESS="127.0.0.1", PORT_ONLINE_PORT_BASE=str(base), HALO2_PORT_GAMEPADS="0",
               HALO2_PORT_ROOT=os.path.join(folder, "root"), PORT_ONLINE_LINK_BASES=",".join(map(str, others)))
    with open(os.path.join(folder, "output.txt"), "w") as log:
        return subprocess.Popen([program, role] + words, cwd=folder, env=env, stdout=log, stderr=subprocess.STDOUT,
                                stdin=subprocess.DEVNULL)


def output_of(work, role):
    with open(os.path.join(work, role, "output.txt"), errors="replace") as f:
        return f.read()


def end(copy, seconds):
    """Waits for a copy, and ends it after so long; its exit status."""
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
    """One damaged copy of a datagram; its header stays the sender's own unless inside is false."""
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
    return bytes(d)                      # and 7: the same again, late and doubled


def pair(program, work, args, part):
    random.seed(args.seed)
    exchange = os.path.join(work, "exchange")
    os.makedirs(exchange)
    copies = [("host", start(program, work, "host", [exchange, "join"], HOST, [CLIENT, OWN])),
              ("client", start(program, work, "client", [exchange, "join"], CLIENT, [HOST, OWN]))]
    # everything on this private network's loopback card, the session's own datagrams with it
    tap = socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(0x0800))
    tap.setblocking(False)
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1" if part == "member" else "127.0.0.9", 0))
    own_port = s.getsockname()[1]
    places = [port + base for port in GAME_PORTS for base in (HOST, CLIENT)]
    kept, seen, sent = {}, 0, 0
    began = time.time()
    while any(p.poll() is None for _, p in copies) and time.time() - began < PAIR_SECONDS:
        while True:
            try:
                frame = tap.recv(4096)
            except BlockingIOError:
                break
            if len(frame) < 14 + 28 + HEADER or frame[23] != 17:
                continue
            source, port = struct.unpack(">HH", frame[34:38])
            datagram = frame[42:]
            if datagram[:4] != b"por2" or source == own_port or port not in places:
                continue
            seen += 1
            kind = (port, datagram[4], len(datagram) // 64)
            kept[kind] = (kept.get(kind, []) + [datagram])[-20:]
        due = int((time.time() - began) * args.rate) - sent
        if part == "noise":
            for _ in range(min(60, due)):
                s.sendto(b"noise" * 12, ("127.0.0.1", (HOST, CLIENT)[sent & 1] + 1000))
                sent += 1
        elif kept:
            for _ in range(min(20, due)):
                kind = random.choice(list(kept))
                port = random.choice(places) if random.random() < 0.2 else kind[0]
                s.sendto(damaged(random.choice(kept[kind]), part == "member"), ("127.0.0.1", port))
                sent += 1
        time.sleep(0.002)
    good = True
    for name, copy in copies:
        code = end(copy, 0.1)
        text = output_of(work, name)
        lines = text.splitlines()
        # a copy that stops ends by a signal (a negative status) or prints no count of its checks
        whole = code in (0, 1) and any("checks pass" in l for l in lines)
        good = good and whole and (code == 0 or part != "noise")
        print("  %s: exit %s; %s" % (name, code, lines[-1] if whole else "stopped: " + text[-400:]))
        if part == "noise":
            for l in lines:
                if l.startswith("FAIL"):
                    print("    " + l)
    print("  the pair's own datagrams: %d; the stranger's: %d, seed %d" % (seen, sent, args.seed))
    return good


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", default="online-system-link", help="link.py's output folder (default: online-system-link)")
    ap.add_argument("--jobs", default="8", help="link.py's --jobs (default: 8)")
    ap.add_argument("--reuse", action="store_true", help="use an earlier link.py build of the same tag")
    ap.add_argument("--only", default=None, metavar="PART,PART", help="these parts alone: " + ", ".join(PARTS))
    ap.add_argument("--rate", type=int, default=5000, metavar="N", help="the stranger's datagrams a second (default: 5000)")
    ap.add_argument("--seed", type=int, default=None, help="the damage's random numbers (printed with each run)")
    ap.add_argument("--built", default=None, help=argparse.SUPPRESS)     # inside the private network: the program
    args = ap.parse_args()
    test_settings.own(os.path.join(ROOT, "build", "port", "online-root"))
    parts = args.only.split(",") if args.only else list(PARTS)
    for part in parts:
        if part not in PARTS:
            sys.exit("no such part: " + part)
    if args.seed is None:
        args.seed = random.randrange(1 << 30)
    out = os.path.join(ROOT, "build", "port", args.tag, "stranger")
    if args.built:
        failed = []
        for part in parts:
            print(part)
            work = os.path.join(out, part)
            good = searches(args.built, work, args) if part == "searches" else pair(args.built, work, args, part)
            if not good:
                failed.append(part)
            for role in ("host", "client"):
                shutil.rmtree(os.path.join(work, role, "root"), ignore_errors=True)
            print("%s: %s" % (part, "passes" if good else "FAILS"), flush=True)
        print("stranger test: %d of %d parts pass" % (len(parts) - len(failed), len(parts)))
        return 1 if failed else 0
    log = []

    def step(name, command, **more):
        p = subprocess.run(command, cwd=ROOT, env=dict(os.environ, LC_ALL="C", LANG="C"), capture_output=True, text=True,
                           errors="replace", **more)
        log.append("$ " + " ".join(command) + "\n" + p.stdout + p.stderr)
        if p.returncode:
            print("%s: exit %d" % (name, p.returncode))
        return p

    spec = importlib.util.spec_from_file_location("online_system_link_test", os.path.join(HERE, "system_link_test.py"))
    link_test = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(link_test)
    program = link_test.build_program(args.tag, args.jobs, args.reuse, "system_link_test.cpp", out, step, [])
    if program is None:
        print("stranger test: FAIL (not built)")
        return 1
    return subprocess.run(["unshare", "-Urn", "sh", "-c", 'ip link set lo up; exec "$@"', "sh", sys.executable,
                           os.path.abspath(__file__), "--built", program, "--seed", str(args.seed)] + sys.argv[1:]).returncode


if __name__ == "__main__":
    sys.exit(main())
