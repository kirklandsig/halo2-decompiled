"""The folder one link works in, held by one link.py at a time."""

import errno
import os

TAG_LOCK = "in-use"             # the file in a tag's folder that a link.py holds locked while it works there
HELD = []                       # its descriptor, which the game gets too: one that outlives link.py still plays from there


def hold_tag(out):
    """The tag's folder for this link.py alone, by the system's lock on a file in it, let go when the last program that has it
    open ends: its descriptor; None when another link.py has it; -1 on a system without such a lock."""
    try:
        import fcntl
    except ImportError:
        return -1
    fd = os.open(str(out / TAG_LOCK), os.O_RDWR | os.O_CREAT, 0o644)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError as e:
        os.close(fd)
        return None if e.errno in (errno.EWOULDBLOCK, errno.EACCES) else -1
    return fd
