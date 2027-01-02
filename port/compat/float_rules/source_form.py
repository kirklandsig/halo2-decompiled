"""This part of the compiler pass in __init__.py restores distinctions that the console's compiler keeps when
clang combines returns, folds branches or changes the arithmetic that feeds a square root, a sine or a similar call.

Start with rewrite in unrounded.py for the order of the changes. It calls named() first so that the pass can
move instructions without having to renumber them."""

import re
import struct

from float_rules.forms import (
    BITS_READ, BITS_TAKEN, CHOICE, EDGE, EDGES, IN_DOUBLE, LABEL, LEADS, MATHS, NARROW, NEGATE, OF_A_DOUBLE,
    ONE_ARM, PHI, PLAIN, RESULT, STEP_OF_TWO, TOKEN, WIDENED, number, plain)
from float_rules.function import Function, dominators


def named(lines):
    """The function with names in the place of clang's bare numbers, which have to follow one another in the text."""
    lines = [re.sub(r"%(\d+)\b(?!\")", r"%n\1", line) for line in lines]
    head = lines[0]
    arguments = re.findall(r"%n(\d+)\b", head[head.index("("):])
    if len(lines) > 1 and not LABEL.match(lines[1]):
        # the first basic block has a number and no label
        lines.insert(1, "n%d:" % len(arguments))
    return [re.sub(r"^(\d+):", r"n\1:", line) for line in lines]


def replace_names(text, replacements):
    """Replace whole LLVM names in one pass, leaving names outside the mapping unchanged."""
    return TOKEN.sub(lambda m: replacements.get(m[0], m[0]), text)


def bits_as_floats(lines):
    """Replace an integer load followed by a conversion of its bits to float with a float load.
    On ARM, clang loads the bits as an integer when a vector call needs them that way.
    Keep the integer form for those uses. The rounding rules need to see which floats come from memory."""
    taken = {}                                           # {the whole number: the floats that its bits are taken for}
    for m in filter(None, map(BITS_TAKEN.match, lines)):
        taken.setdefault(m.group(2), []).append(m.group(1))
    out, instead = [], {}
    for line in lines:
        m = BITS_READ.match(line)
        if m and m.group(1) in taken:
            name = '%%"%s.float"' % plain(m.group(1))
            instead.update(dict.fromkeys(taken[m.group(1)], name))
            out += ["  %s = load float, %s" % (name, m.group(2)), "  %s = bitcast float %s to i32" % (m.group(1), name)]
        else:
            out.append(line)
    if not instead:
        return lines
    return [replace_names(line, instead) for line in out
            if not (BITS_TAKEN.match(line) and BITS_TAKEN.match(line).group(1) in instead)]


def returns(lines):
    """Restore separate float returns where clang combines them.
    The console computes each unrounded return expression on the float unit.
    Clang names the combined result retval. Other names stand for variables in the source.
    If a select chooses between two return values, give each its own return. If a phi collects values from several
    blocks, replace each unconditional branch to it with a return. Keep the phi for any paths that still need it."""
    for i in range(len(lines) - 1, 0, -1):
        m = CHOICE.match(lines[i])
        if m and plain(m.group(1)).startswith("retval") and i + 1 < len(lines) and lines[i + 1] == "  ret float " + m.group(1):
            # (two short returns, of which clang has made a choice)
            arms = ["%s.%s" % (plain(m.group(1)), x) for x in ("first", "second")]
            return lines[:i] + ['  br i1 %s, label %%"%s", label %%"%s"' % (m.group(3), *arms), "", '"%s":' % arms[0],
                                "  ret float " + m.group(4), "", '"%s":' % arms[1], "  ret float " + m.group(5)] + lines[i + 2:]
        m = PHI.match(lines[i])
        if not m or not plain(m.group(1)).startswith("retval") or not LABEL.match(lines[i - 1]) or i + 1 >= len(lines) or \
                lines[i + 1] != "  ret float " + m.group(1):
            continue
        label, edges = LABEL.match(lines[i - 1]).group(1).strip('"'), EDGE.findall(m.group(3))
        out, at, left = list(lines), None, []
        ends = {}                # by basic block: the line of its branch, if that leads nowhere but here
        for k, line in enumerate(lines):
            head = LABEL.match(line)
            at = head.group(1).strip('"') if head and k else at
            to = LEADS.match(line)
            if to and to.group(1).strip('"') == label:
                ends[at] = k
        for x, source in edges:
            if plain(source) in ends:
                out[ends[plain(source)]] = "  ret float " + x
            else:
                left.append("[ %s, %s ]" % (x, source))
        if len(left) == len(edges):
            return lines
        if left:
            out[i] = "  %s = phi %sfloat %s%s" % (m.group(1), m.group(2), ", ".join(left), m.group(4))
        else:
            del out[i - 1:i + 2]
        return out
    return lines


