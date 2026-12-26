"""port/online/private_network.py: isolate network tests on one Linux machine.
start_again runs the test in a private network namespace. A test can call
start for each simulated PC and use ip to connect their virtual interfaces.
Requires user namespaces and the unshare, ip and nsenter commands."""
import os
import subprocess
import sys


def start_again(script, more, mounts=False):
    """Rerun script in a private network namespace and return its exit status.
    Append more to the current arguments. Set mounts for a private mount namespace too."""
    return subprocess.run(["unshare", "-Urnm" if mounts else "-Urn", sys.executable, os.path.abspath(script)]
                          + sys.argv[1:] + more).returncode


def sh(command, inside=None):
    """Runs a command in this network, or in the one that INSIDE holds.
    Exits the test if the command fails."""
    p = subprocess.run((enter(inside) if inside else []) + ["sh", "-ec", command], capture_output=True, text=True)
    if p.returncode:
        sys.exit("private network: %s: %s" % (command, p.stderr.strip()))


def start():
    """Create a network namespace for one PC and return its holder process.
    Closing the holder's stdin lets cat exit."""
    holder = subprocess.Popen(["unshare", "-n", "sh", "-c", "echo; exec cat"],
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    holder.stdout.readline()  # Wait for echo to confirm that the process has entered the namespace.
    sh("ip link set lo up", holder)
    return holder


def enter(holder):
    """What goes in front of a command that is to run in a holder's network.
    nsenter becomes the command, so the process started is the program itself."""
    return ["nsenter", "--net=/proc/%d/ns/net" % holder.pid, "--"]


def end(holders):
    """Stop each holder once. Copies on the same simulated PC share a holder."""
    for holder in set(holders):
        holder.stdin.close()
        holder.wait()
