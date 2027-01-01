"""Run sound tests, read the host stand-ins' recordings and collect the results of each check."""
import array
import os
from pathlib import Path
import re
import subprocess

FRAMES_PER_SECOND = 48000
FRAMES_PER_MS = FRAMES_PER_SECOND // 1000
STEREO_FRAME_BYTES = 4  # two 16-bit samples

# The mixer only copies a block into the queue. Allow for scheduling delays on a busy machine:
# one slow write per hundred, or per thousand in the minute-long test, with at least one allowed.
# A write that reaches LONGEST_WRITE_EVER_US could mean the mixer waits for a stalled host (test_queue.py).
LONGEST_WRITE_US = 20000
LONGEST_WRITE_EVER_US = 500000
# The host targets OUTPUT_RESERVE_US of sound in reserve. A busy machine can delay a thread
# long enough to exhaust that reserve. Allow dry spells shorter than LONGEST_HOLD_UP_US
# if their total for the run is also below HOLD_UPS_TOTAL_US.
OUTPUT_RESERVE_US = 100000
LONGEST_HOLD_UP_US = 200000
HOLD_UPS_TOTAL_US = 1000000
# A stand-in whose clock is the PC's gives its frames their time at 48 kHz to within this.
PACE_SPARE_US = 1
# the stand-ins' word for a dry spell, and the lines left out of plain_calls
DRY = {"alsa": "underrun", "pulse": "dry", "windows": "dry"}
NOT_IN_PLAIN_CALLS = ("underrun", "dry", "recover", "pause", "restart", "late", "pace", "least")


def wrapped_product_modulo(i, step, modulus):
    """Multiply as unsigned 32-bit C integers before taking the remainder."""
    return (i * step & 0xffffffff) % modulus


def numbered(count):
    """Return COUNT stereo frames as bytes. The left sample holds the low 15 bits of the frame
    number and the right sample holds the rest. Numbering starts at zero."""
    samples = array.array("h", bytes(STEREO_FRAME_BYTES * count))
    samples[0::2] = array.array("h", (i & 0x7fff for i in range(count)))
    samples[1::2] = array.array("h", (i >> 15 for i in range(count)))
    return samples.tobytes()


