"""Build the checker image with python tools/build.py and print its map path.

Start with build() and BuildPlan. tools/check.py builds the sources with
generated stand-in callers and links build/halo2.exe and build/halo2.map.
Its --fast mode and the permuter pass selected paths in units to build a
reduced image that allows unresolved references.

object_file_ok validates compiled objects and d3d_objects extracts D3D8
members from the SDK. For source and marker scans see source_objects,
marked_sources, stub_sources and file_flags. load_parse_cache and
save_parse_cache let successive builds reuse the parsed source metadata.
"""
import argparse
import contextlib
import json
import os
import pickle
import re
import struct
import subprocess
import sys
import time
from concurrent.futures import FIRST_COMPLETED, ThreadPoolExecutor, wait

import build_lock
import linkmap
import source_tree
import standins
from inventory import read_rows
from sdk_tools import TOOL_TIMEOUT, run_tool, tool_arg
from source_tree import ROOT, xdk_dir
from standins import (outside_callees, scan, standard_constructors, standard_object,
                      standard_source, tu_source, vtable_classes)

FLAGS = re.compile(r'^\s*//\s*@flags\s+(.+?)\s*$')
FLAGS_LINES = 30
STUB_FLAGS = ['/Og', '/Oi', '/Ot', '/Oy', '/Ob2', '/Gs', '/GF', '/Gr']
SIZE_FLAGS = ['/O1', '/Ob0', '/Gr']


LIBRARIES = ['libcmt.lib', 'libcpmt.lib', 'xapilib.lib', 'xboxkrnl.lib', 'dsound.lib', 'xonlines.lib',
             'xvoice.lib', 'xnet.lib', 'd3d8ltcg.lib', 'xgraphicsltcg.lib', 'd3dx8.lib']
# Link these D3D members before the libraries, in retail order. Changing
# the order changes which calls in the push-buffer cycle use registers.
D3D_LIBRARY = 'd3d8ltcg.lib'
D3D_OBJECTS = ['d3ddev', 'state', 'vshader', 'd3dbase', 'present', 'clear', 'pshader', 'pusher', 'drawprim',
               'resource', 'surface', 'dxgcreate', 'floatmath', 'math', 'pixeljar', 'mpcore', 'mpintr', 'mpdac',
               'mpmode', 'lazy', 'shadersnapshot', 'mphal', 'pushres', 'debug', 'combiner']
# Hold these two d3d8ltcg.lib addresses in generated globals, as for a "standard"
# marker. Otherwise LTCG sees every caller, assumes 8-byte stack alignment on
# entry and adds padding to 0x14ac0, 0x14b60 and their callers.
# In retail neither function realigns the stack. Both take all arguments on
# the stack (`ret 4`, `ret 0x18`) even though all callers use LTCG.
# 0x14ac0 calls both functions. 0x289e0 reaches it with two different stack
# alignments, directly at +0x11c and through 0x14b60 at +0xed.
LIBRARY_OUTSIDE = [
    ('D3DDevice_SetViewport', 'void const *'),
    ('D3DDevice_Clear', 'unsigned long, void const *, unsigned long, unsigned long, float, unsigned long'),
]
D3D_FOLDER = 'd3d8ltcg'  # build/d3d8ltcg: the D3D_OBJECTS, extracted from the SDK (never committed)
EXE_NAME = 'halo2.exe'
MAP_NAME = 'halo2.map'
REDUCED_NAME = 'reduced'  # build(units=...): build/reduced.img, build/reduced.map, build/gen/entry_reduced.cpp
# /d2inlT sets the starting limit for the whole link. At this program size
# the compiler subtracts 10, giving an inlining limit of 71 (docs/INLINE_LIMIT.md).
INLINE_THRESHOLD = 81
# LTCG walks from entry depth first. The first function it reaches in a
# cycle keeps the declared convention. Visit these before file order so
# each cycle closes at the same function as in retail.
ENTRY_FIRST = [0x1fbac0, 0xbab40, 0xcbf60, 0x20d0c0, 0x25d020, 0x1d1260, 0xdbc80]
# Keep even reduced builds above the program size where the inlining limit drops by 10.
BALLAST_FUNCTIONS = 9000


