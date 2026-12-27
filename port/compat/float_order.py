"""Reorder sums of three products to match the console compiler's SSE arithmetic.

Clang groups t1 + t2 + t3 as (t1 + t2) + t3. The console often computes (t2 + t3) + t1.
The grouping can change the last bit of a float. The difference rarely shows in x87 sums,
which use double precision.

Only consider three products in one expression. Keep sums built across statements in source order.

Rank factors by byte offset within the same structure or array, or by the order of the first
stores to separate variables. A larger offset or later store ranks higher. Compare the first
factors of two products, then the second if the first comparison is inconclusive.

Move t1 to the end only if t3 ranks above t1. Further rules depend on the products.

- For three squares, keep the original order if all three values come from memory after optimisation.
- For other products, keep the original order if t2 ranks above t3.
  Also keep it if the first factors of t1 and t2 come through one pointer in descending offset order,
  or if either factor of t1 comes from offset zero through a pointer variable assigned more than once.

    python3 port/compat/float_order.py FILE.ll       # what it makes of one file

FILE.ll is what clang writes with -O2 -Xclang -disable-llvm-passes -S -emit-llvm -fno-discard-value-names.

float_rules/compiling.py calls before() while each expression is still intact in clang's intermediate code.
Two temporary flags carry information across optimisation.

- SQUARE marks the first product and both additions of a sum of squares. After inlining,
  after() can tell whether the values still come from memory.
- READS_FIELD marks arithmetic with exactly one operand read through a pointer. The optimiser
  can replace a field read with a value stored earlier. float_rules/on_the_unit.py uses the mark to
  recognize it.

without_marks() removes both flags before code generation.

These rules reproduce the console compiler's order in about 19 out of 20 sums in the game."""

import re
import sys

MAX_LOOKUP_DEPTH = 20
NAME = r'%(?:"[^"]*"|[-\w$.]+)'
VALUE = r'(?:%s|[-+.\w]+)' % NAME
OWN = "contract"        # clang's flag on the arithmetic of the game's own lines
SQUARE, READS_FIELD = "afn", "arcp"
FLAGS = r'(?:(?:nnan|ninf|nsz|arcp|contract|afn|reassoc|fast) )*'
STEP = re.compile(r'^  (%s) = (fadd|fmul) (%s)float (%s), (%s)(.*)$' % (NAME, FLAGS, VALUE, VALUE))
LOAD = re.compile(r'^  (%s) = load (?:volatile )?[^,]+, ptr (%s|@(?:"[^"]*"|[-\w$.]+))' % (NAME, NAME))
PLACE = re.compile(r'^  (%s) = getelementptr (?:inbounds |nuw |nusw )*(.*)$' % NAME)
ANY = re.compile(r'^  (%s) = ' % NAME)
STORE = re.compile(r'^  store (?:volatile )?[^,]+, ptr (%s)' % NAME)
READER = re.compile(r'^(  %s = (?:fadd|fsub|fmul) %s)(float (%s), (%s).*)$' % (NAME, FLAGS, VALUE, VALUE))
FLAGGED = re.compile(r'^(  %s = f(?:add|sub|mul) )(%s)' % (NAME, FLAGS), re.M)
INLINE = re.compile(r'^attributes (#\d+) = \{[^}]*\b(?:alwaysinline|inlinehint)\b', re.M)
TYPE = re.compile(r'^(%(?:"[^"]*"|[-\w$.]+)) = type (.*)$', re.M)
PIECE = re.compile(r'\s*(<\{|\}>|[{}\[\],]|x(?=\s)|%(?:"[^"]*"|[-\w$.]+)|[\w.]+)')


class Types:
    """Compute type sizes, alignments and member offsets for 32-bit Windows."""
    SIZES = {"float": (4, 4), "double": (8, 8), "ptr": (4, 4), "i1": (1, 1), "i8": (1, 1), "i16": (2, 2), "i32": (4, 4),
             "i64": (8, 8), "half": (2, 2), "x86_mmx": (8, 8)}

    def __init__(self, text):
        self.texts = dict(TYPE.findall(text))
        self.known = {}

    def read(self, text, at=0):
        """Parse a type at position at and return its layout and the next position.
        A layout holds the size, alignment, member offsets and member layouts.
        For arrays the last two entries are the element stride and element layout."""
        m = PIECE.match(text, at)
        word, at = m.group(1), m.end()
        if word in self.SIZES:
            return self.SIZES[word] + (None, None), at
        if word.startswith("%"):
            if word not in self.known:
                self.known[word] = self.read(self.texts[word])[0]
            return self.known[word], at
        if word == "[":
            count = PIECE.match(text, at)
            one, at = self.read(text, PIECE.match(text, count.end()).end())
            return (one[0] * int(count.group(1)), one[1], one[0], one), PIECE.match(text, at).end()
        if word in ("{", "<{"):
            places, members, size, most = [], [], 0, 1
            while True:
                m = PIECE.match(text, at)
                if m.group(1) in ("}", "}>"):
                    break
                one, at = self.read(text, m.end() if m.group(1) == "," else at)
                align = 1 if word == "<{" else one[1]
                size += -size % align
                places.append(size)
                members.append(one)
                size, most = size + one[0], max(most, align)
            return (size + -size % most, most, places, members), m.end()
        raise ValueError(word)          # (a vector: no float of the game's own lines lies in one)

    def place(self, words):
        """Split a getelementptr address into its base pointer, constant byte offset
        and a list of (variable index, stride in bytes) pairs."""
        kind, at = self.read(words)
        parts = [p.strip() for p in words[at:].lstrip(" ,").split(",")]
        parts = [p for p in parts if p and not p.startswith(("align", "!"))]
        pointer, distance, variable_indices = parts[0].split()[-1], 0, []
        for i, part in enumerate(parts[1:]):
            number = part.split()[-1]
            if i == 0:
                step = kind[0]
            elif isinstance(kind[2], list):
                distance, kind = distance + kind[2][int(number)], kind[3][int(number)]
                continue
            else:
                step, kind = kind[2], kind[3]
            if re.fullmatch(r"-?\d+", number):
                distance += int(number) * step
            else:
                variable_indices.append((number, step))
        return pointer, distance, variable_indices


