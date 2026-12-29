#!/usr/bin/env python3
"""port/compat/evaluation_order_test.py: looks for expressions of the game's source whose value depends on which of their
parts is worked out first.

C++ leaves that order open: in `next() - next()` or `count + take()` the console's compiler chose one, and the port's may
choose the other. Each part of such an expression is followed through the calls that the scan can resolve. Two parts
conflict when one writes what the other reads or writes.

    python3 port/compat/evaluation_order_test.py            # the whole source, a minute
    python3 port/compat/evaluation_order_test.py --files src/weapons/weapons.cpp
    python3 port/compat/evaluation_order_test.py --list     # the known conflicts too

It reads clang's syntax tree of every game file and builds nothing. Start at check_source. For each file, scan uses Reader
to record what each function reads, writes and calls. In join, Program follows the calls and says which parts conflict.

Memory is told apart by a global's name, a field's name or the type read through a pointer. So a conflict can be a false
one: those are in KNOWN, each with its reason. The search is first tried on PLANTED, a small file with known answers, and
on the two game files of ANSWERED.

The exit status is 0 when clang reads all files in check_source, the known answers come out and every conflict is in
a function listed in KNOWN. The two preliminary checks ignore clang's exit status. The check accepts every conflict in a listed function, even a new one. A scan of the whole source must also
find at least one conflict in each listed function."""

import argparse
import collections
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor
from itertools import combinations
from pathlib import Path

from components import components

ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402

# Conflicts that are none: the function they are in, and which two parts the search takes for the same memory.
KNOWN = {
    "weapon_barrel_create_projectiles": "a weapon's own count of shots against its limit in the level's data",
    "actor_behavior_hold_position_move": "what a function gives back against the constant that stands for no target",
    "squad_evaluate_orders": "a trigger's answer against a flag in the level's data, which nothing writes",
    "unit_action_vehicle_flip": "two calls of one function, each filling in a matrix of its own",
}

# Two places where the source as the console has it does depend on the order. There the port's part of it (GAME_BUILD) writes
# out the console's order. Without that part the search has to find each: {file: function}.
ANSWERED = {"camera_effects.cpp": "camera_effects_apply_motion", "view_projection_and_weather.cpp": "layered_fog_update"}

# In each function that begins with wrong_ two parts of an expression conflict, in the others none do. The search has to find
# just those.
PLANTED = """
struct s_state { long count; float level; };
extern s_state g_state; extern long g_total; extern s_state *g_other;
struct s_reader { long at; long next() { return at++; } long peek() const { return at; } };
long bump() { return ++g_total; }
void deep(s_state *s) { s->count += 1; }
long through() { deep(g_other); return 3; }
unsigned long roll(unsigned long *seed) { *seed = *seed * 1664525 + 1; return *seed; }
long own(long a) { s_state s; s.count = a; deep(&s); return s.count; }
long wrong_global() { return g_total + bump(); }
long wrong_twice() { return bump() - bump(); }
long wrong_field() { return g_state.count + through(); }
long wrong_local() { unsigned long s = 5; return (long)(roll(&s) - roll(&s)); }
long wrong_object() { s_reader r = { 0 }; return r.next() * 256 + r.next(); }
long wrong_place(long *t) { return t[g_total] = bump(); }
long wrong_added() { g_total += bump(); return 0; }
long right_reads() { s_reader r = { 0 }; return r.peek() * 256 + r.peek(); }
long right_apart() { unsigned long s = 5, t = 6; return (long)(roll(&s) - roll(&t)); }
long right_own() { return own(1) - own(2); }
struct s_part { union { struct { long x, y; }; long both[2]; }; };
long right_unnamed(s_part *part) { s_part *p = part; p->x = p->y = 0; return 0; }
void fill(long *a, long *b) { if (a) *a = 1; if (b) *b = 2; }
long filled() { long mine = 0; fill(&mine, 0); return mine; }
long right_filled() { return filled() - filled(); }
struct s_gain { long bits; s_gain(long b) { bits = b; } };
long louder(s_gain a, s_gain b) { return a.bits > b.bits; }
long right_new() { return louder(s_gain(1), s_gain(2)); }
long right_ordered() { return bump() && bump(); }
long right_one(long a) { return a + bump(); }
"""

