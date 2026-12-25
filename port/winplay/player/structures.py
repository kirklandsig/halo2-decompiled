"""port/winplay/player/structures.py: the level's changes of structure, the part of it that is loaded.

Some scripts wait until the index of the current structure is another. The game changes it by itself once the player stands
in one of certain trigger volumes: the scenario holds a table of them, and each row says which structure it is for and which
it leads to. So for such a wait the player goes for a row's volume as for any other."""

from winplay.memory import watch_specs
from winplay.player.common import LEVEL_GO_ON, LEVEL_SLEEP_UNTIL, TEAMS_AT_PEACE, TEAMS_AT_PEACE_AT, VOLUME_NONE
from winplay.player.scripts_read import expr_calls, script_global_spec, structure_wanted

LEVEL_EQUAL = 13                                # the script function that compares two values for being the same
STRUCTURE_NOW = "g_scenario_loaded_structure:u16"
STRUCTURE_COUNT = "g_scenario->0x130:i32"       # the table's rows
STRUCTURE_ROWS = "g_scenario->0x134->0x%x:u16"    # a field of a row
STRUCTURE_ROW = 14                              # bytes a row
STRUCTURE_FIELDS = (("volume", 0), ("from", 2), ("to", 4))
STRUCTURE_MOST = 64                             # rows read at most
STRUCTURE_INSIDE = 30.0                         # seconds in a volume that changes nothing: that row is left alone
CHANGES_KEPT, ROWS_TOLD = 40, 24                # the changes the report keeps, the rows of a table it shows


def structure_specs():
    """What the level answer has watched for this; and the teams at peace with the player's, which the fight reads."""
    return [STRUCTURE_NOW, STRUCTURE_COUNT, TEAMS_AT_PEACE % (TEAMS_AT_PEACE_AT + 2)]


