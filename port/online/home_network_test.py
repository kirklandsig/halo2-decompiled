#!/usr/bin/env python3
"""port/online/home_network_test.py: two copies of the game find and join
each other on the networks people have at home.

    python3 port/online/home_network_test.py --reuse                    # every layout, about three minutes
    python3 port/online/home_network_test.py --reuse --only vpn,two-copies
    python3 port/online/home_network_test.py --reuse --windows client   # that copy as a Windows program, under Wine

Run system_link_test.cpp in "join" mode. The host creates a session.
The client must find just that session, keep it on the list and join it.
Both copies then stay in the session for a while. No map loads and nothing
is drawn.

Each simulated PC has its own network namespace (unshare). The two-copies
layouts put both programs on one PC. Each program chooses its own ports.
Some layouts set PORT_ONLINE_BROADCAST to name the other PC. All traffic
stays on this machine.

Run this test alone, away from other tests that create or remove networks.
The kernel uses one lock for all of them. Changes to several networks at
once can stall programs that ask for their network cards for seconds.
The game removes a session from the search list after two seconds
without a reply from its host.

Start at main. It builds the programs and runs this script again with
--built in a private network for each attempt. In that run, play sets up
the layout, starts both copies and checks their results.

LAYOUTS describes each network. Four layouts expect the client's search
to find nothing ("tunnel-unnamed", "no-broadcasts", "firewall-client"
and "firewall-host"). Each runs once. The rest expect a successful join.
If one of those fails while the PC stalls for at least half a second,
the test makes the layout again, up to five attempts in all.

Needs Linux with user namespaces and the ip, nft and nsenter commands.
Windows programs use a copy of an up-to-date Wine prefix (WINEPREFIX or
~/.wine). Programs sharing a prefix share the first program's network.

Each layout has a folder under build/port/TAG/home-network/ (--name to
change home-network), with an output.txt for each copy."""
import argparse
import fcntl
import json
import os
import re
import select
import shutil
import signal
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.append(os.path.dirname(HERE))
import private_network                             # noqa: E402
import test_witness                                # noqa: E402  (port/test_witness.py)
import whole_game                                  # noqa: E402

NOT_RUN = 3                                       # Wine is unavailable for a requested Windows copy
ONLINE_LOG_PREFIX = "port online: "
SECONDS = 100                                     # time to wait for both copies once started
# Two whole games answer each other in real time, and the game's own limits are short: a list forgets a game that says
# nothing for two seconds. A layout whose copies did not meet while the PC held programs up for HELD_UP seconds is made
# again, RUNS times in all at most
RUNS, HELD_UP = 5, 0.5
LAN = "203.0.113.%d/26"                           # .0 to .63: the home's network, by cable
AIR = "203.0.113.%d/26"                           # .64 to .127: another one, wireless
ANOTHER = "203.0.113.%d/26"                       # .128 to .191: another home's
ITS_OWN = "169.254.%d.%d/16"                      # what a card gives itself where nobody gives it one
VIRTUAL = "198.51.100.%d/25"                      # .0 to .127: a virtual machine's, inside one PC
PRIVATE = "198.51.100.%d/25"                      # .128 to .255: a VPN's
# Each card is (switch or None, address with prefix length, supplies the default route).
HOST_LAN, CLIENT_LAN = ("lan", LAN % 11, False), ("lan", LAN % 12, False)
HOST_OUT, CLIENT_OUT = ("lan", LAN % 11, True), ("lan", LAN % 12, True)
SAME = (None, VIRTUAL % 1, False)
# Two homes, each on a switch of its own, and the VPN between their PCs (tunnel).
# On the VPN each PC has one address (/32) and a route to the other PC's.
HOST_HOME, CLIENT_HOME = ("lan", LAN % 11, True), ("air", ANOTHER % 140, True)
TUNNEL, TUNNEL_MTU = {"host": "198.51.100.211", "client": "198.51.100.212"}, 1280
# Our Linux ifreq buffer for TUNSETIFF holds a 16-byte interface name, two bytes of flags and 22 unused bytes.
IFREQ_FORMAT = "16sH22x"
TUNSETIFF = 0x400454ca
IFF_TUN, IFF_NO_PI = 0x0001, 0x1000  # IP packets without an extra packet information header
# nft rules for one PC. NO_BROADCAST drops every broadcast that comes in, as if
# a router kept it back. FIREWALL is the PC's own filter: it lets in only what
# comes from the PC itself and the answers to what the PC sent.
NO_BROADCAST = """table netdev home { chain in { type filter hook ingress device "card0" priority 0;
 ether daddr ff:ff:ff:ff:ff:ff ether type ip drop; }
}"""
FIREWALL = """table ip home { chain in { type filter hook input priority 0; policy drop;
 iifname "lo" accept; ct state established,related accept; }
}"""


