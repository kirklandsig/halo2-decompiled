"""Reads the running game's memory from outside: a file /proc/PID/mem, opened without a buffer, so that a place read
twice is read twice. A place that cannot be read gives None."""


def read_block(mem, at, size):
    """SIZE bytes at AT, or None."""
    if not at:
        return None
    try:
        mem.seek(at)
        raw = mem.read(size)
    except (OSError, ValueError, OverflowError):
        return None
    return raw if raw is not None and len(raw) == size else None


def read_word(mem, at, size=4):
    """The number in SIZE bytes at AT, without a sign, or None."""
    raw = read_block(mem, at, size)
    return None if raw is None else int.from_bytes(raw, "little")


def signed(value):
    """A 32-bit number that read_word gave, with its sign (the game's NONE is -1)."""
    return value - (1 << 32) if value is not None and value >= 0x80000000 else value


def signed_byte(value):
    """The same for a number of one byte."""
    return value - 0x100 if value is not None and value >= 0x80 else value


def write_memory(pid, at, data):
    """Puts DATA at address AT of the process PID (for the one measurement whose value no menu offers: {variant puts
    ...})."""
    with open("/proc/%d/mem" % pid, "r+b", buffering=0) as mem:
        mem.seek(at)
        mem.write(data)
