"""Free network ports for the copies of a call: two people's runs on one PC must not meet on the same ones."""
import contextlib
import fcntl
import os
import tempfile

LOOPBACK = "--online-loopback"      # a script's own port base first, then the other copies'
# The scripts' bases lie 100 apart and a copy uses seven ports from its base on (port/play/harness/network.py), so all
# bases of a call can move up together by one of these and meet none of another call's.
SHIFTS = range(0, 100, 10)


def bases_of(own):
    """The port bases a script's settings OWN name."""
    return [int(base) for text in own.get(LOOPBACK, [])[-1:] for base in text.split(",")]


def moved(own, shift):
    """A script's settings OWN with its bases moved up by SHIFT."""
    bases = bases_of(own)
    return dict(own, **{LOOPBACK: [",".join(str(base + shift) for base in bases)]}) if bases else own


@contextlib.contextmanager
def free_shift(play, bases):
    """While the block runs, one of SHIFTS that no other runner on this PC takes and that moves BASES to ports nobody
    uses; None where there is none. (A runner that is gone has given its own back.)"""
    for shift in SHIFTS:
        with open(os.path.join(tempfile.gettempdir(), "halo2-port-menus-%d-ports-%d" % (os.getuid(), shift)), "w") as f:
            try:
                fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except OSError:
                continue
            if not any(play.network.ports_in_use(base + shift) for base in bases):
                yield shift
                return
    yield None
