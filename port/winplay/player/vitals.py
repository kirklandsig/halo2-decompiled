"""port/winplay/player/vitals.py: the player's unit and the units near it, as the game holds them: bodies, shields, teams and
places, who struck the unit, where it has been, and what killed it.

Start with read_vitals(). The report gives counts, distances and places without names."""

import struct

from winplay.geometry import flat
from winplay.memory import UNIT_CENTRE
from winplay.player.common import (
    GAME_TICKS_PER_SECOND, LEVEL_SHIELD_FULL, LEVEL_TRACK_GAP, LEVEL_VITALS_EVERY, MOVER_EVERY, MOVER_FAR, MOVER_FAST,
    OBJECT_PARENT, OBJECT_TEAM, OBJECT_VITALITY, PLAYER_UNIT_HANDLE, TEAMS, TEAMS_AT_PEACE, TEAMS_AT_PEACE_AT)
from winplay.player.riding import (
    CHILD_LIMIT, FIRST_CHILD, NEXT_CHILD, OBJECT_BIPED, OBJECT_HANDLE, OBJECT_VEHICLE, UNIT_DEAD_FLAG, VECTOR3,
    VEHICLE_CLOSED, VEHICLE_READ_SIZE, VEHICLE_UP, unit_flag)

FIGHT_EVERY, AIM_EVERY = 0.4, 0.1   # seconds between reads in a fight and while tracking aim, unless MOVER_EVERY applies
LEVEL_NEAR_UNITS, NEAR_KEPT = 25.0, 6   # the enemies a read keeps the places of: this near, so many
BODY_CHANGE = 0.01              # record a change this large and count a loss as a hit
SHIELD_CHANGE = 0.05            # minimum shield change for a reading in the report
SHIELD_DROP = 0.02              # minimum shield loss to restart the hit timer
HIT_DROP = 0.1                  # minimum shield loss for a hit in the report
ROWS_KEPT, HITS_KEPT, RECENT_KEPT = 800, 400, 6     # the reads and the hits the report keeps; the reads kept for a death's record
VITALITY = struct.Struct("<4f")
TEAM_NUMBER = struct.Struct("<h")
# The unit keeps up to four attackers. The largest contributor keeps its place.
UNIT_STRIKES, STRIKE_COUNT = 0x2f0, 4
STRIKE_RECORD = struct.Struct("<ifii")   # game time, total damage, object handle, player
STRIKE_DAMAGE_LIMIT = 1e6       # reject damage readings at or above this value
STRIKE_AFTER = 6.0              # seconds to keep checking the unit's last handle after its loss
DEATH_CUTOFF_ALLOWANCE = 0.05   # seconds allowed past the cutoff for rounded reading times
DEATH_BODY_TOLERANCE = 0.01     # how far above the lowest body reading still counts
DEATH_STRIKE_AGE = 15.0         # maximum age of the reading of the attacker list in seconds
TRACK_STEP, TRACK_KEPT = 0.5, 240   # the places of the unit's track: this far apart, so many
TRACK_DROP = 0.6                # a fall this high between two of them: nothing before it can be walked back to
VEHICLE_NEAR, VEHICLES_KEPT = 40.0, 200    # maximum distance and number of vehicles in the report
STRIKE_KINDS = {OBJECT_VEHICLE: "a vehicle", OBJECT_BIPED: "a biped"}


def strike_source(attacker):
    """Describe the attacker, including its object index and definition when known.
    Omit both when the unit strikes itself."""
    if attacker["itself"]:
        return "itself or its fall"
    if attacker["index"] is None:
        return "nobody known"
    kind = STRIKE_KINDS.get(attacker["kind"], "object")
    definition = "-" if attacker["definition"] is None else "0x%x" % attacker["definition"]
    return "%s %d (definition %s)" % (kind, attacker["index"], definition)


def strike_description(attacker):
    """Describe one attacker's damage and how long before the latest strike it occurred."""
    words = strike_source(attacker)
    if attacker["away"] is not None:
        words += " %.1f away" % attacker["away"]
    if attacker["peace"]:
        words += " of its own side"
    words += " %.2f in all" % attacker["amount"]
    if attacker["ago"]:
        words += " %.1f s before" % (attacker["ago"] / GAME_TICKS_PER_SECOND)
    return words


def strike_words(strike):
    """Who hurt a unit last (Vitals.read_strikes), in words."""
    if not strike or not strike["by"]:
        return ""
    attackers = ", ".join(strike_description(attacker) for attacker in strike["by"][:STRIKE_COUNT])
    return "; hurt last by %s (body %.2f, shield %.2f then)" % (attackers, strike["body"], strike["shield"])