def index_names(lines):
    """List each line mentioning a name once, including its definition and skipping the function header."""
    uses = {}
    for i, line in enumerate(lines[1:], 1):
        for name in set(TOKEN.findall(line)):
            uses.setdefault(name, []).append(i)
    return uses


def arms(lines):
    """The function with each step back in the arm of a branch that it stood in. Of `if (c) x *= y;` clang makes one step for both
    arms, x * (c ? y : 1), and one such choice serves several steps: `if (c) { x *= y; z *= y; }`. Here each of them becomes a
    choice again, between x and x * y."""
    uses = index_names(lines)
    folded, between = {}, set()                          # {choice name: (select match, operation, value that leaves x unchanged)}
    for i, line in enumerate(lines):
        choice = CHOICE.match(line)
        kind = choice and ONE_ARM.get(re.match(r"%([a-z]*)", choice.group(1)).group(1))
        if kind and kind[1] in choice.groups()[3:5]:
            own = {choice.group(1): (choice,) + kind}
            steps = [STEP_OF_TWO.match(lines[u]) for u in uses[choice.group(1)] if u != i]
            if steps and all(step and folded_operand(step, own) for step in steps):
                folded.update(own)
    # (a step between two of them, x * x or x * y, has no other operand to choose, so both stay)
    for step in filter(None, map(STEP_OF_TWO.match, lines)):
        if {step.group(4), step.group(5)} <= folded.keys():
            between.update(step.groups()[3:5])
    for name in between:
        del folded[name]
    out, gone = [], set()
    for line in lines:
        step = STEP_OF_TWO.match(line)
        name = folded_operand(step, folded) if step else None
        if name is None:
            out.append(line)
            continue
        choice, word, nothing = folded[name]
        result, _, flags, left, right = step.groups()
        x = right if name == left else left
        _, _, condition, first, second = choice.groups()[:5]
        y = second if first == nothing else first
        in_arm = '%%"%s.of.%s"' % (plain(name), plain(result))
        out.append("  %s = %s %sfloat %s, %s" % (in_arm, word, flags, y if name == left else left, y if name == right else right))
        out.append("  %s = select i1 %s, float %s, float %s" % (
            (result, condition) + ((x, in_arm) if first == nothing else (in_arm, x))))
        gone.add(choice.group(0))
    return [line for line in out if line not in gone]


def folded_operand(step, folded):
    """the operand of a step that is one of these choices; what is taken away, or divided by, stands second"""
    _, word, _, left, right = step.groups()
    for name in (right,) if word in ("fsub", "fdiv") else (left, right):
        if name in folded and folded[name][1] == word:
            return name
    return None


def signs(lines):
    """The function with each product by a sign as the source has it. Of `sign = c ? 1.0f : -1.0f; ... x * sign` clang makes a choice
    between x and -x, where the product stands. Here it is x * sign again, and the sign is chosen where c is worked out. If c is
    a parameter or a phi, the sign is an integer (c ? 1 : -1) chosen just ahead of the product."""
    negated = {m.group(1): m.group(4) for m in map(NEGATE.match, lines) if m}
    # A sign choice can follow any definition except a phi. All phis must stay together at the start of the block.
    made = {m.group(1) for m in map(RESULT.match, lines) if m and " = phi " not in m.string}
    chosen, out = {}, []                                 # condition -> choices to insert after its definition
    for line in lines:
        choice = CHOICE.match(line)
        name, _, condition, first, second, _ = choice.groups() if choice else [None] * 6
        minus_first = negated.get(first, "") == second
        product = name and name.startswith("%mul")         # (the choice has the name that clang gave the product)
        if product and (minus_first or negated.get(second, "") == first):
            if_true, if_false = (-1, 1) if minus_first else (1, -1)
            if condition in made:
                sign = '%%"%s.%s"' % (plain(condition), "minus" if minus_first else "plus")
                chosen.setdefault(condition, {})[sign] = "  %s = select i1 %s, float %.6e, float %.6e" % (
                    sign, condition, if_true, if_false)
            else:
                sign, whole = '%%"%s.sign"' % plain(name), '%%"%s.whole"' % plain(name)
                out += ["  %s = select i1 %s, i32 %d, i32 %d" % (whole, condition, if_true, if_false),
                        "  %s = sitofp i32 %s to float" % (sign, whole)]
            line = "  %s = fmul contract float %s, %s" % (name, second if minus_first else first, sign)
        out.append(line)
    if out == lines:
        return lines
    read = set()
    for line in out:
        names = TOKEN.findall(line)
        read.update(names[1:] if NEGATE.match(line) else names)
    with_choices = []
    for line in out:
        negation = NEGATE.match(line)
        if negation and negation.group(1) not in read:
            continue
        with_choices.append(line)
        m = RESULT.match(line)
        with_choices += chosen.get(m.group(1), {}).values() if m else ()
    return with_choices


