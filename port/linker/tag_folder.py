"""The folder one link works in, held by one link.py at a time where locking works."""

import errno
import os

TAG_LOCK = "in-use"             # the file in a tag's folder that a link.py holds locked while it works there
HELD = []                       # The game inherits the lock descriptor so it can keep the folder locked after link.py exits.


def hold_tag(out):
    """Try to lock the tag folder out without waiting. Return the open descriptor on success, None if the lock is
    taken, or -1 if locking is unavailable or fails for another reason. Opening the lock file can raise OSError.
    The last copy of the descriptor holds the lock."""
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
