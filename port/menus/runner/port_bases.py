"""Choose free network ports for all game copies in one invocation of the menu runner."""
import contextlib
import fcntl
import os
import tempfile

LOOPBACK = "--online-loopback"      # a script's own port base first, then the other copies'
# The bundled scripts use bases at least 100 apart. Each copy uses ports base + 1000 through base + 1006
# (port/play/harness/network.py). Shifts of 10 leave room for all seven ports.
SHIFTS = range(0, 100, 10)


def bases_of(own):
    """The port bases a script's settings OWN name."""
    values = own.get(LOOPBACK)
    return [int(base) for base in values[-1].split(",")] if values else []


def moved(own, shift):
    """A script's settings OWN with its bases moved up by SHIFT."""
    bases = bases_of(own)
    return dict(own, **{LOOPBACK: [",".join(str(base + shift) for base in bases)]}) if bases else own


@contextlib.contextmanager
def free_shift(play, bases):
    """Yield the first shift for which all copies' ports are free, or None.
    Hold a lock on the shift for the block so other runners under this user skip it."""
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
