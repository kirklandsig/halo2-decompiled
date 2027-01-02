"""This part of the compiler pass in __init__.py writes the new text of a function, and of a whole file, in which the
results that lie on the float unit are doubles.

convert takes a file and calls rewrite for each function. rewrite has the order of all the steps of the pass.
Unrounded then writes the function's lines."""

import re

from float_rules.forms import DEFINE, EDGE, FLOAT_RESULT, IN_PLACE, LABEL, plain, written_in_place
from float_rules.function import Function
from float_rules.source_form import (
    arms, bits_as_floats, branches, equal_results, in_floats, minus_signs, named, returns, signs, widened_at_use)
from float_rules.divisions import divisions
from float_rules.on_the_unit import held
from float_rules.waiting import in_memory, lasting, read_back


def rewrite(lines, whole, needed, in_place=IN_PLACE):
    """Return the rewritten function and the number of results given a double form. This includes values on the float
    unit and calls that return a rounded float. Add the names of the required LLVM intrinsics to needed.
    whole is true for a file that the console builds without SSE. in_place has the names of the functions whose calls
    let waiting values stay on the float unit."""
    if not any("float" in line or "fdiv" in line for line in lines):
        return lines, 0
    # equal_results and divisions fill these with names: floats that two equal conversions gave, divisors marked for
    # possible sharing of an inverse, and floats that a root, a sine or the like takes twice
    repeated, divisors, asked = set(), set(), set()
    for form in (named, bits_as_floats, returns, arms, signs, branches, in_floats):
        lines = form(lines)
    lines = divisions(widened_at_use(equal_results(lines, repeated, asked)), repeated, divisors)
    f = Function(lines, in_place, divisors, whole)
    f.asked = asked
    if not whole:
        f.part()
    f.sink()
    on, stored = held(f)
    if on or FLOAT_RESULT.match(lines[0]):
        lines = Unrounded(f, on, stored, needed).text()
    return lines if whole else minus_signs(lines), len(on)


