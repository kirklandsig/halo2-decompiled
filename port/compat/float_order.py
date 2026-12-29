"""Reorder sums of three or more products to match the console compiler's SSE arithmetic.

Clang groups t1 + t2 + t3 as (t1 + t2) + t3. The console often computes (t2 + t3) + t1.
The grouping can change the last bit of a float. The difference rarely shows in x87 sums,
which use double precision.

Only consider products in one expression. Keep sums built across statements in source order.

Rank factors by byte offset within the same structure or array, or by the order of the first
stores to separate variables. A larger offset or later store ranks higher. Compare the first
factors of two products, then the second factors if the first comparison is inconclusive.
If neither comparison settles the order, compare each product's first factor with the other's
second factor. A product ranks higher if at least one of these comparisons favors it and
neither favors the other product.

For three products, move t1 to the end only if t3 ranks above t1. Further rules depend on the products.

- For squares, keep the original order if all the values come from memory after optimization.
  Before optimization, also keep it if the source reads every value at a constant offset from a loaded
  pointer and the function is not marked for inlining. The console reads these values again even when clang
  reuses a stored result.
  In an inline function, a pointer can refer to a local variable of the caller.
- For other products, keep the original order if t2 ranks above t3.
  Also keep it if the first factors of t1 and t2 come through one pointer in descending offset order,
  or if either factor of t1 comes from offset zero through a pointer variable assigned more than once.
- A longer sum (the four squares of a quaternion) is reordered only if each product ranks above the one before it, and then
  from its last product back to its first: ((t3 + t4) + t2) + t1.

    python3 port/compat/float_order.py FILE.ll       # what it makes of one file

FILE.ll is what clang writes with -O2 -Xclang -disable-llvm-passes -S -emit-llvm -fno-discard-value-names.

float_rules/compiling.py calls before() while each expression is still intact in clang's intermediate code.
Two temporary flags carry information across optimization.

- SQUARE marks the first product and the additions of a sum of squares. After inlining,
  after() can tell whether the values still come from memory.
- READS_FIELD marks the game's float additions, subtractions and multiplications with exactly one
  operand read at a constant offset from a loaded pointer. Only functions with a floating-point
  addition that the pass treats as non-inline get this mark. The optimizer can replace a field read
  with a value stored earlier. float_rules/on_the_unit.py uses the mark to recognize it.

without_marks() removes both flags before code generation.

These rules reproduce the console compiler's order in about 19 out of 20 sums in the game."""

import re
import sys
from typing import NamedTuple, Optional

# A pointer or a value is followed back through at most so many steps. Behind that it counts as a value of its own.
MAX_LOOKUP_DEPTH = 20

# clang's flags on a float instruction. OWN is on the arithmetic of the game's own lines (compat/msvc.h). The other two mean
# nothing to this code: they are free to carry marks (see above).
OWN = "contract"
SQUARE, READS_FIELD = "afn", "arcp"

# LLVM's text: the name of a value, a name or a number, and the lines that are looked at.
# The groups of STEP: the value, the operation, its flags, the two operands and the rest of the line.
# The groups of READER: the line up to and with its flags, the line from "float" on, and in that the two operands.
IDENTIFIER = r'(?:"[^"]*"|[-\w$.]+)'
NAME = '%' + IDENTIFIER
VALUE = r'(?:%s|[-+.\w]+)' % NAME
FLAGS = r'(?:(?:nnan|ninf|nsz|arcp|contract|afn|reassoc|fast) )*'
STEP = re.compile(r'^  (%s) = (fadd|fmul) (%s)float (%s), (%s)(.*)$' % (NAME, FLAGS, VALUE, VALUE))
LOAD = re.compile(r'^  (%s) = load (?:volatile )?[^,]+, ptr (%s|@%s)' % (NAME, NAME, IDENTIFIER))
PLACE = re.compile(r'^  (%s) = getelementptr (?:inbounds |nuw |nusw )*(.*)$' % NAME)
ANY = re.compile(r'^  (%s) = ' % NAME)
STORE = re.compile(r'^  store (?:volatile )?[^,]+, ptr (%s)' % NAME)
READER = re.compile(r'^(  %s = (?:fadd|fsub|fmul) %s)(float (%s), (%s).*)$' % (NAME, FLAGS, VALUE, VALUE))
FLAGGED = re.compile(r'^(  %s = f(?:add|sub|mul) )(%s)' % (NAME, FLAGS), re.M)
# The attributes of functions marked for inlining
INLINE = re.compile(r'^attributes (#\d+) = \{[^}]*\b(?:alwaysinline|inlinehint)\b', re.M)
TYPE = re.compile(r'^(%s) = type (.*)$' % NAME, re.M)
# One word or bracket of a type
PIECE = re.compile(r'\s*(<\{|\}>|[{}\[\],]|x(?=\s)|%s|[\w.]+)' % NAME)


