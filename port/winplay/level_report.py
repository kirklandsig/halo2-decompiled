"""Format LevelAnswer.summary() from player/level.py as the level section of the run report.

Start with level_text(). It calls the functions below to describe the player's unit, its errands,
the routes it takes, the scripts it waits for and the changes to the level. Recorded waits and
walk rows come last when present.

The harness infers a return to a checkpoint from a drop in game time during play."""

from winplay.player.common import LEVEL_VITALS_EVERY
from winplay.player.doors import DOOR_NOT_ITSELF, DOOR_ONE_SIDE, DOOR_ONE_SIDE_PLAYER, DOOR_STAYS
from winplay.player.vitals import LEVEL_NEAR_UNITS, VEHICLE_NEAR, strike_words
from winplay.player.vitals import UNIT_DISTANCES
from winplay.player.volume import VOLUME_ROW_KEYS
from winplay.player.way_files import way_name
from winplay.report_words import ROWS_SHOWN, listed, place, plural, shown, table

WALK_HEADS = tuple(key.capitalize() for key in VOLUME_ROW_KEYS)
# These limits apply only to the text report. The run keeps its full summary in report.json.
NEAREST_UNITS_SHOWN, DEATHS_SHOWN, HITS_SHOWN = 3, 12, 8
DODGES_SHOWN, HUNTS_SHOWN, FIGHTS_SHOWN, RETREATS_SHOWN = 16, 20, 30, 10
WEAPON_READS_SHOWN, BURST_GROUPS_SHOWN, BARRED_WEAPONS_SHOWN = 24, 16, 20
WEAPON_TRIPS_SHOWN, FETCHES_SHOWN = 12, 20
VEHICLES_SHOWN, SIDED_DOORS_SHOWN, DOOR_READS_SHOWN = 60, 12, 24
STRUCTURE_ROWS_SHOWN = 24


def level_text(v):
    """The lines for the summary V."""
    lines = ["", "The level answer (--answer-level, volume tests by script function%s %s): from run second %s; the state at the "
                 "end: %s; %d walks, %d turns, %d steps aside, %d stalls." % (
                     plural(len(v["tests"])), listed(v["tests"]), shown(v["began at run second"], "%.0f"),
                     v["state at the end"], v["walks"], v["turns"], v["steps aside"], v["stalls"])]
    lines += vitality_text(v["vitality"])
    lines += errands_text(v)
    if v["way file"]:
        lines += way_file_text(v["way file"])
    lines += structures_text(v) + waits_text(v)
    for q in v["searches"]:
        lines += search_text(q)
    lines += planner_text(v) + doors_text(v["doors"]) + story_text(v)
    if v["problem"]:
        lines.append(v["problem"] + ".")
    if v["waits"]:
        lines += ["", "Each wait read (run second, script, the innermost function; the innermost frame's expression):"]
        lines += ["  %7.0f s  script %d, function %d%s: %s" % (
            w["run second"], w["script"], w["function"],
            " (volume%s %s)" % (plural(len(w["volumes"])), listed(w["volumes"])) if w["volumes"] else "", w["expression"])
            for w in v["waits"]]
    return lines + ([""] if v.get("rows") else []) + walk_table(v.get("rows"), "level.tsv")


def walk_table(rows, file):
    """The rows of a walk to a volume."""
    return table(WALK_HEADS, [["%.0f" % r["run second"], r["what"]] + [shown(r.get(k)) for k in VOLUME_ROW_KEYS[2:]]
                              for r in rows or []], ROWS_SHOWN, file)


# ---- the unit

def nearest_words(near):
    """The units near at a read, in words."""
    return "; ".join("%.1f away (%s, %+.1f high, at %s, body %.2f)" % (
        away, "a biped" if kind == 0 else "a vehicle", high, place(at[:2], "%.1f"), body)
        for away, kind, high, at, body, *_ in near[:NEAREST_UNITS_SHOWN]) or "none within %g" % LEVEL_NEAR_UNITS