def object_file_ok(path):
    """Check an SDK object for missing or truncated data, regardless of its age.
    For an anonymous /GL object, check the data size in its header. For an
    i386 COFF object, check the bounds of the sections and tables. Return
    False if the file cannot be read or fails these checks."""
    try:
        with open(path, 'rb') as obj_file:
            # The anonymous header is 32 bytes. The ordinary COFF header is 20.
            head, size = obj_file.read(32), os.fstat(obj_file.fileno()).st_size
            if len(head) < 20:
                return False
            signature, machine = struct.unpack_from('<I2xH', head)
            if signature == 0xFFFF0000:  # anonymous object signatures 0 and 0xffff
                # The SDK writes version 1 at offset 4, i386 (0x14C) at 6 and the data size at 28.
                return (len(head) == 32 and machine == 0x14C and struct.unpack_from('<H', head, 4)[0] == 1
                        and 0 < struct.unpack_from('<I', head, 28)[0] <= size - 32)
            # COFF has 40-byte section headers and 18-byte symbols. The string
            # table follows the symbols and starts with its own four-byte size.
            machine, sections, _, symbols_at, symbols, optional = struct.unpack_from('<HHIIIH', head)
            strings_at = symbols_at + 18 * symbols
            if machine != 0x14C or not sections or optional or 20 + 40 * sections > symbols_at or strings_at + 4 > size:
                return False
            table_end = 20 + 40 * sections
            obj_file.seek(20)
            for _ in range(sections):
                section = obj_file.read(40)
                if len(section) != 40:
                    return False
                length, raw, reloc, line, nrel, nline, flags = struct.unpack_from('<IIIIHHI', section, 16)
                # Uninitialized data has a logical size and no bytes on disk.
                if raw == 0 and flags & 0x80:
                    length = 0
                # Each relocation occupies 10 bytes and each line-number record occupies 6.
                for start, count in ((raw, length), (reloc, 10 * nrel), (line, 6 * nline)):
                    if count and (start < table_end or start + count > symbols_at):
                        return False
            obj_file.seek(strings_at)
            size_bytes = obj_file.read(4)
            return (len(size_bytes) == 4
                    and 4 <= struct.unpack('<I', size_bytes)[0] <= os.fstat(obj_file.fileno()).st_size - strings_at)
    except OSError:
        return False


def remove_if_present(path):
    with contextlib.suppress(FileNotFoundError):
        os.remove(path)


def compile_flags(flags):
    """Drop output overrides in source/config flags. The build supplies the destination."""
    result = []
    it = iter(flags)
    for flag in it:
        if flag.startswith(('/Fo', '-Fo')):
            if len(flag) == 3:  # A bare /Fo or -Fo takes the next argument as its path.
                next(it, None)
        else:
            result.append(flag)
    return result


def compile_object(obj, args, cwd, xdk, lease):
    """Compile to the build's chosen object path under the writer lease.
    Retry once on timeout or a successful exit with an incomplete object.
    Leave the .building marker for BuildPlan.compile_pending to clear."""
    args = [*args, '/Fo' + obj]
    open(obj + '.building', 'a').close()
    try:
        for attempt in (1, 2):
            remove_if_present(obj)
            try:
                run_tool('CL.Exe', args, cwd, xdk, lease=lease, retry_timeout=False, compiler_output=obj)
            except subprocess.TimeoutExpired:
                reason = f'timed out after {TOOL_TIMEOUT}s compiling {obj}'
            else:
                if object_file_ok(obj):
                    return
                reason = f'exited 0 without writing a whole {obj}'
            if attempt == 1:
                print(f'CL.Exe {reason}; compiling it once more', file=sys.stderr)
        raise SystemExit(f'CL.Exe {reason} (two attempts)')
    except BaseException:
        try:
            remove_if_present(obj)
        except OSError as exc:
            print(f'Could not remove incomplete {obj}: {exc}', file=sys.stderr)
        raise


