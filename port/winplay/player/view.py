"""port/winplay/player/view.py: the first level played, answered from the camera: its look tests, then the walks.

It opens with tests of the player's look (look_counts.py by the level's counts of them, or look_camera.py by the camera
alone). After them the player walks a spiral until it is near a control, which the device answer (device.py) goes to and
uses; then the guide is followed (guide.py) or a trigger volume walked into (volume.py). Once the volume answer has seen
another level, the level answer (level.py) plays on from there."""

from winplay.memory import told_fault
from winplay.pad_scripts import STEP_READ_TICKS, step_in_ticks
from winplay.player.common import DEVICE_FLAG, VOLUME_COUNT_SPEC
from winplay.player.look_camera import LookByCamera
from winplay.player.look_counts import LookByCounts
from winplay.player.reverts import Reverts
from winplay.player.view_keeper import ViewKeeper

ANSWER_LINE = 100000            # the answer numbers its steps from the next line on; the follow pad uses the script's lines
ANSWER_ROW_KEYS = ("run second", "phase", "what", "stick", "answered", "way", "up-down change", "moved", "turned",
                   "quiet before")
RESUME_OTHER = 5.0              # a run from a save begins in a level that is not the way file's once it has been there so long


class ViewAnswer(LookByCounts, LookByCamera, Reverts):
    """Polled with each of the run's reads; plays its steps on the pad."""

    def __init__(self, start, pace=1.0, camera=(0, 1), device=None, counts=None):
        self.start = start          # the pad's second at which it begins
        self.pace = pace            # scales the times of the look tests and the spiral; a test's runs are short
        self.camera = camera        # where the camera's point and direction are in a read
        self.counts = counts        # where the counts of the look tests are in a read, or None: by the camera
        self.device = device        # the device.DeviceAnswer that takes over from the spiral near the control, or None
        self.follow = None          # the guide.FollowAnswer after it,
        self.volume = None          # or the volume.VolumeAnswer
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
        for part in (LookByCounts, LookByCamera, Reverts):
            part.fresh(self)

    def begin_tests(self, phase, second):
        """From the first look test on, at the start and after a set back."""
        self.phase = phase          # waiting, look, try, walk, device, level
        self.answers = 0            # look tests answered
        self.inverted = False       # the stick's way against the view's, as the last answer showed
        self.evidence = False       # whether a push has shown the stick's way
        self.view_seen = False      # whether a push has tilted the view, its point still: the player's own view
        self.push, self.next_at = None, second  # the push that is out; when the next may come
        self.walked_at = None       # when the player first walked

    # ---- what the camera shows, and the steps

    def window(self, samples, a, b):
        """The camera's reads of the player's view from run second A to B: [(second, point, direction)]."""
        p, d = self.camera
        self.keeper.update(samples)
        return [(s, v[p], v[d]) for i, (s, v) in enumerate(samples) if a <= s <= b and self.keeper.ok(i)]

    def newest(self, samples, after=None):
        """The newest such read, not older than AFTER, or None."""
        p, d = self.camera
        self.keeper.update(samples)
        for i in range(len(samples) - 1, -1, -1):
            s, v = samples[i]
            if after is not None and s < after:
                return None
            if self.keeper.ok(i):
                return s, v[p], v[d]
        return None

    def _step(self, pad, now, steps, note):
        """STEPS [(action, words[, time])] sent now; "+3r" means three reads after the step before, counted in ticks
        on fast frames. Returns their lines."""
        got = []
        if 0.0 < self.frame_time < STEP_READ_TICKS / 30.0:
            steps = [step_in_ticks(step) for step in steps]
        for step in steps:
            self.line += 1
            got.append((self.line, step[0], step[1], note) + tuple(step[2:3]))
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
            self._step(pad, now, [("stick", ["left", "0", "0"]), ("stick", ["right", "0", "0"])],
                       "the spiral stops near flag %d: the device answer" % DEVICE_FLAG)
            self.push, self.phase = None, "device"
            self.device.enter(second)
        if self.phase == "device":
            self.play_device(pad, now, second, samples)
            return
        if self.counts is not None:
            self.note_counts(samples)
        if self.phase == "waiting":
            if pad.second(now) < self.start:
                return
            self.phase, self.next_at = "look", second
        if self.counts is not None and self.phase in ("look", "try"):
            self.by_counts(pad, now, second, samples)
        else:
            self.by_camera(pad, now, second, samples)

    def play_device(self, pad, now, second, samples):
        """The device answer has the player, and those after it once it is done."""
        device, after, level = self.device, self.follow or self.volume, self.level
        device.poll(self, pad, now, second, samples)
        if device.state in ("gave up", "not a control"):
            self.phase, self.next_at = "walk", second
            if device.state == "gave up":
                device.state = "waiting"
        elif device.state == "done" and after is not None:
            self.play_after(after, "volume" if after is self.volume else "follow", pad, now, second, samples)
            if after is self.volume and level is not None and after.state == "another level" and after.problem is None:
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
        """A run from a kept save: nothing until the first script is over and the level is there, then the level answer
        alone."""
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
                if self.resume_other is None or self.resume_other[0] != count:
                    self.resume_other = [count, second]
                if second - self.resume_other[1] < RESUME_OTHER:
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
                "look by": "counts" if self.counts is not None else "camera", "passes": self.passes,
                "branch": self.branch, "second-view reads dropped": self.keeper.dropped,
                "skip presses": self.skips if self.skip else None, "walk tries": count("try"),
                "walks from run second": self.walked_at, "spiral walks": count("walk"),
                "inverted at the end": self.inverted, "rows": self.rows,
                "reverts": self.reverts if self.revert_cols is not None else None, "reverts off": self.revert_off,
                "device": told(self.device), "follow": told(self.follow), "volume": told(self.volume),
                "level": told(self.level)}
