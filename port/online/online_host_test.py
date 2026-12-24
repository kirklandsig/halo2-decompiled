#!/usr/bin/env python3
"""port/online/online_host_test.py: two to four copies on one PC, each
stopped between choosing its ports and binding them. Nothing is sent.
For a network with all four ranges free:

    unshare -Urn python3 port/online/online_host_test.py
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


@contextlib.contextmanager
def copy():
    with subprocess.Popen([PROGRAM], cwd=OUT, env=test_settings.fresh(PORT_ONLINE_ADDRESS="127.0.0.1"),
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True) as process:
        try:
            yield process
        finally:
            if process.poll() is None:
                process.kill()


def copies(count):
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


def main():
    test_settings.own(os.path.join(OUT, "root"))
    sources = build_test.PORT_HOST_SOURCES + ("online_host_test.c",)
    subprocess.run(build_test.RUNTIME_CC + [build_test.NATIVE_FLAG, "-pthread"] +
                   [os.path.join(HERE, name) for name in sources] +
                   [build_test.RUNTIME_FAULTS, "-o", PROGRAM, "-lm", "-ldl"], cwd=ROOT, check=True)
    passed = [copies(count) for count in (2, 3, 4)]
    message = "port online: another program on this PC has the ports 31000 to 31006; this copy takes 31100 to 31106\n"
    for port in range(31000, 31007):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as other:
            other.bind(("", port))
            with copy() as player:
                good = player.communicate("\n\n") == ("30100\nbound\n", message) and not player.returncode
                if not good:
                    print("FAIL: another program has port %d" % port)
                passed.append(good)
    print("one PC: %d of %d checks pass" % (sum(passed), len(passed)))
    return 0 if all(passed) else 1


if __name__ == "__main__":
    sys.exit(main())
