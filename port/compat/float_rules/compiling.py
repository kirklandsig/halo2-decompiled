"""port/compat/float_rules/compiling.py: part of a compiler pass over LLVM's text form (__init__.py): a file of the game
compiled with that pass, in two or three runs of clang."""

import os
import re
import subprocess
import sys
import tempfile

import float_order
from float_rules.forms import FIELD, IN_DOUBLES, NAME, OF_A_COPY, TOKEN, VALUE, WIDENED, gives_rounded
from float_rules.unrounded import convert


def as_calls(text, stays=gives_rounded):
    """Return LLVM text with noinline and A_CALL added to selected function definitions.
    stays receives the first line of each definition. True keeps the function as a call until the pass
    settles the rounding. By default this applies to functions in float_returns.txt, even those marked
    inline in the source, because the console's linker keeps these calls."""
    def marked(m):
        head = m.group(0)
        return re.sub(r"( #\d+)(?= )", r"\1 noinline " + A_CALL, head, count=1) if stays(head) else head

    return re.sub(r"^define [^\n]*\{$", marked, text, flags=re.M)


def free_to_inline(text):
    """Return LLVM text that lets the last compiler run inline functions held back for the rounding pass.
    Keep noinline on naked and optnone functions. Also keep it on linkonce_odr definitions without A_CALL.
    The source requires those definitions to stay callable because other files call the copy here.
    If other functions share their attributes, give those functions a separate copy that allows inlining."""
    freed = set(re.findall(r"^attributes #(\d+) =.*" + A_CALL, text, re.M))
    kept = set(re.findall(r"^define linkonce_odr [^\n]*? #(\d+) ", text, re.M)) - freed
    other = {n: str(INLINE_GROUP_OFFSET + int(n)) for n in kept}

    def group(m):
        number, words = m.group(1), m.group(2)
        free = words if re.search(r" (?:naked|optnone) ", words) else words.replace(" noinline ", " ")
        if number not in kept:
            return "attributes #%s =%s" % (number, free)
        return "attributes #%s =%s\nattributes #%s =%s" % (number, words, other[number], free)

    text = re.sub(r"^(define (?!linkonce_odr )[^\n]*? #)(\d+) ", lambda m: m.group(1) + other.get(m.group(2), m.group(2)) + " ",
                  text, flags=re.M)
    return re.sub(r"^attributes #(\d+) =(.*)", group, text, flags=re.M)


# in what clang reads out of the source: a float that a step or a cast makes, a store of one, the place of a field, a float
# variable of the function (or a parameter: NAME.addr), a float and the place it is loaded from, a step and its two sides, a
# comparison of doubles
MADE = re.compile(r"^  (%[A-Za-z][-\w$.]*) = f(?:add|sub|mul|div|neg|ptrunc) ", re.M)
PLACED = re.compile(r"^  store float (%s), ptr (%s)," % (NAME, NAME), re.M)
MEMBER = re.compile(r"^  (%s) = getelementptr " % NAME, re.M)
OWN_FLOAT = re.compile(r"^  (%s) = alloca float," % NAME, re.M)
LOADED_FROM = re.compile(r"^  (%s) = load float, ptr ([^,]+)," % NAME, re.M)
STEP_AND_SIDES = re.compile(r"^  (%[A-Za-z][-\w$.]*) = f(?:add|sub|mul|div) (.*)$", re.M)
COMPARED = re.compile(r"^  %s = fcmp [^\n]*\bdouble (%s), (%s)" % (NAME, VALUE, VALUE), re.M)


def of_copies(body):
    """The steps of a function that read a variable to which the source has copied a number from memory: from a field
    (real x = v->x), a global variable or a parameter. Behind the optimiser nothing tells them from steps that read that
    memory itself."""
    own = {name for name in OWN_FLOAT.findall(body) if not name.endswith(".addr")}
    loaded = dict(LOADED_FROM.findall(body))
    copies = {place for value, place in PLACED.findall(body)
              if place in own and value in loaded and loaded[value] not in own}
    return {name for name, sides in STEP_AND_SIDES.findall(body)
            if any(loaded.get(x) in copies for x in TOKEN.findall(sides))}


def with_uses_named(text):
    """Return LLVM text with three uses of float results marked in their names before optimization.
    FIELD marks a result stored in a record field. The optimizer can split the record into separate values.
    OF_A_COPY marks a result made with a variable that is a copy of a number in memory (of_copies).
    IN_DOUBLES marks a result compared as a double, as in a - b > 0.0. The optimizer can compare floats instead."""
    def one(m):
        body = m.group(0)
        members, wide = set(MEMBER.findall(body)), dict(WIDENED.findall(body))
        stored = {value for value, place in PLACED.findall(body) if place in members}
        compared = {wide.get(value) for pair in COMPARED.findall(body) for value in pair}
        copied = of_copies(body)
        names = {x: x + FIELD * (x in stored) + OF_A_COPY * (x in copied) + IN_DOUBLES * (x in compared)
                 for x in MADE.findall(body)}
        return TOKEN.sub(lambda t: names.get(t.group(0), t.group(0)), body)

    return re.sub(r"^define [^\n]*\{\n.*?^\}", one, text, flags=re.M | re.S)


