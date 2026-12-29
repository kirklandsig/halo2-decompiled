"""Read the game's scripts from a running program's memory.

Start with read_scripts for the game clock and live script threads.
ScriptBodies.take records the requested script bodies as they change.
Both readers use hs_expression to follow calls and their arguments."""

import collections
import re
import struct
import subprocess
import zlib

import source_tree

from .common import ROOT, find_tool
from .objects import NM_WRITABLE_DATA_TYPES


# the globals that hold the game's script runtime, and the offsets its headers give (hs_scheduler.h, data_array.h,
# globals.h, hs.h)
SCRIPT_GLOBALS = ("g_hs_threads", "g_hs_expression_nodes", "g_game_time_globals", "g_hs_functions_table")
POOL_SIZE, POOL_HIGH_WATER, POOL_DATA = 0x24, 0x38, 0x44       # s_record_pool's size, high_water_index, data
HS_THREAD_SIZE, HS_NODE_SIZE = 0x418, 0x14                     # s_hs_thread, s_hs_expression_node
HS_THREAD_STACK = 0x18                                         # s_hs_thread::stack, the bottom frame
HS_THREAD_KINDS = ("script", "global initialize", "runtime evaluate", "expression evaluate", "command script")
GAME_TIME_OFFSET = 8                                           # s_game_time_globals::game_time
HS_NODE_KIND, HS_NODE_FLAGS = 2, 6                            # function index, script index or constant type, then flags
HS_NODE_NEXT, HS_NODE_VALUE = 8, 0x10                          # s_hs_expression_node::next_node_index, value

HS_POINTER_SIZE = 4                                           # bytes per pointer in g_hs_functions_table
HS_EVALUATE_OFFSET = 4                                        # s_hs_builtin_signature::evaluate

# e_hs_expression_node_flags in include/scripts/hs_scheduler.h
HS_PRIMITIVE, HS_SCRIPT_CALL, HS_GLOBAL_REFERENCE = 1, 2, 4
HS_MAX_THREADS = 0x140                # k_maximum_hs_threads
HS_FUNCTION_LIMIT = 0x1000            # reject function indexes at or above this value
HS_FRAME_LIMIT = 32                   # frames to follow per thread

# Limit call depth and arguments per call. All levels share one budget of nodes.
HS_TREE_DEPTH, HS_TREE_ARGUMENTS, HS_TREE_NODES = 8, 16, 256

# Offsets and limits for reading a script's whole body from the level's script block.
# HS_SCENARIO_SCRIPT_COUNT and HS_SCENARIO_SCRIPTS are offsets in s_loaded_scenario (globals.h).
# A script's record is s_hs_script (hs_scheduler.h). Its type, return type and root node start at HS_SCRIPT_TYPE.
# HS_BODY_DEPTH limits the levels of calls, HS_BODY_ARGUMENTS the arguments of one call and HS_BODY_NODES the nodes of a body.
# HS_BODY_NODES is also the most nodes a level can have (k_maximum_hs_expression_nodes).
# HS_SCRIPTS_MOST is the most scripts a level is taken to have.
SCENARIO_GLOBAL = "g_scenario"
HS_SCENARIO_SCRIPT_COUNT, HS_SCENARIO_SCRIPTS = 0x1b8, 0x1bc
HS_SCRIPT_SIZE, HS_SCRIPT_TYPE = 0x28, 0x20                    # record size and offset of the first field after name
HS_SCRIPT_NAME_BYTES = 0x20                                    # s_hs_script::name starts at offset zero
HS_BODY_DEPTH, HS_BODY_ARGUMENTS, HS_BODY_NODES = 200, 4096, 0x9000
HS_SCRIPTS_MOST = 0x8000

# a thread of the script runtime, as read_scripts gives it
Thread = collections.namedtuple("Thread", "id kind script sleep flags frames")
ScriptBody = collections.namedtuple("ScriptBody", "kind returns root nodes expression name")


def script_globals(image):
    """Return {name: address} for SCRIPT_GLOBALS, or {} if any is missing.
    Include SCENARIO_GLOBAL when available."""
    p = subprocess.run([find_tool("nm") or "nm", str(image)], capture_output=True, text=True, errors="replace")
    got = {}
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) != 3 or parts[1] not in NM_WRITABLE_DATA_TYPES:
            continue
        m = re.match(r"^\??(g_\w+?)(?:$|@@|[^\w])", parts[2])
        if m and (m.group(1) in SCRIPT_GLOBALS or m.group(1) == SCENARIO_GLOBAL):
            got[m.group(1)] = int(parts[0], 16)
    return got if all(n in got for n in SCRIPT_GLOBALS) else {}


