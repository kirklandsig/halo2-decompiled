"""The C library calls of the game's objects: where each is answered, and the sound work call's counter."""

import collections
import re

from .common import ROOT, plural, say
from .link_copies import assembled
from .names import c_name
from .objects import STACK_NOTE, STRONG_TYPES, UNDEF_TYPES, read_symbols


# For an unresolved game call such as memset, look for a strong definition of port_game_memset
# in a port object (port/link/game_runtime.c). Redirect the call in the game's object copies if found.
# Other calls keep their original names so the host library can supply them.
GAME_RUNTIME_PREFIX = "port_game_"
RuntimeCall = collections.namedtuple("RuntimeCall", "name kind game_callers port_callers port_file host_library")


def defined_names(tables):
    """Collect all definitions across the link, including file-local names."""
    return {name for symbols in tables.values() for name, kind, _ in symbols if kind not in UNDEF_TYPES}


def callers_by_name(tables, built, matches=None):
    """Group the selected objects by the undefined names they reference, keeping only names that match."""
    callers = collections.defaultdict(set)
    for result in built:
        obj = result["object"]
        for name, kind, _ in tables.get(obj, ()):
            if kind in UNDEF_TYPES and (matches is None or matches(name)):
                callers[name].add(obj)
    return callers


def game_runtime_plan(tables, built, port_built, host):
    """Return (rows, renames) for unresolved game names supplied by host code or a strong prefixed port definition.
    Each RuntimeCall lists the port source file and the host library or startup object that define the call.
    Either field is "" if that definition is absent. If both exist, the plan redirects the game to the port's definition.
    Callers are object names.
    renames maps each game object to {original name: prefixed name} for calls to redirect."""
    defined = defined_names(tables)
    game_callers = callers_by_name(tables, built)
    port_callers = callers_by_name(tables, port_built)
    port_defs = {}
    for result in port_built:
        for name, kind, _ in tables.get(result["object"], ()):
            if kind in STRONG_TYPES and name.startswith(GAME_RUNTIME_PREFIX) and len(name) > len(GAME_RUNTIME_PREFIX):
                port_defs.setdefault(name[len(GAME_RUNTIME_PREFIX):], result["file"])
    rows, renames = [], collections.defaultdict(dict)
    for name in sorted(game_callers):
        if name in defined or not (name in host.code or name in port_defs):
            continue
        # Match undefined.tsv's group_of when both a compiler support file and a runtime library define the name.
        kind = "compiler-helper" if name in host.helper else "runtime"
        rows.append(RuntimeCall(name, kind, sorted(game_callers[name]), sorted(port_callers.get(name, ())),
                                port_defs.get(name, ""), host.helper.get(name) or host.runtime.get(name) or ""))
        if name in port_defs:
            for obj in game_callers[name]:
                renames[obj][name] = GAME_RUNTIME_PREFIX + name
    return rows, renames


def point_runtime_calls(link):
    """Schedule redirects for unresolved game references with a strong prefixed port definition."""
    link.runtime_calls, calls = game_runtime_plan(link.tables, link.built, link.port_built, link.host)
    link.renames.calls.update(calls)


def first_game_files(link, call, limit):
    """List the first game source files that call this name, in alphabetical order."""
    return ", ".join(sorted(link.file_of(obj) for obj in call.game_callers)[:limit])


def list_runtime_calls(link):
    """runtime-calls.tsv: the game's runtime calls and where their definitions come from, then the remaining runtime
    and compiler-helper names from undefined.tsv."""
    calls = link.runtime_calls
    planned = {call.name for call in calls}
    rows = [(call.name, call.kind, "the port: %s" % call.port_file if call.port_file else "the host: %s" % call.host_library,
             len(call.game_callers), len(call.port_callers), first_game_files(link, call, 6))
            for call in calls]
    rows += [(r.mangled, r.group, "the host: %s" % r.where.split(" (")[0], 0, len(r.objects), "")
             for r in link.rows if r.group in ("runtime", "compiler-helper") and r.mangled not in planned]
    link.write_list("runtime-calls.tsv", ("name", "kind", "defined for the game by", "game objects", "port objects",
                                          "first game objects"), rows)
    port_files = [call.port_file for call in calls if call.port_file]
    link.tell("runtime calls", "the game's C runtime calls (runtime-calls.tsv): %d names the game's objects call that no game "
              "object defines, %d defined for the game by the port (%s), %d by the host's libraries; %d more only the port's "
              "own code calls" % (len(calls), len(port_files), ", ".join(sorted(set(port_files))) or "none",
                                  len(calls) - len(port_files), len(rows) - len(calls)))
    unanswered = [call for call in calls if not call.port_file] if link.microsoft else []
    if unanswered:
        link.tell("unanswered", "THE GAME CALLS THE PC'S OWN %s, which no file of the port answers: such a function keeps another "
                  "stack, and one for wide texts reads characters of 4 bytes. Where the source has no such call the compiler wrote "
                  "it: a flag in port/probe.py keeps it out (port/link/README.md)" % ", ".join(
                      "%s (%s)" % (call.name, first_game_files(link, call, 3))
                      for call in unanswered))
    link.record["game_runtime"] = {
        call.name: {"defined by": call.port_file or call.host_library, "game objects": len(call.game_callers)}
        for call in calls
    }


