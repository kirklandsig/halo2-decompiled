"""The tables the tools write, as Markdown."""


def rule(columns):
    return "| " + " | ".join(["---"] * columns) + " |"


def row(cells):
    return "|" + "".join(" %s |" % cell if cell else " |" for cell in cells)


def table(head, rows):
    """The lines of a table with HEAD's names, a rule, then ROWS, each the texts of its cells."""
    return [row(head), rule(len(head))] + [row(cells) for cells in rows]


def share(part, whole):
    return "%.1f%%" % (100.0 * part / whole) if whole else "-"