def ending_text(event):
    """Give the outcome and time of a hunt, retreat or fight, keeping the dash for an unknown time."""
    return "%s at %s" % (event["ended"] or "still going", shown(event["to"], "%.1f s"))


def vitality_text(vt):
    """The unit's vitality, its hits and deaths, and what it did about them."""
    if not vt["reads kept"] and not vt["last"]:
        return []
    hits, deaths, last = vt["hits"], vt["deaths"], vt["last"]
    lines = ["  the player's unit (normally every %g s, more often in fights, while aiming or near fast-moving vehicles): "
             "body and shield vitality, and the enemies within %g, %g and %g, flat: %d reads kept, %d hits, %d deaths "
             "(set backs after its reads), %d retreats%s" % (
                 LEVEL_VITALS_EVERY, *UNIT_DISTANCES, len(vt["reads kept"]), len(hits), len(deaths), len(vt["retreats"]),
                 "" if vt["retreat"] else " (the retreat off)")]
    if last:
        lines.append("    the last read at %.1f s: body %.2f of %.2f, shield %.2f of %.2f at %s in the start frame; enemies "
                     "within %s: %s; units at peace with it: %s; units in all %s" % (
                         last["second"], last["body"], last["max body"], last["shield"], last["max shield"], place(last["place"]),
                         listed(UNIT_DISTANCES), listed(last["others within"]), listed(last["team within"]), last["units"]))
    lines += [death_line(d) for d in deaths[:DEATHS_SHOWN]]
    if hits:
        lines.append("    the first hits (run second, body, shield, the fall, place, the nearest enemies):")
        lines += ["      %.1f s  body %.2f  shield %.2f  -%.2f/-%.2f  at %s  %s" % (
            h["run second"], h["body"], h["shield"], h["fell"][0], h["fell"][1], place(h["place"]), nearest_words(h["nearest"]))
            for h in hits[:HITS_SHOWN]]
    fights = vt["fights"]
    bursts, looks, gone, taken, let_be = (
        sum(f[key] for f in fights) for key in ("bursts", "looks", "gone", "taken", "let be"))
    lines.append("    the fight%s: %d fights, %d bursts, %d look pushes, %d enemies gone, %.2f of their vitality taken, %d let "
                 "be (no burst told); %d stands after a set back" % (
                     "" if vt["fight"] else " (off)", len(fights), bursts, looks, gone, taken, let_be,
                     len(vt["stands after a set back"])))
    if vt["dodged"]:
        lines.append("    stepped aside from a vehicle that came: %d times (run second, how far away, its speed, the seconds "
                     "left, how far to its side; body and shield before and after are in the hits): %s" % (
                         vt["dodged"], "; ".join("%.0f s, %.1f, %.1f, %.1f, %.1f" % (
                             d["run second"], d["away"], d["speed"], d["seconds"], abs(d["aside"]))
                         for d in vt["dodges"][:DODGES_SHOWN])))
    lines += arms_text(vt["arms"])
    lines += ["    a walk to the enemies a script waits for (a squad's end) from %.1f s at %s: %d pushes, %d that moved the unit "
              "little, %d enemies let be; %s" % (
                  h["run second"], place(h["place"]), h["pushes"], h["blocked"], h["let be"], ending_text(h))
              for h in vt["hunts"][:HUNTS_SHOWN]]
    lines += [fight_line(f) for f in fights[:FIGHTS_SHOWN]]
    lines += ["    retreat at %.1f s (shield %.2f, body %.2f, at %s): back %.1f%s, %d pushes, %d places passed over; %s" % (
        rt["run second"], rt["shield"] or 0.0, rt["body"] or 0.0, place(rt["place"]), rt["back"],
        "" if rt.get("cover") is None else " to a place out of sight", rt["pushes"], rt["passed over"],
        ending_text(rt)) for rt in vt["retreats"][:RETREATS_SHOWN]]
    return lines