class Unrounded:
    """Writes one function with a double for each result on the float unit. It also writes the rounded float
    unless the result comes from a musttail call. Nothing may come between that call and its return."""

    def __init__(self, function, on, stored, needed):
        self.f, self.on, self.needed = function, on, needed
        before, self.after = lasting(function, on)
        # memory: the lines whose results are stored. direct: (line, use) where the unrounded result is available
        # unless read_back requires a rounded read
        self.memory, self.direct = in_memory(function, on, stored, (before, self.after))
        # For each name, record the store to its field and the one later use that reads it unrounded, if any.
        self.back = read_back(function, on) if function.whole else {}
        self.exact = set()       # values of which the double form of the rounded float is asked for

    def unrounded(self, name):
        return '%"' + plain(name) + '.unrounded"'

    def widened(self, name):
        """Return the name of the double form of the rounded float, and note that exact_forms has to write it."""
        self.exact.add(name)
        return '%"' + plain(name) + '.exact"'

    def is_there(self, name, at):
        """whether the unrounded value of name can be read at line at"""
        i = self.f.defined.get(name)
        if i is None or i not in self.on or name in self.back and at > self.back[name][0] and at != self.back[name][1]:
            return False
        return (i, at) in self.direct

    def leaves(self, name, b):
        """whether the unrounded value of name can be read at the end of basic block b"""
        i = self.f.defined.get(name)
        return i in self.on and i not in self.memory and name in self.after[b] and name not in self.back

    def wide(self, name, at):
        """Return the double that line at reads for name: the unrounded value if it is still there, else the rounded float
        in its double form. A constant stays as it is."""
        if not name.startswith("%"):
            return name
        return self.unrounded(name) if self.is_there(name, at) else self.widened(name)

    def text(self):
        out = [self.line(i) for i in range(len(self.f.lines))]
        # (only now: line() has noted in exact what is asked for)
        after_line = self.exact_forms()
        text, late = [], []      # Emit the extra instructions for a block's phis after its last phi.
        for i, new in enumerate(out):
            if " = phi " in self.f.lines[i]:
                text.append(new[0])
                late += new[1:] + after_line.get(i, [])
            else:
                text += late + new + after_line.get(i, [])
                late = []
        return text

    def exact_forms(self):
        """Group conversions of rounded floats to double by the line they should follow."""
        after_line, lines = {}, self.f.lines
        for name in sorted(self.exact):
            i = self.f.defined.get(name)
            if i is None:        # an argument: at the head of the first block
                i = 1 if len(lines) > 1 and LABEL.match(lines[1]) else 0
            after_line.setdefault(i, []).append('  %%"%s.exact" = fpext float %s to double' % (plain(name), name))
        return after_line

    def line(self, i):
        """what stands in the place of line i"""
        line = self.f.lines[i]
        kind, m = self.f.steps.get(i, (None, None))
        if i == 0:
            return [FLOAT_RESULT.sub(r"\1double \2", line)]
        if kind == "return":
            stored = self.f.rounds_result and m.group(1).startswith("%")
            return ["  ret double %s%s" % (self.widened(m.group(1)) if stored else self.wide(m.group(1), i), m.group(2))]
        if i in self.on:
            name = m.group(1)
            value = "  %s = %s" % (self.unrounded(name), self.value(i, kind, m))
            # nothing may stand between a call of this kind and the return
            last = kind == "call" and m.group(2).startswith("musttail")
            return [value] if last else [value, "  %s = fptrunc double %s to float" % (name, self.unrounded(name))]
        if kind == "compare" and any(self.is_there(x, i) for x in self.f.operands(i) if x.startswith("%")):
            return ["  %s = fcmp %s%s double %s, %s%s" % (m.group(1), m.group(2), m.group(3), self.wide(m.group(4), i),
                                                          self.wide(m.group(5), i), m.group(6))]
        if kind in ("widen", "to") and m.group(3).startswith("%") and self.is_there(m.group(3), i):
            if kind == "widen":
                return ["  %s = bitcast double %s to double" % (m.group(1), self.unrounded(m.group(3)))]
            return ["  %s = %s double %s to %s%s" % (m.group(1), m.group(2), self.unrounded(m.group(3)), m.group(4), m.group(5))]
        return [line]

    def value(self, i, kind, m):
        """the step of line i in double"""
        if kind == "narrow":
            return "bitcast double %s to double" % m.group(3)
        if kind == "call":
            return "%s %sdouble %s" % (m.group(2), m.group(3), m.group(4))
        if kind == "from":
            return "%s %s%s %s to double%s" % (m.group(2), m.group(3), m.group(4), m.group(5), m.group(6))
        if kind == "negate":
            return "fneg %sdouble %s%s" % (m.group(3), self.wide(m.group(4), i), m.group(5))
        if kind == "binary":
            # (a stored value used twice: the first may still be on the unit, the other is read from memory)
            left, right = m.group(4), m.group(5)
            same_stored_operand = right == left and self.f.defined.get(right) in self.memory
            return "%s %sdouble %s, %s%s" % (m.group(2), m.group(3), self.wide(left, i),
                                             self.widened(right) if same_stored_operand else self.wide(right, i), m.group(6))
        if kind == "intrinsic":
            self.needed.add(m.group(4))
            return "%s %sdouble @llvm.%s.f64(%s)%s" % (m.group(2), m.group(3), m.group(4), ", ".join(
                "double " + self.wide(x, i) for x in self.f.operands(i)), m.group(6))
        if kind == "choice":
            return "select %si1 %s, double %s, double %s%s" % (
                m.group(2), m.group(3), self.wide(m.group(4), i), self.wide(m.group(5), i), m.group(6))
        edges = []               # a phi
        for x, label in EDGE.findall(m.group(3)):
            if x.startswith("%"):
                x = self.unrounded(x) if self.leaves(x, self.f.labels.get(plain(label), 0)) else self.widened(x)
            edges.append("[ %s, %s ]" % (x, label))
        return "phi %sdouble %s%s" % (m.group(2), ", ".join(edges), m.group(4))


def convert(text, whole=False):
    """Rewrite one file in LLVM's text form. Return the new text and the number of results given a double form,
    including calls that return a rounded float."""
    lines, out, i, count, needed = text.split("\n"), [], 0, 0, set()
    in_place = written_in_place(lines)
    while i < len(lines):
        line = lines[i]
        if DEFINE.match(line):
            end = lines.index("}", i)
            body, changed = rewrite(lines[i:end], whole, needed, in_place)
            out += body
            count += changed
            i = end
            continue
        if line.startswith("declare") and "@llvm." not in line:
            line = FLOAT_RESULT.sub(r"\1double \2", line)
        out.append(line)
        i += 1
    # clang was told to leave fabs a call, so that the rules can recognize it (READING in compiling.py). Here the call
    # becomes the intrinsic.
    text, absolute = re.subn(r"\bdouble @fabs\((?=double .*\) *(?:#\d+)?$)", "double @llvm.fabs.f64(", "\n".join(out), flags=re.M)
    if absolute:
        needed.add("fabs")
    for name in sorted(needed):
        if not re.search(r"^declare double @llvm\.%s\.f64\(" % name, text, re.M):
            text += "\ndeclare double @llvm.%s.f64(%s)\n" % (name, ", ".join(["double"] * (3 if name == "fmuladd" else 1)))
    return text, count
