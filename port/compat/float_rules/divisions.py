"""port/compat/float_rules/divisions.py: part of a compiler pass over LLVM's text form (__init__.py): divisions the
console's way, as products with an inverse."""

import math
import re

from float_rules.forms import DIVISION, NAME, WIDENED, number, plain, written
from float_rules.function import Function, dominators


def divisions(lines, repeated, divisors):
    """Return the lines with eligible divisions replaced by multiplication by a reciprocal.
    Replacements for constant divisors also change the input list in place.
    repeated contains names of results shared by repeated calculations in equal_results.
    Add the names of divisors marked for sharing to divisors unless they are already in repeated."""
    widened = {m.group(1): m.group(2) for m in map(WIDENED.match, lines) if m}
    found = by_variables(lines)
    # what a root is taken of is a double here; where its divisor divides floats too, all have the one inverse, a float
    for divisor, kind in list(found):
        if kind == "double" and (widened.get(divisor), "float") in found:
            found[widened[divisor], "float"] += found.pop((divisor, kind))
    if not any(len(those) > 1 for those in found.values()):
        return lines
    f = Function(lines)
    # a whole number divided by a whole number stands by itself
    whole_number = lambda name: f.steps.get(f.defined.get(widened.get(name, name)), ("",))[0] == "from"
    quotients = Quotients(f)
    for (divisor, kind), those in found.items():
        those = sorted(((i, m) for i, m in those if not (whole_number(divisor) and whole_number(m.group(4)))), key=lambda d: d[0])
        if len(those) > 1 and not written_out(f, divisor, those[0]):
            if divisor not in repeated:
                divisors.add(divisor)
            quotients.share(divisor, kind, those)
    return quotients.text()


def replacement_product(division, left, right):
    """Multiply the factors with the division's result name, flags, type and trailing metadata."""
    result, flags, kind, _, _, suffix = division.groups()
    return "  %s = fmul %s%s %s, %s%s" % (result, flags, kind, left, right, suffix)


def by_variables(lines):
    """Return the divisions by a variable: {(its name, the type): [(line, match)]}.
    Also change lines in place: a division by a constant becomes a product with the inverse. It stays a division if the
    constant is 0 or the inverse is too large for the type. Only arithmetic of the game's own lines counts."""
    found = {}
    for i, line in enumerate(lines):
        m = DIVISION.match(line) if " = fdiv " in line else None
        if not m or "contract" not in m.group(2):
            continue
        if m.group(5).startswith("%"):
            found.setdefault((m.group(5), m.group(3)), []).append((i, m))
            continue
        divisor = number(m.group(5))
        if divisor is not None:
            try:
                inverse = written(1.0 / divisor, m.group(3))
            except (ZeroDivisionError, OverflowError):
                continue
            # Conversion to the result type can give infinity without raising OverflowError.
            if math.isfinite(number(inverse)):
                lines[i] = replacement_product(m, m.group(4), inverse)
    return found


def written_out(function, divisor, first):
    """Returns true if the first quotient looks like a division by an expression written out in each quotient.
    The numerator and divisor are both arithmetic results in the same block as the division. The numerator has
    one use and comes first. A divisor saved in a variable comes before the numerator instead. The console
    divides separately each time it sees the written-out expression.
    If the numerator is a constant other than 1, the divisor counts as written out when the line that computes it
    stands right before the division. If the numerator is 1, the result is false, because the quotient is the
    reciprocal itself."""
    f, (line, m) = function, first
    divisor_line = f.defined.get(divisor)
    numerator_line = f.defined.get(m.group(4))
    if f.steps.get(divisor_line, ("",))[0] != "binary" or f.block[divisor_line] != f.block[line]:
        return False
    if number(m.group(4)) not in (None, 1.0):
        return divisor_line == line - 1
    return (f.steps.get(numerator_line, ("",))[0] == "binary" and numerator_line < divisor_line < line
            and f.block[numerator_line] == f.block[divisor_line] and len(f.reads(numerator_line)) == 1)


