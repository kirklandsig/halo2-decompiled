"""What the measurements of a run found, in words for its table."""
from measures.level_things import KINDS
from measures.profile import judge_profile
from measures.variant_steps import judge_variant


def is_finished(got):
    """Whether a measurement was read to its end. By then a profile's has "motors", a variant's has "bytes" and every
    other one has "said"."""
    return "motors" in got or "bytes" in got or "said" in got


def all_verdicts(results):
    """[(measurement, its verdicts)] of a run's measurements that were read to their end."""
    results = [got for got in results or [] if is_finished(got)]
    return [(g, g["said"] if "said" in g else judge_variant(g, results) if "bytes" in g else judge_profile(g))
            for g in results]


def measurement_lines(results):
    """The measurements in words for a path's table."""
    out = []
    for got, said in all_verdicts(results):
        if said:
            out.append("settings, %s (%stick %s):" % (got["name"], "gamepad %d, " % got["pad"] if got.get("pad", 1) > 1
                                                      else "", got.get("tick")))
        for what, asks, shows, right in said:
            out.append("  %-14s %s; %s: %s" % (what, asks, shows, "yes" if right else "WRONG"))
        level = got.get("level")
        if level:
            out.append("  %-14s %s; the player has %d weapons, %s grenades, %s of life and shield" % (
                "in the level", ", ".join("%d %s of %d kinds" % (sum(n for _, n in level[k]), k, len(level[k]))
                                          for k in KINDS.values()), len(level.get("carried") or []),
                " and ".join(map(str, level.get("grenades") or [])), " and ".join(map(str, level.get("life") or []))))
    return out


def measurement_faults(results):
    """What the measurements found wrong, a line each."""
    return ["%s, measured (%s): asked %s; %s" % (what, got["name"], asks, shows)
            for got, said in all_verdicts(results) for what, asks, shows, right in said if not right]
