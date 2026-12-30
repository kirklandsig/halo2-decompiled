#!/usr/bin/env python3
"""port/online/online_host_test.py: check how copies on one PC choose and
reserve ports. Also check the highest allowed port base, the warnings for busy
ports, for a list with parts that cannot be used and for missing headset
devices, and the bases that the checks of online_native_test.cpp take.

Start at main(). It builds online_host_test.c, a program that plays one copy,
and runs every check with it.

The test sends no packets. It runs in a private Linux network namespace
so other programs on the PC cannot occupy its ports.

    python3 port/online/online_host_test.py
"""
import contextlib
import os
import socket
import subprocess
import sys

import build_test
import test_settings

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(ROOT, "build", "port", "online-host")
PROGRAM = os.path.join(OUT, "online_host_test")
FIRST_GAME_PORT, LAST_GAME_PORT = 1000, 1006
HIGHEST_BASE = 65535 - LAST_GAME_PORT
BASE_SAMPLE_COUNT = 40  # Number of bases printed by bases() in online_host_test.c.


@contextlib.contextmanager
def copy(*words, **more):
    """Start online_host_test.c with command arguments and extra settings.
    Normally it prints its base, waits for a newline to bind the ports,
    prints 'bound' and waits for another newline to exit. With 'again'
    it retries until it binds the ports, printing 'refused' after 30
    failures and the base on success. It then waits for a newline to exit."""
    with subprocess.Popen([PROGRAM, *words], cwd=OUT, env=test_settings.fresh(PORT_ONLINE_ADDRESS="127.0.0.1", **more),
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True) as process:
        try:
            yield process
        finally:
            if process.poll() is None:
                process.kill()


def copies(count):
    """Check that count copies, started one after the other, choose the bases
    30000, 30100 and so on, and that each binds its ports. When the first is
    killed, a new copy must get its place at once. With four copies, a fifth
    must be refused. Return True if all of this holds."""
    with contextlib.ExitStack() as stack:
        # Let each finish choosing before the next starts. Without a claim
        # they all find the very same ports free, whatever the scheduling.
        players, bases = [], []
        for _ in range(count):
            player = stack.enter_context(copy())
            players.append(player)
            bases.append(int(player.stdout.readline()))
        print("%d copies chose %s" % (count, bases), flush=True)
        # With all four claimed but no game socket open yet, even the
        # fallback to the default base must leave the first copy alone.
        if count == 4:
            with copy() as extra:
                output, errors = extra.communicate("\n\n")
                refused = extra.returncode == 1 and "cannot bind" in errors and "bound" not in output
        for player in players:
            player.stdin.write("\n")
            player.stdin.flush()
        bound = [player.stdout.readline().strip() for player in players]
        if bound != ["bound"] * count:
            for player, result in zip(players, bound):
                if not result:
                    print(player.stderr.read().strip())
            return False
        if bases != [30000 + i * 100 for i in range(count)] or (count == 4 and not refused):
            return False
        # No cleanup by the first copy. Its place is free immediately,
        # while the other copies still have all their ports.
        players[0].kill()
        players[0].wait()
        with copy() as replacement:
            if replacement.communicate("\n\n") != ("30000\nbound\n", "") or replacement.returncode:
                return False
        for player in players[1:]:
            player.communicate("\n")
            if player.returncode:
                return False
        return True


def holds(port):
    """Return a UDP socket that holds the port until the caller closes it."""
    other = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        other.bind(("", port))
    except OSError:
        other.close()
        raise
    return other


def said(player, base):
    """Return the copy's remaining stderr lines in order once it reports the
    expected base, replacing known messages with short labels. Return None
    if it reports the wrong base."""
    if player.stdout.readline() != "%d\n" % base:
        return None
    lines = player.communicate("\n")[1].splitlines()
    kinds = {"cannot bind the game's port": "refused",
             " came free: this copy takes ": "free",
             "another program on this PC": "passed over"}
    return [next((kind for words, kind in kinds.items() if words in line), line) for line in lines]


def refused_once():
    """A copy whose ports are taken: one warning while it retries, a line
    when a port comes free and another warning if the next is taken."""
    good = []
    # every set is taken, and then the third is not
    claim_port = 1003  # Each copy holds this port plus its base to reserve the set.
    others = [holds(30000 + 100 * k + claim_port) for k in range(4)]
    with copy("again") as player:
        waited = player.stdout.readline() == "refused\n"
        others[2].close()
        good.append(waited and said(player, 30200) == ["refused", "free"])
    for other in others:
        other.close()
    # the setting's own set: two of its ports, one after the other
    first, second = holds(31000), holds(31006)
    with copy("again", PORT_ONLINE_PORT_BASE="30000") as player:
        waited = player.stdout.readline() == "refused\n"
        first.close()
        lines = player.stderr.readline(), player.stderr.readline(), player.stderr.readline()
        waited = waited and "port 31000)" in lines[0] and "came free" in lines[1] and "port 31006)" in lines[2]
        second.close()
        good.append(waited and said(player, 30000) == ["free"])
    # nothing is taken: nothing is said
    with copy("again") as player:
        good.append(said(player, 30000) == [])
    for name, passed in zip(("every set taken", "two ports of the setting's set", "all free"), good):
        if not passed:
            print("FAIL: what a copy says while it waits: %s" % name)
    return good


def messages_match(lines, words):
    """Check for exactly one line per expected phrase, in order."""
    return len(lines) == len(words) and all(phrase in line for line, phrase in zip(lines, words))


