"""port/compat/float_order.py: the order in which the console's compiler adds three products.

C++ adds from left to right, and clang keeps that: x*x' + y*y' + z*z' is (x*x' + y*y') + z*z'. The console's compiler
ranks the products of one expression, and in most sums of three it adds the second and the third first and the first one
last. With floats of 24 bits the last digit of the sum depends on it. port/compat/float_unit.py asks this module twice, for
the files that the console builds with SSE arithmetic; on the old float unit a sum has a double's precision, and the order
hardly ever shows.

The rule, for t1 + t2 + t3 written as one expression, each of them a product:
- if their ranks rise, as those of x, y and z do, the sum is (t2 + t3) + t1; if t3 does not rank highest it stays
  (t1 + t2) + t3. In the order y, x, z it stays too when the first factors are read through one pointer, as the rows of a
  matrix that a function was handed, and becomes (t2 + t3) + t1 otherwise;
- of two numbers in one structure or array the one further from its start ranks higher; of two variables the one that is
  given its value later. A product ranks by its first factor, or by its second where the first does not tell;
- the sum also stays as it is written when each product is the square of a number that lies in memory, as in the length of
  a vector that a function was handed. For squares of numbers that were just worked out t3 only has to rank above t1;
- and it stays when t1 reads the very first number behind a pointer variable that the function gives another value on its
  way, as a product of two matrices does whose result may be one of them.
A sum that is put together over several statements (sum = x * x; sum += y * y; ...) and one with a term that is no product
are added as they are written.

    python3 port/compat/float_order.py FILE.ll       # what it makes of one file

FILE.ll is what clang writes with -O2 -Xclang -disable-llvm-passes -S -emit-llvm -fno-discard-value-names.

before() works on clang's intermediate form ahead of its optimiser, where an expression is still whole. Two things can be
told only on one side of the optimiser, and a mark carries them over: a flag of clang's that means nothing to an addition,
a subtraction or a product.
- Whether the number of a square lies in memory shows behind it, when inline functions stand in their callers' lines. The
  sums of squares that may have to change have the mark SQUARE, and after() looks at them.
- That a number is read from a field shows ahead of it: where the function has stored the field itself, the optimiser hands
  the stored value on. A step that reads one such number has the mark READS_FIELD, which float_unit.py looks at.
without_marks() takes them out in the end.

The rule was read off the code that the console's compiler makes of the game's source. It gives the console's order in
about 19 of 20 such sums; for the others the compiler's ranks depend on more than this."""

import re
import sys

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
    """The sizes of the intermediate form's types and the places of their members, as the 32-bit Windows layout has them."""
    SIZES = {"float": (4, 4), "double": (8, 8), "ptr": (4, 4), "i1": (1, 1), "i8": (1, 1), "i16": (2, 2), "i32": (4, 4),
             "i64": (8, 8), "half": (2, 2), "x86_mmx": (8, 8)}

    def __init__(self, text):
        self.texts = dict(TYPE.findall(text))
        self.known = {}

    def read(self, text, at=0):
        """(a type as (size, alignment, members' places or None, members), where it ends)"""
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
        """(the pointer, the distance from it in bytes, the numbers that are not known) of an address"""
        kind, at = self.read(words)
        parts = [p.strip() for p in words[at:].lstrip(" ,").split(",")]
        parts = [p for p in parts if p and not p.startswith(("align", "!"))]
        pointer, distance, open_ = parts[0].split()[-1], 0, []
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
                open_.append((number, step))
        return pointer, distance, open_