class Layout:
    def __init__(self, about, host, client, meets=True, rules=None, settings=None, tunnel=False):
        self.about, self.cards, self.meets = about, {"host": host, "client": client}, meets
        self.rules, self.settings = rules or {}, settings or {}
        self.one_pc = client is None
        self.tunnel = tunnel

    def wine_prefix(self, copy, on_windows):
        """Two Windows copies on one PC share the host's prefix. A lone Windows copy uses its own."""
        return "host" if self.one_pc and "host" in on_windows else copy


LAYOUTS = {
    "one-card": Layout("one card each, on one switch", [HOST_LAN], [CLIENT_LAN]),
    "virtual": Layout("each PC has a virtual machine's card as well, with the same address on both, and there is no router",
                      [SAME, HOST_LAN], [SAME, CLIENT_LAN]),
    "vpn": Layout("each PC sends everything through a VPN's card, which looks like any other and takes nobody to the other PC",
                  [HOST_LAN, (None, PRIVATE % 131, True)], [CLIENT_LAN, (None, PRIVATE % 132, True)]),
    "vpn-host": Layout("the host alone has such a VPN", [HOST_LAN, (None, PRIVATE % 131, True)], [CLIENT_OUT]),
    "vpn-client": Layout("the client alone has such a VPN", [HOST_OUT], [CLIENT_LAN, (None, PRIVATE % 132, True)]),
    "two-networks": Layout("the host is on two networks and goes out by the one the client is not on",
                           [("lan", LAN % 11, True), ("air", AIR % 75, False)], [("air", AIR % 76, True)]),
    "two-networks-client": Layout("the client is on two networks and goes out by the one the host is not on",
                                  [("air", AIR % 75, True)], [("lan", LAN % 12, True), ("air", AIR % 76, False)]),
    "cable-and-wireless": Layout("each PC is on the one network twice, by cable and by wireless",
                                 [HOST_OUT, ("lan", LAN % 21, False)], [("lan", LAN % 22, False), CLIENT_OUT]),
    "one-cable": Layout("one cable from PC to PC and no router, so that each card gives itself an address",
                        [("lan", ITS_OWN % (17, 5), False)], [("lan", ITS_OWN % (201, 77), False)]),
    "tunnel": Layout("two homes whose PCs a VPN joins one by one, with no broadcast and small datagrams; the client's setting names the host",
                     [HOST_HOME], [CLIENT_HOME], settings={"client": {"PORT_ONLINE_BROADCAST": TUNNEL["host"]}}, tunnel=True),
    "tunnel-host": Layout("two homes joined by a VPN, where only the host names the client",
                          [HOST_HOME], [CLIENT_HOME], settings={"host": {"PORT_ONLINE_BROADCAST": TUNNEL["client"]}}, tunnel=True),
    "tunnel-unnamed": Layout("the same with no setting", [HOST_HOME], [CLIENT_HOME], meets=False, tunnel=True),
    "deaf-client": Layout("no broadcast reaches the client", [HOST_LAN], [CLIENT_LAN], rules={"client": NO_BROADCAST}),
    "deaf-host": Layout("no broadcast reaches the host", [HOST_LAN], [CLIENT_LAN], rules={"host": NO_BROADCAST}),
    "no-broadcasts": Layout("no broadcast reaches either PC", [HOST_LAN], [CLIENT_LAN], meets=False,
                            rules={"host": NO_BROADCAST, "client": NO_BROADCAST}),
    "named": Layout("the same, and the client's setting names the host",
                    [HOST_LAN], [CLIENT_LAN], rules={"host": NO_BROADCAST, "client": NO_BROADCAST},
                    settings={"client": {"PORT_ONLINE_BROADCAST": "203.0.113.40, 203.0.113.11"}}),
    "firewall-client": Layout("the client's firewall was told no: it lets in only what a machine it wrote to answers",
                              [HOST_LAN], [CLIENT_LAN], meets=False, rules={"client": FIREWALL}),
    "firewall-client-named": Layout("the same, and the client's setting names the host, so that it writes to it",
                                    [HOST_LAN], [CLIENT_LAN], rules={"client": FIREWALL},
                                    settings={"client": {"PORT_ONLINE_BROADCAST": "203.0.113.11"}}),
    "firewall-host": Layout("the host's firewall was told no", [HOST_LAN], [CLIENT_LAN], meets=False,
                            rules={"host": FIREWALL}),
    "two-copies": Layout("two copies on one PC, with no setting but the folder each keeps its files in",
                         [HOST_LAN], None),
    "two-copies-virtual": Layout("the same on a PC with a virtual machine's card and a VPN",
                                 [SAME, HOST_LAN, (None, PRIVATE % 131, True)], None),
}


