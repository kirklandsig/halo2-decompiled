"""These classes simulate game memory for checks that follow the game's rules or deliberately break a named rule.
Use FakeMemory for a byte buffer, PlayedLevel for gamepad and profile measurements, and PlayedGame for lobby games,
rounds and respawns. Reading memory leaves the file position unchanged."""
import itertools
import math
import struct

from measures.game import (
    CLOCK, GUEST, MODE_AT, PLAYER_DIED, PLAYER_LIVES, PLAYER_LOCAL, PLAYER_PAD, PLAYER_TEAM, PLAYER_WAIT,
    REQUESTED_ROUND_STATE, ROUND_BEGAN, ROUND_NUMBER, ROUND_STATE, SCORES, SCORE_SIZE, SHARED, STATE_AT)
from measures.endings import judge_end
from measures.gamepad import FIRE, RUMBLE_AT
from measures.games_seen import GamesSeen
from measures.layout import (
    AXES, CONTROL, CONTROL_ANGLES, CONTROL_FIRST, CONTROL_LEVELS, CONTROL_SIZE, ENGINE, GAMEPAD_PREFERENCES,
    HEADER_SIZE, LANGUAGE, LOOKS_AT, LOOKS_SIZE, MAPPED, MAPPED_SIZE, MAP_GLOBALS, OBJECTS, PLAYERS, PLAYERS_MOST,
    PLAYER_LOOKS, PLAYER_SIZE, PLAYER_UNIT, PREFERENCES_SIZE, PROFILE, SCENARIO, TICKS, UNIT_WEAPONS,
    VOICE, VOICE_ENGINE)
from measures.places import STATES_AT, STATE_SIZE
from measures.probe import Probe
from measures.profile import FLAGS_AT, OUTPUT_AT, SUBTITLES_AT, wanted_preferences
from measures.variant import FIELDS, VARIANT_AT, VARIANT_SIZE
from runner.facts import FINISH_FLAG, GAME_OPTIONS, SESSION_VARIANT, TAGS, VARIANT_ENGINE
from runner.gamepads import BUTTONS, INPUT, PADS
from runner.screens import MANAGER, POOL_DATA
from runner.session import PLAYER_SLOTS, SLOT_FLAGS, SLOT_SESSION_USER, SLOT_SIGNED_IN, SLOT_SIZE


def advance_steps(steps, wait):
    """Resume STEPS once its wait passes and return the next wait, or None at completion."""
    return next(steps, None) if wait() else wait


# The opening film's flags (k_intro_movie_flags, include/rendering/movie_player.h) without the two bits that control skipping:
# SKIPPABLE and ALLOW_DURING_MAP_COPY of films.py.
BASE_FILM_FLAGS = 0xc4


class MemoryBuffer:
    """Read a block of simulated memory at the last address passed to seek."""

    def seek(self, at):
        self.at = at

    def read_bytes(self, buffer, size):
        """Return up to SIZE bytes without moving the read position."""
        return bytes(buffer[self.at:self.at + size])


class FakeMemory(MemoryBuffer):
    """A stand-in for /proc/PID/mem: a byte buffer read at addresses."""

    def __init__(self, size=0x200000):
        self.data = bytearray(size)
        self.at = 0

    def read(self, n):
        return self.read_bytes(self.data, n)

    def put(self, at, value, size=4):
        self.data[at:at + size] = (value & ((1 << (8 * size)) - 1)).to_bytes(size, "little")

    def put_film(self, at, started, loader_allows_skip, flags, movie):
        """Write the film player record with the supplied movie pointer and start flag."""
        struct.pack_into("<B2xB4xII", self.data, at, started, loader_allows_skip, flags, movie)

    def close(self):
        pass