# ---- clang's tree as text (-ast-dump): a line for each node, indented by two letters a level ----

# A node: the letters before it, its kind, its address, and the rest of the line
LINE = re.compile(r"^([ |`-]*)([A-Z]\w+|<<<NULL>>>)(?: (0x[0-9a-f]+))?(.*)$")
# A source location in the rest: a file or "line", the line and the column, or the column alone. Its opening < stands within
# the first letters of the rest.
PLACE = re.compile(r"(?:(<scratch space>|<built-in>|[\w./+\-]+?):(\d+):(\d+)|\bcol:(\d+)|<invalid sloc>)")
LOCATION_BRACKET_LIMIT = 60
# A type or an operator
QUOTED = re.compile(r"'((?:[^'\\]|\\.)*)'")
# What a name refers to: its kind, its declaration's address and the name
NAMED = re.compile(r"(Var|Function|CXXMethod|ParmVar|EnumConstant|Binding) (0x[0-9a-f]+) '([^']*)' '")
# A field or a method behind -> or a point: the name and its declaration's address. An unnamed union has a type in brackets.
MEMBER = re.compile(r" (->|\.)(~?\w+|operator\S+|[^'>]*\)|) ?(0x[0-9a-f]+)")
CASTS = {"ImplicitCastExpr", "CStyleCastExpr", "ParenExpr", "CXXFunctionalCastExpr", "CXXStaticCastExpr", "ConstantExpr",
         "CXXReinterpretCastExpr", "MaterializeTemporaryExpr", "ExprWithCleanups", "CXXBindTemporaryExpr",
         "CXXConstCastExpr"}
FUNCTIONS = {"FunctionDecl", "CXXMethodDecl", "CXXConstructorDecl", "CXXDestructorDecl", "CXXConversionDecl"}
HOLDERS = {"TranslationUnitDecl", "LinkageSpecDecl", "NamespaceDecl", "CXXRecordDecl"}
ORDERED = {"&&", "||", ","}      # the left side is always first


class Node:
    """A node of clang's tree: its kind, its address in clang, the rest of its line, its children and its place in the source."""
    __slots__ = ("kind", "id", "rest", "kids", "line", "file")

    def __init__(self, kind, ident, rest, file, line):
        self.kind, self.id, self.rest, self.file, self.line, self.kids = kind, ident, rest, file, line, []


def read_tree(text):
    """Build a tree of Node objects from clang's text and return its root.
    Restore the file and line where clang prints only what changes from the previous location."""
    root = Node("TranslationUnitDecl", None, "", "", 0)
    stack, file, line = [(-1, root)], "", 0
    for raw in text.split("\n"):
        m = LINE.match(raw)
        if not m:
            continue
        depth, rest, start = len(m[1]) // 2, m[4] or "", None
        at = rest.find("<", 0, LOCATION_BRACKET_LIMIT)
        if at != -1:
            level = 0
            for end in range(at, len(rest)):
                level += (rest[end] == "<") - (rest[end] == ">")
                if not level:
                    break
            for p in PLACE.finditer(rest[at + 1:end]):
                if p[2]:
                    file, line = (file if p[1] == "line" else p[1]), int(p[2])
                start = start or (file, line)
            rest = rest[end + 1:]
            p = PLACE.match(rest.lstrip())
            if p and p[2]:
                file, line = (file if p[1] == "line" else p[1]), int(p[2])
        node = Node(m[2], m[3], rest, *(start or (file, line)))
        while stack[-1][0] >= depth:
            stack.pop()
        stack[-1][1].kids.append(node)
        stack.append((depth, node))
    return root


def stripped(node):
    """The expression inside casts and brackets."""
    while node.kind in CASTS and node.kids:
        node = node.kids[-1]
    return node


def type_of(node):
    """The node's type without const, volatile, struct and class, or "" if the line has none."""
    m = QUOTED.search(node.rest)
    return re.sub(r"\b(const|volatile|struct|class)\b ?", "", m[1]).strip() if m else ""