def death_line(d):
    """Format one death and the readings that explain it.
    player/vitals.py considers the last six vitality readings. If a previous poll found fresh script data,
    it excludes readings whose rounded times are more than 0.05 seconds past that poll.
    Among the remaining readings, it selects the latest within 0.01 of the lowest body vitality."""
    near_lowest, way = d["read near the lowest body"], d.get("way place")
    return "    death at %.1f s (game time %s to %s, %s%s): the last reading near the lowest body vitality at %.1f s, " \
        "body %.2f, shield %.2f at %s; %d hits in the 30 s before; enemies within %s: %s; nearest: %s%s" % (
            d["run second"], d["game time"][0], d["game time"][1],
            "answering volume %d" % d["answering"][1] if d["answering"] else "no wait answered",
            "" if not way else ", way %s place %d" % (
                "to " + way_name(None, d.get("way aim")) if way[0] is None else way[0], way[1]),
            near_lowest["second"], near_lowest["body"], near_lowest["shield"], place(near_lowest["place"]),
            d["hits in the last 30 s"], listed(UNIT_DISTANCES), listed(near_lowest["others within"]),
            nearest_words(near_lowest["nearest"]), strike_words(d.get("struck")))


def fight_line(f):
    def body_and_shield(values):
        return " ".join(shown(x, "%.2f") for x in values or [None])
    return "    fight at %.1f s at %s (%d enemies, the nearest %.2f; body and shield %s): %d bursts, %d look pushes, %d gone, " \
        "%.2f taken, %d let be%s%s; %s, body and shield %s" % (
            f["run second"], place(f["place"]), f["enemies"], f["nearest"],
            body_and_shield(f["before"]), f["bursts"], f["looks"],
            f["gone"], f["taken"], f["let be"],
            ", %d held for an ally" % f["ally in the line"] if f.get("ally in the line") else "",
            "".join(", %d %s" % (f[k], k) for k in ("blows", "swaps", "charges", "throws") if f.get(k)),
            ending_text(f), body_and_shield(f["after"]))


def arms_text(arms):
    """The weapons held, what their fire took, and those gone for."""
    lines = []
    if arms["reads"]:
        held = "; ".join("%.0f s %s" % (second, ", ".join("%s%d+%d" % ("*" if k == slot else "", loaded, spare)
                                                       for k, (_, loaded, spare) in enumerate(weapons)) or "none")
                         for second, slot, weapons in arms["reads"][:WEAPON_READS_SHOWN])
        lines.append("    the weapons held (a row as one changed, or the rounds went up or fell to none; loaded and not, the "
                     "one in hand marked): %s; %d changes of the weapon in hand, %d blows" % (held, arms["swaps"], arms["blows"]))
    if arms["loaded"]:
        lines.append("    loaded between fights: %d times" % arms["loaded"])
    reads, on, fired, seconds = arms["aim by the look rule"]
    if reads:
        lines.append("    the view kept on enemies by the game's look rule: %d reads in %.1f s, on the enemy at %d, firing at "
                     "%d" % (reads, seconds, on, fired))
    if arms["told"]:
        lines.append("    a second of fire (weapon, the enemy's distance: times, rounds used, vitality taken): %s" %
                     "; ".join("%s, %s: %d, %d, %.2f" % tuple(row) for row in arms["told"][:BURST_GROUPS_SHOWN]))
    barred = arms["weapons no player may take"]
    if barred:
        lines.append("    weapons with rounds that no player may take, left: %d (rounds: %s)" % (
            len(barred), listed(barred[:BARRED_WEAPONS_SHOWN], "%d", " ")))
    lines += ["    a weapon gone to at %.1f s, %.2f away with %d rounds: %d pushes, %d holds; %s" % (
        h["run second"], h["away"], h["rounds"], h["pushes"], h["holds"], shown(h["taken"], "taken at %.1f s", "not taken"))
        for h in arms["weapons gone to"][:WEAPON_TRIPS_SHOWN]]
    lines += ["    a weapon with %d rounds, %.2f away, fetched from %.1f s with %d left (a way of %.1f): %s%s%s" % (
        h["rounds"], h["away"], h["run second"], h["had"], h["length"] or 0.0, h["ended"] or "still gone for",
        shown(h["taken"], ", at %.1f s", ""), "".join("; the button held %.2f from it%s" % (
            q["away"], ", of a kind held" if q["slots of its kind"] else "") for q in h.get("presses") or []))
        for h in arms["weapons fetched"][:FETCHES_SHOWN]]
    return lines


