"""port/winplay/report_words.py: the small forms the reports' lines are made of."""


def plural(n, word="", ending="s"):
    """WORD with its ending for N of them."""
    return word if n == 1 else word + ending


def listed(values, form="%s", between=", "):
    """VALUES in a row; "-" for none."""
    return between.join(form % (v,) for v in values or ()) or "-"


def place(at, form="%.2f"):
    """The numbers of a place."""
    return " ".join(form % x for x in at or [])


def shown(value, form="%s", none="-"):
    """VALUE by its form, or what stands for none."""
    return none if value is None else form % (value,)


def ended(second, why, going):
    """When and why something ended, or that it was still GOING."""
    return going if second is None else "%s at %.0f s" % (why, second)


def table(heads, rows, most, file, unit="more rows"):
    """The first MOST of the ROWS (each its cells) as a table; the others are in FILE."""
    if not rows:
        return []
    lines = ["| %s |" % " | ".join(heads), "| %s |" % " | ".join(["---"] * len(heads))]
    lines += ["| %s |" % " | ".join(cells) for cells in rows[:most]]
    if len(rows) > most:
        lines.append("| ... | %d %s in %s%s |" % (len(rows) - most, unit, file, " |" * (len(heads) - 2)))
    return lines
