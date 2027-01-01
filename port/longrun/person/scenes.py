"""Trigger a campaign level's own cutscene or simulate one by setting the game's cutscene flags."""

import os
import signal
import struct

from person.body import POOL_DATA, POOL_HIGH_WATER
from person.hands import GaveUp

# (global pointer, byte offset, value) from cutscene_begin in src/scripts/cutscene_begin_end.cpp
SCENE_BEGINS = (
    ("g_cutscene_globals", 0x4, 1), ("g_cutscene_globals", 0x5, 1),
    ("g_local_player_assignments", 0x6, 1),
    ("g_object_globals", 0x80, 1), ("g_object_globals", 0x81, 1),
    ("g_ai_shared_state", 0x20, 0), ("g_bloom_settings", 0x0, 1), ("g_current_game", 0x11f8, 1),
    ("g_object_looping_sound_globals", 0x240, 1))

# In the seventh level, script 296 starts cutscene 293 when a player enters volume 53.
# Script 391 sets up this part of the level, places the players and switches the active scripts.
# Nothing calls it during play, so we run it on the first script's thread.
# The script numbers come from port/link.py --script-body.
CUTSCENE_LEVEL, TRIGGER_VOLUME = 6, 53
FIRST_SCRIPT, MIDDLE_SETUP_SCRIPT, TRIGGER_SCRIPT = 377, 391, 296
THREADS, THREAD_NOW, SCENARIO, STRUCTURE = \
    "g_hs_threads", "g_hs_running_thread_index", "g_scenario", "g_scenario_loaded_structure"
# include/scripts/hs_scheduler.h, k_maximum_hs_threads and s_hs_thread
MAX_THREADS, THREAD_SIZE = 0x140, 0x418
THREAD_FLAGS, THREAD_SCRIPT, THREAD_STACK = 0x3, 0x4, 0x18
VOLUMES, VOLUME_SIZE, VOLUME_PLACE = 0x10c, 0x44, 0x24             # a volume's corner, then its extents
# The game image must contain all these symbols.
NAMES = (THREADS, THREAD_NOW, SCENARIO, STRUCTURE) + tuple(name for name, _, _ in SCENE_BEGINS)


class Scenes:
    def thread_of(self, script):
        """The address of the script's thread, or None."""
        m = self.game.memory
        pool = m.word(m.at(THREADS))
        count, data = m.word(pool + POOL_HIGH_WATER, "<i"), m.word(pool + POOL_DATA)
        for i in range(min(count, MAX_THREADS)):
            at = data + i * THREAD_SIZE
            if m.word(at, "<H") and m.word(at + THREAD_SCRIPT, "<i") == script:
                return at
        return None

    def give_script(self, first, other):
        """Stop the process and redirect FIRST's thread to the start of OTHER.
        Return False if the thread is missing or a script is running. Always resume the process."""
        m = self.game.memory
        os.kill(m.pid, signal.SIGSTOP)
        try:
            thread = self.thread_of(first)
            if not thread or m.word(m.at(THREAD_NOW), "<i") != -1:
                return False
            # Clear sleep_until and saved_sleep_until and point frame at the bottom of the stack.
            m.poke(thread + THREAD_SCRIPT, struct.pack("<iiiI", other, 0, 0, thread + THREAD_STACK))
            m.poke(thread + THREAD_FLAGS, b"\0")
            return True
        finally:
            os.kill(m.pid, signal.SIGCONT)

    def run_middle_setup(self):
        """Run the level's setup script for the middle section and wait for the loaded structure to change."""
        m = self.game.memory
        was = m.word(m.at(STRUCTURE), "<h")
        for _ in range(40):
            if self.give_script(FIRST_SCRIPT, MIDDLE_SETUP_SCRIPT):
                break
            yield from self.wait(0.3)
        else:
            raise GaveUp("the level's first script never stood still")
        if not (yield from self.until(lambda: m.word(m.at(STRUCTURE), "<h") != was, 20)):
            raise GaveUp("the level did not go to that part of it")

    def trigger_level_cutscene(self):
        """Reach the middle section and trigger its cutscene by enlarging the trigger volume. Leave it enlarged."""
        m = self.game.memory
        yield from self.played()
        if self.thread_of(TRIGGER_SCRIPT) is None:
            raise GaveUp("the level's scripts are others")
        # Skip setup if its script already has a thread.
        if self.thread_of(MIDDLE_SETUP_SCRIPT) is None:
            yield from self.run_middle_setup()
        yield from self.wait(4)
        # Expand the trigger volume to cover the whole level.
        volume = m.word(m.word(m.at(SCENARIO)) + VOLUMES) + TRIGGER_VOLUME * VOLUME_SIZE
        self.game.memory.poke(volume + VOLUME_PLACE, struct.pack("<6f", *[-1000.0] * 3 + [2000.0] * 3))
        if not (yield from self.until(lambda: self.game.scene, 40)):
            raise GaveUp("no scene of the level's own began")

    def own_scene(self, seconds):
        """Choose the level, start its cutscene and check that it still plays after SECONDS."""
        yield from self.chosen_level(CUTSCENE_LEVEL)
        yield from self.in_level()
        yield from self.trigger_level_cutscene()
        self.note("a scene of the level's own begins")
        yield from self.wait(seconds)
        if not self.game.scene:
            self.fault("the scene was over before the close")
        self.measure_at("a scene of the level's own")

    def past_own_scene(self, kept, seconds):
        """Resume the campaign from the place recorded when the window closed during the cutscene.
        Wait for the scene to end. After SECONDS, check that the tick has advanced and no scene is playing."""
        yield from self.to_level(kept)
        yield from self.in_level()
        if not (yield from self.until(lambda: not self.game.scene, 60)):
            raise GaveUp("the scene that was left does not end")
        self.note("the level goes on without the scene")
        tick = self.game.tick or 0
        yield from self.wait(seconds)
        if self.game.scene or (self.game.tick or 0) <= tick:
            self.fault("the level does not go on after its scene")
        self.measure_at("past the scene")

    def scene(self, plays):
        """Set or clear the cutscene flags according to PLAYS. Check the scene state and advancing ticks."""
        memory, tick = self.game.memory, self.game.tick
        for name, where, what in SCENE_BEGINS:
            memory.poke(memory.word(memory.at(name)) + where, bytes([what if plays else 1 - what]))
        yield from self.wait(4)
        if bool(self.game.scene) != plays or self.game.tick <= tick:
            raise GaveUp("no scene %s in the level" % ("began" if plays else "ended"))
        self.note("a scene %s in the level" % ("begins" if plays else "ends"))
