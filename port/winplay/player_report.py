"""port/winplay/player_report.py: the report's lines for what the player did in the first level played: the look tests, the
control, the guide and the volume (player/view.py and the answers it hands on to). The level answer's are in level_report.py.
"""

from winplay.level_report import level_text, walk_table
from winplay.player.device import DEVICE_ROW_KEYS
from winplay.player.guide import FOLLOW_ROW_KEYS
from winplay.player.look_counts import LOOK_NORMAL_AT
from winplay.report_words import listed, shown, table

ROWS_SHOWN, LOOK_ROWS_SHOWN = 120, 80


def answer_text(a):
    """The lines for the view answer's summary A."""
    lines = ["", "The view answer (--answer-view): %d look pushes, %d answered; %d walk tries; %s" % (
        a["look pushes"], a["look answers"], a["walk tries"],
        "no walk (the phase at the end: %s)" % a["phase at the end"] if a["walks from run second"] is None else
        "walking from run second %.0f, %d walks of the spiral" % (a["walks from run second"], a["spiral walks"]))]
    if a["look by"] == "counts":
        lines.append(counts_line(a))
    if a["reverts"] is not None:
        lines.append(reverts_line(a))
    if a["skip presses"] is not None:
        lines.append("--skip-scenes: %d presses of the A button (a read each) before the player's view answered a tap." %
                     a["skip presses"])
    if a["second-view reads dropped"]:
        lines.append("Camera reads of the render view's second view, dropped: %d." % a["second-view reads dropped"])

    def answered(r):
        if r.get("answered") is None:
            return "-"
        return "no" if not r["answered"] else "yes (%s)" % r["way"] if r.get("way") else "yes"
    lines += [""] + table(
        ("Run second", "Phase", "What", "Stick", "Answered", "Up-down change", "Point moved"),
        [["%.0f" % r["run second"], r["phase"], r["what"], shown(r.get("stick"), "%+d"), answered(r),
          shown(r.get("up-down change"), "%+.1f"), shown(r.get("moved"), "%.2f")] for r in a["rows"]],
        LOOK_ROWS_SHOWN, "answer.tsv")
    for name, text in (("device", device_text), ("follow", follow_text), ("volume", volume_text), ("level", level_text)):
        if a[name]:
            lines += text(a[name])
    return lines


def counts_line(a):
    """The look tests by the level's counts."""
    passes = a["passes"]
    told = ", ".join("%s at %.0f s%s" % (p["way"], p["run second"], ", asked %s" % p["asked"] if p["asked"] else "")
                     for p in passes[:12])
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
    """The control gone to and used."""
    lines = ["", "The device answer (--answer-device, object %d, group %d): %s; %d tries from near the flag, %d presses of the "
             "action button, %d pushes; the group read %s first and %s at the highest%s%s" % (
                 d["object"], d["group"], shown(d["group set at run second"], "the group set at run second %.0f",
                                                "the group not set (the state at the end: %s)" % d["state at the end"]),
                 d["tries"], d["presses"], d["pushes"], shown(d["group first read"], "%.2f"), shown(d["group highest"], "%.2f"),
                 "; the control's position and power groups %s and %s" % tuple(d["group indices"]) if d["group indices"] else "",
                 "; " + d["problem"] if d["problem"] else "")]
    if d["group indices"]:
        lines += ["", "The control's position group (device_can_be_operated lets the control be used only while its value is "
                  "1.0): value %s, flags %s at the end; its values as they changed: %s; %s" % (
                      d["position group value"], d["position group flags"],
                      ", ".join("%g from %.0f s" % (v, t) for t, v in d["position group changes"]) or "-",
                      shown(d["usable from run second"], "usable from run second %.0f", "never usable by the reads"))]
    rows = [["%.0f" % r["run second"], r["what"], {None: "-", True: "yes", False: "no"}[r.get("answered")]] +
            [shown(r.get(k)) for k in DEVICE_ROW_KEYS[3:]] for r in d["rows"]]
    return lines + [""] + table(
        ("Run second", "What", "Answered", "Turned", "Up-down", "Moved", "To the stand point", "To the control", "To the flag",
         "View on forward", "Group", "Position group"), rows, ROWS_SHOWN, "device.tsv")


def follow_text(f):
    """The guide followed."""
    buttons = "the action button" if f["buttons"] in (None, ["x-button"]) else \
        "the buttons %s in turn" % " ".join(f["buttons"])
    lines = ["", "The follow answer (--answer-follow, object %d): %s; %d walks, %d turns, %d steps aside%s; near the guide %d "
             "times, %.0f s in all; the guide %.2f to %.2f away (flat); the guide's path %.2f, %s from where it was first read; "
             "the player's path %.2f, %s from where the follow began" % (
                 f["object"], shown(f["began at run second"], "began at run second %.0f",
                                    "never began (the device test not answered)"),
                 f["walks"], f["turns"], f["steps aside"],
                 "" if f["presses"] is None else ", %d presses of %s" % (f["presses"], buttons), f["times near"],
                 f["seconds near"], f["nearest"] or 0.0, f["farthest"] or 0.0, f["guide path"],
                 shown(f["guide from start"], "%.2f"), f["player path"], shown(f["player from start"], "%.2f"))]
    if f["began at run second"] is not None and not f["guide read"]:
        lines.append("The guide's place was never read (its header empty, or at the origin).")
    if f["problem"]:
        lines.append(f["problem"] + ".")
    if f["guide moves"]:
        lines.append("The guide's moves of 0.5 or more (run seconds): %s." % listed([t for t, _ in f["guide moves"][:60]], "%.0f"))
    rows = [["%.0f" % r["run second"], r["what"]] + [shown(r.get(k)) for k in FOLLOW_ROW_KEYS[2:7]] for r in f["rows"]]
    return lines + [""] + table(("Run second", "What", "Turned", "Up-down", "Moved", "To the guide", "Guide moved"), rows,
                                ROWS_SHOWN, "follow.tsv")


def volume_text(v):
    """The first level's trigger volume walked into."""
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
    lines += ["--volume-next: volume %d (its box %s), %.2f away (flat) when the walk to it began at run second %.0f; %s." % (
        h["index"], listed(h["extents"], "%.2f", " by "), h["distance"], h["began"],
        shown(h.get("inside at"), "inside at run second %.0f", "never inside")) for h in v["hops"]]
    if v["global"] >= 0:
        changes = ["%d from %.0f s" % (value, second) for second, value in v["global changes"]]
        if len(changes) > 10:
            changes = changes[:6] + ["...", changes[-2], changes[-1] + " (the first %d changes kept)" % len(changes)]
        lines.append("Global %d: %s at the device test's answer; as it changed: %s." % (
            v["global"], shown(v["global first"]), listed(changes)))
    if v["problem"]:
        lines.append(v["problem"] + ".")
    return lines + [""] + walk_table(v["rows"], "volume.tsv")