# ---- its errands

def errands_text(v):
    """What the unit was on board of, sat in, used and struck at."""
    lines = ["  On board of an object at run second %.0f, at %s of its frame, %d of its crew there: %d times at the post, %d calls "
             "down the slope (%d grenades or shots), %d times down, %d up again hurt, %d to the roof, %d behind the wall, %d "
             "places passed over; %s." % (
                 d["run second"], place(d["place"]), d["crew"], d["posts"], d["calls"], d["throws"], d["downs"],
                 d["ups"], d["roofs"], d["hides"], d["passed over"],
                 "still there at the end" if d["to"] is None else "it ended at %.0f: %s" % (d["to"], d["ended"]))
             for d in v["on board"]]
    lines += vehicles_text(v["vehicles"])
    lines += ["  Object %d, struck at with a blade from %.0f s for volume %d: %d strokes, %s." % (
        n["object"], n["run second"], n["volume"], n["strokes"], shown(n["gone"], "down at %.0f s", "not down"))
        for n in v["struck down"]]
    for n in v["switches"]:
        moved = n["moved"]
        lines.append("  The switch beside the way to volume %d, at %s, from %.0f s: used %d %s, %s." % (
            n["volume"], place(n["place"], "%.1f"), n["run second"], n["presses"], plural(n["presses"], "time"),
            "not done" if moved is None else "nothing near it moved" if not moved else
            "it moved %s %s" % (plural(len(moved), "object"), listed(moved))))
    lines += ["  The way to volume %s was changed for another of the file's at a shut door, %d %s since the last set back." % (
        vol, n, plural(n, "time")) for vol, n in sorted(v["other ways"].items(), key=lambda q: int(q[0]))]
    lines += ["  In a vehicle's seat %d from %.0f s, for volume %s: %s." % (
        n["seat"], n["from"], shown(n["volume"]),
        "still there at the end" if n["to"] is None else "out at %.0f s, %s" % (n["to"], n["ended"])) for n in v["flights"]]
    return lines + ["  script %d's wait for volume %d went first: the way file has a way to it near the unit, and none to a "
                    "nearer wait" % (script, vol) for script, vol in v["way first"]]


def vehicles_text(vehicles):
    """The vehicles that came near."""
    if not vehicles:
        return []
    free = sum(1 for q in vehicles if not (q["sit in it"] or q["wreck"] or q["closed"] or q["carried"]))
    lines = ["  Vehicles within %g of the unit: %d, of them %d that nobody sat in and the game lets the player into; each as "
             "first read:" % (VEHICLE_NEAR, len(vehicles), free)]
    for q in vehicles[:VEHICLES_SHOWN]:
        lines.append("    at %.0f s, %s volume %s: kind %d at %s, %.1f away and %+.1f in height, %s%s%s%s, up %.2f, speed %.1f" % (
            q["run second"], "before any" if q["after"] is None else "after", shown(q["after"], none=""), q["kind"],
            place(q["place"], "%.1f"), q["away"], q["height"], "%d in it" % q["sit in it"] if q["sit in it"] else "empty",
            ", a wreck" if q["wreck"] else "", ", closed to the player" if q["closed"] else "",
            ", on something" if q["carried"] else "", q["upright"], q["speed"]))
    return lines