def make_network(layout):
    """Create the switches and PC networks. Return each copy's process
    that keeps its network namespace alive. Copies on one PC share a holder."""
    private_network.sh("ip link set lo up")
    for switch in ("lan", "air"):
        private_network.sh("ip link add %s type bridge; ip link set %s up" % (switch, switch))
    holders = {}
    for name, cards in layout.cards.items():
        if cards is None:
            holders[name] = holders["host"]
            continue
        holder = holders[name] = private_network.start()
        for number, (switch, address, way_out) in enumerate(cards):
            end = "%s-%d" % (name, number)
            private_network.sh("ip link add %s type veth peer name card%d netns %d; ip link set %s %s up" % (
                end, number, holder.pid, end, "master " + switch if switch else ""))
            private_network.sh("ip addr add %s brd + dev card%d; ip link set card%d up%s" % (
                address, number, number, "; ip route add default dev card%d" % number if way_out else ""), holder)
        if name in layout.rules:
            private_network.sh("nft -f - <<'END'\n%s\nEND" % layout.rules[name], holder)
    # a new card takes a moment until its system sends from it
    for name, cards in layout.cards.items():
        for number in range(len(cards or ())):
            private_network.sh("until ip -o link show card%d | grep -q 'state UP'; do sleep 0.02; done" % number, holders[name])
    return holders


def forward_packets(ends):
    """Relay each packet from the host to the client or back until the tunnel process exits."""
    host, client = ends
    while True:
        for source in select.select(ends, [], [])[0]:
            destination = client if source == host else host
            os.write(destination, os.read(source, 65536))


def tunnel(holders):
    """Return the PID of a child that creates a VPN interface in each
    network and forwards packets between them until play() stops it. Both
    interfaces run on return. A copy that gets one after startup can
    restart its network if it has no registered session key."""
    there, made = os.pipe()
    pid = os.fork()
    if pid:
        os.close(made)
        with open(there, "rb") as word:
            assert word.read(1), "the VPN's two interfaces were not made"
        return pid
    os.close(there)
    ends = []
    for name, other in (("host", "client"), ("client", "host")):
        with open("/proc/%d/ns/net" % holders[name].pid) as network:
            os.setns(network.fileno())
        end = os.open("/dev/net/tun", os.O_RDWR)
        fcntl.ioctl(end, TUNSETIFF, struct.pack(IFREQ_FORMAT, b"vpn0", IFF_TUN | IFF_NO_PI))
        private_network.sh("ip addr add %s/32 dev vpn0; ip link set vpn0 mtu %d up; ip route add %s/32 dev vpn0" % (
            TUNNEL[name], TUNNEL_MTU, TUNNEL[other]))
        ends.append(end)
    os.write(made, b"+")
    os.close(made)
    forward_packets(ends)


