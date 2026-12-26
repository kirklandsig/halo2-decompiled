"""Build the whole game with python tools/game_build.py [--stubs] [--data].

Run without --stubs to find unresolved symbols. Add --stubs to include
src/stubs/ in the link. Outputs and diagnostics go under build/game/.
After a successful link, --data compares global starting values with the
retail XBE and writes data.tsv.
"""
import argparse
import json
import os
import re
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

import build
import sdk_tools
from game_build_data import GameData
from global_names import read_globals
from inventory import read_rows
from linkmap import LinkMap
from pe import Pe
from standins import address_escape
from xbe import FUNCTIONS_CSV, ROOT, Xbe, retail_xbe_path, xdk_dir

DESCRIPTION = """Game build: compile every source in src/ with the checker's flags and link
them as one program, the way the game itself is built. The SDK's startup code
(mainCRTStartup, then main) enters the game's own main function (0x12190), and
the program links against the same SDK libraries as the checker, with no
stand-ins and no unresolved-symbol override. What it reports is what a
whole-game build still lacks: sources that fail to compile and symbols nothing
defines. docs/RECOMPILING.md explains the numbers."""

OUT = os.path.join(ROOT, 'build', 'game')
MAIN = '''/* the SDK's startup code calls main(); the game's own main function is 0x12190 */
void program_run();
extern "C" void __cdecl main(void) { program_run(); }
'''
UNRESOLVED = re.compile(r'unresolved external symbol (?:"([^"]+)" \(([^)]+)\)|(\S+))')


def tool(name, args, xdk):
    """Run cl or link once. Return (exit code, stdout followed by stderr)
    even for a nonzero exit code. A timeout propagates to the caller."""
    command, env = sdk_tools.sdk_tool_command(name, args, xdk)
    returncode, stdout, stderr = sdk_tools.run_once(command, ROOT, env)
    return returncode, stdout + stderr


def unresolved(text):
    """{symbol: its readable name} for each symbol the linker could not resolve."""
    out = {}
    for readable, mangled, plain in UNRESOLVED.findall(text):
        out[mangled or plain] = readable or plain
    return out


def inline_helpers(names):
    """Return C++ lines grouped by source path to keep out-of-line copies
    of marked functions. Match readable linker names by the function name
    alone, ignoring class qualifiers and parameter types."""
    wanted = set()
    for readable in names:
        m = re.search(r'(\w+(?:::\w+)?)\(', readable)
        if m:
            wanted.add(m.group(1).rpartition('::')[2])
    emit = {}
    for k, marker in enumerate(build.marked_sources(ROOT)):
        if marker.name.rpartition('::')[2] in wanted:
            line = address_escape(marker, f'game_build_copy_{k}')
            if line:
                emit.setdefault(marker.path, []).append(line)
    return emit