class PlayedLevel(object):
    """Simulate a level with four players on one screen so a Probe can test gamepad and profile settings.
    The simulation keeps game memory at fixed addresses and measures time in ticks.
    PAD selects the player's gamepad, starting at zero. The player follows the gamepad commands
    and profile except for the named FAULTS. With "speed", "inversion", "sticks", "auto level",
    "vibration" or "looks", the player ignores that setting. With "others", the other players
    follow the player's yaw but keep their pitch at zero."""

    def __init__(self, faults=(), pad=0, **settings):
        self.pad = pad
        self.faults, self.settings = faults, dict(
            {"inverted": False, "vibration off": False, "auto level": False, "buttons": 0, "sticks": 0, "speed": 3,
             "voice output": 0, "subtitles": 0}, **settings)
        self.bytes, self.names, self.end = {}, {}, 0x1000
        self.tick, self.sticks, self.down = 0, {"left": (0.0, 0.0), "right": (0.0, 0.0)}, set()
        self.yaw = self.pitch = 0.0
        self.levels = False
        for name in PROBE_GLOBALS:
            self.names[name] = self.room(0x4000)
        self.control, self.options, self.session = self.room(0x400), self.room(0x400), self.room(0x6000)
        self.players, self.data = self.room(0x100), self.room(PLAYER_SIZE * PLAYERS_MOST)
        for name, at in ((CONTROL, self.control), (GAME_OPTIONS, self.options), (PLAYERS, self.players)):
            self.put(self.names[name], "<I", at)
        self.put(self.players + POOL_DATA, "<I", self.data)
        s = self.settings
        profile = self.names[PLAYER_SLOTS] + pad * SLOT_SIZE + PROFILE
        # Sign in the pads in reverse order. Controls follow the user and preferences follow the pad.
        for controller in range(PADS):
            slot = self.names[PLAYER_SLOTS] + controller * SLOT_SIZE
            self.put(slot + SLOT_FLAGS, "<I", SLOT_SIGNED_IN)
            self.put(slot + SLOT_SESSION_USER, "<i", PADS - 1 - controller)
        # (the players' records come in another order than their gamepads)
        for i in range(PADS):
            at = self.data + i * PLAYER_SIZE
            self.put(at, "<hH", 0x71 + i, 0)
            self.put(at + PLAYER_PAD, "<i", PADS - 1 - i)
            self.put(at + PLAYER_LOCAL, "<h", i)
            self.put(at + PLAYER_UNIT, "<i", self.unit(PADS - 1 - i))
        self.put(profile + FLAGS_AT, "<IBBB", s["inverted"] | s["vibration off"] << 1 | s["auto level"] << 3,
                 s["buttons"], s["sticks"], s["speed"])
        self.put(profile + OUTPUT_AT, "<i", s["voice output"])
        self.put(profile + SUBTITLES_AT, "<B", s["subtitles"])
        player = self.data + (PADS - 1 - pad) * PLAYER_SIZE
        for i in range(LOOKS_SIZE):
            self.put(profile + LOOKS_AT + i, "<B", i + 1)
            self.put(player + PLAYER_LOOKS + i, "<B", 9 if "looks" in faults else i + 1)
        wanted = wanted_preferences(dict(s, **({"speed": 3} if "speed" in faults else {})))
        self.put(self.names[GAMEPAD_PREFERENCES] + pad * PREFERENCES_SIZE, "<ff16BhBB", wanted["across"], wanted["up"],
                 *(wanted["actions"] + [wanted["sticks"], int(wanted["inverted"]), 0]))
        self.wanted = wanted
        for i in range(VARIANT_SIZE):
            self.put(self.options + VARIANT_AT + i, "<B", i & 0xff)
            self.put(self.session + SESSION_VARIANT + i, "<B", i & 0xff)
        self.put(self.names[VOICE], "<I", self.room(0x400))
        self.show()

    @staticmethod
    def unit(pad):
        return 0x70007 + pad

    def room(self, size):
        at, self.end = self.end, self.end + size
        return at

    def put(self, at, form, *values):
        for i, b in enumerate(struct.pack(form, *values)):
            self.bytes[at + i] = b

    # The level has sparse memory. Unwritten addresses read as zero, even beyond the last write.
    def seek(self, at):
        self.at = at

    def read(self, size):
        return bytes(self.bytes.get(self.at + i, 0) for i in range(size))

    def line(self, text):
        words = text.split()
        assert words[0] == "+0", text
        if self.pad:
            assert words[1:3] == ["pad", str(self.pad + 1)], text
            del words[1:3]
        if words[1] == "stick":
            self.sticks[words[2]] = (float(words[3]), float(words[4]))
        elif words[1] == "down":
            self.down.add(words[2])
        else:
            self.down.discard(words[2])

    def show(self):
        for pad in range(PADS):
            mine = pad == self.pad
            user = PADS - 1 - pad
            at = self.control + CONTROL_FIRST + user * CONTROL_SIZE
            self.put(at, "<i", self.unit(pad))
            self.put(at + CONTROL_ANGLES, "<ffff", self.yaw if mine or "others" in self.faults else 1.0,
                     self.pitch if mine else 0.0, *(
                         (self.ahead, self.side) if mine and self.tick else (0.0, 0.0)))
            self.put(at + CONTROL_LEVELS, "<B", self.levels if mine else 0)
        mapped = self.names[GAMEPAD_PREFERENCES] + MAPPED + self.pad * MAPPED_SIZE
        for action, button in enumerate(self.wanted["actions"]):
            self.put(mapped + action, "<B", 0xff if BUTTONS[button] in self.down else 0)
        fires = BUTTONS[self.wanted["actions"][FIRE]] in self.down
        quiet = self.settings["vibration off"] and "vibration" not in self.faults
        self.put(self.names[INPUT] + RUMBLE_AT + self.pad * 4, "<HH",
                 *((0, 0) if quiet or not fires else (20000, 9000)))

    def view(self, seconds):
        """Update movement and viewing angles from the sticks and write the new state to memory.
        SECONDS is the time since the previous frame."""
        drives = dict(zip(AXES[0 if "sticks" in self.faults else self.wanted["sticks"]],
                          self.sticks["left"] + self.sticks["right"]))
        look = -drives["look"] if self.wanted["inverted"] and "inversion" not in self.faults else drives["look"]
        self.ahead, self.side = drives["ahead"], -drives["side"]
        self.yaw = math.remainder(self.yaw - math.radians(self.wanted["across"]) * seconds * drives["turn"],
                                  2 * math.pi)
        self.pitch = max(-1.45, min(1.45, self.pitch + math.radians(self.wanted["up"]) * seconds * look))
        self.levels = self.settings["auto level"] and "auto level" not in self.faults and self.ahead > 0.5 and not look
        if self.levels:
            self.pitch *= 0.95 ** (TICKS * seconds)
        self.show()

    def measure(self, name="here", frames=(1,), looks=(1,)):
        """Run measurement NAME to completion and return the probe's results.
        FRAMES repeats the frame lengths in thirtieths of a second.
        LOOKS repeats the intervals between the runner's readings in sixtieths of a second.
        Each frame updates the view using the previous frame's duration.
        It then runs at most two ticks, as in an ordinary game frame at normal speed."""
        probe = Probe(self.line, self.names.get, lambda mem: self.session)
        assert not probe.done(name, self.pad)
        now, before, due, looks = 0, 1, 0, itertools.cycle(looks)
        for long in itertools.islice(itertools.cycle(frames), 8000):
            self.view(before / TICKS)
            self.tick += min(before, 2)
            for _ in range(2 * long):
                if now >= due:
                    probe.look(self, self.tick, now / (2 * TICKS))
                    due = now + next(looks)
                now += 1
            before = long
            if not probe.active:
                break
        assert probe.done(name, self.pad) and not self.down and set(self.sticks.values()) == {(0.0, 0.0)}, (
            "the pad was not left alone: %s %s" % (self.down, self.sticks))
        return probe.results