def last_base():
    """Check that a copy accepts the highest valid port base and warns
    and chooses its own base when the setting is one higher."""
    good = []
    for setting, base, words in ((HIGHEST_BASE, HIGHEST_BASE, []), (HIGHEST_BASE + 1, 30000, ["PORT_ONLINE_PORT_BASE"])):
        with copy(PORT_ONLINE_PORT_BASE=str(setting)) as player:
            output, errors = player.communicate("\n\n")
            lines = errors.splitlines()
            good.append(output == str(base) + "\nbound\n" and messages_match(lines, words))
            if not good[-1]:
                print("FAIL: PORT_ONLINE_PORT_BASE=%s: %r, %r" % (setting, output, errors))
    return good


def check_warnings(settings, words, description, forbidden=None):
    """Return True if the copy prints exactly the expected warnings in order
    and leaves out any forbidden text."""
    with copy(**settings) as player:
        lines = player.communicate("\n\n")[1].splitlines()
    if messages_match(lines, words) and (forbidden is None or forbidden not in "".join(lines)):
        return True
    print("FAIL: %s: %r" % (description, lines))
    return False


def lists_read():
    """The two lists for broadcasts: a copy tells of the parts that it cannot use,
    how many they are and not what stands in them, once, though it reads its
    settings more than once. Nothing is said of a list that is whole."""
    good = []
    for setting, value, words in (("PORT_ONLINE_BROADCAST", "192.0.2.7,192.0.2.8,", []),
                                  ("PORT_ONLINE_BROADCAST", "192.0.2.7 ,\t192.0.2.8\t", []),
                                  ("PORT_ONLINE_BROADCAST", "192.0.2.7, next door,192.0.2.8:31001", ["PORT_ONLINE_BROADCAST: 2 "]),
                                  ("PORT_ONLINE_LINK_BASES", "30100,,30200", []),
                                  ("PORT_ONLINE_LINK_BASES", "30100,seventy,70000,1x", ["PORT_ONLINE_LINK_BASES: 3 "])):
        good.append(check_warnings({setting: value}, words, "%s=%s" % (setting, value), "next door"))
    return good


def headset_ports():
    """PORT_ONLINE_HEADSET: a copy tells once of the parts that it cannot use, and nothing of a list that is whole."""
    good = []
    for ports, words in (("0,3,", []), ("4", ["PORT_ONLINE_HEADSET: 1 "]), ("first,1", ["PORT_ONLINE_HEADSET: 1 "])):
        settings = dict(PORT_ONLINE_HEADSET=ports, PORT_ONLINE_HEADSET_TALK="on")
        good.append(check_warnings(settings, words, "PORT_ONLINE_HEADSET=%s" % ports, "first"))
    return good


def headset_ends():
    """Check for one warning per missing headset device across repeated
    reads of the settings."""
    good = []
    for ends, words in (({}, ["no microphone", "no earpiece"]),
                        ({"PORT_ONLINE_HEADSET_EARPIECE": "heard.wav"}, ["no microphone"])):
        settings = dict(PORT_ONLINE_HEADSET="0", **ends)
        good.append(check_warnings(settings, words, "a headset with %s" % (ends or "neither end")))
    return good


def free_bases():
    """Check the bases that online_host_test.c prints for the word "bases".
    They come from port_test_free_base, which online_native_test.cpp's checks use.
    Few ports are free here, and another program holds one. No base may include
    that port. Two bases in a row are for two copies, so they may share no port.
    Return the two results in a list."""
    subprocess.run(["ip", "link", "set", "lo", "up"], check=True)
    with open("/proc/sys/net/ipv4/ip_local_port_range", "w") as ports:
        ports.write("40000 40030")
    held_port = 40015
    with holds(held_port):
        output = subprocess.run([PROGRAM, "bases"], cwd=OUT, capture_output=True, text=True).stdout
    bases = [int(line) for line in output.split()]
    avoids_held_port = len(bases) == BASE_SAMPLE_COUNT and not any(
        base + FIRST_GAME_PORT <= held_port <= base + LAST_GAME_PORT for base in bases)
    separate = all(abs(one - other) > LAST_GAME_PORT - FIRST_GAME_PORT for one, other in zip(bases, bases[1:]))
    good = [avoids_held_port, separate]
    for name, passed in zip(("a port that another program holds", "two that share a port"), good):
        if not passed:
            print("FAIL: the bases for a test: %s: %s" % (name, bases))
    return good


def main():
    if sys.argv[1:] != ["--alone"]:
        # Discard unexpected arguments. Forwarding them would restart the test indefinitely.
        return subprocess.run(["unshare", "-Urn", sys.executable, os.path.abspath(__file__), "--alone"]).returncode
    test_settings.own(os.path.join(OUT, "root"))
    sources = build_test.HOST_SOURCES + ("online_host_test.c",)
    subprocess.run(build_test.RUNTIME_CC + [build_test.NATIVE_FLAG, "-pthread"] +
                   [os.path.join(HERE, name) for name in sources] +
                   [build_test.RUNTIME_FAULTS, "-Wl,--wrap=" + build_test.TEST_CLOCK, "-o", PROGRAM, "-lm", "-ldl"],
                   cwd=ROOT, check=True)
    passed = [copies(count) for count in (2, 3, 4)]
    message = "port online: another program on this PC has the ports 31000 to 31006; this copy takes 31100 to 31106\n"
    for port in range(31000, 31007):
        with holds(port), copy() as player:
            good = player.communicate("\n\n") == ("30100\nbound\n", message) and not player.returncode
            if not good:
                print("FAIL: another program has port %d" % port)
            passed.append(good)
    passed += refused_once() + last_base() + lists_read() + headset_ports() + headset_ends()
    passed += free_bases()      # the last: it changes which ports are free
    print("one PC: %d of %d checks pass" % (sum(passed), len(passed)))
    return 0 if all(passed) else 1


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
