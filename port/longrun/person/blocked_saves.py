"""Test campaign saves when a folder restricts writes, the disk fills or the program dies during a save."""

import time

from person import screens
from person.hands import GaveUp
from rules.saves import judge_left, saves, seconds_until_old_enough
from rules.troubles import drives_said, judge_folder, judge_found

BLOCKED = {"folder-full": "full", "folder-no-new": "taking no new file", "folder-closed": "closed",
           "folder-marked": "marked against writing"}


def resume_tick(place):
    """Return the tick from a (map key, tick) pair, or None if there is no resume point."""
    return place and place[1]


class BlockedSaves:
    def test_blocked_folder(self, kept):
        """Save a level, resume it and try to save again with the folder restricted.
        Change the settings under the same restriction. Restore access and check where the campaign resumes."""
        yield from self.begin(kept)
        yield from self.some_level(kept)
        yield from self.leave_level(kept)               # a whole save, with room for it
        self.note("KEPT with room: %s" % (kept.place,))
        yield from self.some_level(kept)
        before, _ = saves(self.run.drives)
        self.run.block(True)
        self.note("the folder is %s from here" % BLOCKED[self.run.case])
        yield from self.quit_blocked()
        if self.run.case in ("folder-no-new", "folder-marked"):
            # The existing save can be written over, and the runtime takes a mark off the files it writes.
            self.keep_place(kept)
        self.run.told.append("left with the folder %s: the game shows %s" % (BLOCKED[self.run.case], self.game.seen()))
        self.measure_at("after the save in the blocked folder")
        yield from self.settings_blocked()
        if self.run.case == "folder-marked" and saves(self.run.drives)[0] == before:
            self.fault("no save was written while the files were marked")
        self.run.block(False)
        self.note("the folder takes files again")
        yield from self.to_menu()
        yield from self.after_blocked(kept)
        yield from self.close_the_window()

    def play_level(self):
        """Wait for play to start, skip scenes and walk for twelve seconds without firing."""
        yield from self.in_level()
        yield from self.played()
        yield from self.walk(12, [1], fire=False)

    def some_level(self, kept):
        """Start or resume the campaign, then play the level for twelve seconds."""
        yield from self.to_level(kept)
        yield from self.play_level()

    def settings_blocked(self):
        """Change the look speed while the folder restrictions apply and record what the game shows."""
        yield from self.to_menu()
        yield from self.to_controller()
        yield from self.new_look_speed()
        yield from self.start_profile_save()
        yield from self.wait(6)
        self.run.told.append("settings saved there: the game shows %s" % self.game.seen())
        self.measure_at("settings changed with the folder blocked")

    def after_blocked(self, kept):
        """Check where the campaign resumes after access returns and whether the port gives the required warning.
        If the campaign resumes, save again and check for unfinished saves."""
        found = yield from self.goes_on()
        self.run.told.append("gone on with after it at tick %s, the whole save's %s" % (
            resume_tick(found), resume_tick(kept.place)))
        self.run.told.append("the port told the player %s" % (
            "why" if drives_said(self.run.lines()) else "nothing: every write had its room in the file that was there"))
        for fault in judge_folder(self.run.case, kept.place, found, self.run.lines()):
            self.fault(fault)
        if found:
            yield from self.wait(5)
            yield from self.quit_campaign()
            for fault in judge_left(saves(self.run.inside(self.run.drives))[1]):
                self.fault(fault)

    def goes_on(self):
        """Try to resume the campaign from the first row of the campaign menu.
        Return (map key, tick) at the first nonzero campaign tick observed, or None if the wait times out."""
        # Let judge_folder or judge_found check the resumed position against the last complete save.
        self.progress.pending_resume = None
        yield from self.main_row(0, screens.CAMPAIGN_OPTIONS)
        yield from self.row(0)
        self.tap("a-button")
        if (yield from self.wait_for_campaign_tick()):
            return self.game.map_key, self.game.tick
        return None

    def from_title_to_level(self, kept):
        """Play a level: the one that an earlier start left, which must go on where KEPT has it, or a new one."""
        yield from self.begin(kept)
        if kept.place:
            yield from self.goes_on_at(kept.place)
            yield from self.play_level()
        else:
            yield from self.some_level(kept)

    def saved_as_usual(self, kept):
        """Start or resume the campaign, save on leaving it and close the window. The save clears away the unfinished files of
        earlier ones, once they are old enough."""
        yield from self.from_title_to_level(kept)
        yield from self.wait(seconds_until_old_enough(self.run.drives, time.time()))
        yield from self.leave_level(kept)
        yield from self.close_the_window()

    def killed(self, kept, moment):
        """Start or resume the campaign and save on leaving it. Ask the stand-in to end the program MOMENT milliseconds after the
        save's new file appears."""
        yield from self.from_title_to_level(kept)
        kept.before, _ = saves(self.run.drives)
        kept.newer = self.place_of()
        self.run.ask("end %d %s\n" % (moment, self.run.seen_as(self.save_folder())))
        yield from self.wait(1)
        yield from self.quit_blocked()
        yield from self.wait(20)
        self.fault("no save's new file was seen as the level was left")

    def goes_on_at(self, place):
        """Check that the campaign resumes on the map in place, at its saved tick or later."""
        found = yield from self.goes_on()
        for fault in judge_found(place, found):
            self.fault(fault)
        if not found:
            raise GaveUp("the campaign does not go on")
        self.run.told.append("goes on at tick %d, the save's %d" % (resume_tick(found), resume_tick(place)))

    def save_folder(self):
        """The folder of the player's saves (one player: one folder; else the one written last)."""
        return max((p for p in (self.run.drives / "u").iterdir() if p.is_dir()), key=lambda p: max(
            [f.stat().st_mtime for f in p.iterdir()] or [0]))

    def quit_blocked(self):
        """The pause screen's quit, whatever comes after it."""
        yield from self.press("start-button", screens.PAUSE)
        yield from self.wait(1)
        yield from self.leave_by_pause(screens.PAUSE, 40)
        yield from self.wait(8)