def parallel_compile(pending, jobs, compile_one):
    """Run compile_one(*request) for each request in pending, with at most
    jobs outstanding. Check completed requests before submitting more.
    On failure, cancel queued work and wait for running compilers to finish."""
    requests = iter(pending)
    pool = ThreadPoolExecutor(jobs)
    try:
        active = set()
        while True:
            for _ in range(jobs - len(active)):
                request = next(requests, None)
                if request is None:
                    break
                active.add(pool.submit(compile_one, *request))
            if not active:
                return
            done, active = wait(active, return_when=FIRST_COMPLETED)
            for future in done:
                future.result()
    finally:
        pool.shutdown(wait=True, cancel_futures=True)


def d3d_objects(root, xdk, **tool_options):
    """Return the paths of the extracted D3D_OBJECTS in link order.
    Reuse build/d3d8ltcg when every object passes object_file_ok and
    extracted.txt matches the SDK library's name, size and modification time.
    Otherwise extract all the members again with the SDK's lib tool."""
    library = os.path.join(xdk, 'lib', D3D_LIBRARY)
    if not os.path.isfile(library):
        raise SystemExit(f'{library} not found: the build links {len(D3D_OBJECTS)} of its members as objects '
                         '(D3D_OBJECTS in tools/build.py). Set XDK_DIR to the xbox folder of Xbox SDK 5849.')
    folder = os.path.join(root, 'build', D3D_FOLDER)
    paths = [os.path.join(folder, f'{stem}.obj') for stem in D3D_OBJECTS]
    stat = os.stat(library)
    key, stamp = f'{D3D_LIBRARY} {stat.st_size} {stat.st_mtime_ns}\n', os.path.join(folder, 'extracted.txt')
    if os.path.exists(stamp) and all(map(object_file_ok, paths)):
        with open(stamp, encoding='utf-8') as f:
            if f.read() == key:
                return paths
    os.makedirs(folder, exist_ok=True)
    members = {}  # a member's file name: its paths in the library
    for line in filter(None, map(str.strip, run_tool(
            'Lib.Exe', ['/LIST', library], folder, xdk, **tool_options).splitlines())):
        members.setdefault(re.split(r'[\\/]', line)[-1].lower(), []).append(line)
    for stem, path in zip(D3D_OBJECTS, paths):
        found = members.get(f'{stem}.obj', [])
        if len(found) != 1:
            raise SystemExit(f'{library} has {"more than one member" if found else "no member"} named {stem}.obj, '
                             'which the build links as an object (D3D_OBJECTS in tools/build.py). Set XDK_DIR to '
                             'the xbox folder of Xbox SDK 5849.')
        remove_if_present(path + '.tmp')
        run_tool('Lib.Exe', [f'/EXTRACT:{found[0]}', f'/OUT:{path}.tmp', library], folder, xdk, **tool_options)
        os.replace(path + '.tmp', path)
    with open(stamp, 'w', encoding='utf-8') as f:
        f.write(key)
    return paths


def stale(target, sources, newest_header):
    if not os.path.exists(target):
        return True
    t = os.path.getmtime(target)
    return newest_header > t or any(os.path.getmtime(s) > t for s in sources)


def _needs_compile(obj, sources, newest_header):
    """Return True if obj needs compilation.

    Rebuild a missing object, one older than a source or newest_header,
    or one that fails object_file_ok. A .building marker also forces a
    rebuild because the previous build never confirmed success.
    """
    return os.path.exists(obj + '.building') or stale(obj, sources, newest_header) or not object_file_ok(obj)


