"""port/winplay/player_report.py: the report's lines for what the player did in the first level played: the look tests, the
control and the volume (player/view.py and the answers it hands on to). The level answer's are in level_report.py.
"""

from winplay.level_report import level_text, walk_table
from winplay.player.device import DEVICE_ROW_KEYS
from winplay.player.look_tests import LOOK_NORMAL_AT
from winplay.report_words import ROWS_SHOWN, listed, shown, table

LOOK_ROWS_SHOWN, PASSES_SHOWN = 80, 12
CHANGES_SHOWN_IN_FULL = 10
FIRST_CHANGES_SHOWN, LAST_CHANGES_SHOWN = 6, 2


def answered(value, way=None):
    """Show a missing answer as a dash and include the way a look test succeeded when known."""
    if value is None:
        return "-"
    if not value:
        return "no"
    return "yes (%s)" % way if way else "yes"


def answer_text(a):
    """The lines for the view answer's summary A."""
    lines = ["", "The view answer (--answer-view): %d look pushes, %d answered; %d walk tries; %s" % (
        a["look pushes"], a["look answers"], a["walk tries"],
        "no walk (the phase at the end: %s)" % a["phase at the end"] if a["walks from run second"] is None else
        "walking from run second %.0f, %d walks of the spiral" % (a["walks from run second"], a["spiral walks"]))]
    lines.append(counts_line(a))
    if a["reverts"] is not None:
        lines.append(reverts_line(a))
    if a["second-view reads dropped"]:
        lines.append("Camera reads of the render view's second view, dropped: %d." % a["second-view reads dropped"])

    lines += [""] + table(
        ("Run second", "Phase", "What", "Stick", "Answered", "Up-down change", "Point moved"),
        [["%.0f" % r["run second"], r["phase"], r["what"], shown(r.get("stick"), "%+d"),
          answered(r.get("answered"), r.get("way")), shown(r.get("up-down change"), "%+.1f"), shown(r.get("moved"), "%.2f")]
         for r in a["rows"]],
        LOOK_ROWS_SHOWN, "answer.tsv")
    for name, text in (("device", device_text), ("volume", volume_text), ("level", level_text)):
        if a[name]:
            lines += text(a[name])
    return lines


def counts_line(a):
    """The look tests by the level's counts."""
    passes = a["passes"]
    told = ", ".join("%s at %.0f s%s" % (p["way"], p["run second"], ", asked %s" % p["asked"] if p["asked"] else "")
                     for p in passes[:PASSES_SHOWN])
    return "The look tests by the level's counts (globals 17 and 18): %d passes%s; %s." % (
        sum(1 for p in passes if p["way"] != "set back"), " (%s)" % told if passes else "", {
            "normal": "the normal path", "inverted": "the look set inverted",
            "other": "the other branch (neither count at %d)" % LOOK_NORMAL_AT}.get(a["branch"], "the four not passed"))


def reverts_line(a):
    """The set backs of the tests' level."""
    return "--answer-revert: %s%s." % (
        "; ".join("a revert at %.0f s (the game time from tick %d to %d, %d trigger volumes; the answers were at %s: %d look "
                  "answers, the device answer %s, the volume answer %s): the look tests again" % (
                      r["run second"], r["game time from"], r["game time to"], r["volume count"], r["phase"], r["look answers"],
                      r["device"] or "-", r["volume"] or "-") for r in a["reverts"]) or "no revert in the tests' level",
        "; no more looked for: %s" % a["reverts off"] if a["reverts off"] else "")


