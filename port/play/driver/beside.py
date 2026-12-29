"""Pass each game sample from port/link.py to the campaign driver.
Reload the driver when its files change, preserving the state of the run."""
import importlib.util
import os
import re
import sys
import traceback

WORDS = ("--script", "--log", "--held", "--opt")
PARTS = ("driver", "planner")               # the packages that drive.py is made of
# Runtime messages for a script line that it has made: elapsed seconds and the line's number (port/runtime/gamepad_script.c).
# The one for a line that still waits has the same beginning.
MADE_RE = re.compile(r"gamepad script: ([0-9.]+) s \(line (\d+)[^)]*\): (?!still waits)")
# and for a line that it cannot read
LEFT_OUT_RE = re.compile(r"gamepad script: .*, (line \d+: .*); left out$")


def split_words(words):
    """The words link.py hands on, each with a value: {"--script": path, "--log": path, "--held": path or None,
    "--opt": [NAME=VALUE...]}."""
    own = {"--held": None, "--opt": []}
    for name, value in zip(words[::2], words[1::2] + [None]):
        if name not in WORDS or value is None:
            raise ValueError("drive.py: not a word of its own with a value: %r" % name)
        if name == "--opt":
            own[name].append(value)
        else:
            own[name] = value
    for name in ("--script", "--log"):
        if name not in own:
            raise ValueError("drive.py: %s is needed" % name)
    return own


def worth_telling(count):
    """Whether the count-th of the same kind goes to the log: the first five do, then every hundredth."""
    return count <= 5 or count % 100 == 0


class Beside:
    """Makes the driver at the first sample, and makes it again, with what the old one knows of the run, when
    one of its files changes."""

    def __init__(self, own, path):
        self.own, self.path = own, path
        self.log = open(own["--log"], "a", buffering=1)
        self.times, self.driver = None, None            # the files' times, and the driver made of them
        # Highest script line number reported, count of rejected lines and count of driver failures.
        self.made, self.left_out, self.failures = None, 0, 0
        self.wanted = None                              # watches to add to the run's
        # the kept script's lines after its hand-over, and how many the run's script has
        self.held, self.lines = [], None
        if own["--held"] and os.path.exists(own["--held"]):
            with open(own["--held"]) as f:
                self.held = f.read().split("\n")[:-1]

    def script(self):
        try:
            with open(self.own["--script"]) as f:
                return f.read()
        except OSError:
            return ""

    def send(self, lines):
        """Appends the lines to the run's script; the number of the last one."""
        if self.lines is None:
            self.lines = self.script().count("\n")
        with open(self.own["--script"], "a") as f:
            f.write("".join(l + "\n" for l in lines))
        self.lines += len(lines)
        return self.lines

    # ---- the driver, and its files as they change

    def files(self):
        """Files watched for changes, including every Python file under driver/ and planner/."""
        folder = os.path.dirname(self.path)
        return [self.path] + sorted(os.path.join(at, name) for part in PARTS
                                    for at, _, names in os.walk(os.path.join(folder, part))
                                    for name in names if name.endswith(".py"))

    def get(self):
        """The driver, made again if a file has changed; the one there was where the new one does not load."""
        try:
            times = [os.stat(path).st_mtime for path in self.files()]
        except OSError:
            return self.driver
        if times != self.times:
            self.times = times
            try:
                self.driver = self.load()
            except Exception:
                self.log.write("beside: drive.py did not load:\n" + traceback.format_exc())
        return self.driver

    def load(self):
        """A driver of the files as they are now, with the old one's state."""
        for name in [name for name in sys.modules if name.split(".")[0] in PARTS]:
            del sys.modules[name]
        spec = importlib.util.spec_from_file_location("play_drive", self.path)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        old = self.driver
        new = mod.Driver(self.send, self.script, self.log.write, old.held if old else self.held,
                         mod.parse_opts(self.own["--opt"]))
        if old:
            new.s, new.sent, self.wanted = old.s, old.sent, tuple(mod.WATCHES)
            # The followers are the other players of a shared campaign, made by beside_me (shared_campaign.py).
            # Carry each one's state over, keeping the new driver's callbacks and watch specifications.
            for was, now in zip(old.followers, new.beside_me() if old.followers else ()):
                now.__dict__.update((k, v) for k, v in vars(was).items() if k in vars(now) and
                                    k not in ("send_lines", "log", "specs"))
        self.log.write("beside: drive.py %s\n" % ("loaded again" if old else "loaded"))
        return new

    # ---- link.py's looks

    def grow(self, view):
        """Adds what the driver wants to watch, and the run does not yet, to the run's watches: those of files loaded
        again, or a later level's own."""
        wanted, self.wanted = self.wanted, None
        if not wanted and self.driver:
            wanted = self.driver.s.pop("watch_more", None)
        if wanted:
            unread = view.watch(*wanted) or ()
            self.log.write("beside: %d watches asked for; not to be read: %d\n" % (len(wanted), len(unread)))

    def steps_made(self, view):
        """Return (script line number, seconds from input start-up) pairs from this sample's runtime messages."""
        steps = [(int(m.group(2)), float(m.group(1))) for m in map(MADE_RE.search, view.errors) if m]
        self.made = max([self.made or 0] + [line for line, _ in steps]) if steps else self.made
        return steps

    def tell_left_out(self, view):
        """Count rejected script lines and log the first five rejections and every hundredth after that."""
        for m in filter(None, map(LEFT_OUT_RE.search, view.errors)):
            self.left_out += 1
            if worth_telling(self.left_out):
                self.log.write("beside: the runtime left out %s (%d so far)\n" % (m.group(1), self.left_out))

    def sample(self, view):
        """Passes the runtime's gamepad steps and the latest game readings to the driver.
        The driver's first five failures and every hundredth go to its log, and the run goes on."""
        steps = self.steps_made(view)
        self.tell_left_out(view)
        try:
            driver = self.get()
            self.grow(view)
            if driver is None or not view.reads:
                return
            driver.made_line, driver.folder, driver.sampler, driver.pid = self.made, \
                    os.path.dirname(self.own["--log"]), view.sampler, view.pid
            driver.steps_made(view.seconds, steps)
            tick, _ = view.scripts or (None, None)
            driver.sample(view.seconds, tick, view.reads, view.scripts)
        except Exception:
            self.failures += 1
            if worth_telling(self.failures):
                self.log.write("beside: the driver failed at %.1f s (%d so far):\n%s" % (
                    view.seconds, self.failures, traceback.format_exc()))