def source_flags(flags):
    """Prepend the defaults for link-time code generation (/GL) and register
    arguments (/Gr). A source can override them with later flags such as /GL-."""
    return ['/GL', '/Gr', *flags]


def file_flags(text, name, config):
    """Return the compiler flags for one source file.

    Use the first // @flags line in the first 30 lines, then fall back
    to the file's entry in config/files.json or the default flags.
    """
    for line in text.splitlines()[:FLAGS_LINES]:
        m = FLAGS.match(line)
        if m:
            return m.group(1).split()
    return config.get('files', {}).get(name, config['default'])


def source_paths(root):
    """Return the paths of the game's sources, such as 'src/ai/ai.cpp', in link order.
    Follow the names in config/source_order.txt, then append unlisted files by name."""
    listed = os.path.join(root, 'config', 'source_order.txt')
    place = {}
    if os.path.exists(listed):
        lines = _read(listed, 'source order', lambda text: [n.strip() for n in text.splitlines()])
        place = {n: i for i, n in enumerate(n for n in lines if n and not n.startswith('#'))}
    return sorted(source_tree.sources(root), key=lambda path: place.get(os.path.basename(path), len(place)))


def in_tree(root, path):
    """Join root to a repository path such as 'src/ai/ai.cpp'."""
    return os.path.join(root, *path.split('/'))


def stem_of(path):
    """Return the file name without its extension, e.g. 'ai' for 'src/ai/ai.cpp'."""
    return os.path.splitext(os.path.basename(path))[0]


# path -> ((modification time, size), text or None, {what: parsed result})
# The permuter builds repeatedly in one process. _read reuses each parsed
# result until the file's modification time or size changes. A cache loaded
# from disk contains the parsed results without the source text.
_FILES = {}
_derived = False  # whether this process derived anything (save_parse_cache)


def _read(path, what=None, derive=None):
    """Return the file's text or, if what is set, the cached result of derive(text)."""
    stat = os.stat(path)
    key = (stat.st_mtime_ns, stat.st_size)
    entry = _FILES.get(path)
    if entry is None or entry[0] != key:
        entry = _FILES[path] = (key, None, {})
    if what is not None and what in entry[2]:
        return entry[2][what]
    if entry[1] is None:
        with open(path, encoding='utf-8') as f:
            entry = _FILES[path] = (key, f.read(), entry[2])
    if what is None:
        return entry[1]
    global _derived
    _derived = True
    entry[2][what] = derive(entry[1])
    return entry[2][what]


def _parse_version():
    """Return the timestamps and sizes of the modules that parse source metadata.

    standins uses linkmap to name compiler-generated thunks. A change in
    either module can invalidate cached marker names.
    """
    return tuple((stat.st_mtime_ns, stat.st_size)
                 for stat in map(os.stat, (__file__, standins.__file__, linkmap.__file__)))


def load_parse_cache(path):
    """Load parsed results saved by an earlier process with the same parser version.

    _read checks each file's size and modification time before reuse.
    Each tools/check.py --fast run starts a new process, so reusing these
    results saves about a second of parsing per check.
    """
    try:
        with open(path, 'rb') as f:
            version, files = pickle.load(f)
    except Exception:  # missing, or written by another version of Python
        return
    if version == _parse_version():
        for name, (key, derived) in files.items():
            _FILES.setdefault(name, (key, None, derived))


def save_parse_cache(path):
    """Save parsed results for load_parse_cache.

    Skip the write if the cache file exists and this process has computed
    no new results.
    """
    if not _derived and os.path.exists(path):
        return
    files = {name: (key, derived) for name, (key, _, derived) in _FILES.items() if derived}
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path + '.tmp', 'wb') as f:
        pickle.dump((_parse_version(), files), f)
    os.replace(path + '.tmp', path)


def marked_sources(root=ROOT):
    """Return the game's // @retail markers in link order.

    Skip // @stub markers because stubs need neither a check nor a stand-in.
    """
    marked = []
    for path in source_paths(root):
        found = _read(in_tree(root, path), 'scan', lambda text: scan(text, path))
        marked += [m for m in found if not m.stub]
    return marked