class Layout(NamedTuple):
    """Size and alignment in bytes, plus the fields of a struct or the element of an array."""
    size: int
    alignment: int
    offsets: Optional[list] = None
    members: Optional[list] = None
    element: Optional["Layout"] = None


class Types:
    """Compute type sizes, alignments and member offsets for 32-bit Windows.

    texts has the struct types of the file, as they are written. known has the layouts that read has worked out for them."""
    # (size, alignment) of the simple types
    SIZES = {"float": (4, 4), "double": (8, 8), "ptr": (4, 4), "i1": (1, 1), "i8": (1, 1), "i16": (2, 2), "i32": (4, 4),
             "i64": (8, 8), "half": (2, 2), "x86_mmx": (8, 8)}

    def __init__(self, text):
        self.texts = dict(TYPE.findall(text))
        self.known = {}

    def read(self, text, at=0):
        """Parse a type at position at and return its layout and the next position.
        The size includes trailing padding so it also gives the stride in an array."""
        m = PIECE.match(text, at)
        word, at = m.group(1), m.end()
        if word in self.SIZES:
            return Layout(*self.SIZES[word]), at
        if word.startswith("%"):
            if word not in self.known:
                self.known[word] = self.read(self.texts[word])[0]
            return self.known[word], at
        if word == "[":
            count = PIECE.match(text, at)
            element, at = self.read(text, PIECE.match(text, count.end()).end())      # (behind the count stands an x)
            size = element.size * int(count.group(1))
            return Layout(size, element.alignment, element=element), PIECE.match(text, at).end()
        if word in ("{", "<{"):                 # (<{ is a struct without gaps)
            offsets, members, size, alignment = [], [], 0, 1
            while True:
                m = PIECE.match(text, at)
                if m.group(1) in ("}", "}>"):
                    break
                member, at = self.read(text, m.end() if m.group(1) == "," else at)
                align = 1 if word == "<{" else member.alignment
                size += -size % align
                offsets.append(size)
                members.append(member)
                size += member.size
                alignment = max(alignment, align)
            size += -size % alignment
            return Layout(size, alignment, offsets, members), m.end()
        raise ValueError(word)          # (a vector: no float of the game's own lines lies in one)

    def place(self, words):
        """Split a getelementptr address into its base pointer, constant byte offset
        and a list of (variable index, stride in bytes) pairs."""
        layout, at = self.read(words)
        parts = [p.strip() for p in words[at:].lstrip(" ,").split(",")]
        parts = [p for p in parts if p and not p.startswith(("align", "!"))]
        pointer, distance, variable_indices = parts[0].split()[-1], 0, []
        for i, part in enumerate(parts[1:]):
            number = part.split()[-1]
            # The first index steps over whole objects. Later indices select fields or array elements.
            if i and layout.offsets is not None:
                index = int(number)
                distance += layout.offsets[index]
                layout = layout.members[index]
                continue
            if i:
                layout = layout.element
            step = layout.size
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
    """One function: what each of its values is made of.

    line has the index of the line that makes a value, first_store that of the first line that stores to a variable, by the
    variable's name. changed has the variables that are stored to more than once, and goes_on the sums to which another
    product is added."""

    def __init__(self, lines, types):
        self.lines, self.types = lines, types
        self.line = definition_lines(lines)
        self.first_store, self.changed = {}, set()
        for i, line in enumerate(lines):
            m = STORE.match(line)
            if m and self.first_store.setdefault(m.group(1), i) != i:
                self.changed.add(m.group(1))
        self.goes_on = {m.group(4) for m in map(self.addition, range(len(lines))) if m and product(self, m.group(5))}

    def text(self, value):
        """The line that makes a value, or "" if it is a number or comes from outside the function."""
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
        """Return what a value is read from, so that two reads of one variable are the same. A value read from memory gives
        ("read", base, offset), with the base and the offset of where(). Any other value gives its own name or number.
        Look through a change of width."""
        line = self.text(value)
        m = LOAD.match(line)
        if m and depth < MAX_LOOKUP_DEPTH:
            return ("read",) + self.where(m.group(2), depth + 1)
        m = re.match(r'^  %s = (sext|zext|trunc|bitcast) \S+ (%s) to ' % (NAME, NAME), line)
        return self.what(m.group(2), depth + 1) if m and depth < MAX_LOOKUP_DEPTH else value

    def higher(self, a, b):
        """Whether factor a ranks above factor b, or None if this cannot be told."""
        a, b = LOAD.match(self.text(a)), LOAD.match(self.text(b))
        if not a or not b:
            return None
        (base_a, offset_a), (base_b, offset_b) = self.where(a.group(2)), self.where(b.group(2))
        if base_a == base_b:
            return None if offset_a == offset_b else offset_a > offset_b
        if base_a in self.first_store and base_b in self.first_store:
            return self.first_store[base_a] > self.first_store[base_b]
        return None

    def above(self, a, b):
        """Whether product a ranks above product b. Compare the first factors, then the second factors.
        If neither decides, one crosswise comparison in favor of a is enough, unless the other favors b."""
        for a_factor, b_factor in zip(a.group(4, 5), b.group(4, 5)):
            straight = self.higher(a_factor, b_factor)
            if straight is not None:
                return straight
        crosswise = self.higher(a.group(4), b.group(5)), self.higher(a.group(5), b.group(4))
        return True in crosswise and False not in crosswise

    def reads_field(self, value):
        """Whether a value is loaded through a pointer that was itself loaded, at a constant distance from it."""
        m = LOAD.match(self.text(value))
        return bool(m and self.where(m.group(2))[0][0] == "read")

    def ranks_last(self, steps):
        """Return whether the products meet the ranking rule for reordering.
        For three products, the third must rank above the first.
        For a longer sum, each product after the first must rank above its predecessor."""
        if len(steps) > 3:
            return all(self.above(b, a) for a, b in zip(steps, steps[1:]))
        return self.above(steps[2], steps[0])

    def begins_with_the_first(self, steps):
        """Whether the console adds these products in the source's order, whatever the last one's rank."""
        first, second, third = steps[:3]
        return self.above(second, third) or self.behind_one_pointer(first, second) or \
            self.at_changed(first.group(4)) or self.at_changed(first.group(5))

    def behind_one_pointer(self, a, b):
        """Whether the first factors of two products lie behind one pointer, that of a further on."""
        return self.reads_field(a.group(4)) and bool(self.higher(a.group(4), b.group(4)))

    def at_changed(self, value):
        """Whether a factor is read from offset zero through a pointer variable that is assigned more than once."""
        m = LOAD.match(self.text(value))
        if not m:
            return False
        base, offset = self.where(m.group(2))
        return not offset and base[0] == "read" and base[1] in self.changed

    def mark_readers(self, lines):
        """Put READS_FIELD on the steps that read one number from a field and have the other from elsewhere."""
        for i, line in enumerate(self.lines):
            m = READER.match(line)
            if m and OWN in line and self.reads_field(m.group(3)) != self.reads_field(m.group(4)):
                lines[i] = m.group(1) + READS_FIELD + " " + m.group(2)

    def whole_sum(self, i):
        """Return the sum that ends at line i: the lines of its additions, the innermost first, and what they add, in the
        source's order. Return two empty lists if the line is no such addition, or if another product is added to its sum:
        then this is a part of the longer one."""
        step = self.addition(i)
        if not step or step.group(1) in self.goes_on:
            return [], []
        additions, terms = [], []
        while step:
            additions.insert(0, i)
            terms.insert(0, step.group(5))
            first = step.group(4)
            i = self.line.get(first)
            step = self.addition(i)
        return additions, [first] + terms

    def addition(self, i):
        """Return the match of line i if it is an addition of the game's own lines, else None. i may be None too."""
        m = STEP.match(self.lines[i]) if i is not None else None
        return m if m and m.group(2) == "fadd" and OWN in m.group(3) else None

    def square(self, step):
        """Whether both factors of a product are the same value."""
        return self.what(step.group(4)) == self.what(step.group(5))


