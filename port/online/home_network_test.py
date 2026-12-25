#!/usr/bin/env python3
"""port/online/home_network_test.py: two copies of the game find and join
each other on the networks people have at home.

    python3 port/online/home_network_test.py --reuse                    # every layout, about three minutes
    python3 port/online/home_network_test.py --reuse --only vpn,two-copies
    python3 port/online/home_network_test.py --reuse --windows client   # that copy as a Windows program, under Wine

The program is the system link test's (system_link_test.cpp, with "join"):
the host hosts a session, the client searches with the game's own
broadcast, has to have that one session on its list and keep it there, and
joins it with the game's own join; both then stay in it for a while. No map
is loaded and nothing is drawn. Each copy runs as on a PC of its own: a
private network (unshare) with the layout's cards in it, joined by switches,
no address given by a setting, and the ports the copy takes by itself.
Nothing leaves the machine. The addresses are those set aside for documents.

LAYOUTS below has the layouts and what each is about. Most of them have to
end with both copies in one session. In "no-broadcasts", "firewall-client"
and "firewall-host" the copies cannot meet, as the README says, and the test
checks that they do not, so that what keeps the datagrams away is known to.

Needs Linux with user namespaces and the ip, nft and nsenter commands. A
Windows copy runs in a copy of the Wine prefix (WINEPREFIX, or ~/.wine)
made for this test, which has to be up to date: all programs of one prefix
are in the network its first one started in. Output:
build/port/TAG/home-network/ (--name for another folder there), a folder
for each layout with the copies' output.txt."""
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
import network_away_test as away                  # noqa: E402  (commands in a network, the program)

ROOT = away.ROOT
SECONDS = 100                                     # a layout, at most
LAN = "203.0.113.%d/26"                           # .0 to .63: the home's network, by cable
AIR = "203.0.113.%d/26"                           # .64 to .127: another one, wireless
ANOTHER = "203.0.113.%d/26"                       # .128 to .191: another home's
ITS_OWN = "169.254.%d.%d/16"                      # what a card gives itself where nobody gives it one
VIRTUAL = "198.51.100.%d/25"                      # .0 to .127: a virtual machine's, inside one PC
PRIVATE = "198.51.100.%d/25"                      # .128 to .255: a VPN's
# a card: the switch it is on (None: nothing is at its other end), its
# address, and whether the system sends what is for far hosts through it
HOST_LAN, CLIENT_LAN = ("lan", LAN % 11, False), ("lan", LAN % 12, False)
HOST_OUT, CLIENT_OUT = ("lan", LAN % 11, True), ("lan", LAN % 12, True)
SAME = (None, VIRTUAL % 1, False)
# two homes, and the VPN that joins their PCs one by one (tunnel): each has an
# address alone in a network of its own there, and a way to the other's
HOST_HOME, CLIENT_HOME = ("lan", LAN % 11, True), ("air", ANOTHER % 140, True)
TUNNEL, TUNNEL_MOST = {"host": "198.51.100.211", "client": "198.51.100.212"}, 1280
# what a PC's own filter does, and a router that keeps broadcasts back
NO_BROADCAST = """table netdev home { chain in { type filter hook ingress device "card0" priority 0;
 ether daddr ff:ff:ff:ff:ff:ff ether type ip drop; }
}"""
FIREWALL = """table ip home { chain in { type filter hook input priority 0; policy drop;
 iifname "lo" accept; ct state established,related accept; }
}"""


class Layout:
    def __init__(self, about, host, client, meets=True, rules=None, settings=None, one_pc=False, tunnel=False):
        self.about, self.cards, self.meets = about, {"host": host, "client": client}, meets
        self.rules, self.settings, self.one_pc, self.tunnel = rules or {}, settings or {}, one_pc, tunnel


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
    "tunnel-host": Layout("the same, and the host's setting names the client",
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
                         [HOST_LAN], None, one_pc=True),
    "two-copies-virtual": Layout("the same on a PC with a virtual machine's card and a VPN",
                                 [SAME, HOST_LAN, (None, PRIVATE % 131, True)], None, one_pc=True),
}


def make_network(layout):
    """The layout's switches and a network for each PC; the holder of each."""
    away.sh("ip link set lo up")
    for switch in ("lan", "air"):
        away.sh("ip link add %s type bridge; ip link set %s up" % (switch, switch))
    holders = {}
    for name, cards in layout.cards.items():
        if cards is None:
            holders[name] = holders["host"]
            continue
        holder = subprocess.Popen(["unshare", "-n", "sh", "-c", "echo; exec cat"], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE)
        holder.stdout.readline()
        holders[name] = holder
        away.sh("ip link set lo up", holder)
        for number, (switch, address, way_out) in enumerate(cards):
            end = "%s-%d" % (name, number)
            away.sh("ip link add %s type veth peer name card%d netns %d; ip link set %s %s up" % (
                end, number, holder.pid, end, "master " + switch if switch else ""))
            away.sh("ip addr add %s brd + dev card%d; ip link set card%d up%s" % (
                address, number, number, "; ip route add default dev card%d" % number if way_out else ""), holder)
        if name in layout.rules:
            away.sh("nft -f - <<'END'\n%s\nEND" % layout.rules[name], holder)
    # a new card takes a moment until its system sends from it
    time.sleep(0.5)
    return holders