def first_difference(data, wanted):
    """Return the index of the first differing four-byte stereo frame.
    If all shared frames match, return the shorter stream's frame count."""
    size = STEREO_FRAME_BYTES
    shared = min(len(data), len(wanted))
    return next((i // size for i in range(0, shared, size) if data[i:i + size] != wanted[i:i + size]), shared // size)


class OutputRun:
    """A completed run's output and CPU time, plus the stand-ins' recorded frames,
    sound and decoder calls, and speaker queries. Reading the recordings deletes their files."""

    def __init__(self, stdout, stderr, record, cpu_us):
        self.stdout, self.cpu_us = stdout.splitlines(), cpu_us
        # (with a time limit the Windows start-up says once that it calls main)
        self.stderr = [line for line in stderr.splitlines()
                       if line.strip() and not line.startswith("port windows: start-up done")]
        self.data = self.taken(record) or b""
        self.calls = (self.taken(Path(f"{record}.calls")) or b"").decode().splitlines()
        self.decoder = (self.taken(Path(f"{record}.music")) or b"").decode().splitlines()
        asked = self.taken(Path(f"{record}.speakers"))
        self.asked = asked if asked is None else asked.decode().splitlines()

    @staticmethod
    def taken(path):
        """Read and delete the file. Return its bytes, or None if it does not exist."""
        if not path.exists():
            return None
        data = path.read_bytes()
        path.unlink()
        return data

    def numbers(self):
        """The numbers of the numbered frames"""
        if len(self.data) % STEREO_FRAME_BYTES:
            raise ValueError(f"incomplete numbered stereo frame ({len(self.data)} bytes)")
        samples = array.array("h", self.data)
        return [left + (right << 15) for left, right in zip(samples[0::2], samples[1::2])]

    def value(self, key):
        """Return the words after KEY on the first line that starts with KEY and a space, or None if no line matches."""
        line = next((line for line in self.stdout if line.startswith(key + " ")), None)
        return line.split()[1:] if line else None

    def number(self, key):
        return int((self.value(key) or ["0"])[0])

    def spells(self, kind):
        """Return each dry spell as (duration, frames received, time since last write, peak reserve).
        The reserve is the most sound queued after any of the last ten writes. Times are in microseconds."""
        return [tuple(map(int, line.split()[1:5])) for line in self.calls if line.startswith(DRY[kind] + " ")]

    def plain_calls(self):
        return [line for line in self.calls if line.split(" ")[0] not in NOT_IN_PLAIN_CALLS]

    def counts(self, kind):
        """Return (underruns, dropped frames) from the first line that gives them for the output KIND.
        Return (0, 0) without such a line: the output prints none when both are zero."""
        for line in self.stderr:
            match = re.fullmatch(rf"sound: {kind} output: (\d+) underruns, (\d+) frames dropped", line)
            if match:
                return int(match[1]), int(match[2])
        return 0, 0

    @staticmethod
    def no_frame_was_lost(line, kind=r"\w+"):
        """Whether a line tells of underruns that lost no frame, on the output KIND or on any."""
        return re.fullmatch(rf"sound: {kind} output: \d+ underruns, 0 frames dropped", line) is not None

    def has_unexpected_messages(self, kind):
        """Return True for any message except KIND's underrun counts with zero dropped frames."""
        return any(not self.no_frame_was_lost(line, kind) for line in self.stderr)

    def said(self):
        """The stderr lines except underrun reports with no frames dropped"""
        return [line for line in self.stderr if not self.no_frame_was_lost(line)]

    def write_problems(self, a_thousand=False):
        """Return problems with the mixer's write times or a missing or incomplete WRITES line.
        WRITES gives the write count, the longest time and the count over LONGEST_WRITE_US.
        Allow one slow write per hundred, or per thousand if A_THOUSAND is true. Always allow at least one.
        A write that reaches LONGEST_WRITE_EVER_US always fails the check.
        """
        writes = self.value("WRITES")
        if not writes or len(writes) != 3:
            return ["no WRITES line"]
        count, longest, slow = map(int, writes)
        problems = []
        if slow > max(1, count // (1000 if a_thousand else 100)):
            problems.append(f"{slow} of {count} writes over {LONGEST_WRITE_US // 1000} ms")
        if longest >= LONGEST_WRITE_EVER_US:
            problems.append(f"a write took {longest} us")
        return problems

    def write_text(self):
        """The longest write and the number of slow ones in words, for a check's label"""
        count, longest, slow = self.value("WRITES") or ("0", "?", "0")
        return f"longest write {longest} us" + (
            f", {slow} of {count} over {LONGEST_WRITE_US // 1000} ms" if slow != "0" else "")

    def pace_problems(self, devices=1):
        """Return a problem unless each of the run's DEVICES gave its frames their time to within PACE_SPARE_US.
        An empty list means that all of them did."""
        paces = [tuple(map(int, line.split()[1:])) for line in self.calls if line.startswith("pace ")]
        if len(paces) != devices or any(abs(us - frames * 1000000 / FRAMES_PER_SECOND) > PACE_SPARE_US for frames, us in paces):
            return [f"the stand-in's pace (frames, microseconds): {paces[:4]}"]
        return []


def hold_up_problems(spells):
    """Return the problems with dry spells that a busy machine does not explain.
    These are spells of LONGEST_HOLD_UP_US or more, and a total of HOLD_UPS_TOTAL_US or more."""
    problems = []
    long_ones = [spell for spell in spells if spell[0] >= LONGEST_HOLD_UP_US]
    if long_ones:
        problems.append(f"dry spells of {LONGEST_HOLD_UP_US // 1000} ms or more (us, frames, since the write "
                        f"before, in hand): {long_ones[:5]}")
    total_us = sum(spell[0] for spell in spells)
    if total_us >= HOLD_UPS_TOTAL_US:
        problems.append(f"{len(spells)} dry spells, {total_us} us in all: {spells[:5]}")
    return problems


def hold_up_text(spells):
    """Dry spells in words, for a check's label"""
    if not spells:
        return "no gap"
    return (f"{len(spells)} dry spell{'s' if len(spells) > 1 else ''} while the machine held a thread up "
            f"({sum(s[0] for s in spells) // 1000} ms in all, the longest {max(s[0] for s in spells)} us; "
            f"in hand before each {min(s[3] for s in spells) // 1000} to {max(s[3] for s in spells) // 1000} ms)")


class Started:
    """A program that goes on while others are checked, its output in files"""

    def __init__(self, command, folder, name, own, settings, log, drive):
        """Start COMMAND in FOLDER. SETTINGS builds the environment from OWN and the recording paths.
        DRIVE prefixes those paths with 'Z:' under Wine and is empty on Linux."""
        self.command, self.own, self.log = [str(word) for word in command], own, log
        self.record = folder / (name + ".pcm")
        self.paths = [folder / (name + end) for end in (".out", ".err")]
        env = settings(SOUND_STAND_IN_RECORD=f"{drive}{self.record}",
                       MUSIC_STAND_IN_RECORD=f"{drive}{self.record}.music", **own)
        with open(self.paths[0], "wb") as stdout, open(self.paths[1], "wb") as stderr:
            self.process = subprocess.Popen(self.command, cwd=folder, env=env, stdin=subprocess.DEVNULL, stdout=stdout,
                                            stderr=stderr)

    def finish(self):
        """Wait for the program, remove its output files and return its OutputRun.
        Wait without a timeout to avoid killing Wine processes."""
        _, status, usage = os.wait4(self.process.pid, 0)
        code = self.process.returncode = os.waitstatus_to_exitcode(status)
        stdout, stderr = (path.read_text(errors="replace").replace("\r", "") for path in self.paths)
        self.log.write(f"$ {' '.join(self.command)} {self.own}: exit {code}\n{stdout}{stderr}")
        for path in self.paths:
            path.unlink()
        run = OutputRun(stdout, stderr, self.record, int((usage.ru_utime + usage.ru_stime) * 1e6))
        if code or "DONE" not in run.stdout:
            raise RuntimeError(f"{' '.join(self.command)} {self.own} stopped with {code}: " + (stdout + stderr)[-2000:])
        return run


class NotRun(Exception):
    """a part of the test that this PC cannot run, and why"""


class Checks:
    """What one part of the test found"""

    def __init__(self, title):
        self.title, self.not_run, self.again = title, None, []
        self.results = {}       # of each check, by what it asks (key): its line, and whether it passed

    def __call__(self, label, problems=()):
        """A check, which passes without PROBLEMS"""
        self.results[self.key(label)] = label + (": " + "; ".join(problems) if problems else ""), not problems

    def key(self, label):
        """Return the key that matches this check across runs.
        Keep up to two fields separated by ': ' before the first opening parenthesis.
        Append the first parenthesized text that contains no digits.
        Pair the result with the number of earlier checks that give the same text."""
        question, case = ": ".join(label.split("(")[0].split(": ")[:2]), re.search(r"\((\D*?)\)", label)
        asked = question.strip() + (case[1] if case else "")
        return asked, sum(earlier == asked for earlier, _ in self.results)

    @property
    def passed(self):
        return [line for line, good in self.results.values() if good]

    @property
    def failed(self):
        return [line for line, good in self.results.values() if not good]

    def take(self, later, held_up):
        """Merge the results of LATER after the PC delays programs for HELD_UP seconds.
        Keep earlier passes and replace failures that pass in LATER. Add checks that only LATER reaches.
        If LATER ran checks and all passed, also clear earlier failures that have no matching check in LATER.
        This includes an exception that ends the earlier run but does not recur."""
        if later.not_run or not later.results:
            return
        for key, (line, good) in list(self.results.items()):
            if good:
                continue
            result = later.results.get(key)
            passed = result[1] if result is not None else not later.failed
            if passed:
                del self.results[key]
                self.again.append(f"{self.title}: run again after a hold-up of {held_up * 1000:.0f} ms: {line}")
        for key, result in later.results.items():
            self.results.setdefault(key, result)

    def report(self):
        """The part's lines"""
        if self.not_run and not self.failed:
            return [f"{self.title}: not run: {self.not_run}"]
        return self.again + [f"{self.title}: {len(self.passed)} of {len(self.passed) + len(self.failed)} passed "
                             f"({'; '.join(self.passed)})"] + [f"FAIL {self.title}: {label}" for label in self.failed]