def stub_paths(root):
    folder = os.path.join(root, 'src', 'stubs')
    if os.path.isdir(folder):
        for name in sorted(n for n in os.listdir(folder) if n.endswith('.cpp')):
            yield name, os.path.join(folder, name)


def stub_object(name):
    return f'stubs_{stem_of(name)}.obj'


def stub_sources(root=ROOT):
    """Return all @stub markers in src/stubs/*.cpp in file order."""
    marked = []
    for name, path in stub_paths(root):
        found = _read(path, 'scan', lambda text: scan(text, f'src/stubs/{name}'))
        marked.extend(m for m in found if m.stub)
    return marked


def source_objects(root=ROOT):
    """Map linker object names to their source paths."""
    sources = source_paths(root)
    out = {f'{stem_of(path)}.obj': path for path in sources}
    out.update({standard_object(stem_of(path)): path for path in sources})
    out.update({stub_object(name): f'src/stubs/{name}' for name, _ in stub_paths(root)})
    return out


def library_outside(functions=LIBRARY_OUTSIDE):
    """Generate C++ declarations and globals that hold library function addresses."""
    out = []
    for k, (name, params) in enumerate(functions):
        out += [f'extern "C" void __stdcall {name}({params});',
                f'void *volatile standin_library_outside_{k} = (void *)&{name};']
    return out


def entry_source(decls, calls):
    """Return C++ source for the checker entry point, with declarations
    before entry() and calls to the stand-ins in the supplied order."""
    # no _fltused here: float code pulls __fltused from libcmt (fpinit.obj), and a second one clashes
    return ('/* generated by tools/build.py: the image entry point */\n' + '\n'.join(decls) +
            '\nextern "C" int entry(void)\n{\n' + '\n'.join(calls) + '\n\treturn 0;\n}\n')


def ballast_source(functions=BALLAST_FUNCTIONS):
    """Generate unused functions to increase the program size the inliner sees.

    This affects the inlining limit (see INLINE_THRESHOLD). The linker
    discards these functions because nothing calls them.
    """
    out = ['/* generated by tools/build.py: LTCG ballast, discarded by the linker */',
           'static volatile long ltcg_ballast_v[64];',
           '#define B1(k) ltcg_ballast_v[(k) & 63] = ltcg_ballast_v[((k) * 7) & 63] * ((k) + 3) + a;',
           '#define B4(k) B1(k) B1((k) + 1) B1((k) + 2) B1((k) + 3)',
           '#define B32(k) B4(k) B4((k) + 4) B4((k) + 8) B4((k) + 12) B4((k) + 16) B4((k) + 20) B4((k) + 24) '
           'B4((k) + 28)']
    out += [f'void ltcg_ballast_{k}(long a) {{ B32({k}) }}' for k in range(functions)]
    return '\n'.join(out) + '\n'


def tu_inputs(root, headers=None):
    """Collect the class and call information that tu_source needs across files.

    Scan the sources under root and either the supplied headers or all game
    headers. Return the declared class names, the classes with virtual
    members that declare no pure virtual members themselves, and the
    likely targets of calls from outside LTCG. outside_callees estimates
    these targets from each caller's owner and source path, so the set
    can include calls from LTCG libraries.
    """
    if headers is None:
        headers = header_paths(root)
    parsed = [in_tree(root, path) for path in source_paths(root)] + headers
    classes = set().union(*(_read(path, 'declared', standins.class_names) for path in parsed))
    bodies = (_read(path, 'class bodies', standins.class_bodies) for path in parsed)
    polymorphic = standins.polymorphic_classes(bodies)
    outside = outside_callees(read_rows(os.path.join(root, 'config', 'functions.csv')))
    return classes, polymorphic, outside