class Structures:
    """The changes of structure: which can be gone for, and the one that is."""

    def fresh(self):
        self.change = None              # the change gone for now: {"row", "volume", "from", "to", ...}
        self.changes = []               # each one gone for, for the report
        self.tables = []                # the level's table as read: [{run second, now, rows}]
        self.structures_left = {}       # the structures the player's own changes left: the game time of each
        self.backs_noted = set()        # the rows back to one of those, told once

    def globals_read(self, tests):
        """Whether the level's script globals read as TESTS [(number, "is" or "not", value)] ask, and what they read. The
        level's flags are one byte, so each one's low byte counts."""
        values = [self.watch_value(script_global_spec(number)) for number, _, _ in tests]
        values = [v & 0xff if isinstance(v, int) else None for v in values]
        return all(v is not None and (v == wanted) == (how == "is") for v, (_, how, wanted) in zip(values, tests)), values

    def program(self):
        """What reads the going program's memory, or None while it cannot be read."""
        return self.watcher if self.watcher is not None and self.watcher.mem is not None else None

    def watch_value(self, spec):
        """One value of the going game by a watch's spec; None when it cannot be read."""
        parsed = watch_specs([spec])[0]
        return self.program().value(parsed[0]) if parsed and self.program() else None

    def structure_now(self):
        """The index of the level's current structure, or None."""
        v = self.watch_value(STRUCTURE_NOW)
        return None if v is None or v == VOLUME_NONE else v

    def structure_rows(self):
        """The level's table of structure changes: [{row, volume, from, to}]."""
        count = self.watch_value(STRUCTURE_COUNT)
        if count is None or not 0 < count <= 0x1000:
            return []
        rows = []
        for k in range(min(count, STRUCTURE_MOST)):
            row = {"row": k}
            for name, at in STRUCTURE_FIELDS:
                row[name] = self.watch_value(STRUCTURE_ROWS % (STRUCTURE_ROW * k + at))
            if all(row[name] is not None for name, _ in STRUCTURE_FIELDS):
                rows.append(row)
        return rows

    def note_table(self, now_at, table, scripts, second):
        """The table as it stands, a row of the report when it is another than before."""
        if self.tables and self.tables[-1]["now"] == now_at and self.tables[-1]["rows"] == len(table):
            return
        if len(self.tables) < CHANGES_KEPT:
            self.tables.append({"run second": round(second, 1), "now": now_at, "rows": len(table),
                                "table": [[r["volume"], r["from"], r["to"]] for r in table], "waiting": sorted(scripts)})
        self._row(second, "the level's structure index is %d; its table of structure changes has %d rows (volume, from, to): "
                          "%s" % (now_at, len(table), ", ".join("%d %d %d" % (r["volume"], r["from"], r["to"])
                                                                for r in table[:ROWS_TOLD]) or "-"), None)

    def leads_back(self, row):
        """Whether a row leads back to a structure the player's own change left, and that way is not open yet. A run from a
        kept save has seen no change: there every row counts so, unless the unit stands by the way to its volume."""
        left = row["to"] in self.structures_left or self.resumed and self.unit_at is not None and self.ways and \
            not self.ways_off and row["volume"] in self.ways["ways"] and \
            self.way_near(row["volume"], None, self.unit_at) is None
        return left and not self.back_open(row["to"])

    def structure_waits(self, threads, second):
        """The changes to go for while a thread waits on the structure's index: [(script, volume, row, first)], those that
        lead toward the index it wants before the others. FIRST: a stand has ended for that script, so its change comes
        before the other scripts' waits."""
        waiting = [(script not in self.go_on, script, structure_wanted(expr)) for _, script, _, expr, _, chain in threads
                   if LEVEL_SLEEP_UNTIL in chain and expr_calls(expr) & set(LEVEL_GO_ON)]
        now_at = self.structure_now() if waiting else None
        if now_at is None:
            return []
        table = self.structure_rows()
        self.note_table(now_at, table, set(w[1] for w in waiting), second)
        # (not for a wait the index answers already: the threads may have been read just before the change)
        answered = [(t[1], now_at) for t in threads if t[3] and LEVEL_EQUAL in expr_calls(t[3])]
        waiting = sorted(w for w in waiting if w[1:] not in answered)
        if not waiting:
            return []
        late, script, wanted = waiting[0]
        rows = []
        for r in table:
            if r["from"] != now_at or r["to"] in (now_at, VOLUME_NONE) or r["volume"] == VOLUME_NONE:
                continue
            if not self.leads_back(r):
                away = 0 if wanted is None or abs(r["to"] - wanted) < abs(now_at - wanted) else 1
                rows.append(dict(r, wanted=wanted, away=away))
            elif (script, r["row"]) not in self.backs_noted:
                self.backs_noted.add((script, r["row"]))
                self._row(second, "script %d waits for the structure index %s: row %d (volume %d, %d to %d) leads back to a "
                                  "structure the %s left, and is not gone for" % (
                                      script, "?" if wanted is None else wanted, r["row"], r["volume"], r["from"], r["to"],
                                      "answer's own change" if r["to"] in self.structures_left else "run before the save"),
                          None)
        return [(script, r["volume"], r, not late) for r in sorted(rows, key=lambda r: (r["away"], r["row"]))]

    def begin_change(self, c, second):
        """The change of a chosen row (choosing.Choice) is gone for."""
        row = c.row
        self.change = {"script": c.script, "row": row["row"], "volume": c.volume, "from": row["from"], "to": row["to"],
                       "wanted": row.get("wanted"), "run second": round(second, 1), "done at": None, "became": None,
                       "left": None}
        self.hop["structure"] = [row["row"], row["from"], row["to"]]
        if len(self.changes) < CHANGES_KEPT:
            self.changes.append(self.change)

    def change_over(self, second, r, fresh):
        """Whether the change gone for is done, for the index reads another now, or is given up."""
        change = self.change
        now_at = self.structure_now() if fresh else change["from"]
        if now_at is not None and now_at != change["from"]:
            self.note_passed(second)
            self.close_way("the structure changed", second)
            change["done at"], change["became"] = round(second, 1), now_at
            self.structures_left[change["from"]] = change.pop("not yet at", 0)
            self._row(second, "the level's structure index went from %d to %d: the change is done" % (
                change["from"], now_at), r)
            self.end_search("the structure changed", second)
            self.drop_wait()
            return True
        inside = r["second"] - self.inside_since if self.state == "inside" and self.inside_since is not None else 0.0
        if inside < STRUCTURE_INSIDE:
            return False
        self.left.add(self.target)
        change["left"] = round(second, 1)
        self._row(second, "inside volume %d for %.0f s and the structure index still %d: this row is left alone" % (
            self.index, inside, change["from"]), r)
        self.end_search("the structure did not change", second)
        self.not_inside(r)
        self.drop_wait()
        return True

    def back_open(self, to):
        """Whether the structure TO, which the player's own change left, may be gone back to: some script was first seen at a
        volume's wait since that change, and every one seen at one since has ended or waits for the structure itself."""
        since = self.structures_left.get(to, -1)
        return any(at > since for at in self.volume_scripts.values()) and all(
            self.waiting_now.get(s, "finished") in ("structure", "finished")
            for s, at in self.volume_seen.items() if at > since)