class Quotients:
    """Collect replacements for divisions that share a reciprocal.
    Compute 1 divided by the divisor once and multiply each numerator by the result.
    A later division can reuse the reciprocal only if every path to it passes through that calculation."""

    def __init__(self, function):
        self.f, self.over = function, dominators(function.block_count, function.predecessors())
        self.new = {}            # by line: what stands in its place
        self.gone = set()        # the lines whose work a product has taken over
        self.float_parameters_in_order = re.findall(r"float [^,()]*?(%s)(?=[,)])" % NAME, function.lines[0])

    def text(self):
        out = []
        for i, line in enumerate(self.f.lines):
            out += self.new.get(i, [line]) if i not in self.gone else []
        return out

    def share(self, divisor, kind, those):
        """Record replacements for divisions that can share a reciprocal of divisor.
        Reuse a reciprocal only if it comes first on every path to the division. Start a new one only
        if a later division can use it. Leave a division alone if it cannot share either way."""
        over, block = self.over, self.f.block
        heads = []               # (line, block, name) of the divisions of 1 that others can use
        for i, m in those:
            numerator_is_one = number(m.group(4)) == 1.0
            head = next((h for h in heads if h[0] < i and h[1] in over[block[i]]), None)
            if head is None:
                if not any(k > i and block[i] in over[block[k]] for k, _ in those):
                    continue
                if numerator_is_one and m.group(3) == kind:
                    heads.append((i, block[i], m.group(1)))
                    continue
                head = i, block[i], '%%"%s.inverse"' % plain(m.group(1))
                heads.append(head)
                self.new[i] = ["  %s = fdiv %s%s %s, %s" % (head[2], m.group(2), kind, written(1.0, kind), divisor)]
            inverse, own = head[2], self.new.setdefault(i, [])
            if m.group(3) != kind:
                inverse = m.group(1) if numerator_is_one else '%%"%s.by"' % plain(m.group(1))
                own.append("  %s = fpext float %s to double" % (inverse, head[2]))
                if numerator_is_one:
                    continue
            own += self.product(i, m, inverse)

    def product(self, i, m, inverse):
        """Return the lines that stand in the place of the division on line i: what it divides, times the inverse.
        If what it divides is a product itself (factors), its factors that are worked out or read come first, then the
        inverse, the parameters in the order of their declaration, and constants."""
        parts, steps = self.factors(m.group(4), i)
        if len(parts) == 1:
            return [replacement_product(m, m.group(4), inverse)]
        self.gone |= set(steps)
        arguments = self.f.arguments
        early = [x for x in parts if x.startswith("%") and x not in arguments]
        parameters = sorted((x for x in parts if x in arguments), key=self.float_parameters_in_order.index)
        order = early + [inverse] + parameters + [x for x in parts if not x.startswith("%")]
        out, have = [], order[0]
        for n, x in enumerate(order[1:-1]):
            step = '%%"%s.%d"' % (plain(m.group(1)), n)
            out.append("  %s = fmul %s%s %s, %s" % (step, m.group(2), m.group(3), have, x))
            have = step
        return out + [replacement_product(m, have, order[-1])]

    def factors(self, name, user):
        """Return (factors, lines) for a product with one recorded use, on line user in the same basic block.
        The product must have the contract flag and no replacement yet. The result gives its factors and the
        lines that compute it. A factor that is such a product itself is taken apart too. Any other value gives itself
        as the only factor, and no lines."""
        f, i = self.f, self.f.defined.get(name)
        kind, m = f.steps.get(i, ("", None))
        if kind != "binary" or m.group(2) != "fmul" or "contract" not in m.group(3) or f.uses[name] != [user] or \
                f.block[i] != f.block[user] or i in self.new:
            return [name], []
        left, right = self.factors(m.group(4), i), self.factors(m.group(5), i)
        return left[0] + right[0], left[1] + right[1] + [i]