def definition_lines(lines):
    """Map each LLVM value name to the index of the line that defines it."""
    definitions = {}
    for i, line in enumerate(lines):
        match = ANY.match(line)
        if match:
            definitions[match.group(1)] = i
    return definitions


class Body:
    """One function: what each of its values is made of."""

    def __init__(self, lines, types):
        self.lines, self.types = lines, types
        self.line = definition_lines(lines)
        self.given = {}         # a variable's place: the line that first gives it a value
        self.changed = set()    # the variables that get more than one
        for i, line in enumerate(lines):
            m = STORE.match(line)
            if m and self.given.setdefault(m.group(1), i) != i:
                self.changed.add(m.group(1))

    def text(self, value):
        return self.lines[self.line[value]] if value in self.line else ""

    def where(self, pointer, depth=0):
        """Return the address's base and its constant byte offset.
        The base includes any variable indices and their strides.
        When two bases match, compare the offsets to rank the addresses."""
        m = PLACE.match(self.text(pointer))
        if m and depth < MAX_LOOKUP_DEPTH:
            try:
                start, distance, variable_indices = self.types.place(m.group(2))
            except (ValueError, KeyError, AttributeError, IndexError, TypeError):
                return ("?", pointer), 0
            root, before = self.where(start, depth + 1)
            if variable_indices:
                indices = tuple((self.what(index, depth + 1), stride) for index, stride in variable_indices)
                root = (root, indices)
            return root, before + distance
        return self.what(pointer, depth + 1), 0

    def what(self, value, depth=0):
        """a value by what it is read from, so that two reads of one variable are the same"""
        line = self.text(value)
        m = LOAD.match(line)
        if m and depth < MAX_LOOKUP_DEPTH:
            return ("read",) + self.where(m.group(2), depth + 1)
        m = re.match(r'^  %s = (sext|zext|trunc|bitcast) \S+ (%s) to ' % (NAME, NAME), line)
        return self.what(m.group(2), depth + 1) if m and depth < MAX_LOOKUP_DEPTH else value

    def higher(self, a, b):
        """whether the factor A ranks above B; None when this cannot be told"""
        a, b = LOAD.match(self.text(a)), LOAD.match(self.text(b))
        if not a or not b:
            return None
        (root, offset_a), (other, offset_b) = self.where(a.group(2)), self.where(b.group(2))
        if root == other:
            return None if offset_a == offset_b else offset_a > offset_b
        if root in self.given and other in self.given:
            return self.given[root] > self.given[other]
        return None

    def above(self, a, b):
        """Does product A rank above B? Compare first factors, then second factors.
        If neither decides, accept a crosswise comparison in A's favour unless the other contradicts it."""
        first, second, one, other = (self.higher(a.group(i), b.group(k)) for i, k in ((4, 4), (5, 5), (4, 5), (5, 4)))
        for straight in (first, second):
            if straight is not None:
                return straight
        return bool(one and other is not False or other and one is not False)

    def reads_field(self, value):
        """whether a value is read through a pointer"""
        m = LOAD.match(self.text(value))
        return bool(m and self.where(m.group(2))[0][0] == "read")

    def behind_one_pointer(self, a, b):
        """whether the first factors of two products lie behind one pointer, that of A further on"""
        return self.reads_field(a.group(4)) and bool(self.higher(a.group(4), b.group(4)))

    def at_changed(self, value):
        """whether a factor is read from the very place that a pointer variable holds, and the variable changes"""
        m = LOAD.match(self.text(value))
        root, distance = self.where(m.group(2)) if m else ("", 1)
        return not distance and root[0] == "read" and root[1] in self.changed

    def mark_readers(self, lines):
        """gives READS_FIELD to the steps that read one number from a field and have the other from elsewhere"""
        for i, line in enumerate(self.lines):
            m = READER.match(line)
            if m and OWN in line and self.reads_field(m.group(3)) != self.reads_field(m.group(4)):
                lines[i] = m.group(1) + READS_FIELD + " " + m.group(2)

    def square(self, step):
        return self.what(step.group(4)) == self.what(step.group(5))