def tunnel(holders):
    """A VPN's card in each PC's network and a program that carries what is sent
    into one to the other; the program's process, which ends when it is told to."""
    pid = os.fork()
    if pid:
        return pid
    ends = []
    for name, other in (("host", "client"), ("client", "host")):
        with open("/proc/%d/ns/net" % holders[name].pid) as network:
            os.setns(network.fileno())
        end = os.open("/dev/net/tun", os.O_RDWR)
        fcntl.ioctl(end, 0x400454ca, struct.pack("16sH22x", b"vpn0", 0x1001))      # TUNSETIFF: IFF_TUN and IFF_NO_PI
        away.sh("ip addr add %s/32 dev vpn0; ip link set vpn0 mtu %d up; ip route add %s/32 dev vpn0" % (
            TUNNEL[name], TUNNEL_MOST, TUNNEL[other]))
        ends.append(end)
    while True:
        for end in select.select(ends, [], [])[0]:
            os.write(ends[1 - ends.index(end)], os.read(end, 65536))


def play(args, programs, name, work):
    layout = LAYOUTS[name]
    exchange = os.path.join(work, "exchange")
    os.makedirs(exchange)
    holders = make_network(layout)
    carrier = tunnel(holders) if layout.tunnel else None
    link_test = away.load("online_system_link_test", "system_link_test.py")
    wine, no_randomisation = link_test.wine_command()[:2] if args.on_windows else (None, None)
    copies = []
    try:
        for copy in ("host", "client"):
            folder = os.path.join(work, copy)
            os.makedirs(folder)
            env = {k: v for k, v in os.environ.items()
                   if not k.startswith(("PORT_ONLINE", "PORT_TEST", "HALO2_PORT_")) and k not in ("DISPLAY", "WAYLAND_DISPLAY")}
            env.update(LC_ALL="C", HALO2_PORT_ROOT=os.path.join(folder, "root"), HALO2_PORT_GAMEPADS="0", PORT_ONLINE_TRACE="1")
            env.update(layout.settings.get(copy, {}))
            if args.trace:
                env["PORT_ONLINE_TRACE_PACKETS"] = "1"
            command, more = [programs.get("posix"), copy, exchange, "join"], {}
            if copy in args.on_windows:
                command = [wine, programs["windows"], copy, link_test.windows_path(exchange), "join"]
                env["HALO2_PORT_ROOT"] = link_test.windows_path(env["HALO2_PORT_ROOT"])
                # two copies on one PC are two programs of one Windows
                env.update(WINEDEBUG="-all", WINEPREFIX=os.path.join(args.wine_folder, "host" if layout.one_pc else copy),
                           HALO2_PORT_WINDOWS_SECONDS=str(SECONDS))
                more = {"preexec_fn": no_randomisation}
            with open(os.path.join(folder, "output.txt"), "w") as output:
                copies.append((copy, folder, subprocess.Popen(
                    ["nsenter", "--net=/proc/%d/ns/net" % holders[copy].pid, "--"] + command, cwd=folder, env=env,
                    stdout=output, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, **more)))
        limit = time.monotonic() + SECONDS
        whole, texts = True, {}
        for copy, folder, process in copies:
            try:
                code = process.wait(timeout=max(1, limit - time.monotonic()))
            except subprocess.TimeoutExpired:
                code = "none in time"
                if copy not in args.on_windows:       # a Windows copy ends itself
                    process.terminate()
                    process.wait()
            text = texts[copy] = away.text_of(folder)
            checks = [l for l in text.splitlines() if l.endswith("checks pass")]
            whole = whole and code == 0 and bool(checks)
            shutil.rmtree(os.path.join(folder, "root"), ignore_errors=True)
            if layout.meets and code != 0:
                print("  %s: exit %s; %s" % (copy, code, checks[-1] if checks else "no end: " + text.strip()[-500:]))
                for line in text.splitlines():
                    if line.startswith("FAIL"):
                        print("    " + line)
    finally:
        # Wine's server opens a Windows copy's sockets and outlives it by some seconds: the next layout's
        # copies would be on this one's network. This waits for its own end and stops nothing.
        for name in {"host" if layout.one_pc else copy for copy in args.on_windows}:
            subprocess.run(["wineserver", "-w"], env=dict(os.environ, WINEPREFIX=os.path.join(args.wine_folder, name)), timeout=60)
        if carrier:
            os.kill(carrier, signal.SIGTERM)
            os.waitpid(carrier, 0)
        for holder in set(holders.values()):
            holder.stdin.close()
            holder.wait()
    found = re.search(r"found the session at index \d+ after (\d+) ms", texts["client"])
    joined = re.search(r"the join ended with (\d+) after (\d+) ms", texts["client"])
    print("  %s%s" % ("found after %s ms" % found.group(1) if found else "not found",
                      ", the join ended with %s after %s ms" % joined.groups() if joined else ""))
    for copy, text in texts.items():
        for line in text.splitlines():
            if line.startswith("port online: ") and not re.match(r"port online: +(call|\+?\d)", line):
                print("  %s says: %s" % (copy, line[13:]))
    # apart: the client looked and had nobody on its list
    return whole if layout.meets else not found and "is in the list within 10 s" in texts["client"]


