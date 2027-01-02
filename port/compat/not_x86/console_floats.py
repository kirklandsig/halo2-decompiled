#!/usr/bin/env python3
"""port/compat/not_x86/console_floats.py: the console's roundings (../float_rules) in the ARM builds.

    python3 port/compat/not_x86/console_floats.py [--sse|--whole] < FILE.ll > NEW.ll     # port/probe.py's arm_object calls this

On a PC ../float_unit.py stands before clang and runs it up to three times. An ARM object goes through clang's intermediate form in
any case, in steps of its own, and the rules stand between these: clang reads the source, this program has LLVM's optimiser
run, rewrites what lies on the console's float unit in double, and hands the text on to the steps that make the object.
--whole is for a file that the console builds without SSE arithmetic, --sse for the others, and without one of them no
rounding is looked at: a file of the port, one without optimisation, or one with -DPORT_PLAIN_FLOATS.

The C body that stands for an assembly block (source.py) is one step here, as the block is on a PC: it stays a call, of which
the optimiser knows nothing, until the roundings are settled, and is taken into its caller after that.

How a float comes back from a function. By the rules a function returns a double, rounded for some functions. On
an x86 that makes no difference to a caller, on ARM the two are different bits of one register. So in ARM objects every C++
function that returns a float returns a double, also in a file whose roundings are clang's own. A function of the C library
or of the port's C code returns the float it says. C code that calls a C++ function for a float has to declare a double."""

import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import float_unit                                       # noqa: E402
from float_rules import compiling                       # noqa: E402
from float_rules.forms import CALL, FLOAT_RESULT, RETURN  # noqa: E402

# LLVM's optimiser ahead of the roundings: float_rules/compiling.py says the same to clang, and why
OPTIMISER = ["-vectorize-loops=false", "-vectorize-slp=false", "-enable-load-in-loop-pre=false"]
# It goes other ways for another processor, and by what it knows of the C library, and the roundings follow it. So for this one
# run the text is a PC's: its processor, and its names of these functions, of which the optimizer knows only what ../math.h says
PC_PROCESSOR = [
    'target datalayout = "e-m:e-p:32:32-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32-a:0:32-S32"',
    'target triple = "i686-pc-windows-msvc-elf"']
PC_FEATURES = "+sse2"
PC_NAME = "port_x87_"
OF_THE_HEADER = r"(?=(?:sin|cos|tan|asin|acos|atan|atan2|log|log10)\()"
PC_NAMED, OWN_NAMED = re.compile("@" + OF_THE_HEADER), re.compile("@" + PC_NAME + OF_THE_HEADER)
PROCESSOR = re.compile(r"^target .*$", re.M)
C_NAME = r"[A-Za-z_][\w.]*"
C_FLOAT = re.compile(r"^declare [^@\n]*?\bfloat @(?!llvm\.)%s\(.*" % C_NAME, re.M)


class Floats:
    """What the compile of one file has to do for its floats, by clang's command for it."""

    def __init__(self, command):
        self.source, self.rounding_option = float_unit.game_file(command), None
        if self.source and float_unit.is_optimised(command) and float_unit.PLAIN_FLOATS not in command:
            self.rounding_option = "--whole" if float_unit.without_sse(self.source) else "--sse"
        self.clang_flags = ["-DPORT_CONSOLE_FLOATS"] + compiling.READING if self.rounding_option else []

    def __call__(self, code):
        """The intermediate form with the roundings settled, or an error message on failure.
        A process of its own, since the files are compiled side by side."""
        command = [sys.executable, "-B", __file__]
        if self.rounding_option:
            command.append(self.rounding_option)
        done = subprocess.run(command, input=code, capture_output=True, text=True, errors="surrogateescape")
        # (what is no intermediate form stops the next step, which quotes it)
        return "console_floats.py: %s: %s" % (self.source, done.stderr) if done.returncode else done.stdout


