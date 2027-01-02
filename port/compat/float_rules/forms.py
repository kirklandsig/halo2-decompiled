"""port/compat/float_rules/forms.py: part of a compiler pass over LLVM's text form (__init__.py): patterns for the
instructions that the rules ask about, the names and numbers in them, and which calls leave a waiting value on the float
unit (written_in_place).

The other files read the parts of an instruction by group number. For the patterns listed below, group 1 is the
result name. The table gives the remaining groups in order. RETURN has no result. Its two groups are the value
and the rest of the line.

BINARY, IN_DOUBLE  operation, flags, left side, right side (None for IN_DOUBLE's fneg), rest of the line
NEGATE             operation, flags, value, rest
INTRINSIC          word of the call, flags, function, arguments, rest
COMPARE            flags, relation, left side, right side, rest
NARROW, WIDEN      flags, value, rest
FROM_INTEGER       operation, "nneg " or nothing, type of the integer, value, rest
TO_INTEGER         operation, value, type of the integer, rest
CALL               word of the call, words ahead of the type, function with its arguments and the rest
PHI                flags, pairs of value and label, rest
CHOICE             flags, condition, value if true, value if false, rest
DIVISION           flags, type, numerator, divisor, rest"""

import os
import re
import struct

NAME = r'%(?:"[^"]*"|[-\w$.]+)'
VALUE = r'(?:%s|[-+.\w]+)' % NAME
FLAG = r'(?:(?:nnan|ninf|nsz|arcp|contract|afn|reassoc|fast) )*'
LABEL = re.compile(r'^("[^"]*"|[-\w$.]+):')
DEFINE = re.compile(r'^define [^\n]*\{(?:[^\n]*)$')
TOKEN = re.compile(NAME)
BINARY = re.compile(r'^  (%s) = (fadd|fsub|fmul|fdiv) (%s)float (%s), (%s)(.*)$' % (NAME, FLAG, VALUE, VALUE))
DOUBLED = re.compile(r'^  %s = fadd %sfloat (%s), \1(?:,|$)' % (NAME, FLAG, NAME))     # (clang's form of x * 2: one read of x)
NEGATE = re.compile(r'^  (%s) = (fneg) (%s)float (%s)(.*)$' % (NAME, FLAG, VALUE))
INTRINSIC = re.compile(r'^  (%s) = ((?:tail |notail )?call) (%s)float @llvm\.(fabs|sqrt|fmuladd)\.f32\((.*?)\)(.*)$' % (NAME, FLAG))
COMPARE = re.compile(r'^  (%s) = fcmp (%s)(\w+) float (%s), (%s)(.*)$' % (NAME, FLAG, VALUE, VALUE))
NARROW = re.compile(r'^  (%s) = fptrunc (%s)double (%s) to float(.*)$' % (NAME, FLAG, VALUE))
WIDEN = re.compile(r'^  (%s) = fpext (%s)float (%s) to double(.*)$' % (NAME, FLAG, VALUE))
FROM_INTEGER = re.compile(r'^  (%s) = (sitofp|uitofp) ((?:nneg )?)(i\d+) (%s) to float(.*)$' % (NAME, VALUE))
# a whole number of which only the low byte is used: made a byte, or masked
LOW_BYTE = re.compile(r'^  %s = (?:trunc (?:nuw |nsw )*i32 %s to i8|and i32 %s, 255)(?:$|,| )' % (NAME, NAME, NAME))
# an integer joined with another in the same 32 bits, and one shifted to its place there
JOINED_BITS = re.compile(r'^  %s = or (?:disjoint )?i32 ' % NAME)
SHIFTED = re.compile(r'^  (%s) = shl (?:nuw |nsw )*i32 %s, ' % (NAME, NAME))
TO_INTEGER = re.compile(r'^  (%s) = (fptosi|fptoui) float (%s) to (i\d+)(.*)$' % (NAME, VALUE))
CALL = re.compile(r'^  (%s) = ((?:tail |notail |musttail )?call) ([^@%%(]*?)\bfloat ((?:@(?:"[^"]*"|[-\w$.]+)|%s)\(.*)$' %
                  (NAME, NAME))
RETURN = re.compile(r'^  ret float (%s)(.*)$' % VALUE)
PHI = re.compile(r'^  (%s) = phi (%s)float (\[.*\])(.*)$' % (NAME, FLAG))
# a step that clang has taken out of an arm, and its choice of a number that changes nothing for the other arm: the names say so
ONE_ARM = {"mul": ("fmul", "1.000000e+00"), "div": ("fdiv", "1.000000e+00"), "add": ("fadd", "-0.000000e+00"),
           "sub": ("fsub", "0.000000e+00")}