def read_vitality(watcher, obj):
    """Return maximum body and shield followed by current body and shield, or None if unreadable."""
    raw = watcher.read_at(obj + OBJECT_VITALITY, VITALITY.size)
    return VITALITY.unpack(raw) if raw is not None else None


def read_team(watcher, obj):
    """Return the object's team number or None if unreadable."""
    raw = watcher.read_at(obj + OBJECT_TEAM, TEAM_NUMBER.size)
    return TEAM_NUMBER.unpack(raw)[0] if raw else None


def peace_mask_spec(team):
    """Return the watch for TEAM's 16-bit mask of teams at peace with it, one bit per team."""
    return TEAMS_AT_PEACE % (TEAMS_AT_PEACE_AT + 2 * team)


def peace_mask(watch_value, team):
    """Read the bit mask of teams at peace with TEAM, or return None if unknown."""
    if team is None or not 0 <= team < TEAMS:
        return None
    return watch_value(peace_mask_spec(team))


def at_peace(team, other_team, mask):
    """Return True if the other team is unknown, matches ours or has its bit set in MASK."""
    if other_team is None or other_team < 0 or other_team == team:
        return True
    return mask is not None and other_team < TEAMS and bool(mask >> other_team & 1)


UNIT_DISTANCES = (5, 10, 20)        # the report tells how many enemies and how many friends are within each of these


def counts_within(units):
    """Count the units within each of UNIT_DISTANCES."""
    return [sum(1 for unit in units if unit["distance"] <= limit) for limit in UNIT_DISTANCES]


