"""The port bases, UDP port checks and loopback settings that run.py uses to run copies of the game together
on one machine."""
import socket

# Add these UDP port numbers to each copy's base. Check availability on all local addresses.
# port/online/online_host.c reserves 1003 plus the base between transport starts when it chooses the base itself.
GAME_PORTS, GAME_PORTS_ADDRESS = range(1000, 1007), "0.0.0.0"
LOOPBACK_BASE_MAX = 65535 - GAME_PORTS[-1]
# The bases that port/play's commands take, and those that port/menus takes. No run reads the two lists.
# tests/runs.py checks them against each other, the commands in the guides and the table in docs/running.md.
# Keep port/play's bases clear of port/menus' bases. When ports are busy, port/menus/runner/port_bases.py
# can move all the bases of one call up together by 10, 20, ... 90.
PLAY_BASES = (47300, 47400, 47500, 47600, 48720, 48820)
OTHER_BASES = (51300, 51500, 51600, 51700, 51800, 51900, 52100, 52200)


def bases_clash(a, b):
    """Whether two copies' bases share a game port."""
    return abs(a - b) <= GAME_PORTS[-1] - GAME_PORTS[0]


def online_loopback(text):
    """The bases of --online-loopback: this copy's first, then the other copies' on the same machine."""
    try:
        bases = [int(x) for x in text.split(",") if x.strip()]
    except ValueError:
        raise SystemExit("run.py: --online-loopback takes port bases, a comma list of numbers")
    if not bases or any(b < 0 or b > LOOPBACK_BASE_MAX for b in bases):
        raise SystemExit("run.py: --online-loopback: each base is 0 to %d" % LOOPBACK_BASE_MAX)
    if len(set(bases)) != len(bases):
        raise SystemExit("run.py: --online-loopback: copies on one machine need bases of their own")
    return bases


def ports_in_use(base, address=GAME_PORTS_ADDRESS):
    """Return the port numbers at this base that a UDP socket cannot bind on address."""
    busy = []
    for port in GAME_PORTS:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            try:
                s.bind((address, base + port))
            except OSError:
                busy.append(base + port)
    return busy


def loopback_env(bases):
    """Return the loopback settings for this copy and the other copies' port bases.
    Broadcasts use this copy's base and up to the first 16 other bases on this machine.
    PORT_ONLINE_BROADCAST, which is not set here, changes the addresses they go to and keeps the same bases."""
    return ["PORT_ONLINE_ADDRESS=127.0.0.1", "PORT_ONLINE_PORT_BASE=%d" % bases[0]] + (
        ["PORT_ONLINE_LINK_BASES=" + ",".join(map(str, bases[1:]))] if bases[1:] else [])