def play(args, programs, name, work):
    """Run both copies in the named layout. Return whether they meet
    the layout's expectation for discovery and joining."""
    layout = LAYOUTS[name]
    exchange = os.path.join(work, "exchange")
    os.makedirs(exchange)
    holders = make_network(layout)
    carrier = tunnel(holders) if layout.tunnel else None
    wine, no_randomization = whole_game.wine_command()[:2] if args.on_windows else (None, None)
    prefixes = {copy: layout.wine_prefix(copy, args.on_windows) for copy in args.on_windows}
    copies = []
    try:
        for copy in ("host", "client"):
            folder = os.path.join(work, copy)
            os.makedirs(folder)
            env = dict(whole_game.copy_environment(folder), PORT_ONLINE_TRACE="1", **layout.settings.get(copy, {}))
            if args.trace:
                env["PORT_ONLINE_TRACE_PACKETS"] = "1"
            command = [programs.get("posix"), copy, exchange, "join"]
            if copy in args.on_windows:
                command = [wine, programs["windows"], copy, whole_game.windows_path(exchange), "join"]
                whole_game.settings_for_windows(env, SECONDS)
                env["WINEPREFIX"] = os.path.join(args.wine_folder, prefixes[copy])
            copies.append((copy, folder, whole_game.start_copy(
                private_network.enter(holders[copy]) + command, folder, env, no_randomization if copy in args.on_windows else None)))
        limit = time.monotonic() + SECONDS
        both_copies_passed, texts = True, {}
        for copy, folder, process in copies:
            wait = whole_game.wait_windows if copy in args.on_windows else whole_game.end_of
            code = wait(process, limit - time.monotonic())
            text = texts[copy] = whole_game.output_of(folder)
            checks = [l for l in text.splitlines() if l.endswith("checks pass")]
            both_copies_passed = both_copies_passed and code == 0 and bool(checks)
            shutil.rmtree(os.path.join(folder, "root"), ignore_errors=True)
            if layout.meets and code != 0:
                print("  %s: exit %s; %s" % (copy, code, checks[-1] if checks else "no end: " + text.strip()[-500:]))
                for line in text.splitlines():
                    if line.startswith("FAIL"):
                        print("    " + line)
    finally:
        # Wine's server opens the sockets and can outlive the game. Wait for it
        # to exit so the next layout gets its own network.
        for prefix in set(prefixes.values()):
            subprocess.run(["wineserver", "-w"],
                           env=dict(os.environ, WINEPREFIX=os.path.join(args.wine_folder, prefix)), timeout=60)
        if carrier:
            os.kill(carrier, signal.SIGTERM)
            os.waitpid(carrier, 0)
        private_network.end(holders.values())
    found = re.search(r"found the session at index \d+ after (\d+) ms", texts["client"])
    joined = re.search(r"the join ended with (\d+) after (\d+) ms", texts["client"])
    print("  %s%s" % ("found after %s ms" % found.group(1) if found else "not found",
                      ", the join ended with %s after %s ms" % joined.groups() if joined else ""))
    for copy, text in texts.items():
        for line in text.splitlines():
            if not line.startswith(ONLINE_LOG_PREFIX):
                continue
            message = line[len(ONLINE_LOG_PREFIX):]
            if not re.match(r" *(call|\+?\d)", message):
                print("  %s says: %s" % (copy, message))
    # When discovery should fail, require evidence that the client reached
    # the ten-second search check and never reported finding the session.
    return both_copies_passed if layout.meets else not found and "is in the list within 10 s" in texts["client"]


def wine_leaves_out(where, inside):
    """Return the names copytree should skip in this directory.
    Skip Temp contents and keep only the listed entries under drive_c
    and the two Program Files directories."""
    where, own = os.path.basename(where).lower(), None
    if where == "temp":
        return inside
    if where == "drive_c":
        own = ("windows", "users", "programdata", "program files", "program files (x86)")
    elif where in ("program files", "program files (x86)"):
        own = ("common files", "internet explorer", "windows media player", "windows nt")
    return [name for name in inside if own and name.lower() not in own]


