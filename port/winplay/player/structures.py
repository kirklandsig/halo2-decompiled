"""Find trigger volumes that change which part of a level is loaded and read game values for the player.

Some scripts wait for a particular structure index. Each row of the scenario's table gives a trigger volume,
the source structure and the structure the game requests when the volume and source both match.

Other parts of the player use watch_value() to read game memory and globals_read() to test script flags."""

from winplay.memory import watch_specs
from winplay.player.common import VOLUME_NONE
from winplay.player.scripts_read import expr_calls, is_structure_wait, script_global_spec, structure_wanted
from winplay.player.vitals import peace_mask_spec

LEVEL_EQUAL = 13                                # the script function that compares two values for being the same
STRUCTURE_NOW = "g_scenario_loaded_structure:u16"
STRUCTURE_COUNT = "g_scenario->0x130:i32"       # the table's rows
STRUCTURE_FIELD_SPEC = "g_scenario->0x134->0x%x:u16"    # a field of a row
STRUCTURE_ROW_SIZE = 14                         # bytes per row
STRUCTURE_FIELDS = (("volume", 0), ("from", 2), ("to", 4))
STRUCTURE_COUNT_MAX = 0x1000                    # reject the entire table above this count
STRUCTURE_MOST = 64                             # rows read at most
STRUCTURE_INSIDE = 30.0                         # seconds in a volume that changes nothing: that row is left alone
CHANGES_KEPT, ROWS_TOLD = 40, 24                # the changes the report keeps, the rows of a table it shows


def structure_specs():
    """Return watch specifications for the current structure index, the number of rows in the structure table
    and the teams at peace with the player's team, which is team 1."""
    return [STRUCTURE_NOW, STRUCTURE_COUNT, peace_mask_spec(1)]