def doors_text(doors):
    """Summarize all recorded doors and their flags. Show state changes for doors near the unit."""
    if not doors:
        return []
    sided = [d for d in doors if d["flags"] & (DOOR_ONE_SIDE | DOOR_ONE_SIDE_PLAYER) and not d["flags"] & DOOR_NOT_ITSELF]
    lines = ["The level's doors read: %d; %d do not open by themselves, %d stay shut to a player's unit on their front side%s; "
             "%d came near the unit." % (
                 len(doors), sum(1 for d in doors if d["flags"] & DOOR_NOT_ITSELF), len(sided),
                 "" if not sided else " (%s)" % "; ".join(
                     "%s facing %.0f" % (place(d["place"], "%.1f"), d["faces"]) for d in sided[:SIDED_DOORS_SHOWN]),
                 sum(1 for d in doors if d["rows"]))]
    words = ((DOOR_NOT_ITSELF, "does not open by itself"), (DOOR_STAYS, "stays open"),
             (DOOR_ONE_SIDE, "shut to units on its front side"),
             (DOOR_ONE_SIDE_PLAYER, "shut to a player's unit on its front side"))
    for d in doors:
        if d["rows"]:
            how = ", ".join(w for bit, w in words if d["flags"] & bit) or "opens by itself to any unit"
            lines.append("A door (object %d) at %s, facing %.0f degrees, its radius %.2f (%s; flags 0x%x): %s." % (
                d["object"], place(d["place"]), d["faces"], d["radius"], how, d["flags"], "; ".join(
                    "%.1f s %s, the unit %.2f away at its %s, %d %s in its radius" % (
                        second, state, away, side, n, plural(n, "other"))
                    for second, state, _, away, side, n, *_ in d["rows"][:DOOR_READS_SHOWN])))
    return lines


# ---- the ways

def way_file_text(wf):
    """What the way file said, and what came of it."""
    first = wf["first read"]
    ways = ", ".join("%s (%d places)" % kv for kv in sorted(wf["ways"].items(), key=lambda kv: int(kv[0]))) or "-"
    lines = ["The way file %s (for a level of %s trigger volumes): ways to volume%s %s; holds on %s; stand places after %s; "
             "avoided places for %s; run to %s%s%s; its places' frame from %s%s%s." % (
                 wf["file"], shown(wf["level"]), plural(len(wf["ways"])), ways, listed(wf["holds"]), listed(wf["stands"]),
                 listed(wf["avoid"]), listed(wf["runs"]), ", dash to " + listed(wf["dashes"]) if wf["dashes"] else "",
                 ", rests on the way to " + listed(wf["rests"]) if wf["rests"] else "", wf["frame from"] or "no read yet",
                 "" if not first else "; the run's first settled read of the player at %.2f %.2f %.2f in it, its view %.1f "
                 "degrees from the frame's" % tuple(first), "" if not wf["not used"] else "; NOT USED: %s" % wf["not used"])]
    lines += ["The way file had changed and was read again at %.0f s (ways new or changed: %s)." % (at, listed(told))
              for at, told in wf["read again"]]

    def held(words, h):
        return words % (h["script"], h["volume"]) + " (%s; %.0f s at most) from %.0f s: %s." % (
            " and ".join(h["tests"]), h["most"], h["from"],
            "to the run's end" if h["to"] is None else "to %.0f s, %s" % (h["to"], h["why"]))
    lines += [held("Script %d's wait for volume %d too early", h) for h in wf["too early"]]
    lines += [held("A hold on script %d's volume %d", h) for h in wf["held"]]
    lines += ["The stand place after volume %d's wait, from %.0f s: %s away, %d %s; %s%s." % (
        n["volume"], n["run second"], shown(n["from"], "%.2f"), n["pushes"], plural(n["pushes"], "push", "es"),
        n["ended"] or "still walked to at the run's end", shown(n["left"], " (%.2f from it)", "")) for n in wf["stood"]]
    lines += ["A detour from %.0f s, %d places, %s long, back to the file's way to %s%s (try %d)." % (
        d["run second"], d["places"], shown(d["length"], "%.1f"), way_name(d["volume"]),
        "" if d["back at"] is None else " at %.1f %.1f %.1f" % tuple(d["back at"]), d["try"]) for d in wf["detours"]]
    return lines + [walked_line(n) for n in wf["walked"]]