# The sound work call is the game's call for a sound update. The port answers it with the function whose entire body
# calls sound_pump(). The device can mix on its own clock, so its frames alone do not measure the game's updates.
# Count the game's calls of that function instead. progress.tsv records both counters when available.
SOUND_FOLDER, SOUND_PUMP = "port/sound", "sound_pump"
WORK_ENTRY, WORK_COUNTER = "port_link_work_entry", "port_link_work_calls"
WORK_LABEL = "sound work calls"
WORK_HEAD = """# generated by port/link.py: a counting entry in front of the game's sound
# work call. The game's objects call the entry in place of the call's name;
# it adds one to %s, which the run reads while it goes, and jumps on to the
# definition, so the call's arguments, result and stack are the definition's
# own.
""" % WORK_COUNTER
SOUND_WORK_RE = re.compile(r"^(?!static\b)[^\n;{}#]*?\b(\w+)\s*\(\s*void\s*\)\s*\{\s*%s\s*\(\s*\)\s*;\s*\}" %
                           SOUND_PUMP, re.M)


def sound_work_call():
    """Return the name of the function whose whole body calls SOUND_PUMP.
    Search the C files in SOUND_FOLDER except those ending in _test.c.
    Return None unless exactly one distinct name matches."""
    found = set()
    for path in sorted((ROOT / SOUND_FOLDER).glob("*.c")):
        if path.name.endswith("_test.c"):
            continue
        try:
            found.update(SOUND_WORK_RE.findall(path.read_text(errors="replace")))
        except OSError:
            pass
    return found.pop() if len(found) == 1 else None


def work_call_name(name, work):
    """Whether an object's name is the work call's (work, a plain name): a plain C name, a Microsoft-decorated one (_name@N,
    @name@N) or an Itanium one."""
    return bool(work) and (c_name(name) == work or re.match(r"_Z%d%sv$" % (len(work), work), name) is not None)


def work_call_plan(tables, built, link_names, work=None):
    """Builds a counting entry for the game's sound work call and the renames that send callers through it.
    Returns (assembly, {game object: {name: WORK_ENTRY}}, name), or (None, {}, reason) on failure.
    The entry increments the counter and jumps to the definition under its link name."""
    work = work or sound_work_call()
    if not work:
        return None, {}, "no function of %s has %s's call as its whole body" % (SOUND_FOLDER, SOUND_PUMP)
    defined = defined_names(tables)
    callers = callers_by_name(tables, built, lambda name: work_call_name(name, work))
    if not callers:
        return None, {}, "no game object calls %s" % work
    names = sorted(n for n in callers if n in defined)
    if len(names) != 1:
        return None, {}, "%s defined in the link" % (
            "none of its names (%s) is" % ", ".join(sorted(callers)) if not names else
            "%d of its names are" % len(names))
    name = names[0]
    target = link_names.get(name, name)         # quoted for the assembler below
    if "@" in target or '"' in target or not target.isprintable():
        return None, {}, "its name %s cannot be linked from the entry" % target
    text = "\n".join([WORK_HEAD, "\t.text", "\t.globl\t%s" % WORK_ENTRY, "\t.type\t%s, @function" % WORK_ENTRY,
                      "%s:" % WORK_ENTRY, "\tlock incl\t%s" % WORK_COUNTER, '\tjmp\t"%s"' % target,
                      "\t.size\t%s, .-%s" % (WORK_ENTRY, WORK_ENTRY), "\t.data", "\t.globl\t%s" % WORK_COUNTER,
                      "\t.type\t%s, @object" % WORK_COUNTER, "\t.p2align\t2", "%s:" % WORK_COUNTER,
                      "\t.zero\t4", "\t.size\t%s, 4" % WORK_COUNTER,
                      STACK_NOTE])
    return text, dict((o, {name: WORK_ENTRY}) for o in callers[name]), name


def count_sound_work(link):
    """Add a counting entry if the sound work call can be identified and the entry assembles."""
    text, calls, name = work_call_plan(link.tables, link.built, link.link_names)
    if text is None:
        say("the game's sound work call: not counted (%s)" % name)
        return
    entry = assembled(link, link.out / "work-call" / "work-call.s", text)
    if entry is None:
        return
    link.add_object(entry.with_suffix(".s"), entry,
                    [(link.unlink.get(n, n), t, size) for n, t, size in read_symbols(entry)])
    link.renames.counted.update(calls)
    say("the game's sound work call: a counting entry in front of %s for %d game object%s (work-call/)" % (
        name, len(calls), plural(len(calls))))