def product(body, value):
    """Return the match of the line that makes a value if it is a product of the game's own lines, else None."""
    m = STEP.match(body.text(value))
    return m if m and m.group(2) == "fmul" and OWN in m.group(3) else None


def with_mark(line):
    """Put SQUARE on a float instruction."""
    return FLAGGED.sub(lambda m: m.group(0) + SQUARE + " ", line)


def without_marks(text):
    """Take SQUARE and READS_FIELD from floating-point additions, subtractions and multiplications."""
    return FLAGGED.sub(lambda m: m.group(1) + m.group(2).replace(SQUARE + " ", "").replace(READS_FIELD + " ", ""), text)


def add_last_pair_first(lines, additions, products):
    """Rewrite (first + second) + third as (second + third) + first, and a longer sum in the same way: from its last two
    products back to its first. additions has the indices of the lines, the innermost first. All move to the place of the
    last one, where every product has been made."""
    steps, text = [STEP.match(lines[i]) for i in additions], []
    left, rest = products[-2], [products[-1]] + products[-3::-1]
    for step, right in zip(steps, rest):
        text.append("  %s = fadd %sfloat %s, %s%s" % (step.group(1), step.group(3), left, right, step.group(6)))
        left = step.group(1)
    for i in additions[:-1]:
        lines[i] = None
    lines[additions[-1]] = "\n".join(text)


