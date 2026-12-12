"""Game build: compile every source in src/ with the checker's flags and link
them as one program, the way the game itself is built. The SDK's startup code
(mainCRTStartup, then main) enters the game's own main function (0x12190), and
the program links against the same SDK libraries as the checker, with no
stand-ins and no unresolved-symbol override. What it reports is what a
whole-game build still lacks: sources that fail to compile and symbols nothing
defines. docs/RECOMPILING.md explains the numbers.

    python tools/game_build.py [--stubs] [--jobs N] [--data]

--stubs also links src/stubs/ (placeholders for functions not written yet),
which shows whether the rest links. Writes build/game/: obj/, game.exe,
game.map, link.txt (the linker's output) and unresolved.txt (one symbol a line).
--data compares the linked globals with retail and writes build/game/data.tsv.

A helper written `inline` in one source and called from another has no
out-of-line copy in a plain build (the checker's stand-ins give it one). When
the first link reports such helpers, their sources are compiled again with a
global holding each helper's address, which makes the compiler keep a copy,
and the program is linked a second time.
"""
import argparse
import bisect
import csv
import json
import os
import re
import sys
import tempfile
import time
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
from typing import NamedTuple

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build as B  # noqa: E402
from linkmap import LinkMap, _number, plain_name  # noqa: E402
from pe import Pe  # noqa: E402
from xbe import FUNCTIONS_CSV, Xbe, retail_xbe_path  # noqa: E402

ROOT = B.ROOT
OUT = os.path.join(ROOT, 'build', 'game')
STUB_FLAGS = ['/Og', '/Oi', '/Ot', '/Oy', '/Ob2', '/Gs', '/GF', '/Gr']  # as tools/build.py compiles src/stubs
MAIN = '''/* the SDK's startup code calls main(); the game's own main function is 0x12190 */
void function_12190();
extern "C" void __cdecl main(void) { function_12190(); }
'''
UNRESOLVED = re.compile(r'unresolved external symbol (?:"([^"]+)" \(([^)]+)\)|(\S+))')
ADDRESSED = re.compile(r'(g|function)_([0-9a-fA-F]{5,8})')
REFERENCE = re.compile(r'@@[0-4]A[A-D]')
SCALAR = re.compile(r'@[0-4](_N|[C-KMN])[A-D]$')
SCALAR_BYTES = {'_N': 1, 'C': 1, 'D': 1, 'E': 1, 'F': 2, 'G': 2, 'H': 4, 'I': 4, 'J': 4, 'K': 4, 'M': 4, 'N': 8}
STRING = re.compile(r'\?\?_C@_[01](\d|[A-P]+@)')
DATA_LIMIT = 0x4000  # maximum extent to attribute to one name when the map omits local objects


def tool(name, args, xdk):
    """Runs cl or link once and returns (exit code, output); unlike
    build.run_tool, a failure is returned, not raised."""
    command, env = B.sdk_tool_command(name, args, xdk)
    returncode, stdout, stderr = B._run_tool_once(command, ROOT, env)
    return returncode, stdout + stderr


def unresolved(text):
    """{symbol: its readable name} for each symbol the linker could not resolve."""
    out = {}
    for readable, mangled, plain in UNRESOLVED.findall(text):
        out[mangled or plain] = readable or plain
    return out


def inline_helpers(names):
    """{source path: [lines that keep an out-of-line copy]} for the unresolved
    names that are functions marked in src/ (written inline in their source)."""
    wanted = set()
    for readable in names:
        m = re.search(r'(\w+(?:::\w+)?)\(', readable)
        if m:
            wanted.add(m.group(1).rpartition('::')[2])
    emit = {}
    for k, m in enumerate(B.marked_sources(ROOT)):
        if m.name.rpartition('::')[2] in wanted:
            line = B._escape(m, f'game_build_copy_{k}')
            if line:
                emit.setdefault(m.path, []).append(line)
    return emit


class PointerResult(NamedTuple):
    method: str
    verdict: str


def compare_global(ours, theirs, pointers):
    """Compare equal-length buffers, keeping named placement independent of the content check."""
    masked = {i for offset in pointers for i in range(offset, offset + 4)}
    differences = sum(a != b for i, (a, b) in enumerate(zip(ours, theirs, strict=True)) if i not in masked)
    if differences or PointerResult('name', 'wrong') in pointers.values():
        return ('zero' if not pointers and not any(ours) else 'differs'), differences
    if any(p.method != 'name' for p in pointers.values()):
        return 'pointer unverified', differences
    return 'same', differences


def section_bytes_left(image, address):
    for s in image.sections:
        if s.va <= address < s.va + s.vsize:
            return s.va + s.vsize - address
    return 0


