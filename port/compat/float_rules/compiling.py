"""port/compat/float_rules/compiling.py: part of a compiler pass over LLVM's text form (__init__.py): a file of the game
compiled with that pass, in two or three runs of clang."""

import os
import re
import subprocess
import sys
import tempfile

import float_order
from float_rules.forms import gives_rounded
from float_rules.unrounded import convert


def as_calls(text, stays=gives_rounded):
    """The functions of float_returns.txt stay calls until the roundings are settled, also those that the source marks inline:
    the console's linker left them calls. An argument STAYS decides instead, by the first line of each."""
    def marked(m):
        head = m.group(0)
        return re.sub(r"( #\d+)(?= )", r"\1 noinline " + A_CALL, head, count=1) if stays(head) else head

    return re.sub(r"^define [^\n]*\{$", marked, text, flags=re.M)


def free_to_inline(text):
    """What the first run was told to leave a call, the last may take in. A function that is marked inline and not to be
    taken in is so in the source, and stays so: other files call the copy that lies here."""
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


# What clang is told when it reads the source. (It makes the same of an absolute value and of a sign that the source clears in
# memory: by the last word the first stays a call)
READING = ["-fno-discard-value-names", "-finline-hint-functions", "-fno-builtin-fabs"]
# what its optimiser is told ahead of the roundings: compile_rounded says why
FIRST_RUN = ("-inline-threshold=1000", "-inlinehint-threshold=1000", "-unroll-full-max-count=0", "-unroll-threshold=0",
             "-unroll-allow-partial=false", "-unroll-runtime=false", "-disable-vector-combine")
# A shared LLVM attribute group keeps its number on functions that must stay calls.
# The copy that allows inlining gets a number in a separate range.
INLINE_GROUP_OFFSET = 100000
A_CALL = '"port-a-call"'         # what as_calls() marks a function with


def before_optimiser(text, whole):
    """What clang reads out of a file of the game, as its optimiser is to get it."""
    return text if whole else as_calls(float_order.before(text))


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
    """Compiles as command says, by way of LLVM's text form. Returns clang's exit status. RULE: a file for clang's list
    of what it read.

    The first run stops short of three things, which the last does when the roundings are settled. The optimiser's own
    vectors would hide which steps are whose. A function it takes into its caller by itself would hand its result over
    unrounded where the console's compiler made a call and a store: only what the source marks inline or defines in a
    class is taken in. And a loop written out would show the same division several times.
    Where the file may use SSE, sums are put in the console's order before the optimiser, sums of squares after it."""
    target = command[command.index("-o") + 1]
    handle, middle = tempfile.mkstemp(suffix=".ll", prefix=".float-unit-", dir=os.path.dirname(target) or ".")
    os.close(handle)
    to_text = ["-S", "-emit-llvm"]
    optimise = ["-fno-vectorize", "-fno-slp-vectorize", "-fno-unroll-loops"] + [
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