class Structures:
    """The changes of structure: which can be gone for, and the one that is."""

    def fresh(self):
        self.change = None              # the change gone for now: {"row", "volume", "from", "to", ...}
        self.changes = []               # each one gone for, for the report
        self.tables = []                # table snapshots with time, index, row count, entries and waiting scripts
        self.structures_left = {}       # structure left -> last game time seen there before the change, or 0
        self.backs_noted = set()        # the rows taken to lead back, told once per script

    def globals_read(self, tests):
        """Return (all tests pass, values read) for TESTS of the form (global number, "is" or "not", value).
        Use each flag's low byte. An unreadable flag gives None and fails its test."""
        values = [self.watch_value(script_global_spec(number)) for number, _, _ in tests]
        values = [v & 0xff if isinstance(v, int) else None for v in values]
        return all(v is not None and (v == wanted) == (how == "is")
                   for v, (_, how, wanted) in zip(values, tests)), values

    def globals_hold(self, tests):
        """Whether all of TESTS pass (globals_read)."""
        holds, _ = self.globals_read(tests)
        return holds

    def program(self):
        """What reads the going program's memory, or None while it cannot be read."""
        return self.watcher if self.watcher is not None and self.watcher.mem is not None else None

    def watch_value(self, spec):
        """One value of the going game by a watch's spec; None when it cannot be read."""
        parsed, _ = watch_specs([spec])
        if not parsed:
            return None
        reader = self.program()
        return reader.value(*parsed) if reader else None

    def structure_now(self):
        """The index of the level's current structure, or None."""
        v = self.watch_value(STRUCTURE_NOW)
        return None if v is None or v == VOLUME_NONE else v

    def structure_rows(self):
        """The level's table of structure changes: [{row, volume, from, to}]."""
        count = self.watch_value(STRUCTURE_COUNT)
        if count is None or not 0 < count <= STRUCTURE_COUNT_MAX:
            return []
        rows = []
        for k in range(min(count, STRUCTURE_MOST)):
            row = {"row": k}
            for name, at in STRUCTURE_FIELDS:
                row[name] = self.watch_value(STRUCTURE_FIELD_SPEC % (STRUCTURE_ROW_SIZE * k + at))
            if all(row[name] is not None for name, _ in STRUCTURE_FIELDS):
                rows.append(row)
        return rows

    def note_table(self, now_at, table, scripts, second):
        """Report the table on the first read or when the structure index or row count changes."""
        if self.tables and self.tables[-1]["now"] == now_at and self.tables[-1]["rows"] == len(table):
            return
        if len(self.tables) < CHANGES_KEPT:
            self.tables.append({"run second": round(second, 1), "now": now_at, "rows": len(table),
                                "table": [[r["volume"], r["from"], r["to"]] for r in table], "waiting": sorted(scripts)})
        self._row(second, "the level's structure index is %d; its table of structure changes has %d rows (volume, from, to): "
                          "%s" % (now_at, len(table), ", ".join("%d %d %d" % (r["volume"], r["from"], r["to"])
                                                                for r in table[:ROWS_TOLD]) or "-"), None)

    def leads_back(self, row):
        """Whether to postpone a return to a structure the player has left.
        After loading a save, also treat a row as a return if its volume has a way with no nearby waypoint found."""
        left = row["to"] in self.structures_left or self.resumed and self.unit_at is not None and self.ways and \
            not self.ways_off and row["volume"] in self.ways["ways"] and \
            self.way_near(row["volume"], None, self.unit_at) is None
        return left and not self.back_open(row["to"])

    def structure_waits(self, threads, second):
        """Choose one waiting script and return its possible changes as [(script, volume, row, first)].
        Prefer scripts whose stand ended for a structure change. FIRST gives their changes a better rank than ordinary
        volume waits. Nearby ways and preceding volumes take priority over rank.
        List rows that bring the index closer to the requested value first."""
        waiting = [(script not in self.go_on, script, structure_wanted(expr))
                   for _, script, _, expr, _, chain in threads
                   if is_structure_wait(chain, expr)]
        now_at = self.structure_now() if waiting else None
        if now_at is None:
            return []
        table = self.structure_rows()
        self.note_table(now_at, table, {script for _, script, _ in waiting}, second)
        # (not for a wait the index answers already: the threads may have been read just before the change)
        equality_scripts = {t.script for t in threads if t.expression and LEVEL_EQUAL in expr_calls(t.expression)}
        waiting = sorted((late, script, wanted) for late, script, wanted in waiting
                         if wanted != now_at or script not in equality_scripts)
        if not waiting:
            return []
        late, script, wanted = waiting[0]
        rows = []
        for r in table:
            if r["from"] != now_at or r["to"] in (now_at, VOLUME_NONE) or r["volume"] == VOLUME_NONE:
                continue
            if not self.leads_back(r):
                priority_penalty = 0 if wanted is None or abs(r["to"] - wanted) < abs(now_at - wanted) else 1
                rows.append(dict(r, wanted=wanted, priority_penalty=priority_penalty))
            elif (script, r["row"]) not in self.backs_noted:
                self.backs_noted.add((script, r["row"]))
                self._row(second, "script %d waits for the structure index %s: row %d (volume %d, %d to %d) leads back to a "
                                  "structure the %s left, and is not gone for" % (
                                      script, "?" if wanted is None else wanted, r["row"], r["volume"], r["from"], r["to"],
                                      "answer's own change" if r["to"] in self.structures_left else "run before the save"),
                          None)
        return [(script, r["volume"], r, not late) for r in sorted(rows, key=lambda r: (r["priority_penalty"], r["row"]))]

    def begin_change(self, c, second):
        """Start tracking the structure change selected by C (choosing.Choice).
        Record its row and both structure indices on the current walk."""
        row = c.row
        self.change = {"script": c.script, "row": row["row"], "volume": c.volume, "from": row["from"], "to": row["to"],
                       "wanted": row.get("wanted"), "run second": round(second, 1), "done at": None, "became": None,
                       "left": None}
        self.trip["structure"] = [row["row"], row["from"], row["to"]]
        if len(self.changes) < CHANGES_KEPT:
            self.changes.append(self.change)

    def change_over(self, second, r, fresh):
        """Return True when the index changes or the unit spends STRUCTURE_INSIDE seconds inside without a change.
        Check the index only on a fresh read of the scripts. Drop the wait in either case."""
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
        self.finish_stay(r)
        self.drop_wait()
        return True

    def back_open(self, to):
        """Allow a return to TO once a new script has waited for a volume after the change.
        Every script seen waiting for a volume after the change must also have finished or be waiting for a structure."""
        since = self.structures_left.get(to, -1)
        return any(at > since for at in self.volume_scripts.values()) and all(
            self.waiting_now.get(s, "finished") in ("structure", "finished")
            for s, at in self.volume_seen.items() if at > since)
