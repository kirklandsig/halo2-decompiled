"""Direct the automated player from the first look test through the later levels, or resume a saved game.

ViewAnswer.poll() starts with the look tests (look_tests.py). The player then walks a spiral (spiral.py)
until it nears a control. The device answer (device.py) approaches and uses the control.
The volume answer (volume.py) walks into a trigger volume. When it detects another level,
the level answer (level.py) takes over.

For a saved game, play_resumed() waits for the opening script and the level to load.
It then runs the level answer alone."""

import collections

from winplay.memory import told_fault
from winplay.pad_scripts import STEP_READ_TICKS, step_in_ticks
from winplay.player.common import DEVICE_FLAG, VOLUME_COUNT_SPEC
from winplay.player.look_tests import LookTests
from winplay.player.reverts import Reverts
from winplay.player.saves import GAME_TICKS_PER_SECOND
from winplay.player.spiral import Spiral
from winplay.player.view_keeper import ViewKeeper

ANSWER_LINE = 100000            # the answer numbers its steps from the next line on; the follow pad uses the script's lines
ANSWER_ROW_KEYS = ("run second", "phase", "what", "stick", "answered", "way", "up-down change", "moved", "turned")
RESUME_OTHER = 5.0              # a run from a save begins in a level that is not the way file's once it has been there so long

# a read of the camera: the run's second, where the player looks from, and the way it looks
ViewRead = collections.namedtuple("ViewRead", "second point direction")


def release_sticks():
    """Return the steps to centre the move stick and then the look stick."""
    return [("stick", ["left", "0", "0"]), ("stick", ["right", "0", "0"])]