def link_arguments(exe, response, d3d, force=()):
    """Return linker arguments for exe and its adjacent map. Link the
    objects in the response file first, then the D3D members and libraries.
    Reduced builds pass ['/FORCE:UNRESOLVED'] in force.
    tools/matching/permute.py --batch also uses these arguments."""
    map_path = os.path.splitext(exe)[0] + '.map'
    return ['/LTCG', '/NODEFAULTLIB', '/ENTRY:entry', '/SUBSYSTEM:CONSOLE', '/MAP:' + map_path, '/MAPINFO:FIXUPS',
            '/FIXED:NO', *force, f'/OUT:{exe}', '@' + tool_arg(response), *d3d, *LIBRARIES]


def build(root=ROOT, xdk=None, units=None, image=None, include=(), jobs=1, reuse=False, timings=None):
    """Build the checker image and return the path to its map.

    root is the source tree and xdk is the SDK's xbox directory.
    With units=None, build the full image. Otherwise units selects sources
    by paths such as 'src/ai/foo.cpp' and 'src/stubs/bar.cpp' for a reduced link.
    image overrides build/halo2.exe or build/reduced.img. The map goes beside it.

    include names symbols to pull in with /INCLUDE, along with the library
    objects that define them. jobs limits parallel compiles. A value of 1
    or less compiles sequentially. Link order is independent of jobs.

    reuse allows a completed link to stand when <image>.inputs matches
    the linker arguments, included symbols and ordered object paths, sizes
    and modification times.
    If supplied, the timings dict receives compilation seconds ('compile'),
    the number of objects compiled ('compiled') and link seconds ('link',
    None when the image is reused)."""
    image = image or os.path.join(root, 'build', EXE_NAME if units is None else REDUCED_NAME + '.img')
    root = os.path.abspath(root)
    xdk = os.path.abspath(xdk or xdk_dir())
    if not os.path.exists(os.path.join(xdk, 'bin', 'vc71', 'CL.Exe')):
        raise SystemExit(f'Xbox SDK 5849 not found at {xdk}. Put its xbox folder at sdk/xbox, '
                         'or set XDK_DIR to it.')
    out = os.path.join(root, 'build')
    os.makedirs(out, exist_ok=True)
    with build_lock.writer(os.path.join(out, '.writer.lock')) as lease:
        _build(root, xdk, units, os.path.abspath(image), include, jobs, reuse, timings, lease)
    return os.path.splitext(image)[0] + '.map'


def _build(root, xdk, units, exe, include, jobs, reuse, timings, lease):
    # the map names an object by its file name alone, so a source must not share one with a D3D member
    clash = [path for path in source_paths(root) if stem_of(path).lower() in D3D_OBJECTS]
    if clash:
        raise SystemExit(f'{clash[0]} builds an object with the name of a {D3D_LIBRARY} member that the build '
                         'links as an object (D3D_OBJECTS in tools/build.py); rename the source.')
    d3d = d3d_objects(root, xdk, lease=lease)
    plan = BuildPlan(root, xdk, jobs, timings, lease)
    plan.sources(units)
    plan.stubs(units)
    plan.generated_objects(units)
    plan.compile_pending()
    incomplete = [path for path in [*plan.objects, *d3d] if not object_file_ok(path)]
    if incomplete:
        raise SystemExit(f'not linking: {len(incomplete)} object(s) missing or not whole, such as {incomplete[0]}; '
                         'build again to regenerate it')
    plan.link(units, exe, include, d3d, reuse)


def header_paths(root):
    return [in_tree(root, path) for path in source_tree.headers(root)]


def include_flags(root):
    """Return a compiler /I option for each game header and source folder."""
    return [word for folder in source_tree.include_folders(root) for word in ('/I', in_tree(root, folder))]


def newest_header(headers):
    return max((os.path.getmtime(path) for path in headers), default=0)