def copy_wine_folder(folder):
    """Replace folder with a copy of the user's Wine prefix unless it has the copied marker."""
    if os.path.exists(os.path.join(folder, "copied")):
        return
    shutil.rmtree(folder, ignore_errors=True)
    shutil.copytree(os.environ.get("WINEPREFIX") or os.path.expanduser("~/.wine"), folder, symlinks=True, ignore=wine_leaves_out)
    open(os.path.join(folder, "copied"), "w").close()


def wine_folders(args):
    """Prepare a Wine prefix for each Windows copy. Return True on success.
    If Wine is unavailable, print the reason and return False."""
    wine, _, why_not = whole_game.wine_command()
    if not wine:
        print("home network test: Wine cannot be used: %s" % why_not)
        return False
    for name in args.on_windows:
        copy_wine_folder(os.path.join(args.wine_folder, name))
    return True


def build(args, work):
    """Build the test program for each system that a copy runs on. Return
    {"posix" or "windows": its path}, or None if one was not built."""
    programs = {}
    if len(args.on_windows) < 2:
        programs["posix"] = whole_game.build_quietly(args, os.path.join(work, "program"), "home network test", "system_link_test.cpp")
    if args.on_windows:
        programs["windows"] = whole_game.build_quietly(args, os.path.join(work, "program-windows"), "home network test",
                                                       "system_link_test.cpp", windows=True)
    return None if None in programs.values() else programs


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", default="online-system-link", help="link.py's output folder (default: online-system-link)")
    ap.add_argument("--jobs", default="8", help="link.py's --jobs (default: 8)")
    ap.add_argument("--reuse", action="store_true", help="use an earlier link.py build of the same tag")
    ap.add_argument("--name", default="home-network", help="the run's folder under the tag's (default: home-network)")
    ap.add_argument("--only", default=None, metavar="LAYOUT,LAYOUT", help="these layouts alone: " + ", ".join(LAYOUTS))
    ap.add_argument("--windows", choices=("none", "host", "client", "both"), default="none",
                    help="which copies are Windows programs, under Wine (default: none)")
    ap.add_argument("--trace", action="store_true", help="a line for each datagram in each copy's output.txt")
    ap.add_argument("--built", default=None, help=argparse.SUPPRESS)      # inside the network: the programs and the layout
    args = ap.parse_args()
    args.on_windows = {"none": [], "both": ["host", "client"]}.get(args.windows, [args.windows])
    work = os.path.join(whole_game.ROOT, "build", "port", args.tag, args.name)
    args.wine_folder = os.path.join(whole_game.ROOT, "build", "port", args.tag, "home-network-wine")
    if args.built:
        programs, name = json.loads(args.built)
        return 0 if play(args, programs, name, os.path.join(work, name)) else 1
    names = args.only.split(",") if args.only else list(LAYOUTS)
    for name in names:
        if name not in LAYOUTS:
            sys.exit("no such layout: " + name)
    if args.on_windows and not wine_folders(args):
        return NOT_RUN
    programs = build(args, work)
    if programs is None:
        return 1
    failed = []
    for name in names:
        layout = LAYOUTS[name]
        shutil.rmtree(os.path.join(work, name), ignore_errors=True)
        print("%s: %s" % (name, layout.about), flush=True)
        for runs_left in reversed(range(RUNS if layout.meets else 1)):
            with test_witness.Witness(test_witness.network_cards) as witness:
                good = private_network.start_again(__file__, ["--built", json.dumps([programs, name])], mounts=True) == 0
            if good or not runs_left or not witness.saw_a_hold_up(HELD_UP):
                break
            shutil.rmtree(os.path.join(work, name), ignore_errors=True)
            print("  the PC held programs up for as long as %d ms: made again" % (witness.longest * 1000), flush=True)
        expected = "they meet: pass" if layout.meets else "they do not meet: pass"
        print("%s: %s" % (name, expected if good else "FAIL"), flush=True)
        if not good:
            failed.append(name)
    print("home network test: %d of %d layouts pass%s" % (
        len(names) - len(failed), len(names), "; failed: " + ", ".join(failed) if failed else ""))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