class ViewAnswer(LookTests, Spiral, Reverts):
    """Polled with each of the run's reads; plays its steps on the pad."""

    def __init__(self, start, pace=1.0, camera=(0, 1), device=None, counts=None):
        self.start = start          # the pad's second at which it begins
        self.pace = pace            # scales the times of the look tests and the spiral; a test's runs are short
        self.camera = camera        # where the camera's point and direction are in a read
        self.counts = counts        # where the counts of the look tests are in a read
        self.device = device        # the device.DeviceAnswer that takes over from the spiral near the control, or None
        self.volume = None          # the volume.VolumeAnswer after it
        self.level = None           # the level.LevelAnswer after that
        self.resume = None          # --saves-from: the count of trigger volumes that the first way file names
        self.menu_count = None      # the first such count read: the menus' own
        self.resume_other = None    # [count, run second first read] of another level there
        self.keeper = ViewKeeper(camera)
        if device is not None:
            device.keeper = self.keeper
        self.frame_time = 0.0       # the average time per frame over the newest frames, set by the run's loop
        self.rows, self.notes = [], {}  # the report's rows; each of its lines in the script: what the step was for
        self.line = ANSWER_LINE
        self.begin_tests("waiting", 0.0)
        for part in (LookTests, Spiral, Reverts):
            part.fresh(self)

    def begin_tests(self, phase, second):
        """Go to PHASE with no look test answered, no push out and no walk made.
        Used at the start and after a set back. The next push may come from run second SECOND on."""
        self.phase = phase          # waiting, look, try, walk, device or level
                                    # device also runs the volume and level answers. A saved game uses level directly.
        self.answers = 0            # look tests answered
        self.inverted = False       # the stick's way against the view's, as the last answer showed
        self.push, self.next_at = None, second  # the push that is out; when the next may come
        self.walked_at = None       # when the player first walked

    # ---- what the camera shows, and the steps

    def window(self, samples, a, b):
        """The camera's reads of the player's view from run second A to B: [ViewRead]."""
        p, d = self.camera
        self.keeper.update(samples)
        return [ViewRead(s, v[p], v[d]) for i, (s, v) in enumerate(samples) if a <= s <= b and self.keeper.ok(i)]

    def newest(self, samples, after=None):
        """The newest read of the player's own view as a ViewRead, not older than AFTER, or None."""
        p, d = self.camera
        self.keeper.update(samples)
        for i in range(len(samples) - 1, -1, -1):
            s, v = samples[i]
            if after is not None and s < after:
                return None
            if self.keeper.ok(i):
                return ViewRead(s, v[p], v[d])
        return None

    def _step(self, pad, now, steps, note):
        """STEPS [(action, words[, time])] sent now; "+3r" means three reads after the step before, counted in ticks
        on fast frames. Returns their lines."""
        got = []
        if 0.0 < self.frame_time < STEP_READ_TICKS / GAME_TICKS_PER_SECOND:
            steps = [step_in_ticks(step) for step in steps]
        for step in steps:
            self.line += 1
            action, words, *time = step
            got.append((self.line, action, words, note, *time[:1]))
        lines = pad.play(now, got)
        self.notes.update(dict.fromkeys(lines, note))
        return lines

    # ---- one look

    def poll(self, pad, now, second, samples):
        if not pad.ready:
            return
        if self.resume is not None:
            self.play_resumed(pad, now, second, samples)
            return
        if self.note_revert(pad, now, second, samples):
            return
        if self.device and self.phase == "walk" and self.device.near(samples, second):
            self._step(pad, now, release_sticks(),
                       "the spiral stops near flag %d: the device answer" % DEVICE_FLAG)
            self.push, self.phase = None, "device"
            self.device.enter(second)
        if self.phase == "device":
            self.play_device(pad, now, second, samples)
            return
        if self.phase == "walk":
            self.spiral(pad, now, second, samples)
            return
        self.note_counts(samples)
        if self.phase == "waiting":
            if pad.second(now) < self.start:
                return
            self.phase, self.next_at = "look", second
        self.answer_tests(pad, now, second, samples)

    def play_device(self, pad, now, second, samples):
        """The device answer has the player, and those after it once it is done."""
        device, volume, level = self.device, self.volume, self.level
        device.poll(self, pad, now, second, samples)
        if device.state in ("gave up", "not a control"):
            self.phase, self.next_at = "walk", second
            if device.state == "gave up":
                device.state = "waiting"
        elif device.state == "done" and volume is not None:
            self.play_after(volume, "volume", pad, now, second, samples)
            if level is not None and volume.state == "another level" and volume.problem is None:
                self.play_after(level, "level", pad, now, second, samples)

    def play_after(self, answer, name, pad, now, second, samples):
        """One look by an answer that came after this one. A fault of its own ends it, not the run, and the report has it."""
        if answer.problem is not None:
            return
        answer.keeper = self.keeper
        try:
            answer.poll(self, pad, now, second, samples)
        except Exception as e:
            answer.problem = "the %s answer stopped at run second %.0f: %s" % (name, second, told_fault(e))

    def play_resumed(self, pad, now, second, samples):
        """Play a run from a kept save: nothing until the first script is over and the level is there, then the level answer
        alone. The level is known by its count of trigger volumes. A level that is not the way file's is accepted once it
        has been there for RESUME_OTHER seconds. ways_here() then takes up the way file for it, if there is one."""
        level = self.level
        if self.phase == "waiting":
            count = level.watch_value(VOLUME_COUNT_SPEC)
            if self.menu_count is None:
                self.menu_count = count
            if pad.second(now) < self.start:
                return
            if count != self.resume:
                if not count or count == self.menu_count:
                    self.resume_other = None
                    return
                other, since = self.resume_other or (None, None)
                if other != count:
                    _, since = self.resume_other = (count, second)
                if second - since < RESUME_OTHER:
                    return
                level.ways_here(count)
            self.phase = "level"
            level.begin_resumed(second)
        self.play_after(level, "level", pad, now, second, samples)

    def summary(self):
        def told(answer):
            return dict(answer.summary(), rows=answer.rows) if answer else None

        def count(phase):
            return sum(1 for r in self.rows if r["phase"] == phase)
        return {"phase at the end": self.phase, "look answers": self.answers,
                "look pushes": sum(1 for r in self.rows if r["phase"] == "look" and r.get("stick") is not None),
                "passes": self.passes, "branch": self.branch, "second-view reads dropped": self.keeper.dropped,
                "walk tries": count("try"),
                "walks from run second": self.walked_at, "spiral walks": count("walk"),
                "inverted at the end": self.inverted, "rows": self.rows,
                "reverts": self.reverts if self.revert_cols is not None else None, "reverts off": self.revert_off,
                "device": told(self.device), "volume": told(self.volume),
                "level": told(self.level)}