class GameData:
    """The linked data symbols and the retail starts that bound objects and identify pointer targets."""

    def __init__(self, image, linkmap, retail, functions, markers):
        self.image, self.linkmap, self.retail = image, linkmap, retail
        self.functions = functions
        self.fixups = sorted(image.fixups)
        self.globals = []
        self.addresses = {}
        marked = defaultdict(set)
        for m in markers:
            marked[m.name].add(m.retail)
        boundaries = set(functions)
        for s in linkmap.symbols:
            name = plain_name(s.name)
            m = ADDRESSED.fullmatch(name.rpartition('::')[2])
            if m:
                address = int(m[2], 16)
                if m[1] == 'g' and not s.function:
                    self.globals.append((address, s))
                    if REFERENCE.search(s.name):
                        continue  # the map names a reference's storage, not the object it aliases
                    boundaries.add(address)
                self.addresses[s.name] = address
            elif s.function and len(marked.get(name, ())) == 1:
                self.addresses[s.name] = next(iter(marked[name]))
        self.boundaries = sorted(boundaries)

    def extent(self, address):
        """Distance to the next known retail start, if there is one."""
        i = bisect.bisect_right(self.boundaries, address)
        return self.boundaries[i] - address if i < len(self.boundaries) else None

    def vtable(self, symbol, offset, expected):
        """Compare relocated slots by function identity, including folded function aliases."""
        start, end = self.linkmap.extent(symbol)
        size = 0
        while start + size + 4 <= end and start + size in self.image.fixups:
            size += 4
        base = expected - offset
        available = section_bytes_left(self.retail, base)
        if offset >= size or min(available, section_bytes_left(self.image, start)) < size:
            return PointerResult('unknown', 'unverified')
        ours, theirs = self.image.read(start, size), self.retail.read(base, size)
        placed = True
        for pos in range(0, size, 4):
            target = int.from_bytes(ours[pos:pos + 4], 'little')
            value = int.from_bytes(theirs[pos:pos + 4], 'little')
            candidates = {self.addresses[s.name] for s in self.linkmap.symbols_at(target)
                          if s.va == target and s.name in self.addresses}
            if candidates and value not in candidates:
                return PointerResult('vtable', 'wrong')
            if not candidates:
                placed = False
        if not placed:
            return PointerResult('vtable', 'unverified')
        # Adjacent retail tables can run together. Record the next word separately from the slots compared.
        if available >= size + 4 and int.from_bytes(self.retail.read(base + size, 4), 'little') in self.functions:
            return PointerResult('vtable followed by function', 'right')
        return PointerResult('vtable', 'right')

    def pointer(self, target, expected):
        """Place the linked address by name and offset, or compare the unnamed target's contents."""
        symbols = self.linkmap.symbols_at(target)
        candidates = set()
        for s in symbols:
            base = self.addresses.get(s.name)
            if base is not None:
                offset = target - s.va
                limit = self.extent(base)
                if limit is None or offset < limit:
                    candidates.add(base + offset)
        if candidates:
            return PointerResult('name', 'right' if expected in candidates else 'wrong')
        for s in symbols:
            offset = target - s.va
            m = STRING.match(s.name)
            if m and offset < (size := _number(m[1])):
                # The decorated length includes the terminator of a narrow or wide literal.
                base = expected - offset
                if min(section_bytes_left(self.image, s.va), section_bytes_left(self.retail, base)) >= size:
                    equal = self.image.read(s.va, size) == self.retail.read(base, size)
                    return PointerResult('string', 'right' if equal else 'wrong')
            if s.name.startswith('??_7'):
                return self.vtable(s, offset, expected)
        return PointerResult('unknown', 'unverified')

    def compare(self, address, symbol):
        start, end = self.linkmap.extent(symbol)
        available = min(section_bytes_left(self.image, start), section_bytes_left(self.retail, address))
        if not available:
            return 'unreadable', 0, 0, {}
        size = min(end - start, self.extent(address) or DATA_LIMIT, DATA_LIMIT, available)
        if m := SCALAR.search(symbol.name):
            size = min(size, SCALAR_BYTES[m[1]])
        if size <= 0:
            return 'no extent', 0, 0, {}
        ours, theirs = self.image.read(start, size), self.retail.read(address, size)
        pointers = {}
        lo = bisect.bisect_left(self.fixups, start)
        hi = bisect.bisect_right(self.fixups, start + size - 4)
        for field in self.fixups[lo:hi]:
            offset = field - start
            target = int.from_bytes(ours[offset:offset + 4], 'little')
            expected = int.from_bytes(theirs[offset:offset + 4], 'little')
            pointers[offset] = self.pointer(target, expected)
        kind, differences = compare_global(ours, theirs, pointers)
        return kind, size, differences, pointers

    def write_report(self, path):
        counts, sizes, all_pointers, content = Counter(), Counter(), Counter(), Counter()
        wrong_globals, content_wrong = set(), set()
        extra_copies = 0
        seen = set()
        kinds = ('same', 'differs', 'zero', 'pointer unverified')
        with open(path, 'w', newline='', encoding='utf-8') as f:
            out = csv.writer(f, delimiter='\t', lineterminator='\n')
            out.writerow(('retail', 'name', 'linked', 'object', 'extra copy', 'starting value', 'bytes', 'unequal bytes',
                          'named right', 'named wrong', 'content right', 'content wrong', 'content unverified',
                          'pointer details (offset, method, verdict)'))
            for address, s in sorted(self.globals, key=lambda item: item[0]):
                extra = False
                if REFERENCE.search(s.name):
                    kind, size, differences, pointers = 'reference', 0, 0, {}
                else:
                    extra = address in seen
                    seen.add(address)
                    kind, size, differences, pointers = self.compare(address, s)
                named, by_content = Counter(), Counter()
                details = []
                for offset, p in pointers.items():
                    group = named if p.method == 'name' else by_content
                    group[p.verdict] += 1
                    if p.method != 'name' or p.verdict == 'wrong':
                        details.append(f'+{offset:#x} {p.method} {p.verdict}')
                out.writerow((hex(address), plain_name(s.name), hex(s.va), s.object, int(extra), kind, size, differences,
                              named['right'], named['wrong'], by_content['right'], by_content['wrong'],
                              by_content['unverified'], ', '.join(details)))
                if extra:
                    extra_copies += 1
                    continue
                counts[kind] += 1
                sizes[kind] += size
                content.update(by_content)
                all_pointers.update(named)
                all_pointers.update(by_content)
                if by_content['wrong']:
                    content_wrong.add(address)
                if named['wrong'] or by_content['wrong']:
                    wrong_globals.add(address)
        compared = sum(counts[k] for k in kinds)
        groups = ', '.join(f'{k}={counts[k]} ({sizes[k]} B)' for k in kinds)

        def totals(group, holders):
            addresses = ', '.join(map(hex, sorted(holders)))
            return (f"{sum(group.values())} checked, {group['right']} right, {group['wrong']} wrong, "
                    f"{group['unverified']} unverified, wrong globals=[{addresses}]")

        return (f'game data: {compared} globals, {groups}, skipped={sum(counts.values()) - compared}, '
                f'extra copies={extra_copies} | pointers: {totals(all_pointers, wrong_globals)} | '
                f'by content: {totals(content, content_wrong)}')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--stubs', action='store_true', help='also link src/stubs/')
    ap.add_argument('--data', action='store_true', help='compare linked global data with retail and write data.tsv')
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 1, help='compiles to run at once')
    a = ap.parse_args()
    xdk = B.xdk_dir()
    obj_dir, copies = os.path.join(OUT, 'obj'), os.path.join(OUT, 'copies')
    os.makedirs(obj_dir, exist_ok=True)
    os.makedirs(copies, exist_ok=True)
    with open(os.path.join(ROOT, 'config', 'files.json'), encoding='utf-8') as f:
        config = json.load(f)
    src = os.path.join(ROOT, 'src')
    headers = [os.path.join(d, n) for base in ('include', 'src') for d, _, ns in os.walk(os.path.join(ROOT, base))
               for n in ns if n.endswith('.h')]
    newest_header = max((os.path.getmtime(h) for h in headers), default=0)
    # GAME_BUILD switches on drafts the checker doesn't compile (and their stubs off)
    includes = ['/DGAME_BUILD=1', '/I', os.path.join(ROOT, 'include'), '/I', src]
    failures = []

    def compile_all(jobs):
        def run(args):
            rc, text = tool('CL.Exe', args, xdk)
            if rc:
                failures.append((args[-2], text[-2000:]))
        with ThreadPoolExecutor(max(1, a.jobs)) as pool:
            list(pool.map(run, jobs))

    def source_job(name, emit_lines=None):
        path = os.path.join(src, name)
        with open(path, encoding='utf-8') as f:
            flags = B.source_flags(B.file_flags(f.read(), name, config))
        stem = os.path.splitext(name)[0]
        if not emit_lines:
            obj = os.path.join(obj_dir, f'{stem}.obj')
            return obj, (['/c', *flags, *includes, path, f'/Fo{obj}'] if B._stale(obj, [path], newest_header) else None)
        # the source itself, then a global holding each helper's address, with inlining off so the copy stays
        wrapper, obj = os.path.join(copies, f'{stem}.cpp'), os.path.join(copies, f'{stem}.obj')
        with open(wrapper, 'w', encoding='utf-8') as f:
            f.write(f'#include "{B.tool_arg(path)}"\n#pragma auto_inline(off)\n' + '\n'.join(emit_lines) + '\n')
        return obj, ['/c', *flags, *includes, wrapper, f'/Fo{obj}']

    objects, jobs = {}, []
    for name in B._source_names(ROOT):
        objects[name], job = source_job(name)
        jobs.append(job)
    stub_objects = []
    folder = os.path.join(src, 'stubs')
    if a.stubs and os.path.isdir(folder):
        for name in sorted(n for n in os.listdir(folder) if n.endswith('.cpp')):
            path, obj = os.path.join(folder, name), os.path.join(obj_dir, f'stubs_{os.path.splitext(name)[0]}.obj')
            stub_objects.append(obj)
            jobs.append(['/c', *STUB_FLAGS, *includes, path, f'/Fo{obj}'] if B._stale(obj, [path], newest_header)
                        else None)
    entry, entry_obj = os.path.join(OUT, 'game_main.cpp'), os.path.join(obj_dir, 'game_main.obj')
    with open(entry, 'w', encoding='utf-8') as f:
        f.write(MAIN)
    jobs.append(['/c', '/O2', '/Gr', entry, f'/Fo{entry_obj}'])
    jobs = [j for j in jobs if j]
    t = time.time()
    print(f'compiling {len(jobs)} of {len(objects) + len(stub_objects) + 1} objects, {a.jobs} at a time', flush=True)
    compile_all(jobs)
    print(f'compiled in {time.time() - t:.0f}s, {len(failures)} failed', flush=True)

    d3d = B.d3d_objects(ROOT, xdk)
    exe, response = os.path.join(OUT, 'game.exe'), os.path.join(OUT, 'link.rsp')

    def link():
        linked = [o for o in [*objects.values(), *stub_objects, entry_obj] if os.path.exists(o)]
        with open(response, 'w', encoding='utf-8') as f:
            f.write(''.join(f'"{B.tool_arg(o)}"\n' for o in linked))
        args = ['/LTCG', '/NODEFAULTLIB', '/ENTRY:mainCRTStartup', '/SUBSYSTEM:XBOX', '/FIXED:NO',
                '/MAP:' + os.path.join(OUT, 'game.map'), f'/OUT:{exe}', '@' + B.tool_arg(response),
                *d3d, *B.LIBRARIES]
        t = time.time()
        rc, text = tool('Link.Exe', args, xdk)
        with open(os.path.join(OUT, 'link.txt'), 'w', encoding='utf-8') as f:
            f.write(' '.join(args) + '\n' + text)
        print(f'link exit {rc} in {time.time() - t:.0f}s', flush=True)
        return rc, unresolved(text)

    if os.path.exists(exe):
        os.remove(exe)
    rc, missing = link()
    emit = inline_helpers(missing.values()) if missing else {}
    if emit:
        print(f'keeping out-of-line copies of {sum(map(len, emit.values()))} inline helpers from {len(emit)} '
              'sources and linking again', flush=True)
        jobs = []
        for path, lines in sorted(emit.items()):
            name = path[len('src/'):]
            objects[name], job = source_job(name, lines)
            jobs.append(job)
        compile_all(jobs)
        rc, missing = link()
    with open(os.path.join(OUT, 'unresolved.txt'), 'w', encoding='utf-8') as f:
        f.write(''.join(f'{readable}\n' for readable in sorted(missing.values())))
    with open(os.path.join(OUT, 'compile-failures.txt'), 'w', encoding='utf-8') as f:
        f.write(''.join(f'== {path}\n{text}\n' for path, text in failures))
    linked = rc == 0 and os.path.exists(exe)
    print(f'game build: {len(failures)} compile failure(s), {len(missing)} unresolved symbol(s), '
          f'{"links" if linked else "does not link"}{" (with src/stubs)" if a.stubs else ""}; '
          f'details in {os.path.relpath(OUT, ROOT)}')
    if a.data and linked:
        try:
            data = GameData(Pe(exe), LinkMap.read(os.path.join(OUT, 'game.map')), Xbe(retail_xbe_path()),
                            set(B.read_rows(FUNCTIONS_CSV)), B.marked_sources(ROOT))
            with tempfile.TemporaryDirectory(dir=OUT) as tmp:
                report = os.path.join(tmp, 'data.tsv')
                summary = data.write_report(report)
                os.replace(report, os.path.join(OUT, 'data.tsv'))
            print(summary)
        except (OSError, ValueError) as e:
            print(f'game data: {e}', file=sys.stderr)
            return 1
    return 0 if linked and not failures else 1


if __name__ == '__main__':
    sys.exit(main())