class Effects:
    """Record what an expression reads, writes and calls.

    Each memory access names a place (owner, name). The owner is None for memory
    that any function may reach. The name then identifies a global, a field or
    the type of memory read through a pointer.
    An owner of ("local", variable) identifies a local variable. Its place name
    is empty, so accesses to its fields count as accesses to the same variable.
    An owner of ("given", n) identifies memory reached through argument n.
    Arguments start at 0. The method's own object has number -1."""
    __slots__ = ("reads", "writes", "calls")

    def __init__(self):
        self.reads, self.writes, self.calls = set(), set(), set()

    def may_write(self):
        """Count each call as a possible write until its effects are known."""
        return bool(self.writes or self.calls)

    def has_effects(self):
        """Return whether the expression reads, writes or calls anything."""
        return bool(self.reads) or self.may_write()

    def add(self, other):
        self.reads |= other.reads
        self.writes |= other.writes
        self.calls |= other.calls


def place_for(owner, name):
    """Treat every field of a local as the same place, identified by the variable alone."""
    return owner, "" if owner and owner[0] == "local" else name


class Reader:
    """Walks the body of one function. It records the function's effects, and in pairs the parts of its expressions that
    may conflict: (file, line, function, what the expression is, the effects of one part, those of the other)."""

    def __init__(self, methods, global_variables, function):
        self.methods, self.globals = methods, global_variables      # as Declarations has them
        self.pairs, self.name = [], function
        self.given = {}         # a parameter's address in clang: its number
        self.given_types = {}   # the same: its type
        self.aliases = {}       # a local pointer's or reference's address: the owner of what it leads to

    def owner(self, node):
        """Whose memory a pointer expression leads to."""
        n = stripped(node)
        if n.kind == "CXXThisExpr":
            return ("given", -1)
        if n.kind == "UnaryOperator" and "'&'" in n.rest and n.kids:
            return self.base(n.kids[0])
        if n.kind == "DeclRefExpr":
            m = NAMED.search(n.rest)
            if m and m[1] == "ParmVar" and m[2] in self.given:
                return ("given", self.given[m[2]])
            if m and m[1] == "Var" and m[2] in self.aliases:
                return self.aliases[m[2]]
            if "[" in type_of(n) or "ArrayToPointerDecay" in node.rest:
                return self.base(n)
        elif n.kind in ("MemberExpr", "ArraySubscriptExpr") and "ArrayToPointerDecay" in node.rest:
            return self.base(n)
        return None

    def base(self, node):
        """Return the owner of the storage named by this expression.
        Return None if the storage is global or its owner is unknown."""
        n = stripped(node)
        if n.kind == "DeclRefExpr":
            m = NAMED.search(n.rest)
            if m and m[1] in ("Var", "ParmVar") and m[2] not in self.globals:
                if m[2] in self.aliases:
                    return self.aliases[m[2]]
                if m[2] in self.given and "&" in self.given_types.get(m[2], ""):
                    return ("given", self.given[m[2]])
                return ("local", m[3])
        elif n.kind == "MemberExpr" and n.kids:
            m = MEMBER.search(n.rest)
            return self.owner(n.kids[0]) if m and m[1] == "->" else self.base(n.kids[0])
        elif n.kind == "ArraySubscriptExpr":
            return self.owner(n.kids[0]) or self.owner(n.kids[1])
        elif n.kind == "UnaryOperator" and "'*'" in n.rest:
            return self.owner(n.kids[0])
        return None

    def place(self, node, found):
        """Return the owner and name of the storage this expression accesses, or None if no place is found.
        Record in `found` the effects of locating it, such as reading an array index."""
        n = node
        while n.kids and (n.kind in ("ParenExpr", "MaterializeTemporaryExpr", "ExprWithCleanups") or
                          n.kind in CASTS and "LValueToRValue" not in n.rest and "lvalue" in n.rest):
            n = n.kids[-1]
        if n.kind == "DeclRefExpr":
            m = NAMED.search(n.rest)
            if not m or m[1] not in ("Var", "ParmVar"):
                return None
            owner = self.base(n)
            if owner is None:
                return (None, "global " + m[3])
            return place_for(owner, type_of(n))
        if n.kind == "MemberExpr" and n.kids:
            m = MEMBER.search(n.rest)
            if m and m[1] == "->":
                self.walk(n.kids[0], found)
            else:
                self.place(n.kids[0], found)
            owner = self.base(n)
            return place_for(owner, "field " + (m[2] if m else "?"))
        if n.kind == "ArraySubscriptExpr":
            owner = self.base(n)
            inner = None
            for kid in n.kids:
                if "ArrayToPointerDecay" in kid.rest and kid.kids:
                    inner = self.place(kid.kids[0], found)
                else:
                    self.walk(kid, found)
            return inner or place_for(owner, "a " + type_of(n))
        if n.kind == "UnaryOperator" and "'*'" in n.rest:
            self.walk(n.kids[0], found)
            owner = self.owner(n.kids[0])
            return place_for(owner, "a " + type_of(n))
        self.walk(n, found)
        if n.kind in ("BinaryOperator", "CompoundAssignOperator", "UnaryOperator") and n.kids and "lvalue" in n.rest:
            return self.place(n.kids[0], Effects())
        return None

    def parts(self, node, what, expressions):
        """Walks the parts of an expression, notes pairs that may conflict, and gives all their effects."""
        part_effects = []
        whole = Effects()
        for expression in expressions:
            found = Effects()
            self.walk(expression, found)
            part_effects.append(found)
            whole.add(found)
        self.note(node, what, part_effects)
        return whole

    def note(self, node, what, part_effects):
        """Keep pairs that may conflict once we know what their calls read and write."""
        for left, right in combinations(part_effects, 2):
            if left.has_effects() and right.has_effects() and (left.may_write() or right.may_write()):
                self.pairs.append((node.file, node.line, self.name, what, left, right))

    def callee(self, node):
        """The called function's name, and the object it is called on."""
        n = stripped(node)
        if n.kind == "DeclRefExpr":
            m = NAMED.search(n.rest)
            if m and m[1] in ("Function", "CXXMethod"):
                return self.methods.get(m[2], m[3]), None
        elif n.kind == "MemberExpr" and "bound member function" in n.rest:
            m = MEMBER.search(n.rest)
            if m:
                return self.methods.get(m[3], m[2]), (n.kids[0] if n.kids else None)
        return "*", None

    def handed(self, argument):
        """Whose memory a call may reach through this argument. A copy of its own counts as local."""
        n = stripped(argument)
        if n.kind in ("CXXTemporaryObjectExpr", "CXXConstructExpr", "CallExpr") and "*'" not in argument.rest:
            return ("local", "a value of its own")
        if n.kind in ("GNUNullExpr", "CXXNullPtrLiteralExpr", "IntegerLiteral"):
            return ("local", "nothing, by a null pointer")
        owner = self.base(argument) if "lvalue" in argument.rest else self.owner(argument)
        if owner is None and "lvalue" not in argument.rest and "*" not in type_of(argument):
            return ("local", "a value of its own")
        return owner

    def walk(self, n, found):
        """What working out an expression reads, writes and calls goes to `found`."""
        special = self.SPECIAL.get(n.kind)
        if not special or not special(self, n, found):
            for kid in n.kids:
                self.walk(kid, found)

    # Each of the next methods records one kind of node (SPECIAL), and returns whether it did. If not, and for every other
    # kind, walk goes on with the node's children.

    def value(self, n, found):
        if "LValueToRValue" not in n.rest:
            return False
        place = self.place(n.kids[0], found)
        if place:
            found.reads.add(place)
        return True

    def call(self, n, found):
        name, target = self.callee(n.kids[0])
        arguments = n.kids[1:]
        if name == "*":
            self.walk(n.kids[0], found)
        if n.kind == "CXXOperatorCallExpr" and "::" in name and arguments:
            target, arguments = arguments[0], arguments[1:]
        found.add(self.parts(n, "a call of " + name, ([target] if target is not None else []) + arguments))
        given = []
        if target is not None:
            given = [(-1, self.handed(target) if "lvalue" in target.rest else self.owner(target))]
        found.calls.add((name, tuple(given + [(i, self.handed(a)) for i, a in enumerate(arguments)])))
        return True

    def construct(self, n, found):
        found.add(self.parts(n, "a constructor", n.kids))
        name = type_of(n)
        found.calls.add(("%s::%s" % (name, name), ((-1, ("local", "a new object, " + str(n.id))),) +
                         tuple((i, self.handed(a)) for i, a in enumerate(n.kids))))
        return True

    def two_sides(self, n, found):
        sign = (QUOTED.findall(n.rest) or [""])[-1]
        if sign in ORDERED:
            return False
        if sign == "=":
            self.assign(n, sign, found, False)
        else:
            found.add(self.parts(n, sign, n.kids))
        return True

    def compound_assignment(self, n, found):
        self.assign(n, next((q for q in QUOTED.findall(n.rest) if q.endswith("=")), "?="), found, True)
        return True

    def one_side(self, n, found):
        if "'&'" in n.rest:
            self.place(n.kids[0], found)
        elif "'++'" in n.rest or "'--'" in n.rest:
            place = self.place(n.kids[0], found)
            if place:
                found.reads.add(place)
                found.writes.add(place)
        else:
            return False
        return True

    def member(self, n, found):
        self.place(n, found)
        return True

    def subscript(self, n, found):
        self.parts(n, "[]", n.kids)
        self.place(n, found)
        return True

    def assembly(self, n, found):
        place = (None, "an assembly block")
        if re.search(r"\b(call|rdtsc|cpuid)\b", n.rest):
            found.reads.add(place)
            found.writes.add(place)
        return True

    def variable(self, n, found):
        """A pointer or a reference that is only another name for a place is noted as that."""
        if n.kids:
            owner = self.base(n.kids[-1]) if "&'" in n.rest else self.owner(n.kids[-1])
            if owner and re.search(r"[*&]'", n.rest):
                self.aliases[n.id] = owner
            self.walk(n.kids[-1], found)
        return True

    SPECIAL = {"ImplicitCastExpr": value, "CallExpr": call, "CXXMemberCallExpr": call, "CXXOperatorCallExpr": call,
               "CXXConstructExpr": construct, "CXXTemporaryObjectExpr": construct, "BinaryOperator": two_sides,
               "CompoundAssignOperator": compound_assignment, "UnaryOperator": one_side, "MemberExpr": member,
               "ArraySubscriptExpr": subscript, "MSAsmStmt": assembly, "VarDecl": variable}

    def assign(self, n, sign, found, reads_first):
        """Record an assignment: the place on the left is written at the end, and read before with a sign such as +=."""
        left, right = Effects(), Effects()
        place = self.place(n.kids[0], left)
        if place and reads_first:
            left.reads.add(place)
        self.walk(n.kids[1], right)
        self.note(n, sign, [left, right])
        found.add(left)
        found.add(right)
        if place:
            found.writes.add(place)

    def read(self, function):
        """Walk the function's body and return its effects."""
        parameters = [kid for kid in function.kids if kid.kind == "ParmVarDecl"]
        self.given = {p.id: i for i, p in enumerate(parameters)}
        self.given_types = {p.id: type_of(p) for p in parameters}
        whole = Effects()
        for kid in function.kids:
            if kid.kind in ("CompoundStmt", "CXXCtorInitializer"):
                self.walk(kid, whole)
        return whole