def wine_leaves_out(where, inside):
    """What a copy of a Wine prefix does without: what programs that run in
    it now have in their folders for a moment, and everything that somebody
    has installed there, which is none of a test's business."""
    where, own = os.path.basename(where).lower(), None
    if where == "temp":
        return inside
    if where == "drive_c":
        own = ("windows", "users", "programdata", "program files", "program files (x86)")
    elif where in ("program files", "program files (x86)"):
        own = ("common files", "internet explorer", "windows media player", "windows nt")
    return [name for name in inside if own and name.lower() not in own]


def copy_wine_folder(folder):
    """A copy of the user's Wine prefix in folder, unless it is there."""
    if os.path.exists(os.path.join(folder, "copied")):
        return
    shutil.rmtree(folder, ignore_errors=True)
    shutil.copytree(os.environ.get("WINEPREFIX") or os.path.expanduser("~/.wine"), folder, symlinks=True, ignore=wine_leaves_out)
    open(os.path.join(folder, "copied"), "w").close()


def wine_folders(args):
    """A copy of the Wine prefix for each Windows copy; False with why not."""
    wine, _, why_not = away.load("online_system_link_test", "system_link_test.py").wine_command()
    if not wine:
        print("home network test: Wine cannot be used: %s" % why_not)
        return False
    for name in args.on_windows:
        copy_wine_folder(os.path.join(args.wine_folder, name))
    return True


def build_windows(args, work, source):
    """A test's program for Windows; None when it is not built."""
    def step(name, command, **more):
        p = subprocess.run(command, cwd=ROOT, env=dict(os.environ, LC_ALL="C", LANG="C"), capture_output=True, text=True,
                           errors="replace", **more)
        if p.returncode:
            print("%s: exit %d" % (name, p.returncode))
        return p
    return away.load("online_system_link_test", "system_link_test.py").build_windows_program(
        args.tag, args.jobs, args.reuse, source, work, step)


def build(args, work):
    """The programs, by the system; None when one is not built."""
    programs = {}
    if len(args.on_windows) < 2:
        programs["posix"] = away.build(args, os.path.join(work, "program"), "home network test", "system_link_test.cpp")
    if args.on_windows:
        programs["windows"] = build_windows(args, os.path.join(work, "program-windows"), "system_link_test.cpp")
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
    work = os.path.join(ROOT, "build", "port", args.tag, args.name)
    args.wine_folder = os.path.join(ROOT, "build", "port", args.tag, "home-network-wine")
    if args.built:
        programs, name = json.loads(args.built)
        return 0 if play(args, programs, name, os.path.join(work, name)) else 1
    names = args.only.split(",") if args.only else list(LAYOUTS)
    for name in names:
        if name not in LAYOUTS:
            sys.exit("no such layout: " + name)
    if args.on_windows and not wine_folders(args):
        return 3
    programs = build(args, work)
    if programs is None:
        return 1
    failed = []
    for name in names:
        shutil.rmtree(os.path.join(work, name), ignore_errors=True)
        print("%s: %s" % (name, LAYOUTS[name].about), flush=True)
        good = subprocess.run(["unshare", "-Urnm", sys.executable, os.path.abspath(__file__), "--built",
                               json.dumps([programs, name])] + sys.argv[1:]).returncode == 0
        print("%s: %s" % (name, ("they meet: pass" if LAYOUTS[name].meets else "they do not meet: pass") if good else "FAIL"), flush=True)
        if not good:
            failed.append(name)
    print("home network test: %d of %d layouts pass%s" % (
        len(names) - len(failed), len(names), "; failed: " + ", ".join(failed) if failed else ""))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