def write_response(path, objects, include=()):
    """Write quoted object paths and /INCLUDE: options to path.

    A response file preserves link order even when the paths exceed the
    command line limit.
    """
    with open(path, 'w', encoding='utf-8') as f:
        f.writelines(f'"{tool_arg(obj)}"\n' for obj in objects)
        f.writelines(f'/INCLUDE:{symbol}\n' for symbol in include)


def write_if_changed(path, text):
    if os.path.exists(path):
        with open(path, encoding='utf-8') as f:
            if f.read() == text:
                return
    with open(path, 'w', encoding='utf-8') as f:
        f.write(text)


class BuildPlan:
    """Keep all objects in link order and queue only those needing compilation.
    The build holds the tree's writer lease throughout. The link also takes
    a lease on the output image, which may lie outside this tree."""

    def __init__(self, root, xdk, jobs, timings, lease):
        self.root, self.xdk, self.jobs, self.lease = root, xdk, jobs, lease
        self.out = os.path.join(root, 'build')
        self.obj_dir = os.path.join(self.out, 'obj')
        self.gen = os.path.join(self.out, 'gen')
        os.makedirs(self.obj_dir, exist_ok=True)
        os.makedirs(self.gen, exist_ok=True)
        self.config_path = os.path.join(root, 'config', 'files.json')
        with open(self.config_path, encoding='utf-8') as f:
            self.config = json.load(f)
        headers = header_paths(root)
        self.newest = newest_header(headers)
        self.includes = include_flags(root)
        self.timings = {} if timings is None else timings
        self.timings.update(compile=0.0, compiled=0, link=None)
        self.pending = []
        self.markers = {}
        for marker in marked_sources(root):
            self.markers.setdefault(marker.path, []).append(marker)
        self.classes, self.polymorphic, self.outside = tu_inputs(root, headers)
        self.objects = []
        self.entry = []
        self.standard = []

    def compile_one(self, obj, args):
        compile_object(obj, args, self.root, self.xdk, self.lease)

    def compile_pending(self):
        started = time.perf_counter()
        if self.jobs > 1:
            parallel_compile(self.pending, self.jobs, self.compile_one)
        # Only the parent confirms each success, after joining any workers.
        for obj, args in self.pending:
            if self.jobs <= 1:
                self.compile_one(obj, args)
            remove_if_present(obj + '.building')
        self.timings['compile'] += time.perf_counter() - started
        self.timings['compiled'] += len(self.pending)
        self.pending.clear()

    def add(self, name, depends, args, *, headers=True):
        """Add an object to the link and queue it if _needs_compile says to rebuild.

        With headers=True, a newer .h file under include/ or src/ also
        triggers compilation. The header scan skips src/stubs/.
        """
        obj = os.path.join(self.obj_dir, name)
        if _needs_compile(obj, depends, self.newest if headers else 0):
            self.pending.append((obj, args))
        self.objects.append(obj)

    def sources(self, units):
        """Add the selected sources of the game. For a marked source, compile a
        generated translation unit that includes it and its stand-in callers.
        Keep both files as dependencies of the object."""
        for source_path in source_paths(self.root):
            if units is not None and source_path not in units:
                continue
            path = in_tree(self.root, source_path)
            stem = stem_of(path)
            text = _read(path)
            flags = file_flags(text, os.path.basename(path), self.config)
            marked = self.markers.get(source_path)
            compiled, depends = path, [path, self.config_path]
            if marked:
                compiled = os.path.join(self.gen, f'{stem}_tu.cpp')
                source = tu_source(os.path.abspath(path), marked, stem, self.classes, self.polymorphic,
                                   self.outside, keep_results='/GL-' in flags)
                write_if_changed(compiled, source)
                depends.append(compiled)
                self.add_callers(stem, marked)
                if standard_constructors(marked):
                    self.standard.append((stem, standard_source(text, marked, stem, self.classes)))
            self.add(stem + '.obj', depends, ['/c', *compile_flags(source_flags(flags)), *self.includes, compiled])

    def add_callers(self, stem, marked):
        """Record each stand-in's name and priority for entry(). The stable
        sort in generated_objects preserves source order among equal priorities."""
        for index, marker in standins.callers(marked):
            order = ENTRY_FIRST.index(marker.retail) if marker.retail in ENTRY_FIRST else len(ENTRY_FIRST)
            self.entry.append((order, standins.caller_name(stem, index)))
        for index in range(len(vtable_classes(marked, self.polymorphic))):
            self.entry.append((len(ENTRY_FIRST), standins.vtable_caller_name(stem, index)))

    def stubs(self, units):
        # STUB_FLAGS spells out the optimizations without /Gy so the linker
        # keeps identical stub bodies at distinct addresses.
        for name, path in stub_paths(self.root):
            if units is None or f'src/stubs/{name}' in units:
                self.add(stub_object(name), [path], ['/c', *STUB_FLAGS, *self.includes, path])

    def generated_objects(self, units):
        # Non-LTCG constructor callers belong after the stubs.
        for stem, text in self.standard:
            generated = os.path.join(self.gen, f'{stem}_standard.cpp')
            write_if_changed(generated, text)
            self.add(standard_object(stem), [generated], ['/c', *STUB_FLAGS, *self.includes, generated])

        ballast = os.path.join(self.gen, 'ltcg_ballast.cpp')
        write_if_changed(ballast, ballast_source())
        self.add('ltcg_ballast.obj', [ballast], ['/c', '/GL', '/O2', '/Gr', f'/d2inlT{INLINE_THRESHOLD}', ballast],
                 headers=False)

        entry_name = 'entry' if units is None else f'entry_{REDUCED_NAME}'
        entry = os.path.join(self.gen, entry_name + '.cpp')
        callers = [name for _, name in sorted(self.entry, key=lambda item: item[0])]
        declarations = [f'void {name}(void);' for name in callers]
        calls = [f'\t{name}();' for name in callers]
        write_if_changed(entry, entry_source([*declarations, *library_outside()], calls))
        self.add(entry_name + '.obj', [entry], ['/c', '/GL', *SIZE_FLAGS, entry])

    def link(self, units, exe, include, d3d, reuse):
        if units is None:
            response, force = os.path.join(self.out, 'link_objects.rsp'), []
        else:
            response, force = os.path.join(self.out, f'link_{REDUCED_NAME}.rsp'), ['/FORCE:UNRESOLVED']
        os.makedirs(os.path.dirname(exe), exist_ok=True)
        write_response(response, self.objects, include)
        link = link_arguments(exe, response, d3d, force)
        with build_lock.writer(exe + '.lock') as image_lease:
            stamp = exe + '.inputs'
            if reuse:
                inputs = link_inputs(link, include, self.objects + d3d)
                if current_image(exe, stamp, inputs):
                    return
            open(exe + '.building', 'a').close()
            remove_if_present(stamp)
            started = time.perf_counter()
            run_tool('Link.Exe', link, self.root, self.xdk, lease=image_lease, input_lease=self.lease)
            self.timings['link'] = time.perf_counter() - started
            if reuse:
                with open(stamp, 'w', encoding='utf-8') as f:
                    f.write(inputs)
            remove_if_present(exe + '.building')


def link_inputs(link, include, objects):
    lines = [*link, *include]
    for obj in objects:
        stat = os.stat(obj)
        lines.append(f'{obj} {stat.st_mtime_ns} {stat.st_size}')
    return ''.join(f'{line}\n' for line in lines)


def current_image(exe, stamp, inputs):
    map_path = os.path.splitext(exe)[0] + '.map'
    if os.path.exists(exe + '.building') or not all(map(os.path.exists, (exe, map_path, stamp))):
        return False
    with open(stamp, encoding='utf-8') as f:
        return f.read() == inputs


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description='Build the checker image with Xbox SDK 5849 and print the linker map path.')
    ap.parse_args()
    print(build())