FUNCTION_NAME = re.compile(r"(?:\b(?:line:\d+:\d+|col:\d+|[\w./+\-]+:\d+:\d+)\s+)?"
                           r"(?:(?:implicit|used|referenced|constexpr|invalid|imported)\s+)*(~?\w+|operator[^']*?) '")


class Declarations:
    """The declarations of a file and of its headers, from clang's printed tree: each method's name with its class, the classes'
    bases, the virtual functions and the global variables."""

    def __init__(self, text):
        self.methods, self.bases, self.virtual, self.global_variables = {}, {}, set(), set()
        self.around = []        # the declarations that the line stands in: (depth, a class's name)
        for raw in text.split("\n"):
            if "Decl 0x" in raw:
                m = re.match(r"^([ |`-]*)(\w+) (0x[0-9a-f]+)(.*)", raw)
                if m:
                    self.declaration(len(m[1]) // 2, m[2], m[3], m[4])
                continue
            m = re.match(r"^[ |`-]*(?:virtual )?(?:public|private|protected) '(?:struct |class )?(\w+)'", raw)
            if m and self.around:
                self.bases.setdefault(self.around[-1][1], set()).add(m[1])

    def declaration(self, depth, kind, ident, rest):
        """Take in one line of the tree that declares something."""
        while self.around and self.around[-1][0] >= depth:
            self.around.pop()
        if kind == "CXXRecordDecl":
            c = re.search(r"\b(?:struct|class|union) (\w+) definition", rest)
            self.around.append((depth, c[1] if c else ""))
        elif kind in FUNCTIONS:
            self.methods[ident] = name = self.function_name(rest)
            if "' virtual" in rest:
                self.virtual.add(name)
        elif kind == "VarDecl" and (depth <= 1 or " extern" in rest or " static" in rest):
            self.global_variables.add(ident)

    def function_name(self, rest):
        """A function's name, with its class in front if it is a method. A later declaration has the name of the first."""
        before = re.search(r"\bprev (0x[0-9a-f]+)", rest)
        if before and before[1] in self.methods:
            return self.methods[before[1]]
        c = FUNCTION_NAME.search(rest)
        name = c[1].strip() if c else "?"
        in_class = self.around and self.around[-1][1] and not re.search(r"\bparent (0x[0-9a-f]+)", rest)
        return "%s::%s" % (self.around[-1][1], name) if in_class else name


def functions_with_bodies(node):
    """Yield the nodes of the functions that are written out below this one."""
    for kid in node.kids:
        if kid.kind in FUNCTIONS and any(k.kind == "CompoundStmt" for k in kid.kids):
            yield kid
        elif kid.kind in HOLDERS:
            yield from functions_with_bodies(kid)


def without_headers(text, source):
    """The printed tree from the first declaration of the file itself on."""
    m = re.search(r"^[|`]-\w+ 0x[0-9a-f]+ (?:parent 0x\w+ )?(?:prev 0x\w+ )?<" + re.escape(source) + ":", text, re.M)
    return text[m.start():] if m else ""


def scan(job):
    """Read one file for its functions' effects and the pairs of parts that may conflict. In a job stand clang's command, the
    file, and whether to read the functions of its headers too. Return the effects by function, the pairs, the classes'
    bases, the set of virtual functions, and the file's name if clang refuses it, else None. The effects come back from the
    worker as frozen sets of reads, writes and calls."""
    command, source, headers = job
    done = subprocess.run(command + ["-Xclang", "-ast-dump"], capture_output=True, text=True, errors="replace")
    declared, functions, pairs = Declarations(done.stdout), {}, []
    for function in functions_with_bodies(read_tree(done.stdout if headers else without_headers(done.stdout, source))):
        reader = Reader(declared.methods, declared.global_variables, declared.methods.get(function.id, "?"))
        functions.setdefault(reader.name, Effects()).add(reader.read(function))
        pairs.extend(reader.pairs)

    def sets_of(effects):
        return frozenset(effects.reads), frozenset(effects.writes), frozenset(effects.calls)
    return ({name: sets_of(effects) for name, effects in functions.items()},
            [(*expression, sets_of(left), sets_of(right)) for *expression, left, right in pairs],
            declared.bases, declared.virtual, source if done.returncode else None)


def relatives(bases):
    """Return {class: the classes above and below it}, from {class: those it is directly derived from}."""
    found = collections.defaultdict(set)
    for name in bases:
        above, todo = set(), [name]
        while todo:
            for base in bases.get(todo.pop(), ()):
                if base not in above:
                    above.add(base)
                    todo.append(base)
        for base in above:
            found[base].add(name)
            found[name].add(base)
    return found


class Program:
    """The whole program: each function's effects with those of all it calls.

    The places of Effects are kept as {owner: names}. There the names are one whole number with a bit for each, since the
    largest functions reach thousands of them. self.bit gives the bit of a name, and self.names[i] the name of bit i."""

    def __init__(self, functions, bases, virtual):
        self.functions, self.virtual, self.relatives = functions, virtual, relatives(bases)
        self.bit, self.names = {}, []
        self.masks([(None, "")])        # (the empty name of a local variable needs a bit for through)
        # edges: {function: [(a called function, {argument number: owner})]}. total: {function: [reads, writes]}.
        self.edges = {name: [(t, dict(given)) for call, given in effects[2] for t in self.targets(call)]
                      for name, effects in functions.items()}
        self.total = {name: [self.masks(p for p in side if not p[0] or p[0][0] != "local") for side in effects[:2]]
                      for name, effects in functions.items()}
        self.add_what_is_called()

    def targets(self, name):
        """Return the functions that a call by this name can reach: for a virtual one, those of the related classes too."""
        names = [name]
        if name in self.virtual:
            of_class, _, method = name.partition("::")
            names += ["%s::%s" % (other, method) for other in self.relatives[of_class]]
        return [name for name in names if name in self.functions]

    def masks(self, places):
        """Turn places (owner, name) into {owner: names}, and give each new name a bit."""
        kept = {}
        for owner, name in places:
            if name not in self.bit:
                self.bit[name] = 1 << len(self.names)
                self.names.append(name)
            kept[owner] = kept.get(owner, 0) | self.bit[name]
        return kept

    def through(self, places, given):
        """Translate the called function's memory accesses into the caller's places.
        Replace each argument number with the owner of the argument at this call.
        Keep shared memory unchanged and skip the called function's own locals.
        If the caller passes a local, count every access to it under the empty name."""
        seen = {}
        for owner, names in places.items():
            if owner is not None:
                if owner[0] != "given":
                    continue
                owner = given.get(owner[1])
                if owner is not None and owner[0] == "local":
                    names = self.bit[""]
            seen[owner] = seen.get(owner, 0) | names
        return seen

    def call_effects(self, sides, target, given):
        """Yield each read or write mask that grows when the caller includes this call."""
        for mine, called in zip(sides, self.total[target]):
            for owner, names in self.through(called, given).items():
                previous = mine.get(owner, 0)
                if names & ~previous:
                    yield mine, owner, previous | names

    def add_what_is_called(self):
        """Pass effects up the call graph. A function's own locals cannot affect its callers.
        In a group whose functions call one another, or for one that calls itself, go round until nothing is added any more."""
        def callees(name):
            return {called for called, _ in self.edges[name]}

        for group in components(self.edges, callees):
            goes_round = len(group) > 1 or group[0] in callees(group[0])
            grew = True
            while grew:
                grew = False
                for name in group:
                    for target, given in self.edges[name]:
                        for side, owner, names in self.call_effects(self.total[name], target, given):
                            if owner is None or owner[0] != "local":
                                side[owner] = names
                                grew = goes_round

    def whole(self, effects):
        """Include calls in an expression's reads and writes, keeping locals shared by its parts."""
        sides = [self.masks(effects[0]), self.masks(effects[1])]
        for call, given in effects[2]:
            for target in self.targets(call):
                for side, owner, names in self.call_effects(sides, target, dict(given)):
                    side[owner] = names
        return sides

    def shared(self, a, b):
        """Return the places that one of two parts writes and the other reads or writes."""
        (reads_a, writes_a), (reads_b, writes_b) = self.whole(a), self.whole(b)
        both = set()
        for one, other in ((writes_a, reads_b), (writes_a, writes_b), (writes_b, reads_a)):
            for owner in one.keys() & other.keys():
                names = one[owner] & other[owner]
                if names:
                    both.update((owner, name) for i, name in enumerate(self.names) if names >> i & 1)
        return both


def join(results):
    """Put the scans of the files together. Return the number of distinct function names, the number of pairs of parts,
    and the conflicts
    as {(file, line, function, what the expression is): the places that both parts reach}."""
    functions, pairs, bases, virtual = {}, [], collections.defaultdict(set), set()
    for file_functions, file_pairs, file_bases, file_virtual, _ in results:
        for name, effects in file_functions.items():
            for kept, more in zip(functions.setdefault(name, (set(), set(), set())), effects):
                kept.update(more)
        pairs += file_pairs
        virtual |= file_virtual
        for name, above in file_bases.items():
            bases[name] |= above
    program, conflicts = Program(functions, bases, virtual), {}
    for *expression, left, right in pairs:
        both = program.shared(left, right)
        if both:
            conflicts.setdefault(tuple(expression), set()).update(both)
    return len(functions), len(pairs), conflicts


def format_place(owner, name):
    """Describe one place that both parts of an expression access."""
    if owner is None:
        return name
    if owner[0] == "local":
        return "the variable " + owner[1] + name
    return "what it is given, " + name


def shown(places):
    """The first few of the places that both parts access, in words."""
    return ", ".join(sorted(format_place(owner, name) for owner, name in places)[:4])


def files_with_every_header(files):
    """Return the files whose scans should include function bodies from headers.
    Every scan reads the declarations in its headers. Pick the file that adds the most
    uncovered headers each time until all are covered. Only quoted includes whose names
    appear in source_tree.by_name() count toward coverage."""
    named, game_files = {}, source_tree.by_name()

    def included(path):
        """The headers a file includes, with those that they do, by their names in the text."""
        if path not in named:
            named[path] = set()
            text = Path(path).read_text(errors="replace")
            for h in re.findall(r'^\s*#\s*include\s*"([^"]+)"', text, re.M):
                if h in game_files:
                    named[path] |= {h} | included(game_files[h])
        return named[path]

    headers = {file: included(file) for file in files}
    uncovered, chosen = set().union(*headers.values()), set()
    while uncovered:
        best = max(files, key=lambda file: len(headers[file] & uncovered))
        chosen.add(best)
        uncovered -= headers[best]
    return chosen


def finds_what_is_planted(command, folder):
    """Whether conflicts come up in just the small file's wrong_ functions."""
    planted = Path(folder, "planted.cpp")
    planted.write_text(PLANTED)
    _, _, found = join([scan((command(str(planted)), str(planted), False))])
    named = {function for _, _, function, _ in found}
    wanted = set(re.findall(r"\b(wrong_\w+)\(", PLANTED))
    if named == wanted:
        print("ok: the %d planted conflicts are found, and nothing else" % len(wanted))
    else:
        print("FAIL: the planted file: not found: %s; found and none: %s" %
              (", ".join(sorted(wanted - named)) or "-", ", ".join(sorted(named - wanted)) or "-"))
    return named == wanted


def finds_what_the_port_answers(command, pool):
    """Whether each place of ANSWERED comes up in the console's own form of the source."""
    good = True
    scans = pool.map(scan, [(command(source, port_parts=False), source, True) for source in map(source_tree.path_of, ANSWERED)])
    for (source, function), result in zip(ANSWERED.items(), scans):
        _, _, conflicts = join([result])
        comes_up = any(of_function == function for _, _, of_function, _ in conflicts)
        print("%s: without the port's part of it, %s in %s %s" % (
            "ok" if comes_up else "FAIL", function, source, "comes up" if comes_up else "does not come up"))
        good = good and comes_up
    return good


def check_source(command, pool, files, every_file, list_known):
    """Read the game's files and print new conflicts, or all conflicts if asked.
    Return True if clang reads every file and all conflicts are known.
    A full scan must also find a conflict in every function in KNOWN."""
    with_headers = files_with_every_header(files)
    results = list(pool.map(scan, [(command(file), file, file in with_headers) for file in files], chunksize=4))
    unread = [refused for *_, refused in results if refused]
    if unread:
        print("FAIL: clang does not read %s" % ", ".join(unread))
    functions, pairs, found = join(results)
    new = 0
    for (file, line, function, what), places in sorted(found.items()):
        reason = KNOWN.get(function)
        new += reason is None
        if reason is None or list_known:
            print("%s:%d, in %s, the parts of %s: %s%s" % (file, line, function, what, shown(places),
                                                          " (known: %s)" % reason if reason else ""))
    gone = sorted(set(KNOWN) - {function for _, _, function, _ in found}) if every_file else []
    for name in gone:
        print("KNOWN has %s, which is not found any more: take its row out" % name)
    print("evaluation order: %d files, %d functions, %d pairs of parts: %d conflicts, %d of them not known" %
          (len(files), functions, pairs, len(found), new))
    return not (new or gone or unread)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--files", nargs="+", help="these files alone (calls into others are not followed)")
    ap.add_argument("--jobs", type=int, default=6, help="files read at once (default 6)")
    ap.add_argument("--list", action="store_true", help="print the known conflicts too")
    args = ap.parse_args()
    sys.setrecursionlimit(20000)        # (the tree of a long expression is deep; workers that are forked have this too)
    os.chdir(ROOT)
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(ROOT / "port"))
    import probe
    files = args.files or source_tree.sources()
    with tempfile.TemporaryDirectory() as folder, ProcessPoolExecutor(max(1, args.jobs)) as pool:
        def command(source, port_parts=True):
            return probe.command(probe.settings(no_game_build=not port_parts), source, Path(folder))

        good = [finds_what_is_planted(command, folder), finds_what_the_port_answers(command, pool),
                check_source(command, pool, files, not args.files, args.list)]
    return 0 if all(good) else 1


if __name__ == "__main__":
    sys.exit(main())