def functions(text, work):
    """Call work with the lines of each function that adds floats. It changes the list in place, and sets a line to None to
    leave it out. Return the whole text with these changes."""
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


def times_named(value, text):
    """How often a value's name stands in a text."""
    return len(re.findall(re.escape(value) + r'(?![-\w$.])', text))


# Moving an inner sum is safe only if its name stands where it is made and in the next addition, and nowhere else.
NAMED_IN_ONE_SUM = 2


def before(text):
    """Reorder sums of three and more products to match the console compiler's addition order before optimization.
    Mark eligible sums of squares for after()."""
    types, inline = Types(text), set(INLINE.findall(text))

    def work(lines):
        body = Body(list(lines), types)
        whole_text = "\n".join(lines)
        # (an inline function's pointer may lead to a variable of its caller, which is no field)
        inlined = " linkonce_odr " in lines[0] or bool(inline & set(re.findall(r"#\d+", lines[0])))
        if not inlined:
            body.mark_readers(lines)
        for i in range(len(body.lines)):
            additions, products = body.whole_sum(i)
            steps = [product(body, value) for value in products]
            if len(steps) < 3 or not all(steps):
                continue
            inner_sums = [STEP.match(lines[k]).group(1) for k in additions[:-1]]
            if any(times_named(value, whole_text) != NAMED_IN_ONE_SUM for value in inner_sums):
                continue
            if all(body.square(step) for step in steps):
                from_memory = not inlined and all(body.reads_field(step.group(4)) for step in steps)
                if body.ranks_last(steps) and not from_memory:
                    for k in [body.line[products[0]]] + additions:
                        lines[k] = with_mark(lines[k])
            elif body.ranks_last(steps) and not body.begins_with_the_first(steps):
                add_last_pair_first(lines, additions, products)

    return functions(text, work)


def marked_sum(marked, name):
    """Return the sum of squares that ends in the value name: the names of its additions, the innermost first, and its
    products in the source's order. marked has the matches of the marked lines by the values they make: the first product
    and the additions. By them the two sides of an addition are told apart, since the optimizer can swap them.
    The first product is None if neither side of an addition is marked."""
    additions, products = [], []
    while name in marked and marked[name].group(2) == "fadd":
        additions.insert(0, name)
        left, right = marked[name].group(4, 5)
        name = left if left in marked else right if right in marked else None
        products.insert(0, right if name == left else left)
    return additions, [name] + products


def after(text):
    """Reorder the sums of squares that before() has marked, after optimization, unless all their numbers are loads."""
    if " %s " % SQUARE not in text:
        return text

    def work(lines):
        at, marked = definition_lines(lines), {}
        for name, i in at.items():
            step = STEP.match(lines[i])
            if step and SQUARE in step.group(3):
                marked[name] = step
        inner = {side for step in marked.values() if step.group(2) == "fadd" for side in step.group(4, 5)}
        for name, step in marked.items():
            if step.group(2) != "fadd" or name in inner:
                continue
            additions, products = marked_sum(marked, name)
            if len(products) < 3 or products[0] is None:
                continue
            squares = [STEP.match(lines[at[value]]) if value in at else None for value in products]
            if all(m and LOAD.match(lines[at[m.group(4)]] if m.group(4) in at else "") for m in squares):
                continue
            whole_text = "\n".join(line for line in lines if line)
            if all(times_named(value, whole_text) == NAMED_IN_ONE_SUM for value in additions[:-1]):
                add_last_pair_first(lines, [at[value] for value in additions], products)

    return functions(text, work)


if __name__ == "__main__":
    with open(sys.argv[1], errors="surrogateescape") as file:
        sys.stdout.write(before(file.read()))