STEP_OF_TWO = re.compile(r'^  (%s) = (fadd|fsub|fmul|fdiv) (%s)float (%s), (%s)$' % (NAME, FLAG, VALUE, VALUE))
CHOICE = re.compile(r'^  (%s) = select (%s)i1 (%s), float (%s), float (%s)(.*)$' % (NAME, FLAG, VALUE, VALUE, VALUE))
# the end of the name that clang gives a variable of the source where branches meet (x.0), or a name for a choice (cond)
VARIABLE = re.compile(r"(?:\.\d+|^cond\d*)(?:\.i\d*)*$")
# the name of a phi for what the arms of a branch store, where clang makes one store of theirs (storemerge or sink)
MERGED = re.compile(r'(?:^|\.)(?:storemerge|sink)\d*(?:\.|$)')
# One pair of a phi: the value and the label it comes from. EDGES takes any text without square brackets as the value, EDGE
# only a name, a number or a word.
EDGES = re.compile(r'\[ ([^\[\]]*?), (%s) \]' % NAME)
EDGE = re.compile(r'\[ (%s), (%s) \]' % (VALUE, NAME))
# a branch without a condition, and the label it goes to
LEADS = re.compile(r'^  br label %("[^"]*"|[-\w$.]+)')
FLOAT_RESULT = re.compile(r'^((?:define|declare) [^@]*?)\bfloat (@(?:"[^"]*"|[-\w$.]+)\()')
ANY_CALL = re.compile(r'^  (?:%s = )?(?:tail |notail |musttail )?(?:call|invoke) ' % NAME)
CALLEE = re.compile(r'@("[^"]*"|[-\w$.]+)\(')
DECORATED = re.compile(r'(?:\\01)?\?(\w+)@(?:(\w+)@)?@')
with open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "float_returns.txt")) as names:
    # the functions that hand their float back rounded, a class's as CLASS::FUNCTION
    ROUNDED_RESULTS = {line.strip() for line in names if line.strip() and not line.startswith("#")}
