"""The port's Linux program as the watch reads it: its process, its variables' addresses, its end."""
import os
import re
import signal
import subprocess

from runner.press_times import linux_counter
from runner.processes import descendants, end_game, process_start
from runner.screens import MANAGER

# nm uses upper case for global symbols and lower case for local ones.
NM_SYMBOL_TYPES = "BbDdTt"  # B uninitialized data, D initialized data, T executable code.


def symbol_address(image, name=MANAGER):
    """A variable's or a function's address in the run image (nm; link.py replaces a Microsoft name's '@' with an
    unused character), or None."""
    wanted = re.compile(r"^\??%s(?:$|[^\w])" % re.escape(name))
    for address, symbol in image_symbols(image):
        if wanted.match(symbol):
            return address
    return None


def image_symbols(image):
    """Return (address, name) pairs for the image's variables and functions.
    Cache the result of nm so all lookups share it until the image changes."""
    try:
        now = os.stat(image)
        path, key = os.path.abspath(image), (now.st_mtime_ns, now.st_size, now.st_ino)
        kept = IMAGE_SYMBOLS.get(path)
        if kept is not None and kept[0] == key:
            return kept[1]
        out = subprocess.run(["nm", image], capture_output=True, text=True, errors="replace").stdout
    except OSError:
        return []
    found = [(int(parts[0], 16), parts[2]) for parts in map(str.split, out.splitlines())
             if len(parts) == 3 and parts[1] in NM_SYMBOL_TYPES]
    if found:
        # one entry an image, set whole: --parallel's threads read several
        IMAGE_SYMBOLS[path] = (key, found)
    return found


IMAGE_SYMBOLS = {}    # absolute path -> ((modification time in ns, size, inode), symbols)


def find_game(pid, image):
    """Return the first descendant PID running IMAGE, or None."""
    real = os.path.realpath(image)
    for p in descendants(pid):
        try:
            if os.path.realpath("/proc/%d/exe" % p) == real:
                return p
        except OSError:
            continue
    return None


class LinuxProgram:
    """Finds and controls the Linux game process for the watch.
    WindowsProgram has the same methods for the Windows program, so some have little to do here (close).
    Addresses are those of the executable's symbols. The watch counts seconds from the process's start if known.
    counter gives the address and struct format of the count of frames presented, or None.
    end asks port/link.py to stop and write its report, or sends SIGTERM to the game if its parent differs."""

    def __init__(self, image):
        self.image = image

    def find(self, pid):
        return find_game(pid, self.image)

    def address(self, name):
        return symbol_address(self.image, name)

    def counter(self, folder):
        return linux_counter(self.image, folder)

    def started(self, game):
        return process_start(game)

    def end(self, game):
        end_game(game)

    def stop(self, game):
        """Ends the program at once and without a word, as a machine whose power goes."""
        try:
            os.kill(game, signal.SIGKILL)
        except OSError:
            pass

    def close(self):
        pass
