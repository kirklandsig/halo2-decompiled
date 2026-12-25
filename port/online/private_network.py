"""port/online/private_network.py: networks of a test's own, for the tests that
give each copy a PC of its own. A script starts itself again in a network with
nothing of this machine's in it (start_again), makes one more for each PC
(start), and joins them by cards and switches with the host's own ip command.
Linux with user namespaces, and the ip and nsenter commands. Nothing sent there
can leave the machine."""
import os
import subprocess
import sys


def start_again(script, more, mounts=False):
    """Runs SCRIPT once more, with its options and MORE after them, in a network
    of its own; with MOUNTS it can also mount folders. Its exit status."""
    return subprocess.run(["unshare", "-Urnm" if mounts else "-Urn", sys.executable, os.path.abspath(script)] + sys.argv[1:] + more).returncode


def sh(command, inside=None):
    """Runs a command in this network, or in the one that INSIDE holds."""
    p = subprocess.run((enter(inside) if inside else []) + ["sh", "-ec", command], capture_output=True, text=True)
    if p.returncode:
        sys.exit("private network: %s: %s" % (command, p.stderr.strip()))


def start():
    """A network for one PC. It lives as long as a process is in it: this one,
    its holder, which ends with its standard input."""
    holder = subprocess.Popen(["unshare", "-n", "sh", "-c", "echo; exec cat"], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    holder.stdout.readline()
    sh("ip link set lo up", holder)
    return holder


def enter(holder):
    """What goes in front of a command that is to run in a holder's network.
    nsenter becomes the command, so the process started is the program itself."""
    return ["nsenter", "--net=/proc/%d/ns/net" % holder.pid, "--"]


def end(holders):
    for holder in set(holders):
        holder.stdin.close()
        holder.wait()