def walked_line(n):
    """One route attempt, even if the unit never joined the route."""
    linked, again = n.get("with the ways to"), n.get("rejoined")
    return "The %sway to %s%s from %.0f s: %s; %d places reached of %d, %d pushes (%d failed), %d steps back; %s.%s" % (
        "planned " if n.get("planned") else "", way_name(n["volume"], n.get("aim")),
        " (after the file's way%s to %s)" % (plural(len(linked)), listed(linked)) if linked else "", n["run second"],
        shown(n["joined"], "joined at place %d", "not joined"),
        n["reached"], n["places"], n["pushes"], n["failed"], n["backs"],
        "still walked at the run's end" if n["ended"] is None else
        "ended%s: %s" % (shown(n["to"], " at %.0f s", ""), n["ended"]),
        " It went on %d %s at a place ahead whose height fitted the unit's." %
        (again, plural(again, "time")) if again else "")


def planner_text(v):
    """What the planner was asked for."""
    lines = []
    if v["sights"][0]:
        lines.append("  which enemies the unit can see, asked %d times: %d reads of one in sight, %d of one behind a wall" %
                     tuple(v["sights"]))
    for n in v["plans"]:
        if n["answered"] is None:
            what = "no answer by the run's end"
        elif not n["places"]:
            what = "none, %s" % n["why"]
        else:
            what = "%d places, %.1f long, %.1f s to plan%s" % (
                n["places"], n["length"], n["seconds"], "" if n["whole"] else "; it ends %.1f short (%s)" % (n["left"], n["why"]))
        lines.append("A planned way to %s asked for at %.0f s (try %d): %s." % (
            way_name(n["volume"]), n["run second"], n["try"], what))
    return lines


# ---- the waits

def structures_text(v):
    """The level's structure, and the changes of it gone for."""
    lines = ["The level's structure index read %d at %.0f s (waited on by script%s %s); its table of structure changes: %d rows "
              "(volume, from, to): %s." % (t["now"], t["run second"], plural(len(t["waiting"])), listed(t["waiting"]), t["rows"],
                                           "; ".join("%d, %d, %d" % tuple(r) for r in t["table"][:STRUCTURE_ROWS_SHOWN]) or "-")
              for t in v["structure tables"]]
    for c in v["structure changes"]:
        if c.get("done at") is not None:
            what = "done at %.0f s, the index then %d" % (c["done at"], c["became"])
        else:
            what = shown(c.get("left"), "left alone at %.0f s (inside the volume, no change)", "not done")
        lines.append("A structure change gone for from %.0f s (script %d's wait on the structure index%s): row %d, from %d to %d "
                     "in volume %d; %s." % (c["run second"], c["script"], shown(c.get("wanted"), ", compared with %d", ""),
                                            c["row"], c["from"], c["to"], c["volume"], what))
    return lines


def waits_text(v):
    """The waits gone for, and those left alone."""
    lines = []
    for h in v["hops"]:
        near = shown(h.get("nearest"), "the unit's center %.2f from its middle at the nearest", "the walk never read")
        lines.append("Script %d's %s volume %d (its box %s, %.2f from the unit, flat): read at %.0f s; %s; %s; %s." % (
            h["script"], "structure change in" if h.get("structure") else "wait for", h["index"],
            listed(h["extents"], "%.2f", " by "), h["distance"], h["read at"],
            shown(h.get("view at"), "the player's own view at %.0f s", "the player's view never given"),
            shown(h.get("inside at"), "inside at %.0f s", "never inside (%s)" % near),
            shown(h.get("passed at"), "passed at %.0f s", "not passed")))
    if v["distances"]:
        lines.append("The waited volumes' middles from the player's unit (flat) when first read: %s." % ", ".join(
            "script %d's volume %d %.2f" % tuple(t) for t in v["distances"]))
    if v["left alone"]:
        lines.append("Left alone: %s." % ", ".join("script %d's volume %d" % tuple(t) for t in v["left alone"]))
    return lines