def minus_signs(lines):
    """Write each minus sign of the source (-x) that SSE computes as the console does, 0 - x.
    clang flips the sign bit instead. That gives zero a sign that it does not have on the console, and an arc tangent of it
    then lies half a turn to the other side. Keep the flip that clang makes of a product with -1: there the console's
    zero gets its sign too."""
    out = []
    for line in lines:
        m = NEGATE.match(line)
        if m and (plain(m.group(1)).startswith("fneg") or "contract" not in m.group(3) and "mul" not in m.group(1)):
            line = "  %s = fsub %sfloat 0.000000e+00, %s%s" % (m.group(1), m.group(3), m.group(4), m.group(5))
        out.append(line)
    return out


def branches(lines):
    """Restore block boundaries where clang folded branches. Start a block after a run of float selects
    with the same condition. Also split after a scalar float comparison if several instructions use its
    result or if its only user is something other than a conditional branch (br i1)."""
    uses = index_names(lines)
    out, label, moved = [], None, {}
    for i, line in enumerate(lines):
        m = LABEL.match(line)
        if m and i:
            label = m.group(1).strip('"')
        out.append(line)
        m = CHOICE.match(line)
        after = CHOICE.match(lines[i + 1]) if m and i + 1 < len(lines) else None
        split = m and not (after and after.group(3) == m.group(3))
        if " = fcmp " in line and "<4 x float>" not in line:       # (one of vectors is an instruction, on ARM too)
            others = [u for u in uses[RESULT.match(line).group(1)] if u != i]
            split = len(others) > 1 or others and not lines[others[0]].startswith("  br i1 ")
        if split and label:
            new = '%s.behind%d' % (moved.get(label, label).split(".behind")[0], i)
            out += ['  br label %%"%s"' % new, "", '"%s":' % new]
            moved[label] = new
    if not moved:
        return lines
    edge = lambda m: '[ %s, %%"%s" ]' % (m.group(1), moved[plain(m.group(2))]) if plain(m.group(2)) in moved else m.group(0)
    return [EDGES.sub(edge, line) if " = phi " in line else line for line in out]


def without_notes(line):
    """Return the expression without its result name or trailing optimizer annotations."""
    return re.sub(r"(?:, ![-\w.]+(?: !\d+)?| #\d+)+$", "", line.split(" = ", 1)[1])


