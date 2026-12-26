"""A scene in the middle of a campaign level, begun from outside: one of the level's own, or its marks alone."""

import os
import signal
import struct

from person.hands import GaveUp

# what the game's own script call sets as a scene begins (cutscene_begin, src/cutscene_begin_end.cpp): (the record, where, what)
SCENE_BEGINS = (
    ("g_cutscene_globals", 0x4, 1), ("g_cutscene_globals", 0x5, 1), ("g_local_player_assignments", 0x6, 1), ("g_object_globals", 0x80, 1),
    ("g_object_globals", 0x81, 1), ("g_ai_shared_state", 0x20, 0), ("g_bloom_settings", 0x0, 1), ("g_current_game", 0x11f8, 1),
    ("g_object_looping_sound_globals", 0x240, 1))
# A scene of a level's own, in its middle. The seventh level of the list has one that its script 296 begins, as soon as a player
# is in the level's volume 53 there (its script 293 is the scene: the camera, the figures, the words). Its script 391 is the
# level's own way to begin at that part of it: the part's structure, the players put to their places in it, the scripts of the
# parts before it ended and those of this part woken. Nothing in the game calls it. So the thread of the level's first script is
# given that one to run, and from there on the level does all of it. (All by number, read from the scripts with port/link.py's
# --script-body.)
OWN_LEVEL, OWN_FIRST, OWN_MIDDLE, OWN_SCENE, OWN_VOLUME = 6, 377, 391, 296, 53
THREADS, THREAD_NOW, SCENARIO, STRUCTURE = "g_hs_threads", "g_hs_running_thread_index", "g_scenario", "g_scenario_loaded_structure"
THREAD_SIZE, THREAD_SCRIPT, THREAD_STACK = 0x418, 0x4, 0x18        # include/hs_scheduler.h: s_hs_thread
VOLUMES, VOLUME_SIZE, VOLUME_PLACE = 0x10c, 0x44, 0x24             # a volume's corner, then its extents
NAMES = (THREADS, THREAD_NOW, SCENARIO, STRUCTURE) + tuple(name for name, _, _ in SCENE_BEGINS)     # (each must be in the image)


class Scenes:
    def thread_of(self, script):
        """The address of the script's thread, or None."""
        m = self.game.memory
        pool = m.word(m.at(THREADS))
        count, data = m.word(pool + 0x38, "<i"), m.word(pool + 0x44)          # (s_record_pool)
        for i in range(max(0, min(count, 0x140))):
            at = data + i * THREAD_SIZE
            if m.word(at, "<H") and m.word(at + THREAD_SCRIPT, "<i") == script:
                return at
        return None

    def give_script(self, first, other):
        """The thread of the script FIRST given the script OTHER to run from its beginning; whether that could be. The program stands
        still meanwhile, and between two of the game's ticks no script runs."""
        m = self.game.memory
        os.kill(m.pid, signal.SIGSTOP)
        try:
            thread = self.thread_of(first)
            if not thread or m.word(m.at(THREAD_NOW), "<i") != -1:
                return False
            m.poke(thread + THREAD_SCRIPT, struct.pack("<iiiI", other, 0, 0, thread + THREAD_STACK))
            m.poke(thread + 3, b"\0")
            return True
        finally:
            os.kill(m.pid, signal.SIGCONT)

    def own_middle(self):
        """The level's own start at that part of it."""
        m = self.game.memory
        was = m.word(m.at(STRUCTURE), "<h")
        for _ in range(40):
            if self.give_script(OWN_FIRST, OWN_MIDDLE):
                break
            yield from self.wait(0.3)
        else:
            raise GaveUp("the level's first script never stood still")
        if not (yield from self.until(lambda: m.word(m.at(STRUCTURE), "<h") != was, 20)):
            raise GaveUp("the level did not go to that part of it")

    def own_begins(self):
        """The level played at that part of it, and its scene begun there."""
        m = self.game.memory
        yield from self.played()
        if self.thread_of(OWN_SCENE) is None:
            raise GaveUp("the level's scripts are others")
        if self.thread_of(OWN_MIDDLE) is None:          # (else the save the level goes on with was made in that part of it)
            yield from self.own_middle()
        yield from self.wait(4)
        # (from the part's beginning a player rides and walks to the scene's volume; here the volume becomes the whole level)
        volume = m.word(m.word(m.at(SCENARIO)) + VOLUMES) + OWN_VOLUME * VOLUME_SIZE
        self.game.memory.poke(volume + VOLUME_PLACE, struct.pack("<6f", *[-1000.0] * 3 + [2000.0] * 3))
        if not (yield from self.until(lambda: self.game.scene, 40)):
            raise GaveUp("no scene of the level's own began")

    def own_scene(self, seconds):
        """The level with a scene in its middle: chosen from the list of levels, begun at that part of it, and SECONDS of the scene."""
        yield from self.chosen_level(OWN_LEVEL)
        yield from self.in_level()
        yield from self.own_begins()
        self.note("a scene of the level's own begins")
        yield from self.wait(seconds)
        if not self.game.scene:
            self.fault("the scene was over before the close")
        self.stop("a scene of the level's own")

    def past_own_scene(self, kept, seconds):
        """The level gone on with that was left in its scene. Its last save is the one the scene makes as it begins; from there the
        scene ends by itself within a second and the level is played, as after a skip."""
        yield from self.to_level(kept)
        yield from self.in_level()
        if not (yield from self.until(lambda: not self.game.scene, 60)):
            raise GaveUp("the scene that was left does not end")
        self.note("the level goes on without the scene")
        tick = self.game.tick or 0
        yield from self.wait(seconds)
        if self.game.scene or (self.game.tick or 0) <= tick:
            self.fault("the level does not go on after its scene")
        self.stop("past the scene")

    def scene(self, plays):
        """A scene in the middle of the level, begun or ended as a level's script does it: its marks are set from outside."""
        memory, tick = self.game.memory, self.game.tick
        for name, where, what in SCENE_BEGINS:
            memory.poke(memory.word(memory.at(name)) + where, bytes([what if plays else 1 - what]))
        yield from self.wait(4)
        if bool(self.game.scene) != plays or self.game.tick <= tick:
            raise GaveUp("no scene %s in the level" % ("began" if plays else "ended"))
        self.note("a scene %s in the level" % ("begins" if plays else "ends"))