def grid_words(q):
    """What a search's grid came to: its steps, and what they showed."""
    return "%d steps, %d of them failed; %d places stood in (floor%s %s, the unit %.2f below to %.2f above where it began), %d " \
        "steps found shut, %d places taken as solid; forgotten %d %s" % (
            q["steps"], q["failed"], q["places"],
            plural(len(q["floors stood on"])), listed(q["floors stood on"], "%+d"),
            -q["height"][0], q["height"][1], q["shut"], q["solid"], q["forgiven"], plural(q["forgiven"], "time"))


def search_text(q):
    """A search for a way round, and the finer one in it."""
    def end(note):
        return "still going at the end" if not note.get("ended") else "it ended%s: %s" % (
            shown(note.get("to"), " at %.0f s", ""), note["ended"])
    lines = ["A search for a way round to volume %d (script %d's wait) from %.0f s, %.2f from its middle (cells %g wide; the box "
             "on floor%s %s of the search's first): %s; %s%s." % (
                 q["index"], q["script"], q["from"], q["away"], q["cell"], plural(len(q["floors"])), listed(q["floors"], "%+d"),
                 grid_words(q), shown(q.get("inside at"), "inside the box at %.0f s; ", ""), end(q))]
    f = q.get("fine")
    if f:
        lines.append("  Its finer search near the box from %.0f s, %.2f from the middle (cells %g wide, floors %g high, within "
                     "%g of the box; the box on floor%s %s of it): %s; %s." % (
                         f["from"], f["away"], f["cell"], f["floor"], f["near"], plural(len(f["floors"])),
                         listed(f["floors"], "%+d"), grid_words(f), end(f)))
    return lines


# ---- the level

def story_text(v):
    """The saves, the set backs, the other levels, and the stands for the scripts."""
    lines = []
    backs = [n for n in v["saves"] if n.get("back")]
    if backs:
        lines.append("    back to the level's own checkpoint, stuck: %d %s: %s" % (
            len(backs), plural(len(backs), "time"), "; ".join("%.0f s, %s, on again %s" % (
                n["run second"], n["back"], shown(n["went on at"], "at %.0f s", "never")) for n in backs)))
    lines += ["    script %s's wait on volume%s %s never passes (what it waits for is always false): not gone for" % (
        script, plural(len(vols)), listed(vols)) for script, vols in sorted(v["endless"].items())]
    for n in v["saves"]:
        lines.append("The game was saved and quit at %.0f s%s: %s%s." % (
            n["run second"], shown(n["volume"], ", before volume %d's wait", ", asked for"),
            n["why"] or ("not gone on from by the run's end" if n["went on at"] is None else
                         "gone on from at %.0f s, the game time from %s back to %s" % (n["went on at"], n["game time"], n["to"])),
            "" if not n["kept as"] else "; its profile kept as %s (%d files)" % (n["kept as"], n["files"])))
    for b in v["levels"]:
        lines.append("Another level began at %.0f s: %d trigger volumes, %d before (the game time from %s to %d); what was kept "
                     "of the level before was forgotten.%s" % (
                         b["run second"], b["volumes"][1], b["volumes"][0], b["game time"][0], b["game time"][1],
                         "" if "play began" not in b else " Its play began at %.0f s, its opening scene over (the game time from "
                         "%s to %d)." % tuple(b["play began"])))
    for b in v["set back"]:
        lines.append("The level was set back at %.0f s (the game time from %d to %d; %d waits passed and %d left alone until "
                     "then%s): its waits read again." % (
                         b["run second"], b["game time"][0], b["game time"][1], b["passed"], b["left alone"],
                         "" if not b["answering"] else "; script %d's volume %d was being answered" % tuple(b["answering"])))
    for st in v["stands"]:
        lines.append("Stood for script %d from %.0f s (it %s): %s%s." % (
            st["script"], st["from"], ", then ".join(st["doing"]) or "went on",
            "to the end" if st["to"] is None else "to %.0f s, %s" % (st["to"], st["why"]),
            "; %d turns of the view in a look round" % st["looks"] if st.get("looks") else ""))
    return lines