def device_text(d):
    """Return the report's lines for the device answer's summary D: the control gone to and used."""
    lines = ["", "The device answer (--answer-device, object %d, group %d): %s; %d tries from near the flag, %d presses of the "
             "action button, %d rows below; the group read %s first and %s at the highest%s%s" % (
                 d["object"], d["group"], shown(d["group set at run second"], "the group set at run second %.0f",
                                                "the group not set (the state at the end: %s)" % d["state at the end"]),
                 d["tries"], d["presses"], d["row count"], shown(d["group first read"], "%.2f"), shown(d["group highest"], "%.2f"),
                 "; the control's power and position groups %s and %s" % tuple(d["group indices"]) if d["group indices"] else "",
                 "; " + d["problem"] if d["problem"] else "")]
    if d["group indices"]:
        lines += ["", "The control's power group (device_can_be_operated lets the control be used only while its value is "
                  "1.0): value %s, flags %s at the end; its values as they changed: %s; %s" % (
                      d["power group value"], d["power group flags"],
                      ", ".join("%g from %.0f s" % (v, t) for t, v in d["power group changes"]) or "-",
                      shown(d["usable from run second"], "usable from run second %.0f", "never usable by the reads"))]
    rows = [["%.0f" % r["run second"], r["what"], answered(r.get("answered"))] +
            [shown(r.get(k)) for k in DEVICE_ROW_KEYS[3:]] for r in d["rows"]]
    return lines + [""] + table(
        ("Run second", "What", "Answered", "Turned", "Up-down", "Moved", "To the stand point", "To the control", "To the flag",
         "View on forward", "Group", "Power group"), rows, ROWS_SHOWN, "device.tsv")


def volume_text(v):
    """Return the report's lines for the volume answer's summary V: the first level's trigger volume walked into, and those
    gone to after the lift."""
    began, inside = v["began at run second"], v["inside at run second"]
    lines = ["", "The volume answer (--answer-volume %d): %s; %s" % (
        v["index"], "no walk (the state at the end: %s)" % v["state at the end"] if began is None else
        "the walk began at run second %.0f (%s)" % (began, v["began why"]), "never inside" if inside is None else
        "inside at run second %.0f, %s, %.0f s in all" % (
            inside, "once" if v["times inside"] == 1 else "%d times" % v["times inside"], v["seconds inside"]))]
    facts = v["volume"]
    if facts:
        lines.append("The volume: %s of the level's %s; its box %s; its centre %.2f from the player when first read%s." % (
            v["index"], shown(facts.get("count")), listed(facts["extents"], "%.2f", " by "), facts["centre to the player"],
            shown(facts.get("centre to the flag"), ", %.2f from the flag", "")))
    if began is not None:
        lines.append("The way: %d way points from %d points of the player's path, %d loop(s) left out; %d walks, %d turns, %d "
                     "steps aside, %d stalls." % tuple(v[k] for k in (
                         "way points", "path points", "loops cut", "walks", "turns", "steps aside", "stalls")))
    if v["lifted at run second"] is not None:
        lines.append("Carried up out of the box's top at run second %.0f, to %.2f above its floor; the player stood still." % (
            v["lifted at run second"], v["lift top"]))
    if v["carried at run second"] is not None:
        lines.append("Carried out of the box with no push of ours at run second %.0f, at most %.2f from its centre (flat); the "
                     "player stood still." % (v["carried at run second"], v["carried most"]))
    if v["another level at run second"] is not None:
        lines.append("Another level from run second %.0f (the level's volume count changed): the answer stopped." %
                     v["another level at run second"])
    lines += ["After the lift volume %d (its box %s), %.2f away (flat) when the walk to it began at run second %.0f; %s." % (
        h["index"], listed(h["extents"], "%.2f", " by "), h["distance"], h["began"],
        shown(h.get("inside at"), "inside at run second %.0f", "never inside")) for h in v["hops"]]
    if v["global"] >= 0:
        changes = ["%d from %.0f s" % (value, second) for second, value in v["global changes"]]
        if len(changes) > CHANGES_SHOWN_IN_FULL:
            changes[-1] += " (the first %d changes kept)" % len(changes)
            changes = changes[:FIRST_CHANGES_SHOWN] + ["..."] + changes[-LAST_CHANGES_SHOWN:]
        lines.append("Global %d: %s at the device test's answer; as it changed: %s." % (
            v["global"], shown(v["global first"]), listed(changes)))
    if v["problem"]:
        lines.append(v["problem"] + ".")
    return lines + [""] + walk_table(v["rows"], "volume.tsv")