def node_kind_and_flags(node):
    """Return the function index, script index or constant type followed by the flags that distinguish them."""
    return struct.unpack_from("<h", node, HS_NODE_KIND)[0], node[HS_NODE_FLAGS]


def next_node_index(node):
    """Return the next argument's index, or -1 at the end of the list or if the node is unreadable."""
    return struct.unpack_from("<i", node, HS_NODE_NEXT)[0] if node else -1


def hs_expression(node_at, evaluator, index, depth, budget, most_arguments=None):
    """Read an expression and return a tuple that describes it.
    The forms are ('call', function index, evaluator address, [arguments]), ('script', index, [arguments]),
    ('global', index), ('value', type, value) and ('...',).
    node_at returns a node's bytes by index. evaluator returns a function's evaluator address.
    depth counts the remaining levels of calls. All calls share the remaining node count in budget[0].
    most_arguments limits each call separately. None uses HS_TREE_ARGUMENTS.
    A call's value identifies its name node. The next node after the name is the first argument.
    A limit or an unreadable expression produces ('...',). An unreadable name gives no arguments.
    An unreadable next link or a repeated argument index ends the argument list."""
    if most_arguments is None:
        most_arguments = HS_TREE_ARGUMENTS
    node = node_at(index) if budget[0] > 0 else None
    if node is None:
        return ("...",)
    budget[0] -= 1
    kind_index, flags = node_kind_and_flags(node)
    value = struct.unpack_from("<i", node, HS_NODE_VALUE)[0]
    if flags & HS_PRIMITIVE:
        return ("global", value & 0xffff) if flags & HS_GLOBAL_REFERENCE else ("value", kind_index, value & 0xffffffff)
    args = []
    if depth > 0:
        name_node = node_at(value)
        nxt = next_node_index(name_node)
        seen = set()
        while nxt != -1 and nxt not in seen:
            if len(args) >= most_arguments:
                args.append(("...",))
                break
            seen.add(nxt)
            args.append(hs_expression(node_at, evaluator, nxt, depth - 1, budget, most_arguments))
            argument_node = node_at(nxt)
            nxt = next_node_index(argument_node)
    else:
        args.append(("...",))
    if flags & HS_SCRIPT_CALL:
        return ("script", kind_index, args)
    return ("call", kind_index, evaluator(kind_index), args)


def signed32(value):
    """Interpret an unsigned 32-bit word as a signed integer."""
    return value - (1 << 32) if value >= 0x80000000 else value


def script_readers(read_mem, addrs):
    """Bind unsigned and signed word reads and function evaluator lookup to the sampled process."""
    def u32(address):
        data = read_mem(address, 4)
        return struct.unpack("<I", data)[0] if data and len(data) == 4 else None

    def s32(address):
        value = u32(address)
        return signed32(value) if value is not None else None

    def evaluator(index):
        if not 0 <= index < HS_FUNCTION_LIMIT:
            return None
        entry = u32(addrs["g_hs_functions_table"] + HS_POINTER_SIZE * index)
        return u32(entry + HS_EVALUATE_OFFSET) if entry else None

    return u32, s32, evaluator