def product(body, value):
    m = STEP.match(body.text(value))
    return m if m and m.group(2) == "fmul" and OWN in m.group(3) else None


def with_mark(line):
    return FLAGGED.sub(lambda m: m.group(0) + SQUARE + " ", line)


def without_marks(text):
    return FLAGGED.sub(lambda m: m.group(1) + m.group(2).replace(SQUARE + " ", "").replace(READS_FIELD + " ", ""), text)


def first_added_last(lines, inner, outer, first, second, third):
    """Rewrite (first + second) + third as (second + third) + first.
    Move the inner addition next to the outer one so that third is available."""
    a, b = STEP.match(lines[inner]), STEP.match(lines[outer])
    lines[inner] = None
    lines[outer] = "  %s = fadd %sfloat %s, %s%s\n  %s = fadd %sfloat %s, %s%s" % (
        a.group(1), a.group(3), second, third, a.group(6), b.group(1), b.group(3), a.group(1), first, b.group(6))


def functions(text, work):
    """Apply work to each function containing fadd. Return the edited text, omitting lines set to None."""
    lines, out, at = text.split("\n"), [], 0
    while at < len(lines):
        if lines[at].startswith("define ") and lines[at].endswith("{"):
            end = lines.index("}", at)
            body = lines[at:end]
            if any(" = fadd " in line for line in body):
                work(body)
            out += [line for line in body if line is not None]
            at = end
        out.append(lines[at])
        at += 1
    return "\n".join(out)


def before(text):
    """Reorder sums of three products to match the console compiler's addition order before optimization.
    Mark eligible sums of squares for after()."""
    types, inline = Types(text), set(INLINE.findall(text))

    def work(lines):
        body = Body(list(lines), types)
        used = "\n".join(lines)
        # (an inline function's pointer may lead to a variable of its caller, which is no field)
        if " linkonce_odr " not in lines[0] and not inline & set(re.findall(r"#\d+", lines[0])):
            body.mark_readers(lines)
        for i, line in enumerate(body.lines):
            outer = STEP.match(line)
            if not outer or outer.group(2) != "fadd" or OWN not in outer.group(3):
                continue
            inner = STEP.match(body.text(outer.group(4)))
            if not inner or inner.group(2) != "fadd" or OWN not in inner.group(3):
                continue
            first, second, third = inner.group(4), inner.group(5), outer.group(5)
            steps = [product(body, v) for v in (first, second, third)]
            if not all(steps):
                continue
            squares = all(body.square(step) for step in steps)
            # Moving the inner sum is safe only if its name occurs once at definition and once at use.
            if not body.above(steps[2], steps[0]) or len(re.findall(
                    re.escape(outer.group(4)) + r'(?![-\w$.])', used)) != 2:
                continue
            if not squares and (body.above(steps[1], steps[2]) or body.behind_one_pointer(steps[0], steps[1]) or
                                body.at_changed(steps[0].group(4)) or body.at_changed(steps[0].group(5))):
                continue
            at = body.line[outer.group(4)]
            if squares:
                for k in (body.line[first], at, i):
                    lines[k] = with_mark(lines[k])
            else:
                first_added_last(lines, at, i, first, second, third)

    return functions(text, work)


def after(text):
    """Reorder marked sums of squares after optimisation unless all three inputs are loads.
    The optimiser can swap the operands of either addition, so search both orders."""
    if " %s " % SQUARE not in text:
        return text

    def work(lines):
        at = definition_lines(lines)
        steps = {}
        for name, i in at.items():
            step = STEP.match(lines[i])
            if step and SQUARE in step.group(3):
                steps[name] = step
        for name, outer in steps.items():
            if outer.group(2) != "fadd":
                continue
            for value, third in ((outer.group(4), outer.group(5)), (outer.group(5), outer.group(4))):
                inner = steps.get(value)
                if inner and inner.group(2) == "fadd":
                    break
            else:
                continue
            for first, second in ((inner.group(4), inner.group(5)), (inner.group(5), inner.group(4))):
                if first in steps and steps[first].group(2) == "fmul":
                    break
            else:
                continue
            squares = [STEP.match(lines[at[v]]) if v in at and lines[at[v]] else None for v in (first, second, third)]
            if all(m and m.group(4) in at and LOAD.match(lines[at[m.group(4)]] or "") for m in squares):
                continue
            uses = sum(len(re.findall(re.escape(value) + r'(?![-\w$.])', line)) for line in lines if line)
            if uses == 2:
                first_added_last(lines, at[value], at[name], first, second, third)

    return functions(text, work)


if __name__ == "__main__":
    with open(sys.argv[1], errors="surrogateescape") as file:
        sys.stdout.write(before(file.read()))
