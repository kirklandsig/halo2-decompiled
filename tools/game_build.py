"""Game build: compile every source in src/ with the checker's flags and link
them as one program, the way the game itself is built. The SDK's startup code
(mainCRTStartup, then main) enters the game's own main function (0x12190), and
the program links against the same SDK libraries as the checker, with no
stand-ins and no unresolved-symbol override. What it reports is what a
whole-game build still lacks: sources that fail to compile and symbols nothing
defines. docs/RECOMPILING.md explains the numbers.

    python tools/game_build.py [--stubs] [--jobs N]

--stubs also links src/stubs/ (placeholders for functions not written yet),
which shows whether the rest links. Writes build/game/: obj/, game.exe,
game.map, link.txt (the linker's output) and unresolved.txt (one symbol a line).

A helper written `inline` in one source and called from another has no
out-of-line copy in a plain build (the checker's stand-ins give it one). When
the first link reports such helpers, their sources are compiled again with a
global holding each helper's address, which makes the compiler keep a copy,
and the program is linked a second time.
"""
import argparse
import json
import os
import re
import sys
import time
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build as B  # noqa: E402

ROOT = B.ROOT
OUT = os.path.join(ROOT, 'build', 'game')
STUB_FLAGS = ['/Og', '/Oi', '/Ot', '/Oy', '/Ob2', '/Gs', '/GF', '/Gr']  # as tools/build.py compiles src/stubs
MAIN = '''/* the SDK's startup code calls main(); the game's own main function is 0x12190 */
void function_12190();
extern "C" void __cdecl main(void) { function_12190(); }
'''
UNRESOLVED = re.compile(r'unresolved external symbol (?:"([^"]+)" \(([^)]+)\)|(\S+))')


def tool(name, args, xdk):
    """Runs cl or link once and returns (exit code, output); unlike
    build.run_tool, a failure is returned, not raised."""
    include, lib = (B.tool_arg(os.path.join(xdk, d)) for d in ('include', 'lib'))
    env = dict(os.environ, INCLUDE=include, LIB=lib)
    command = [os.path.join(xdk, 'bin', 'vc71', name), '/nologo', *(B.tool_arg(a) for a in args)]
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


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--stubs', action='store_true', help='also link src/stubs/')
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
    return 0 if linked and not failures else 1


if __name__ == '__main__':
    sys.exit(main())