def in_floats(lines):
    """The function with the arithmetic that serves a root in floats again: compat/math.h asks clang for doubles there, and
    so hides that the same sum or quotient stands elsewhere in the function too. How exact it is, held() decides."""
    # source: by the name of a double, the float that it is the double form of
    # new: by line, the step in floats and the widening of its result, which can take the line's place
    source, new = {}, {}
    uses = index_names(lines)

    def short(value):
        """the float whose double form a value is, or None"""
        if value.startswith("%"):
            return source.get(value)
        n = number(value)
        try:
            return value if n is not None and struct.unpack("f", struct.pack("f", n))[0] == n else None
        except OverflowError:
            return None

    for i, line in enumerate(lines):
        m = WIDENED.match(line)
        if m:
            source[m.group(1)] = m.group(2)
            continue
        m = IN_DOUBLE.match(line)
        if not m or "contract" not in m.group(3) or OF_A_DOUBLE in m.group(1):      # (a double of the source stays one)
            continue
        parts = [short(x) for x in (m.group(4), m.group(5)) if x]
        if None in parts or not any(x.startswith("%") for x in parts):
            continue
        name = '%%"%s.float"' % plain(m.group(1))
        source[m.group(1)] = name
        new[i] = ["  %s = %s %sfloat %s%s" % (name, m.group(2), m.group(3), ", ".join(parts), m.group(6)),
                  "  %s = fpext float %s to double" % (m.group(1), name)]
    # only what ends in a root and its like, over steps that are worked out so themselves, is worked out in floats
    made, good = {RESULT.match(lines[i]).group(1): i for i in new}, set(new)
    while True:
        bad = {i for name, i in made.items() if i in good and not (
            all(u == i or MATHS.match(lines[u]) or u in good for u in uses[name]) and
            all(made.get(x, i) in good for x in TOKEN.findall(lines[i])))}
        if not bad:
            break
        good -= bad
    out = []
    for i, line in enumerate(lines):
        out += new[i] if i in good else [line]
    return out


def equal_results(lines, repeated, asked):
    """Reuse the result of a math call or calculation when every path to it passes through
    the same calculation first. Leave functions without math calls unchanged.
    Reuse float squares and sums of float squares only within one basic block.
    Clang keeps separate calls because each can report an error of its own.

    When two conversions to float become one, add the surviving name to repeated if each
    result has one use. Keep the name there if more conversions match it.
    When two math calls become one, add to asked the floats that the duplicate call takes
    as doubles. The rules treat these as variables shared by calls."""
    if not any(MATHS.match(line) for line in lines):
        return lines
    f = Function(lines)
    over = dominators(f.block_count, f.predecessors())
    seen, instead, gone, squares = {}, {}, set(), set()
    for i in sorted(f.steps):
        kind, m = f.steps[i]
        if kind == "binary" and (m.group(2) == "fmul" and m.group(4) == m.group(5) or m.group(2) == "fadd" and all(
                f.defined.get(x) in squares for x in (m.group(4), m.group(5)))):
            squares.add(i)
    for i, line in enumerate(lines):
        m = RESULT.match(line)
        if not m or not (MATHS.match(line) or PLAIN.match(line)):
            continue
        what = replace_names(without_notes(line), instead)
        # Recompute a float square or a sum of float squares after a branch.
        far = i not in squares
        first = next((k for k in seen.get(what, ())
                      if f.block[k] == f.block[i] or far and f.block[k] in over[f.block[i]]), None)
        if first is None:
            seen.setdefault(what, []).append(i)
        else:
            instead[m.group(1)] = RESULT.match(lines[first]).group(1)
            gone.add(i)
            if MATHS.match(line):
                for operand in TOKEN.findall(line.split(" = ")[1]):
                    kind, conversion = f.steps.get(f.defined.get(operand), ("", None))
                    if kind == "widen":
                        asked.add(conversion.group(3))
            if NARROW.match(line) and all(len(f.reads(k)) == 1 or instead[m.group(1)] in repeated for k in (first, i)):
                repeated.add(instead[m.group(1)])
    return [replace_names(line, instead) for i, line in enumerate(lines) if i not in gone]


def widened_at_use(lines):
    """The function with the double form of a float worked out ahead of each line that reads it, unless a phi reads it.
    clang makes the form once for all uses. The float unit can still have the unrounded number at one use and not at
    another, so each line gets a form of its own."""
    forms = {}
    for i, line in enumerate(lines):
        m = WIDENED.match(line)
        if m:
            forms[m.group(1)] = (i, m.group(2))
    if not forms:
        return lines
    uses = index_names(lines)
    widen_at_use = {name for name, (i, _) in forms.items()
                    if not any(" = phi " in lines[u] for u in uses[name] if u != i)}
    drop = {forms[name][0] for name in widen_at_use}
    out = []
    for i, line in enumerate(lines):
        if i in drop:
            continue
        for name in sorted(set(TOKEN.findall(line)) & widen_at_use):
            here = '%%"%s.at%d"' % (plain(name), i)
            out.append("  %s = fpext float %s to double" % (here, forms[name][1]))
            line = replace_names(line, {name: here})
        out.append(line)
    return out