# these the console's compiler writes in place, or hands values over to on the float unit: nothing is stored for them
MATHEMATICAL = ("sqrt", "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "fabs", "exp", "log", "log10", "pow", "fmod")
# Include the names from compat/math.h both with and without the underscore that clang can add.
IN_PLACE = {before + name for name in MATHEMATICAL for before in ("", "port_x87_", "\\01port_x87_", "\\01_port_x87_")}
# A comparison of a whole number with 1 to 8. Function.loops() takes it as the sign of a loop with a few turns.
TURNS = re.compile(r"^  %s = icmp (?:eq|ne|ult|slt|ule|sle) i\d+ %s, [1-8]$" % (NAME, NAME))
BITS_READ = re.compile(r"^  (%s) = load i32, (ptr [^!]*?)(?:, !.*)?$" % NAME)
BITS_TAKEN = re.compile(r"^  (%s) = bitcast i32 (%s) to float$" % (NAME, NAME))
# A float that is loaded. LOADED gives its name and its place, or None for the place of a global variable. LOADED_PLACE gives
# the place alone, a global variable's (@) too.
LOADED = re.compile(r"^  (%s) = load float, ptr (%s)?" % (NAME, NAME))
LOADED_PLACE = re.compile(r"^  %s = load float, ptr ((?:%s|@(?:\"[^\"]*\"|[-\w$.]+)))," % (NAME, NAME))
PLACE = re.compile(r"^  (%s) = getelementptr [^,]*, ptr (%s)," % (NAME, NAME))
STORE = re.compile(r'^  store float (%s), ptr ((?:%s|@(?:"[^"]*"|[-\w$.]+))),' % (NAME, NAME))
WIDENED = re.compile(r"^  (%s) = fpext (?:%s)float (%s) to double" % (NAME, FLAG, NAME), re.M)
# compiling.py appends these suffixes to a result name to show how the source uses it.
FIELD = ".field"                    # it is stored through getelementptr, as in a record field or array element
OF_A_COPY = ".copy"                 # a step of it reads a variable that is a copy of a number in memory
BEGINS_WITH_VARIABLE = ".begun"     # its expression begins with a float variable
OF_A_DOUBLE = ".wide"               # it is kept in a double of the function
IN_DOUBLES = ".compared"            # it is compared as a double
RESULT = re.compile(r"^  (%s) = " % NAME)
BLOCK_END = re.compile(r'^  br label %"[^"]*\.behind\d+"$')      # where source_form.branches() has ended a block
# PART is a condition that clang has put together of two, and TWO_WAYS the branch on one. The groups of TWO_WAYS are called
# after the condition that goes there early: (a || b) to its first way as soon as a holds, (a && b) to its second one as soon
# as a does not.
PART = re.compile(r"^  (%s) = (?:(or|and) i1 |select i1 .*i1 (?:true|false)(?:,|$))" % NAME)
TWO_WAYS = re.compile(r'^  br i1 [^,]+, label %(?P<or>"[^"]*"|[-\w$.]+), label %(?P<and>"[^"]*"|[-\w$.]+)')
MATHS = re.compile(r'^  %s = (?:tail |notail )?call [^@]*\bdouble @"?(?:llvm\.|(?:\\01_?)?port_x87_)?(?:%s)(?:\.f64)?"?\(' % (
    NAME, "|".join(MATHEMATICAL)))
# the ones that are functions on the console as well, called at their place; the others are instructions of the float unit
LIBRARY = re.compile(r'^  %s = (?:tail |notail )?call [^@]*\bdouble @"?(?:(?:\\01_?)?port_x87_)?(?:acos|asin|fmod|pow)"?\(' % NAME)
# a step, a change of width or a fabs whose result source_form.equal_results() can use again
PLAIN = re.compile(r"^  %s = (?:fpext|fptrunc|fadd|fsub|fmul|fdiv|fneg|"
                   r"(?:tail )?call [^@]*(?:float|double) @llvm\.fabs\.) ?" % NAME)
IN_DOUBLE = re.compile(r"^  (%s) = (fadd|fsub|fmul|fdiv|fneg) (%s)double (%s)(?:, (%s))?(.*)$" % (NAME, FLAG, VALUE, VALUE))
DIVISION = re.compile(r"^  (%s) = fdiv (%s)(float|double) (%s), (%s)(.*)$" % (NAME, FLAG, VALUE, VALUE))


def plain(name):
    """Return a local name without its % and its quotes."""
    return name[1:].strip('"')


def number(text):
    """The value of a constant in LLVM's text form, or None."""
    try:
        if text.startswith("0x"):
            return struct.unpack(">d", bytes.fromhex(text[2:].rjust(16, "0")))[0]
        return float(text)
    except (ValueError, struct.error):
        return None


def written(value, kind):
    """A number as a constant in LLVM's text form: a float's too has the digits of a double."""
    if kind == "float":
        value = struct.unpack("f", struct.pack("f", value))[0]
    return "0x" + struct.pack(">d", value).hex().upper()


def gives_rounded(line):
    """Whether the function that a line calls or defines hands its float back rounded, in a register of SSE"""
    callee = CALLEE.search(line)
    name = DECORATED.match(callee.group(1).strip('"')) if callee else None
    return bool(name) and "::".join(filter(None, (name.group(2), name.group(1)))) in ROUNDED_RESULTS


def is_call(line):
    """Whether a line is a call of a function or an assembly block of the game's, before allowing for functions written in
    place. Not an intrinsic or an instruction of the port's own without side effects, such as the root of
    compat/xmmintrin.h and PORT_ROUNDED"""
    return bool(ANY_CALL.match(line)) and "@llvm." not in line and ' asm "' not in line


def is_vector_root(line):
    """Whether a line is the root of a vector call (sqrtss): the instruction, or on ARM the intrinsic without the mark of the
    game's own arithmetic. A value waits through it on the unit, but not if it has to last over a branch as well"""
    return ' asm "sqrtss ' in line or " call float @llvm.sqrt.f32(" in line


def written_in_place(lines):
    """Return the names of functions whose calls let waiting values stay on the float unit.
    Start with the math routines in IN_PLACE and the port's approximate reciprocal instructions.
    Add functions defined in a class or marked inline that clang leaves as calls if all their callees
    are already in the set. Repeat until the set stops growing. The pass treats functions in
    float_returns.txt as calls, so these definitions do not qualify."""
    calls, name = {}, None
    for line in lines:
        if name is None:
            m = DEFINE.match(line) and " linkonce_odr " in line and not gives_rounded(line) and CALLEE.search(line)
            if m:
                name = m.group(1).strip('"')
                calls[name] = set()
        elif line == "}":
            name = None
        elif is_call(line):
            m = CALLEE.search(line)
            calls[name].add(m.group(1).strip('"') if m else None)
    # (compat/xmmintrin.h's functions for the two approximate reciprocals are one instruction on the console)
    found, more = IN_PLACE | set(re.findall(r"\?port_reciprocal(?:_root)?@@[^\"(]*", "\n".join(lines))), True
    while more:
        now = {n for n, called in calls.items() if n not in found and called <= found}
        found |= now
        more = bool(now)
    return found