class Body:
    """One function: what each of its values is made of."""

    def __init__(self, lines, types):
        self.lines, self.types = lines, types
        self.line = {}
        self.given = {}         # a variable's place: the line that first gives it a value
        self.changed = set()    # the variables that get more than one
        for i, line in enumerate(lines):
            m = ANY.match(line)
            if m:
                self.line[m.group(1)] = i
            m = STORE.match(line)
            if m:
                if self.given.setdefault(m.group(1), i) != i:
                    self.changed.add(m.group(1))

    def text(self, value):
        return self.lines[self.line[value]] if value in self.line else ""

    def where(self, pointer, depth=0):
        """(what an address starts from, the distance): two that start from the same can be compared"""
        m = PLACE.match(self.text(pointer))
        if m and depth < 20:
            try:
                start, distance, open_ = self.types.place(m.group(2))
            except (ValueError, KeyError, AttributeError, IndexError, TypeError):
                return ("?", pointer), 0
            root, before = self.where(start, depth + 1)
            return (root, tuple((self.what(n, depth + 1), s) for n, s in open_)) if open_ else root, before + distance
        return self.what(pointer, depth + 1), 0

    def what(self, value, depth=0):
        """a value by what it is read from, so that two reads of one variable are the same"""
        line = self.text(value)
        m = LOAD.match(line)
        if m and depth < 20:
            return ("read",) + self.where(m.group(2), depth + 1)
        m = re.match(r'^  %s = (sext|zext|trunc|bitcast) \S+ (%s) to ' % (NAME, NAME), line)
        return self.what(m.group(2), depth + 1) if m and depth < 20 else value

    def higher(self, a, b):
        """whether the factor A ranks above B; None when this cannot be told"""
        a, b = LOAD.match(self.text(a)), LOAD.match(self.text(b))
        if not a or not b:
            return None
        (root, far), (other, near) = self.where(a.group(2)), self.where(b.group(2))
        if root == other:
            return None if far == near else far > near
        if root in self.given and other in self.given:
            return self.given[root] > self.given[other]
        return None

    def above(self, a, b):
        """whether the product A ranks above B: by their first factors, or else their second ones, or else crosswise, when
        the two ways across agree"""
        first, second, one, other = (self.higher(a.group(i), b.group(k)) for i, k in ((4, 4), (5, 5), (4, 5), (5, 4)))
        for straight in (first, second):
            if straight is not None:
                return straight
        return bool(one and other is not False or other and one is not False)

    def behind_one_pointer(self, a, b):
        """whether the first factors of two products lie behind one pointer, that of A further on"""
        m = LOAD.match(self.text(a.group(4)))
        return bool(m and self.where(m.group(2))[0][0] == "read" and self.higher(a.group(4), b.group(4)))

    def at_changed(self, value):
        """whether a factor is read from the very place that a pointer variable holds, and the variable changes"""
        m = LOAD.match(self.text(value))
        root, distance = self.where(m.group(2)) if m else ("", 1)
        return not distance and root[0] == "read" and root[1] in self.changed

    def reads_field(self, value):
        """whether a value is read through a pointer"""
        m = LOAD.match(self.text(value))
        return bool(m and self.where(m.group(2))[0][0] == "read")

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


def last_is_first(lines, inner, outer, first, second, third):
    """(first + second) + third becomes (second + third) + first: the inner addition moves to just ahead of the outer one"""
    a, b = STEP.match(lines[inner]), STEP.match(lines[outer])
    lines[inner] = None
    lines[outer] = "  %s = fadd %sfloat %s, %s%s\n  %s = fadd %sfloat %s, %s%s" % (
        a.group(1), a.group(3), second, third, a.group(6), b.group(1), b.group(3), a.group(1), first, b.group(6))


def functions(text, work):
    """TEXT with each function's lines given to WORK, which changes them in place. A line set to None goes"""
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
    """clang's intermediate form ahead of its optimiser, each sum of three products in the console's order. Sums of squares
    that may have to change are marked for after()"""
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
            if not body.above(steps[2], steps[0]) or len(re.findall(re.escape(outer.group(4)) + r'(?![-\w$.])', used)) != 2:
                continue
            if not squares and (body.above(steps[1], steps[2]) or body.behind_one_pointer(steps[0], steps[1]) or
                                body.at_changed(steps[0].group(4)) or body.at_changed(steps[0].group(5))):
                continue
            at = body.line[outer.group(4)]
            if squares:
                for k in (body.line[first], at, i):
                    lines[k] = with_mark(lines[k])
            else:
                last_is_first(lines, at, i, first, second, third)

    return functions(text, work)


def after(text):
    """The same behind the optimiser: the marked sums of squares, but for those of numbers that lie in memory"""
    if " %s " % SQUARE not in text:
        return text

    def work(lines):
        at = {}
        for i, line in enumerate(lines):
            m = ANY.match(line)
            if m:
                at[m.group(1)] = i
        steps = {name: m for name, i in at.items() for m in [STEP.match(lines[i])] if m and SQUARE in m.group(3)}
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
                last_is_first(lines, at[value], at[name], first, second, third)

    return functions(text, work)


if __name__ == "__main__":
    with open(sys.argv[1], errors="surrogateescape") as file:
        sys.stdout.write(before(file.read()))
