"""port/winplay/player/view_keeper.py: which reads of the camera are the player's own view.

The renderer sometimes shows a second view far from the player. Treat a distant camera point as provisional.
If successive distant points stay close to their predecessors, accept the whole sequence as a camera cut."""

from winplay.geometry import distance
from winplay.watched import WATCH_IDLE

VIEW_FAR = 10.0                     # distance from the last accepted point that starts a possible cut
VIEW_CONFIRM, VIEW_AGREE = 4, 1.0   # points needed to confirm a cut, and distance limit between successive points


class ViewKeeper:
    """CAMERA: the columns of the camera's point and direction in a read."""

    def __init__(self, camera=(0, 1)):
        self.camera = camera
        self.kept = []          # per read: True (kept), False (dropped) or None (the camera not read, or idle)
        self.last = None        # the newest kept point
        self.pending = []       # indices of far reads awaiting confirmation, ignoring missing and idle samples
        self.dropped = 0

    def update(self, samples):
        """Decides which new camera samples show the player's own view.
        Takes the full sample history and revises earlier decisions if a camera cut is confirmed."""
        p_col, d_col = self.camera
        for i in range(len(self.kept), len(samples)):
            p, d = samples[i][1][p_col], samples[i][1][d_col]
            if p is None or d is None or [p, d] == list(WATCH_IDLE):
                self.kept.append(None)
                continue
            if self.last is None or distance(p, self.last) < VIEW_FAR:
                self.kept.append(True)
                self.last, self.pending = p, []
                continue
            if self.pending and distance(p, samples[self.pending[-1]][1][p_col]) >= VIEW_AGREE:
                self.pending = []
            self.pending.append(i)
            self.kept.append(False)
            self.dropped += 1
            if len(self.pending) >= VIEW_CONFIRM:
                for j in self.pending:
                    self.kept[j] = True
                self.dropped -= len(self.pending)
                self.last, self.pending = p, []

    def ok(self, index):
        """Whether the read of this number is the player's own view."""
        return index < len(self.kept) and self.kept[index] is True