class Vitals:
    """What is read of the player's unit and the others."""

    def fresh(self):
        self.vital, self.vital_at = None, None  # the newest successful read of the unit, and when the last attempt began
        self.vital_rows, self.vital_recent = [], []     # those the report keeps; the last few
        self.others = []                        # the units near at that read
        self.hits, self.deaths = [], []
        self.unit_was = None                    # its handle, and when it was read
        self.strike = None                      # who struck it last
        self.vehicles = {}                      # each vehicle that was near, as first read
        Vitals.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.hit_at = None                      # when a shield or body loss last reached the hit timer's threshold
        self.track = []                         # its places, TRACK_STEP apart: {"at", "full", "second"}

    def read_vitals(self, second):
        """Update the player's health, nearby units, attackers, hit records and retreat path when a reading is due.
        If the current unit cannot be found, keep checking its previous handle for attackers for STRIKE_AFTER seconds."""
        w = self.program()
        if w is None or self.vital_at is not None and second - self.vital_at < self.vitals_every():
            return
        self.vital_at = second
        handle = self.watch_value(PLAYER_UNIT_HANDLE)
        me = w.object_address(handle) if handle not in (None, -1) else None
        if not me:
            last_handle, last_second = self.unit_was or (None, None)
            if last_handle is not None and second - last_second <= STRIKE_AFTER:
                self.read_strikes(w, w.object_address(last_handle), second, True)
            return
        vitality = read_vitality(w, me)
        at, team = w.read_at(me + UNIT_CENTRE, VECTOR3.size), read_team(w, me)
        if vitality is None or at is None:
            return
        most_body, most_shield, body, shield = vitality
        centre = list(VECTOR3.unpack(at))
        self.read_arms(me, second)
        self.others = self.read_others(w, handle & 0xffff, centre, team)
        self.note_movers(second)
        self.note_vehicles(w, second)
        self.unit_was = (handle, second)
        self.read_strikes(w, me, second, False)
        foes, friends = [o for o in self.others if not o["peace"]], [o for o in self.others if o["peace"]]
        before = self.vital
        current = {
            "second": round(second, 1), "game time": self.scripts.game_time(), "body": round(body, 3),
            "shield": round(shield, 3), "max body": round(most_body, 2), "max shield": round(most_shield, 2), "team": team,
            "place": self.frame_place(centre), "centre": centre,
            "others within": counts_within(foes),
            "team within": counts_within(friends),
            "units": len(self.others) + 1,
            "nearest": [[round(o["distance"], 2), o["kind"], round(o["height"], 2), self.frame_place(o["at"]),
                         round(o["body"], 2), round(o["shield"], 2)]
                        for o in foes if o["distance"] <= LEVEL_NEAR_UNITS][:NEAR_KEPT]}
        self.vital = current
        self.vital_recent = (self.vital_recent + [current])[-RECENT_KEPT:]
        self.note_read(before, current, second)
        self.note_track(centre, shield >= LEVEL_SHIELD_FULL, most_shield <= 0.0, current["second"])

    def vitals_every(self):
        if any(m["speed"] >= MOVER_FAST and m["away"] <= MOVER_FAR for m in self.movers.values()):
            return MOVER_EVERY
        return LEVEL_VITALS_EVERY if self.fight is None else AIM_EVERY if self.tracked else FIGHT_EVERY

    def read_others(self, w, mine, centre, team):
        """Other units with something left of their bodies, and those still to be finished off, the nearest first.
        With no table of the teams at peace read, a unit of another team is taken for an enemy."""
        peace = peace_mask(self.watch_value, team)
        others = []
        for index, kind, obj in w.objects():
            if index == mine:
                continue
            at, vitality = w.read_at(obj + UNIT_CENTRE, VECTOR3.size), read_vitality(w, obj)
            if at is None or vitality is None:
                continue
            at = list(VECTOR3.unpack(at))
            _, _, body, shield = vitality
            if not body > 0.0 and index not in self.finish:
                continue
            other_team = read_team(w, obj)
            held = w.read_at(obj + OBJECT_PARENT, OBJECT_HANDLE.size) if kind == OBJECT_BIPED else None
            others.append({"distance": flat(centre, at), "kind": kind, "index": index, "team": other_team,
                           "rides": held is not None and OBJECT_HANDLE.unpack(held)[0] != -1,
                           "peace": at_peace(team, other_team, peace),
                           "height": at[2] - centre[2], "at": at, "body": body, "shield": shield})
        return sorted(others, key=lambda o: o["distance"])

    def note_read(self, before, current, second):
        """Compare CURRENT with BEFORE to decide whether to record a reading or a hit.
        Keep the first reading and changes in nearby enemy counts, body or shield that meet the reporting thresholds.
        A smaller shield loss can restart the hit timer without adding a hit to the report."""
        body_lost = before["body"] - current["body"] if before is not None else 0.0
        shield_lost = before["shield"] - current["shield"] if before is not None else 0.0
        if (before is None or abs(body_lost) >= BODY_CHANGE or abs(shield_lost) >= SHIELD_CHANGE or
                before["others within"] != current["others within"]) and len(self.vital_rows) < ROWS_KEPT:
            nearest = current["nearest"][0][0] if current["nearest"] else None
            self.vital_rows.append([current["second"], current["game time"], current["body"], current["shield"],
                                    current["place"], current["others within"], nearest])
        if (shield_lost >= HIT_DROP or body_lost >= BODY_CHANGE) and len(self.hits) < HITS_KEPT:
            hit = {k: current[k] for k in ("game time", "body", "shield", "place", "others within", "nearest")}
            hit.update(self.doing())
            hit["fell"] = [round(body_lost, 3), round(shield_lost, 3)]
            hit["run second"] = current["second"]
            self.hits.append(hit)
        if shield_lost >= SHIELD_DROP or body_lost >= BODY_CHANGE:
            self.hit_at = second

    def doing(self):
        """What the unit was at, for a note of a hit or a death."""
        way = self.current_way
        return {"answering": None if self.target is None else list(self.target), "state": self.state,
                "way place": None if way is None else [way["volume"], way["at"] + 1],
                "way aim": None if way is None else way["note"].get("aim")}

    def note_track(self, centre, full, no_shield, second):
        """Add the unit's place to its own track, which a retreat goes back by.
        The track begins anew after a fall of more than TRACK_DROP or a gap of more than LEVEL_TRACK_GAP.
        FULL says that the shield is full, NO_SHIELD that the unit has none."""
        last = self.track[-1] if self.track else None
        if last and (centre[2] < last["at"][2] - TRACK_DROP or flat(last["at"], centre) > LEVEL_TRACK_GAP):
            self.track, last = [], None
        if last is None or flat(last["at"], centre) >= TRACK_STEP:
            self.track = (self.track + [{"at": centre, "full": full or no_shield, "second": second}])[-TRACK_KEPT:]
        elif full:
            last["full"] = True

    def note_vehicles(self, w, second):
        """Record each vehicle near the unit once for the report, as it was first read there.
        The record says where it stood, whether its flag blocks player entry and how many bipeds sat in it. It shows which
        part of a level has a vehicle that could be driven."""
        for o in self.others:
            if o["kind"] != OBJECT_VEHICLE or o["distance"] > VEHICLE_NEAR or o["index"] in self.vehicles or \
                    len(self.vehicles) >= VEHICLES_KEPT:
                continue
            obj = next((a for i, _, a in w.objects((OBJECT_VEHICLE,)) if i == o["index"]), None)
            raw = w.read_at(obj, VEHICLE_READ_SIZE) if obj else None
            if raw is None:
                continue
            child, parent = (h & 0xffff for h in struct.unpack_from("<II", raw, FIRST_CHILD))
            # Count every biped by index. Boarding checks the seat of each full handle for a driver.
            sits = 0
            for _ in range(CHILD_LIMIT):
                if child == 0xffff:
                    break
                inner = w.object_address(child)
                link = w.read_at(inner + NEXT_CHILD, 4) if inner else None
                if link is None:
                    break
                sits += any(i == child for i, _, _ in w.objects((OBJECT_BIPED,)))
                child = struct.unpack("<I", link)[0] & 0xffff
            m = self.movers.get(o["index"]) or {}
            self.vehicles[o["index"]] = {
                "run second": round(second, 1), "place": self.frame_place(o["at"]), "away": round(o["distance"], 1),
                "height": round(o["height"], 1), "kind": struct.unpack_from("<I", raw)[0] & 0xffff, "sit in it": sits,
                "carried": parent != 0xffff, "wreck": unit_flag(raw, UNIT_DEAD_FLAG),
                "closed": unit_flag(raw, VEHICLE_CLOSED),
                "upright": round(VECTOR3.unpack_from(raw, VEHICLE_UP)[2], 2), "peace": o["peace"],
                "speed": round(m.get("speed", 0.0), 1), "after": self.last_passed()}

    def read_strikes(self, w, me, second, after):
        """Record the attackers of the unit at ME, most recent first.
        AFTER is true when the current unit cannot be found and ME comes from its previous handle.
        In that case, save the reading even if the attacker list is empty."""
        if not me:
            return
        raw = w.read_at(me + UNIT_STRIKES, STRIKE_COUNT * STRIKE_RECORD.size)
        vitality = read_vitality(w, me)
        if raw is None or vitality is None:
            return
        got = sorted(((time, amount, handle, player) for time, amount, handle, player in STRIKE_RECORD.iter_unpack(raw)
                      if time > 0 and 0.0 < amount < STRIKE_DAMAGE_LIMIT), reverse=True)
        newest = got[0][0] if got else 0
        known = {o["index"]: o for o in self.others}
        attackers = []
        own, _ = self.unit_was or (None, None)
        for time, amount, handle, _ in got:
            index = None if handle == -1 else handle & 0xffff
            unit = known.get(handle & 0xffff)
            tag = None if index is None else w.read_at(w.object_address(handle) or 0, 4)
            attackers.append({"ago": newest - time, "amount": round(amount, 2), "index": index,
                              "itself": own is not None and handle == own,
                              "definition": None if tag is None else struct.unpack("<I", tag)[0] & 0xffff,
                              "kind": unit and unit["kind"], "away": unit and round(unit["distance"], 2),
                              "peace": unit and unit["peace"]})
        if attackers or after:
            body, shield = vitality[2:]
            self.strike = {"second": round(second, 1), "body": round(body, 3), "shield": round(shield, 3), "after": after,
                           "by": attackers}

    def note_death(self, second, gt):
        """Record a death for the report, with the latest read near the unit's lowest body.
        GT is the game time the level was set back to. The cutoff is fresh_before, the time of the previous poll
        that saw a new script reading, plus DEATH_CUTOFF_ALLOWANCE for rounding.
        Without fresh_before, all recent reads count.
        A read made after the level was loaded again is of the checkpoint, though the game time is
        still the old one until the scripts are read."""
        cut = self.fresh_before
        before = [r for r in self.vital_recent if cut is None or r["second"] <= cut + DEATH_CUTOFF_ALLOWANCE]
        if not before:
            self.vital_recent = []
            return
        lowest = min(r["body"] for r in before)
        last = [r for r in before if r["body"] <= lowest + DEATH_BODY_TOLERANCE][-1]
        struck = self.strike if self.strike is not None and second - self.strike["second"] <= DEATH_STRIKE_AGE else None
        self.deaths.append(dict(self.doing(), **{
            "run second": round(second, 1), "game time": [self.time_high, gt],
            "read near the lowest body": {k: last[k] for k in ("second", "body", "shield", "place", "others within", "team within", "nearest")},
            "lowest body read": round(lowest, 3),
            "hits in the last 30 s": sum(1 for h in self.hits if h["run second"] >= second - 30.0),
            "retreating": self.retreat is not None, "struck": struck}))
        words = strike_words(struck)
        if words:
            self._row(second, "the unit was lost" + words, None)
        self.vital_recent, self.strike, self.unit_was = [], None, None