def read_scripts(read_mem, addrs):
    """Reads the game's clock and script threads using read_mem(address, size) and the global addresses in addrs.
    Returns (game time, thread rows). Game time can be available with no rows and is None if unreadable.
    Each row is a Thread. Its id holds the pool slot in the low 16 bits and the salt in the high 16 bits.
    The salt changes when the pool reuses a slot, so the old and new threads have different IDs.
    script holds the script index. sleep holds sleep_until, an absolute game tick, zero if the thread
    can run now, or a negative state described by sleep_words.
    Frames run innermost first. Each is ('function', index, evaluator address), ('script', index) or ('value',).
    An innermost function frame also holds its expression as a fourth item."""
    u32, s32, evaluator = script_readers(read_mem, addrs)
    gt = u32(addrs["g_game_time_globals"])
    game_time = s32(gt + GAME_TIME_OFFSET) if gt else None
    pool, nodes = u32(addrs["g_hs_threads"]), u32(addrs["g_hs_expression_nodes"])
    if not pool or not nodes or u32(pool + POOL_SIZE) != HS_THREAD_SIZE or \
            u32(nodes + POOL_SIZE) != HS_NODE_SIZE:
        return game_time, []
    count, data = s32(pool + POOL_HIGH_WATER), u32(pool + POOL_DATA)
    ndata = u32(nodes + POOL_DATA)
    if not data or not ndata or count is None or not 0 <= count <= HS_MAX_THREADS:
        return game_time, []
    raw = read_mem(data, count * HS_THREAD_SIZE) or b""
    threads = []

    def node_at(index):
        node = read_mem(ndata + (index & 0xffff) * HS_NODE_SIZE, HS_NODE_SIZE) if index != -1 else None
        return node if node and len(node) == HS_NODE_SIZE else None

    for i in range(len(raw) // HS_THREAD_SIZE):
        base = i * HS_THREAD_SIZE
        salt, kind, flags, script, sleep, _, frame = struct.unpack_from("<hBBiiiI", raw, base)
        if salt == 0:
            continue
        frames, seen = [], set()
        lo, hi = data + base + HS_THREAD_STACK, data + base + HS_THREAD_SIZE
        while frame and lo <= frame < hi and frame not in seen and len(frames) < HS_FRAME_LIMIT:
            seen.add(frame)
            nxt, node_index = struct.unpack_from("<Ii", raw, frame - data)
            node = node_at(node_index)
            if node is not None:
                index, node_flags = node_kind_and_flags(node)
                if node_flags & HS_SCRIPT_CALL:
                    frames.append(("script", index))
                elif node_flags & HS_PRIMITIVE:
                    frames.append(("value",))
                else:
                    call = ("function", index, evaluator(index))
                    if not frames:
                        # The innermost expression shows what a waiting thread tests at each poll.
                        call += (hs_expression(node_at, evaluator, node_index, HS_TREE_DEPTH, [HS_TREE_NODES]),)
                    frames.append(call)
            frame = nxt
        threads.append(Thread((salt & 0xffff) << 16 | i, kind, script, sleep, flags, frames))
    return game_time, threads


def script_name(raw):
    """A script's name from its record, a byte outside printable ASCII, a backslash or a quotation mark as \\xNN."""
    raw = raw[:HS_SCRIPT_NAME_BYTES].split(b"\0", 1)[0]
    return "".join(chr(b) if 0x20 <= b < 0x7f and b not in (0x22, 0x5c) else "\\x%02x" % b for b in raw)


def read_script_bodies(read_mem, addrs, wanted, cache=None):
    """Reads the bodies of the level's scripts selected by wanted, or all of them if wanted is None.
    Returns (script count, a ScriptBody by index, block key), or None if the required data is unavailable.
    Each selection needs its own cache, which checks both the script block and the expression nodes."""
    u32, s32, read_evaluator = script_readers(read_mem, addrs)
    if SCENARIO_GLOBAL not in addrs:
        return None
    scenario, nodes = u32(addrs[SCENARIO_GLOBAL]), u32(addrs["g_hs_expression_nodes"])
    if not scenario or not nodes or u32(nodes + POOL_SIZE) != HS_NODE_SIZE:
        return None
    count, block = s32(scenario + HS_SCENARIO_SCRIPT_COUNT), u32(scenario + HS_SCENARIO_SCRIPTS)
    high, ndata = s32(nodes + POOL_HIGH_WATER), u32(nodes + POOL_DATA)
    if count is None or not 0 <= count <= HS_SCRIPTS_MOST or (count and not block) or \
            not ndata or high is None or not 0 <= high <= HS_BODY_NODES:
        return None
    sraw = read_mem(block, count * HS_SCRIPT_SIZE) if count else b""
    nraw = read_mem(ndata, high * HS_NODE_SIZE) if high else b""
    if sraw is None or len(sraw) != count * HS_SCRIPT_SIZE or nraw is None:
        return None
    scripts_key = (block, count, zlib.crc32(sraw))
    key = scripts_key + (ndata, len(nraw), zlib.crc32(nraw))
    if cache is not None and cache.get("key") == key:
        return cache["got"]

    def node_at(index):
        i = index & 0xffff
        return nraw[i * HS_NODE_SIZE:(i + 1) * HS_NODE_SIZE] if index != -1 and \
            (i + 1) * HS_NODE_SIZE <= len(nraw) else None

    # A whole body can call the same function many times. Cache its address only for this reading.
    evaluators = {}

    def evaluator(index):
        if index not in evaluators:
            evaluators[index] = read_evaluator(index)
        return evaluators[index]

    got = {}
    for i in (range(count) if wanted is None else wanted):
        if not 0 <= i < count:
            continue
        stype, rtype, root = struct.unpack_from("<hhi", sraw, i * HS_SCRIPT_SIZE + HS_SCRIPT_TYPE)
        budget = [HS_BODY_NODES]
        expr = hs_expression(node_at, evaluator, root, HS_BODY_DEPTH, budget, HS_BODY_ARGUMENTS)
        got[i] = ScriptBody(stype, rtype, root & 0xffffffff, HS_BODY_NODES - budget[0], expr,
                            script_name(sraw[i * HS_SCRIPT_SIZE:i * HS_SCRIPT_SIZE + HS_SCRIPT_NAME_BYTES]))
    if cache is not None:
        cache["key"], cache["got"] = key, (count, got, scripts_key)
    return count, got, scripts_key


def hs_type_names():
    """{number: name} of the script values' types, from hs.h; {} where it cannot be read so."""
    try:
        text = (ROOT / source_tree.path_of("hs.h")).read_text(errors="replace")
    except OSError:
        return {}
    m = re.search(r"enum\s+e_hs_type\s*\{(.*?)\}", text, re.S)
    if not m:
        return {}
    names, n = {}, 0
    for item in re.sub(r"/\*.*?\*/|//[^\n]*", "", m.group(1), flags=re.S).split(","):
        item = item.strip()
        if not item:
            continue
        e = re.match(r"^_hs_type_(\w+)\s*(?:=\s*(0x[0-9a-fA-F]+|\d+))?$", item)
        if not e:
            return {}
        if e.group(2):
            n = int(e.group(2), 0)
        names[n] = e.group(1)
        n += 1
    return names


def hs_value_text(vtype, value, types):
    """A script's constant by its type: a real, a boolean and a whole number as written, any other in hex."""
    name = types.get(vtype, "type %d" % vtype)
    if name == "real":
        return "real %g" % struct.unpack("<f", struct.pack("<I", value & 0xffffffff))[0]
    if name == "boolean":
        return "boolean %s" % ("true" if value & 0xff else "false")
    if name == "short_integer":
        v = value & 0xffff
        return "short_integer %d" % (v - 0x10000 if v >= 0x8000 else v)
    if name == "long_integer":
        return "long_integer %d" % signed32(value)
    return "%s 0x%x" % (name, value)


def script_body_lines(expr, name_of, types, indent="  "):
    """An expression's lines, one a node, a call's arguments a step in below it. A function is named by its evaluator
    (name_of), a script and a global by their index."""
    lines = []

    def walk(t, level):
        pad = indent * level
        if t[0] == "call":
            lines.append("%s%s (function %d)" % (pad, name_of(t[2]) if t[2] else "?", t[1]))
        elif t[0] == "script":
            lines.append("%sscript %d" % (pad, t[1]))
        elif t[0] == "global":
            lines.append("%sglobal 0x%x" % (pad, t[1]))
            return
        elif t[0] == "value":
            lines.append(pad + hs_value_text(t[1], t[2], types))
            return
        else:
            lines.append(pad + "...")
            return
        for a in t[-1]:
            walk(a, level + 1)
    walk(expr, 1)
    return lines


def script_body_list(texts):
    """Parse --script-body values. Return (sorted unique indexes, None), (None, None) on reaching all,
    or (None, error message) on reaching an invalid index."""
    got = set()
    for text in texts:
        for item in text.split(","):
            item = item.strip()
            if item == "all":
                return None, None
            try:
                n = int(item, 0)
            except ValueError:
                return None, "'%s' is not a script's index (a whole number, or all)" % item
            if not 0 <= n < HS_SCRIPTS_MOST:
                return None, "%d is not a script's index (0 to %d)" % (n, HS_SCRIPTS_MOST - 1)
            got.add(n)
    return sorted(got), None


def script_bodies(args):
    """--script-body's ScriptBodies for one run, or None."""
    texts = getattr(args, "script_body", None)
    if not texts:
        return None
    # check_samples has already rejected invalid indexes.
    return ScriptBodies(script_body_list(texts)[0])


class ScriptBodies:
    """The bodies that --script-body asks for, read at each sample by take.
    take adds a row (seconds, game time, script count, index, body) when a body is first read and when it differs from its
    last read. When the level's script block changes, it adds a row for every requested body, even an unchanged one.
    reads counts the samples that found the scripts. counts holds the different script counts they found."""

    def __init__(self, wanted):
        self.wanted, self.rows, self.last, self.reads, self.counts = wanted, [], {}, 0, set()
        self.cache, self.block = {}, None

    def take(self, read_mem, addrs, seconds, game_time):
        got = read_script_bodies(read_mem, addrs, self.wanted, self.cache) if addrs else None
        if got is None:
            return
        self.reads += 1
        count, bodies, block = got
        self.counts.add(count)
        new_block = block != self.block
        self.block = block
        for i in sorted(bodies):
            if new_block or self.last.get(i) != bodies[i]:
                self.last[i] = bodies[i]
                self.rows.append((seconds, game_time, count, i, bodies[i]))


def sleep_words(sleep, game_time):
    """A script thread's sleep_until in words."""
    if sleep == -1:
        return "finished"
    if sleep == -2:
        return "dormant (until another script wakes it)"
    if sleep == -3:
        return "until its command script resumes it"
    if sleep == 0:
        return "due"
    if game_time is not None:
        return "until tick %d (%+d)" % (sleep, sleep - game_time)
    return "until tick %d" % sleep