# These flags control how clang reads the source. Without -fno-builtin-fabs, clang gives fabs and
# a sign bit cleared in memory the same form. Keep fabs as a call so the pass can tell them apart.
# Keep floor and ceil as calls too. Clang would give them a rounded float, and the console's float
# unit hands them the unrounded number.
READING = ["-fno-discard-value-names", "-finline-hint-functions", "-fno-builtin-fabs", "-fno-builtin-floor", "-fno-builtin-ceil"]
# what its optimiser is told ahead of the roundings: compile_rounded says why
FIRST_RUN = ("-inline-threshold=1000", "-inlinehint-threshold=1000", "-unroll-full-max-count=4", "-unroll-threshold=24",
             "-unroll-allow-partial=false", "-unroll-runtime=false", "-disable-vector-combine", "-instcombine-code-sinking=0")
# A shared LLVM attribute group keeps its number on functions that must stay calls.
# The copy that allows inlining gets a number in a separate range.
INLINE_GROUP_OFFSET = 100000
A_CALL = '"port-a-call"'         # what as_calls() marks a function with


def before_optimiser(text, whole):
    """What clang reads out of a file of the game, as its optimiser is to get it."""
    return text if whole else as_calls(with_uses_named(float_order.before(text)))


def after_optimiser(text, whole):
    """What the optimiser has left, with the console's roundings settled."""
    text = text if whole else float_order.after(text)
    return float_order.without_marks(free_to_inline(convert(text, whole)[0]))


def rewritten(path, change):
    with open(path, errors="surrogateescape") as file:
        text = change(file.read())
    with open(path, "w", errors="surrogateescape") as file:
        file.write(text)


def code_writer(command):
    """The command without what only the reading of C++ needs, for a run that starts from LLVM's text form."""
    arguments, skip = [command[0]], False
    for argument, after in zip(command[1:], command[2:] + [""]):
        if skip:
            skip = False
        elif argument in ("-include", "-o", "-I", "-D", "-isystem", "-idirafter", "-x") or \
                argument == "-Xclang" and after.startswith(("-fno-wchar", "-fdefault-calling-conv")):
            skip = True
        elif not argument.startswith(("-I", "-D", "-std=", "-include")) and not (
                argument.endswith((".cpp", ".c", ".cc", ".ii")) and not argument.startswith("-") and os.path.exists(argument)):
            arguments.append(argument)
    return arguments


def compile_rounded(command, whole, rule=None):
    """Compile the command through LLVM text and return clang's exit status.
    If rule is set, clang writes its list of input files there.
    If whole is true, the console uses the float unit throughout the file. The first run produces optimized
    LLVM text and the last produces the object. Otherwise the console can use SSE. A separate run optimizes
    the text so the pass can put sums in console order before optimization and sums of squares after it.

    Four optimizations wait until the rounding rules have run. Vectorization hides which operations belong
    together. Inlining can leave a result unrounded where the console makes a call and stores it, so only
    functions marked inline or defined in a class are candidates at first. Unrolling a long loop can make one
    division look like several and keep a value on the float unit from turn to turn, so only loops that the
    console's compiler unrolls too, with a few turns of a step or two each, are unrolled at first. Moving an
    operation into the branch that uses it can hide where it runs in the source."""
    target = command[command.index("-o") + 1]
    handle, middle = tempfile.mkstemp(suffix=".ll", prefix=".float-unit-", dir=os.path.dirname(target) or ".")
    os.close(handle)
    to_text = ["-S", "-emit-llvm"]
    optimise = ["-fno-vectorize", "-fno-slp-vectorize", "-funroll-loops"] + [
        w for option in FIRST_RUN for w in ("-mllvm", option)]
    first, last = [w for w in command if w != "-c"], code_writer(command)
    first[first.index("-o") + 1] = middle
    first += to_text + READING + optimise
    if rule:
        first += ["-MD", "-MF", rule]
    try:
        done = subprocess.run(first + ([] if whole else ["-Xclang", "-disable-llvm-passes"]))
        if done.returncode == 0 and not whole:
            rewritten(middle, lambda text: before_optimiser(text, whole))
            done = subprocess.run([w for w in last if w != "-c"] + to_text + READING[:1] + optimise + ["-x", "ir", middle, "-o", middle])
        if done.returncode == 0:
            rewritten(middle, lambda text: after_optimiser(text, whole))
            done = subprocess.run(last + ["-x", "ir", middle, "-o", target])
        return done.returncode
    finally:
        if os.path.exists(middle):      # clang takes it away itself when the file does not compile
            os.unlink(middle)


def list_one(arguments):
    """--list: prints what the pass makes of a file in LLVM's text form."""
    path = [argument for argument in arguments if argument != "--whole"][0]
    with open(path, errors="surrogateescape") as file:
        text, count = convert(file.read(), "--whole" in arguments)
    sys.stdout.write(text)
    print("%s: %d results" % (path, count), file=sys.stderr)
    return 0
