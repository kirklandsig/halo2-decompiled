"""Two copies of the game on one machine: the port bases, and port/online's settings for the loopback address."""
import socket

# the game's datagram ports, each added to a copy's base, and the address port/online binds them on
# (port/online/README.md, "Settings")
GAME_PORTS, GAME_PORTS_ADDRESS = range(1000, 1007), "0.0.0.0"
LOOPBACK_BASE_MAX = 65535 - GAME_PORTS[-1]
# the bases that port/play's own runs take (README, "Network port bases"), and those of other folders' runs,
# which these keep clear of
PLAY_BASES = (47300, 47400, 47500, 47600, 48720, 48820)
OTHER_BASES = {51300: "port/menus's single-copy native-network scripts (game ports 52300 to 52306)",
                    51500: "port/menus's join pairs and three-copy lobby (game ports 52500 to 52506)",
                    51600: "port/menus's join pairs and three-copy lobby (game ports 52600 to 52606)",
                    51700: "port/menus's three-copy lobby, its third copy (game ports 52700 to 52706)",
                    52100: "port/menus's map packs, the host's copy (game ports 53100 to 53106)",
                    52200: "port/menus's map packs, the guest's copy (game ports 53200 to 53206)"}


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
    """The ports of a copy's base that another process holds now: a copy that does not get one of them is
    never found by the others."""
    busy = []
    for port in GAME_PORTS:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            try:
                s.bind((address, base + port))
            except OSError:
                busy.append(base + port)
    return busy


def loopback_env(bases):
    """port/online's settings for a copy on the loopback address: nothing it sends leaves the machine, and its
    broadcasts reach the other copies' bases."""
    return ["PORT_ONLINE_ADDRESS=127.0.0.1", "PORT_ONLINE_PORT_BASE=%d" % bases[0]] + (
        ["PORT_ONLINE_LINK_BASES=" + ",".join(map(str, bases[1:]))] if bases[1:] else [])