def optimised(code):
    """Optimize the intermediate form as PC code, then restore the original target and math names.
    The target and the math functions LLVM recognizes affect which operations reach the rounding rules."""
    from arm64 import tool
    own, pc = iter(PROCESSOR.findall(code)), iter(PC_PROCESSOR)
    code = PC_NAMED.sub("@" + PC_NAME, PROCESSOR.sub(lambda line: next(pc), code))
    done = subprocess.run([tool("opt"), "-S", "-passes=default<O2>", "-mattr=" + PC_FEATURES, *OPTIMISER, *compiling.FIRST_RUN,
                           "-o", "-", "-"], input=code, capture_output=True, text=True, errors="surrogateescape")
    if done.returncode:
        sys.exit(done.stderr)
    code = OWN_NAMED.sub("@", PROCESSOR.sub(lambda line: next(own), done.stdout))
    # (another word in the place of the PC's vector unit: a group of attributes may not be empty)
    return code.replace('"target-features"="%s"' % PC_FEATURES, '"port-optimised"')


def returned_as_doubles(code):
    """Rewrite C++ functions and their calls to return a double in place of a float.
    Widen float results on return and convert them back to float at the call site.
    A musttail call passes the double straight through because its return must follow it immediately."""
    out, in_cpp_function, musttail_result = [], False, None
    for number, line in enumerate(code.split("\n")):
        call, back = CALL.match(line), RETURN.match(line)
        if line.startswith(("define ", "declare ")):
            in_cpp_function = is_cplusplus(line)
            musttail_result = None  # Local names can recur in the next function.
            line = FLOAT_RESULT.sub(r"\1double \2", line) if in_cpp_function else line
        elif call and " asm " not in line and is_cplusplus(call.group(4)):
            name, how, words, callee = call.groups()
            # (nothing may stand between a call of this kind and the return of its result)
            musttail_result = name if "musttail" in how else None
            wide = musttail_result or "%%port.wide.%d" % number
            out.append("  %s = %s %sdouble %s" % (wide, how, words, callee))
            if musttail_result:
                continue
            line = "  %s = fptrunc double %s to float" % (name, wide)
        elif back and in_cpp_function:
            value, rest = back.groups()
            if value.startswith("%") and value != musttail_result:
                out.append("  %%port.back.%d = fpext float %s to double" % (number, value))
                value = "%%port.back.%d" % number
            line = "  ret double %s%s" % (value, rest)
        out.append(line)
    return "\n".join(out)


def is_cplusplus(text):
    """Whether to use the C++ return convention. Calls through pointers are taken for C++ calls."""
    return not re.search(r"@(?:llvm\.|%s\()" % C_NAME, text)


def rounded(code, whole):
    """Optimize the text and apply the console's rounding rules.
    Set whole for files that use no SSE arithmetic on the console.
    Keep the replacements for assembly blocks as calls until rounding is settled.
    Then restore their internal definitions so the compiler can inline them."""
    from source import CALLS
    bodies = {name for _, _, call in CALLS for name in re.findall(r"\b(x8[67]_\w+)\(", call)} - {"x86_read"}
    first_line = r'^define %%s (?=[^\n]*@"\?(?:%s)@@)' % "|".join(sorted(bodies))
    # (a weak function may be another one after the link, so the optimiser does not look into it)
    code = re.sub(first_line % "internal", "define weak ", code, flags=re.M)
    code = compiling.as_calls(code, lambda head: head.startswith("define weak "))
    code = optimised(compiling.before_optimiser(code, whole))
    other = C_FLOAT.search(code)
    if other:
        sys.exit("a C function that returns a float, which the rules would take for a double: " + other[0])
    # (the mark on the arithmetic of the game's lines would let the processor join a product and a sum, with one rounding)
    code = re.sub(r"\bcontract ", "", compiling.after_optimiser(code, whole))
    return re.sub(first_line % "weak", "define internal ", code, flags=re.M)


def main():
    sys.stdin.reconfigure(errors="surrogateescape")
    sys.stdout.reconfigure(errors="surrogateescape")
    code, how = sys.stdin.read(), sys.argv[1:]
    sys.stdout.write(rounded(code, how == ["--whole"]) if how else returned_as_doubles(code))


if __name__ == "__main__":
    main()