class GameBuild:
    """Compile the game and retry the link if inline helpers need external definitions."""

    def __init__(self, workers):
        self.workers = workers
        self.xdk = xdk_dir()
        self.obj_dir = os.path.join(OUT, 'obj')
        self.copies = os.path.join(OUT, 'copies')
        os.makedirs(self.obj_dir, exist_ok=True)
        os.makedirs(self.copies, exist_ok=True)
        with open(os.path.join(ROOT, 'config', 'files.json'), encoding='utf-8') as f:
            self.config = json.load(f)
        self.src = os.path.join(ROOT, 'src')
        self.newest_header = build.newest_header(build.header_paths(ROOT))
        self.includes = ['/DGAME_BUILD=1', '/I', os.path.join(ROOT, 'include'), '/I', self.src]
        self.failures = []
        self.objects = {}
        self.stub_objects = []
        self.entry_obj = os.path.join(self.obj_dir, 'game_main.obj')
        self.exe = os.path.join(OUT, 'game.exe')

    def compile_all(self, jobs):
        """Run lists of compiler arguments in parallel. For each failed job,
        keep the source path and the last 2,000 characters of diagnostics.
        Each job ends with the source path followed by its /Fo output option."""
        def run(args):
            rc, text = tool('CL.Exe', args, self.xdk)
            if rc:
                self.failures.append((args[-2], text[-2000:]))
        with ThreadPoolExecutor(max(1, self.workers)) as pool:
            list(pool.map(run, jobs))

    def source_job(self, name, emit_lines=None):
        """Return (object path, compiler arguments) for a filename under src/.
        The arguments are None for an up-to-date object. With emit_lines,
        always compile a wrapper that includes the source and adds those lines."""
        path = os.path.join(self.src, name)
        with open(path, encoding='utf-8') as f:
            flags = build.source_flags(build.file_flags(f.read(), name, self.config))
        stem = os.path.splitext(name)[0]
        if not emit_lines:
            obj = os.path.join(self.obj_dir, f'{stem}.obj')
            if not build.stale(obj, [path], self.newest_header):
                return obj, None
            return obj, ['/c', *flags, *self.includes, path, f'/Fo{obj}']
        # Taking each helper's address forces the compiler to emit a callable copy.
        wrapper, obj = os.path.join(self.copies, f'{stem}.cpp'), os.path.join(self.copies, f'{stem}.obj')
        with open(wrapper, 'w', encoding='utf-8') as f:
            f.write(f'#include "{build.tool_arg(path)}"\n#pragma auto_inline(off)\n'
                    + '\n'.join(emit_lines) + '\n')
        return obj, ['/c', *flags, *self.includes, wrapper, f'/Fo{obj}']

    def compile_sources(self, stubs):
        """Collect the objects for linking and compile stale sources, including
        src/stubs/ when requested. Always compile the generated main that
        connects the SDK startup code to program_run."""
        jobs = []
        for name in build.source_names(ROOT):
            self.objects[name], job = self.source_job(name)
            if job:
                jobs.append(job)
        if stubs:
            for name, path in build.stub_paths(ROOT):
                obj = os.path.join(self.obj_dir, build.stub_object(name))
                self.stub_objects.append(obj)
                if build.stale(obj, [path], self.newest_header):
                    jobs.append(['/c', *build.STUB_FLAGS, *self.includes, path, f'/Fo{obj}'])
        entry = os.path.join(OUT, 'game_main.cpp')
        with open(entry, 'w', encoding='utf-8') as f:
            f.write(MAIN)
        jobs.append(['/c', '/O2', '/Gr', entry, f'/Fo{self.entry_obj}'])
        total = len(self.objects) + len(self.stub_objects) + 1
        t = time.time()
        print(f'compiling {len(jobs)} of {total} objects, {self.workers} at a time', flush=True)
        self.compile_all(jobs)
        print(f'compiled in {time.time() - t:.0f}s, {len(self.failures)} failed', flush=True)

    def link(self, d3d):
        """Link the available objects with the supplied D3D object paths and
        SDK libraries. Save the linker output and return (exit code, unresolved symbols)."""
        response = os.path.join(OUT, 'link.rsp')
        objects = [*self.objects.values(), *self.stub_objects, self.entry_obj]
        build.write_response(response, (obj for obj in objects if os.path.exists(obj)))
        args = ['/LTCG', '/NODEFAULTLIB', '/ENTRY:mainCRTStartup', '/SUBSYSTEM:XBOX', '/FIXED:NO',
                '/MAP:' + os.path.join(OUT, 'game.map'), f'/OUT:{self.exe}', '@' + build.tool_arg(response),
                *d3d, *build.LIBRARIES]
        t = time.time()
        rc, text = tool('Link.Exe', args, self.xdk)
        with open(os.path.join(OUT, 'link.txt'), 'w', encoding='utf-8') as f:
            f.write(' '.join(args) + '\n' + text)
        print(f'link exit {rc} in {time.time() - t:.0f}s', flush=True)
        return rc, unresolved(text)

    def link_game(self):
        """Link once, then retry once if unresolved names match marked helpers.
        Substitute wrapper objects for the affected sources and return the
        final link's exit code and unresolved symbols."""
        d3d = build.d3d_objects(ROOT, self.xdk)
        if os.path.exists(self.exe):
            os.remove(self.exe)
        rc, missing = self.link(d3d)
        emit = inline_helpers(missing.values()) if missing else {}
        if not emit:
            return rc, missing
        print(f'keeping out-of-line copies of {sum(map(len, emit.values()))} inline helpers from {len(emit)} '
              'sources and linking again', flush=True)
        jobs = []
        for path, lines in sorted(emit.items()):
            name = path[len('src/'):]
            self.objects[name], job = self.source_job(name, lines)
            jobs.append(job)
        self.compile_all(jobs)
        return self.link(d3d)


def report_data(exe):
    """Compare linked globals and pointer targets with retail. Replace data.tsv
    only after the complete report has been written, then print its summary."""
    data = GameData(Pe(exe),
                    LinkMap.read(os.path.join(OUT, 'game.map')),
                    Xbe(retail_xbe_path()),
                    set(read_rows(FUNCTIONS_CSV)),
                    build.marked_sources(ROOT),
                    read_globals())
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        report = os.path.join(tmp, 'data.tsv')
        summary = data.write_report(report)
        os.replace(report, os.path.join(OUT, 'data.tsv'))
    print(summary)


def main():
    ap = argparse.ArgumentParser(description=DESCRIPTION)
    ap.add_argument('--stubs', action='store_true', help='also link src/stubs/')
    ap.add_argument('--data', action='store_true', help='compare linked global data with retail and write data.tsv')
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 1, help='compiles to run at once')
    args = ap.parse_args()
    game = GameBuild(args.jobs)
    game.compile_sources(args.stubs)
    rc, missing = game.link_game()
    failures = game.failures
    with open(os.path.join(OUT, 'unresolved.txt'), 'w', encoding='utf-8') as f:
        f.write(''.join(f'{readable}\n' for readable in sorted(missing.values())))
    with open(os.path.join(OUT, 'compile-failures.txt'), 'w', encoding='utf-8') as f:
        f.write(''.join(f'== {path}\n{text}\n' for path, text in failures))
    linked = rc == 0 and os.path.exists(game.exe)
    print(f'game build: {len(failures)} compile failure(s), {len(missing)} unresolved symbol(s), '
          f'{"links" if linked else "does not link"}{" (with src/stubs)" if args.stubs else ""}; '
          f'details in {os.path.relpath(OUT, ROOT)}')
    if args.data and linked:
        try:
            report_data(game.exe)
        except (OSError, ValueError) as e:
            print(f'game data: {e}', file=sys.stderr)
            return 1
    return 0 if linked and not failures else 1


if __name__ == '__main__':
    sys.exit(main())