# The host has authority in a synchronous game. GUEST is the distributed client mode.
SYNCHRONOUS_HOST = 3
ROUND_ACTIVE, ROUND_FINISHED = 1, 2
WITH_FIRST_TEAMMATE, IN_WAVES, INDEPENDENTLY = 0, 1, 2
MAX_WAVE_WAIT_TICKS = 9998  # The simulation must find a wave within this many ticks.

# Variant setting numbers used to simulate rounds and respawns.
ROUND_FORMAT, TIME_LIMIT = 0x0, 0xa
LIVES, RESPAWN_DELAY, SUICIDE_PENALTY, TEAM_RESPAWN = 0x10, 0x11, 0x12, 0x19
HILL_SECONDS = 0x28         # how long a hill stays before it moves, 0 for the whole round


class PlayedGame(MemoryBuffer):
    """A made-up lobby game for GamesSeen: the options, the engine's globals and the players' records in one block of
    memory, and a clock of ticks. VARIANT gives the settings that the memory shows. WRONG gives the settings that the
    game does not keep to, each with the value it follows instead. TEAMS gives each player's side, by default a side
    for each. With GUEST, dies() leaves the death tick alone and over() leaves the requested round state alone."""

    OPTIONS, ENGINE, POOL, DATA, SIZE = 0x1000, 0x3000, 0x4000, 0x5000, 0x8000
    FIRST_UNIT = 0x10       # Object number of the first player's unit at the start of a round.
    FIRST_RESPAWNED_UNIT = 0x20
    most = 0        # how many players of a side may play at once (0: all)
    hurries = False     # whether a wait runs down while no place is free, too

    def __init__(self, engine, variant, players=2, teams=None, wrong=None, guest=False):
        self.guest = guest
        self.raw, self.tick = bytearray(self.SIZE), 0
        self.variant = {ROUND_FORMAT: 0, TIME_LIMIT: 0, LIVES: 0, RESPAWN_DELAY: 5, SUICIDE_PENALTY: 5}
        self.variant.update(variant)
        self.does = dict(self.variant)
        self.does.update(wrong or {})
        self.names = {GAME_OPTIONS: 0x100, ENGINE: 0x104, PLAYERS: 0x108}
        self.put(self.names[GAME_OPTIONS], "<I", self.OPTIONS)
        self.put(self.names[ENGINE], "<I", self.ENGINE)
        self.put(self.names[PLAYERS], "<I", self.POOL)
        self.put(self.POOL + POOL_DATA, "<I", self.DATA)
        self.put(self.OPTIONS + STATE_AT, "<I", SHARED)
        self.put(self.OPTIONS + MODE_AT, "<b", GUEST if guest else SYNCHRONOUS_HOST)
        at = self.OPTIONS + VARIANT_AT
        self.put(at + VARIANT_ENGINE, "<i", engine)
        for setting, value in self.variant.items():
            kind, field = FIELDS[setting][:2]
            if kind == "bit":
                old, = struct.unpack_from("<I", self.raw, at + field)
                self.put(at + field, "<I", old | bool(value) << FIELDS[setting][2])
            else:
                self.put(at + field, {"byte": "<B", "word": "<H", "long": "<i"}[kind], value)
        self.players = players
        self.lives, self.teams = {}, teams or list(range(players))
        for i in range(players):
            self.put(self.player(i), "<hH", 0x71 + i, 0)
            self.put(self.player(i) + PLAYER_PAD, "<i", i)
            self.put(self.player(i) + PLAYER_LOCAL, "<h", i)
            self.put(self.player(i) + PLAYER_TEAM, "<b", self.teams[i])
        for i in range(7):      # (five of the map's seven places hold something; past them the table is zeros)
            self.put(self.ENGINE + STATES_AT + i * STATE_SIZE, "<i", 0x100 + i if i < 5 else -1)
        self.seen = GamesSeen(self.names.get)
        self.round(0)

    def read(self, size):
        return self.read_bytes(self.raw, size)

    def put(self, at, form, *values):
        struct.pack_into(form, self.raw, at, *values)

    def player(self, i):
        return self.DATA + i * PLAYER_SIZE

    def install_objects(self, *objects):
        """Set up an object pool with one header for each (object number, address) pair."""
        pool, headers = 0x120, 0x7c00
        self.names[OBJECTS] = 0x110
        self.put(self.names[OBJECTS], "<I", pool)
        self.put(pool + POOL_DATA, "<I", headers)
        for number, address in objects:
            self.put(headers + number * HEADER_SIZE + 8, "<I", address)

    def install_unarmed_players(self, *units):
        """Give each player a unit with four empty weapon slots, in the order used by round()."""
        self.install_objects(*enumerate(units, self.FIRST_UNIT))
        for unit in units:
            self.put(unit + UNIT_WEAPONS, "<4i", -1, -1, -1, -1)

    def round(self, number):
        self.put(self.ENGINE + ROUND_NUMBER, "<H", number)
        if number:
            self.run(1)         # (a second in which the round has its number and still the start of the one before)
        self.put(self.ENGINE + ROUND_BEGAN, "<i", self.tick)
        self.number, self.began, self.waits = number, self.tick, {}
        self.put(self.ENGINE + REQUESTED_ROUND_STATE, "<i", ROUND_ACTIVE)
        self.put(self.ENGINE + ROUND_STATE, "<h", ROUND_ACTIVE)
        for i in range(self.players):
            self.lives[i] = self.does[LIVES] or -1
            self.put(self.player(i) + PLAYER_UNIT, "<i", self.FIRST_UNIT + i)
            self.put(self.player(i) + PLAYER_WAIT, "<i", 0)
            self.spend(i)

    def look_as_it_changes(self, number):
        """Record one reading during the change to round NUMBER.
        The new round number is in place and the requested state is active.
        The current state and start tick still belong to the previous round.
        No player has a unit, and the first three map places are empty.
        After the reading, set the requested state back to finished."""
        self.put(self.ENGINE + ROUND_NUMBER, "<H", number)
        self.put(self.ENGINE + REQUESTED_ROUND_STATE, "<i", ROUND_ACTIVE)
        for i in range(self.players):
            self.put(self.player(i) + PLAYER_UNIT, "<i", -1)
        for i in range(3):
            self.put(self.ENGINE + STATES_AT + i * STATE_SIZE, "<i", -1)
        self.seen.look(self, self.tick)
        self.put(self.ENGINE + REQUESTED_ROUND_STATE, "<i", ROUND_FINISHED)

    def spend(self, i):
        if self.lives[i] > 0:
            self.lives[i] -= 1
        self.put(self.player(i) + PLAYER_LIVES, "<h", self.lives[i])

    def run(self, seconds):
        """Advance the game by SECONDS, one tick at a time.
        Count down waits while a place is free. With hurries set, a blocked wait can fall to one tick.
        Give a unit to those whose wait is over if they have a life left.
        GamesSeen looks at every third tick, which is ten times a second."""
        for _ in range(int(seconds * TICKS)):
            self.tick += 1
            gone = (self.tick - self.began) // int(TICKS)
            limit = self.does[TIME_LIMIT]
            self.put(self.ENGINE + CLOCK, "<h", limit - gone if limit else gone)
            waiting = list(self.waits)  # Death order stays fixed even as players return during this tick.
            for index, i in enumerate(waiting):
                side = [n for n in range(self.players) if self.teams[n] == self.teams[i]]
                playing = sum(n not in self.waits for n in side)
                ahead = sum(n in self.waits and n in side for n in waiting[:index])
                free = not self.most or playing + ahead < self.most
                self.waits[i] -= bool(free or self.hurries and self.waits[i] > 1)
                self.put(self.player(i) + PLAYER_WAIT, "<i", self.waits[i])
                if not self.waits[i]:
                    del self.waits[i]
                    if self.lives[i]:
                        self.put(self.player(i) + PLAYER_UNIT, "<i", self.FIRST_RESPAWNED_UNIT + i)
                        self.spend(i)
            if self.tick % 3 == 0:
                self.seen.look(self, self.tick)

    def respawn_wait(self, i, own):
        """Return the respawn delay in ticks for player I.
        The individual delay includes any suicide penalty. A teammate's earlier return can shorten it.
        In wave mode, use the first wave at least one second away, measured from the round's start.
        Raise StopIteration if that wait exceeds MAX_WAVE_WAIT_TICKS."""
        second = int(TICKS)
        delay = self.does[RESPAWN_DELAY]
        penalty = self.does[SUICIDE_PENALTY] if own else 0
        wait = max(delay + penalty, 1) * second
        mode = self.does.get(TEAM_RESPAWN, INDEPENDENTLY)
        if mode == WITH_FIRST_TEAMMATE:
            wait = min([n for k, n in self.waits.items() if self.teams[k] == self.teams[i] and n >= second] + [wait])
        elif mode == IN_WAVES:
            interval = abs(delay * second)
            # Round the earliest return up to a wave measured from the start of the round.
            earliest = self.tick - self.began + second
            wait = second + (-earliest % interval)
            if wait > MAX_WAVE_WAIT_TICKS:
                raise StopIteration
        return wait

    def dies(self, i, own=False, scorer=None):
        self.put(self.player(i) + PLAYER_UNIT, "<i", -1)
        if not self.guest:
            self.put(self.player(i) + PLAYER_DIED, "<i", self.tick - self.began)
        self.waits[i] = self.respawn_wait(i, own)
        self.put(self.player(i) + PLAYER_WAIT, "<i", self.waits[i])
        self.run(0.2)
        if own:
            self.seen.suicide(i, self.tick)
        if scorer is not None:
            self.put(self.ENGINE + SCORES + scorer * SCORE_SIZE, "<h", 1)

    def over(self, last=True):
        if not self.guest:
            self.put(self.ENGINE + REQUESTED_ROUND_STATE, "<i", ROUND_FINISHED)
        self.put(self.ENGINE + ROUND_STATE, "<h", ROUND_FINISHED)
        self.put(self.OPTIONS + FINISH_FLAG, "<B", last)
        self.run(0.2)

    def wrongs(self, why):
        """Return the names of the failed verdicts when {game ends WHY} judges the last game seen."""
        return [v[0] for v in judge_end(self.seen.games[-1], why) if not v[3]]


# the variables of the game's that a level in memory has
PROBE_GLOBALS = (MANAGER, PLAYER_SLOTS, GAMEPAD_PREFERENCES, CONTROL, INPUT, PLAYERS, OBJECTS, GAME_OPTIONS, VOICE,
                 VOICE_ENGINE, LANGUAGE, MAP_GLOBALS, SCENARIO, TAGS, ENGINE)


def walking_sticks(probe, pad=None):
    """A stand-in for feet() with the first stick layout and numbered actions: the left stick walks, the right turns and looks."""
    return ({"ahead": ("left", 1), "side": ("left", 0), "turn": ("right", 0), "look": ("right", 1)},
            {"actions": list(range(16)), "inverted": False})
