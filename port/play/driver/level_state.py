"""Keep what is read of the level at each look, and tell the log when it changes: the unit's body and shield, the
scripts' globals and threads, the devices, and the volumes that kill. For the log, s["told"] keeps the third
level's cutscene flag positions and the structure switch count.

Start with look_round, which takes note of most of this. with_volumes comes before it in every sample: it adds the
trigger volumes' boxes to the look's reads."""
import math
import struct

from driver import watches
from driver.geometry import box, center
from driver.levels import level3, level4
from driver.objects import POSITION_SIZE
from driver.watches import number, triple

VOLUMES_MOST = 512          # more than any level has: a count past this is not one
SWITCH_LIMIT = 64           # reject structure switch counts at or above this value


class LevelState:
    """The level as it is read."""

    def script_global(self, n):
        """The scripts' global n as last read, or None."""
        return self.s.get("globals", {}).get(n)

    def device(self, n):
        """Device position by script object number, normally 0 to 1, or None without a place or position."""
        return self.s.get("devices", {}).get(n)

    def thread(self, n):
        """The last recorded calls of script n (threads below), or None if the script is not kept."""
        return self.s.get("threads", {}).get(n)

    def shield_now(self, unread=0.0):
        """The unit's shield, 1 when full and more when overcharged, or the unread argument (default 0.0)."""
        vitality = self.s.get("vitality")
        return vitality.shield if vitality else unread

    def healed(self):
        """Whether the shield is full, or nearly."""
        return self.shield_now() >= 0.95

    def tell_game_state(self, seconds, tick, reads, pos):
        """Log changes in difficulty and record the latest checkpoint tick.
        Log a checkpoint change only after the first reading and only if the new tick is positive
        and no later than the current game tick."""
        s = self.s
        difficulty, checkpoint = reads.get(watches.DIFFICULTY), reads.get(watches.CHECKPOINT)
        if tick is None:
            return
        if isinstance(difficulty, int) and s.get("difficulty") != difficulty & 0xffff:
            s["difficulty"] = difficulty & 0xffff
            self.log("%.1f s tick %s: the game's difficulty reads %d (0 easy, 1 normal, 2 heroic, 3 legendary)" % (
                seconds, tick, difficulty & 0xffff))
        if isinstance(checkpoint, int) and s.get("checkpoint") != checkpoint:
            if "checkpoint" in s and 0 < checkpoint <= tick:
                self.log("%.1f s tick %s: the game's checkpoint is of tick %d%s" % (
                    seconds, tick, checkpoint, " at " + self.where(pos) if pos else ""))
            s["checkpoint"] = checkpoint

    def look_round(self, seconds, tick, reads, scripts, pos):
        """Record script calls, vitality, globals and devices. Check flags and switches for the log."""
        self.threads(tick, scripts, pos)
        self.vitality(seconds, tick, reads, pos)
        self.globals(seconds, tick, reads, pos)
        self.flags(tick, reads, pos)
        self.devices(tick, reads, pos)
        self.switches(reads)

    def threads(self, tick, scripts, pos):
        """Record up to four innermost frames per script in s["threads"], a function as f33 and a script as s368.
        The thread list can include finished scripts. An empty list leaves the previous readings in place.
        Levels three and four keep only the scripts in their WATCHED_SCRIPTS.
        (The later levels' play tells of its scripts itself.)"""
        s = self.s
        try:
            _, running = scripts or (None, None)
            if not running or s.get("later"):
                return
            seen = s.setdefault("threads", {})
            told = {3: level3.WATCHED_SCRIPTS, 4: level4.WATCHED_SCRIPTS}.get(self.level)
            for thread in running:
                if told is None or thread.script in told:
                    what = ",".join("%s%s" % (kind[0], "" if n is None else n) for kind, n in watches.calls_of(thread)[:4])
                    if seen.get(thread.script) != what:
                        seen[thread.script] = what
                        self.log("t%d script %d now in %s at %s" % (tick, thread.script, what, self.where(pos)))
            alive = set(thread.script for thread in running)
            for n in [n for n in seen if n not in alive]:
                del seen[n]
                self.log("t%d script %d has ended" % (tick, n))
        except (TypeError, IndexError, KeyError):
            # A malformed frame or an empty call kind can break calls_of or kind[0].
            # Keep changes already logged and let the rest of this sample proceed.
            return

    def vitality(self, seconds, tick, reads, pos):
        """The unit's body and shield, in s["vitality"] as watches.Vitality."""
        s, seen = self.s, self.s.setdefault("told", {})
        now, was = watches.vitality(reads.get(watches.VITALITY)), seen.get("vit")
        s["vitality"] = now
        if now and (was is None or abs(now.body - was.body) > 0.005 or abs(now.shield - was.shield) > 0.02):
            self.log("%.1f s t%d: body %.2f of %.2f, shield %.2f of %.2f at %s" % (
                seconds, tick, now.body, now.most_body, now.shield, now.most_shield, self.where(pos)))
            seen["vit"] = now

    def globals(self, seconds, tick, reads, pos):
        """Save the low byte of each watched script global in s["globals"] by number.
        Log changes to these values, the loaded structure and the flag count.
        Keep the tick when global 21 becomes true for the third level's stand before volume 13."""
        s, seen = self.s, self.s.setdefault("told", {})
        was = self.script_global(21)
        read = dict((n, reads.get(watches.global_spec(n))) for n in watches.GLOBALS)
        s["globals"] = dict((n, v & 0xff if isinstance(v, int) else None) for n, v in read.items())
        now = {"structure": reads.get(watches.STRUCTURE), "flags": reads.get(watches.FLAG_COUNT)}
        now.update(("g%d" % n, v) for n, v in s["globals"].items())
        for k in sorted(now):
            if now[k] != seen.get(k):
                self.log("%.1f s t%d: %s reads %s (was %s) at %s" % (seconds, tick, k, now[k], seen.get(k),
                                                                     self.where(pos)))
                seen[k] = now[k]
        if s["globals"][21] and not was:
            s["g21_at"] = tick              # (for the third level's stand before volume 13)
        elif not s["globals"][21]:
            s.pop("g21_at", None)

    def flags(self, tick, reads, pos):
        """Tell the log where the third level's cutscene flags are, when one is first read or its place changes."""
        seen = self.s.setdefault("told", {})
        for n in sorted(watches.FLAGS):
            place = triple(reads.get(watches.FLAGS[n]))
            if place and seen.get("flag%d" % n) != place:
                seen["flag%d" % n] = place
                self.log("t%d: cutscene flag %d at %s, %.2f from the unit" % (
                    tick, n, self.where(place), math.dist(place, pos)))

    def devices(self, tick, reads, pos):
        """The devices of the goals, in s["devices"] by number."""
        s, seen = self.s, self.s.setdefault("told", {})
        for n in watches.DEVICES_WATCHED:
            specs = watches.device_specs(n)
            place = triple(reads.get(specs.place))
            power = number(reads.get(specs.power))
            position = number(reads.get(specs.position))
            if place and (seen.get("dp%d" % n) is None or math.dist(place, seen["dp%d" % n]) > 0.3):
                seen["dp%d" % n] = place
                self.log("t%d: device %d at %s, %.2f from the unit" % (tick, n, self.where(place),
                                                                       math.dist(place, pos)))
            s.setdefault("devices", {})[n] = position if place else None
            shown = tuple(None if v is None else round(v, 1) for v in (power, position))
            if place and seen.get("dv%d" % n) != shown:
                seen["dv%d" % n] = shown
                self.log("t%d: device %d position %s power %s" % (
                    tick, n, *("-" if v is None else "%.2f" % v for v in (position, power))))

    def switches(self, reads):
        """Log up to SWITCH_RECORDS structure switches when the valid, positive count changes.
        Each gives the volume in which the level goes from one structure to another."""
        seen, n = self.s.setdefault("told", {}), reads.get(watches.SWITCHES)
        if not isinstance(n, int) or not 0 < n < SWITCH_LIMIT or seen.get("switches") == n:
            return
        seen["switches"] = n
        for i in range(min(n, watches.SWITCH_RECORDS)):
            record = reads.get(watches.switch_spec(i))
            if isinstance(record, int):
                self.log("structure switch record %d of %d: trigger volume %d, in structure %d, to structure %d" % (
                    i, n, record & 0xffff, record >> 16 & 0xffff, record >> 32 & 0xffff))

    def with_volumes(self, reads):
        """The reads with each trigger volume's box and kill number. The driver reads these itself, all in one go:
        link.py reads watches one by one and may stop the game. A level has up to 143 volumes."""
        at, count = reads.get(watches.VOLUME_RECORDS), reads.get(watches.VOLUMES)
        raw = self.memory(at, watches.VOLUME_SIZE * count) if isinstance(at, int) and isinstance(count, int) and \
            0 < count <= VOLUMES_MOST else None
        if raw is None:
            return reads
        got = dict(reads)
        for n in range(count):
            record = watches.VOLUME_SIZE * n
            got[watches.kill_spec(n)], = struct.unpack_from("<H", raw, record + watches.KILL_NUMBER)
            for field in watches.BOX_FIELDS:
                start = record + field
                got[watches.box_spec(n, field)] = raw[start:start + POSITION_SIZE]
        return got

    def kills(self, tick, reads):
        """The volumes that kill, in s["kill"] as (volume, box) while their bits are clear. A search avoids their cells
        at its starting height unless they are goals.
        To the log those the level has and those that are on."""
        s, have, on = self.s, [], []
        count = reads.get(watches.VOLUMES)
        for n in range(count if isinstance(count, int) else 0):
            bit, b = reads.get(watches.kill_spec(n)), box(reads, n)
            if not isinstance(bit, int) or not 0 <= bit < 32 * len(watches.KILL_BITS) or b is None:
                continue
            word = reads.get(watches.KILL_BITS[bit >> 5])
            have.append((n, b))
            if isinstance(word, int) and not word >> (bit & 31) & 1:
                on.append((n, b))
        now = (tuple(n for n, _ in have), tuple(n for n, _ in on))
        if have and s.get("kill_said") != now:
            s["kill_said"] = now
            self.log("t%d volumes that kill: %s; on now: %s" % (
                tick, "; ".join("%d (middle %s, %.1f by %.1f by %.1f)" % ((n, self.where(center(b))) + tuple(b.extent))
                                for n, b in have),
                ", ".join(str(n) for n, _ in on) or "none"))
        s["kill"] = on
