"""Check how build.build compiles, validates and reuses objects before linking.

fake_tree builds a source tree and FakeTools records compiler and linker calls.
test_immediate_restart_keeps_abandoned_writer_out_of_the_new_build checks
that a restart waits for the previous compiler or linker to finish.
"""

import os
import shutil
import struct
import subprocess
import threading
import time
from pathlib import Path

import pytest

import build
import sdk_tools
from build import file_flags, source_flags, stub_sources
from matching.permute import scoring
from source_samples import SOURCE, STUBS


def test_build_reports_missing_sdk(tmp_path):
    with pytest.raises(SystemExit) as e:
        build.build(root=str(tmp_path), xdk=str(tmp_path / 'nowhere'))
    message = str(e.value)
    assert str(tmp_path / 'nowhere') in message and 'XDK_DIR' in message


def test_every_source_gets_ltcg_and_register_calls():
    assert source_flags(['/O1']) == ['/GL', '/Gr', '/O1']
    assert source_flags([])[:2] == ['/GL', '/Gr']


CONFIG = {'default': ['/O2', '/Gr'], 'files': {'old.cpp': ['/O1', '/Gr']}}


def test_flags_line_in_the_source_wins():
    text = '/* a file */\n// @flags /O1 /Gr\n#include "x.h"\n'
    assert file_flags(text, 'old.cpp', CONFIG) == ['/O1', '/Gr']
    assert file_flags('// @flags /O2 /Ob1 /Gr\n', 'new.cpp', CONFIG) == ['/O2', '/Ob1', '/Gr']


def test_flags_fall_back_to_files_json_then_default():
    assert file_flags('int x;\n', 'old.cpp', CONFIG) == ['/O1', '/Gr']
    assert file_flags('int x;\n', 'new.cpp', CONFIG) == ['/O2', '/Gr']
    assert file_flags('int x;\n', 'new.cpp', {'default': ['/O2']}) == ['/O2']


def test_flags_line_after_the_first_thirty_lines_is_ignored():
    text = '\n' * 30 + '// @flags /O1\n'
    assert file_flags(text, 'new.cpp', CONFIG) == ['/O2', '/Gr']


def test_stub_sources_reads_only_the_stubs_folder(tmp_path):
    (tmp_path / 'src' / 'stubs').mkdir(parents=True)
    (tmp_path / 'src' / 'stubs' / 'physlib.cpp').write_text(STUBS)
    (tmp_path / 'src' / 'sample.cpp').write_text(SOURCE)
    assert [m.name for m in stub_sources(str(tmp_path))] == ['physlib_vector4_length']
    assert [m.name for m in build.marked_sources(str(tmp_path))][0] == 'crc32_add_bytes'
    assert all(not m.stub for m in build.marked_sources(str(tmp_path)))


def test_markers_are_read_again_when_a_source_changes(tmp_path):
    (tmp_path / 'src').mkdir()
    source = tmp_path / 'src' / 'sample.cpp'
    source.write_text(SOURCE)
    assert [m.retail for m in build.marked_sources(str(tmp_path))] == [0x163ba0, 0x163c00, 0x259d0]
    source.write_text(SOURCE.replace('0x163c00', '0x163c10'))
    stat = source.stat()
    # The edit leaves the file size unchanged. Advance the modification time by one second
    # so the parse cache sees a different key.
    os.utime(source, ns=(stat.st_atime_ns, stat.st_mtime_ns + 10 ** 9))
    assert [m.retail for m in build.marked_sources(str(tmp_path))] == [0x163ba0, 0x163c10, 0x259d0]


def test_source_objects_name_objects_as_the_build_does(tmp_path):
    (tmp_path / 'src' / 'stubs').mkdir(parents=True)
    (tmp_path / 'src' / 'math').mkdir()
    (tmp_path / 'src' / 'math' / 'sample.cpp').write_text(SOURCE)
    (tmp_path / 'src' / 'stubs' / 'physlib.cpp').write_text(STUBS)
    assert build.source_objects(str(tmp_path)) == {
        'sample.obj': 'src/math/sample.cpp', 'standard_sample.obj': 'src/math/sample.cpp',
        'stubs_physlib.obj': 'src/stubs/physlib.cpp'}


def test_entry_source_leaves_fltused_to_libcmt():
    text = build.entry_source(['void standin_a_0(void);'], ['	standin_a_0();'])
    assert 'fltused' not in text
    assert 'standin_a_0();' in text and 'int entry(void)' in text


def test_ballast_source_is_unreferenced_code_only():
    text = build.ballast_source(3)
    assert [line.split('(')[0] for line in text.splitlines() if line.startswith('void ')] == [
        'void ltcg_ballast_0', 'void ltcg_ballast_1', 'void ltcg_ballast_2']
    # The ballast adds code for the inliner to consider. The linker can discard
    # the functions and their private array because nothing needs them.
    assert 'static volatile long ltcg_ballast_v[64];' in text
    assert 'ltcg_ballast_0(' not in text.replace('void ltcg_ballast_0(', '')
    assert '&ltcg' not in text and 'pragma' not in text


def fake_lib_tool(monkeypatch, members):
    """Simulate the SDK's Lib.Exe and record the first argument of each call.

    Replace build.run_tool and return the list of recorded arguments.
    /LIST returns the supplied member names. /EXTRACT writes a COFF object
    followed by the member name so the test can identify what was extracted.
    """
    runs = []

    def run_tool(tool, args, cwd, xdk):
        runs.append(args[0])
        if args[0] == '/LIST':
            return ''.join(f'{m}\n' for m in members)
        with open(args[1][len('/OUT:'):], 'wb') as f:
            f.write(COFF + args[0][len('/EXTRACT:'):].encode())
        return ''
    monkeypatch.setattr(build, 'run_tool', run_tool)
    return runs


def test_d3d_objects_are_extracted_in_order_once_per_library(tmp_path, monkeypatch):
    assert len(build.D3D_OBJECTS) == len(set(build.D3D_OBJECTS)) == 25
    xdk = tmp_path / 'xdk'
    (xdk / 'lib').mkdir(parents=True)
    library = xdk / 'lib' / 'd3d8ltcg.lib'
    library.write_bytes(b'library')
    runs = fake_lib_tool(monkeypatch, [f'obj\\i386\\{stem}.obj' for stem in ['texture', *reversed(build.D3D_OBJECTS)]])
    paths = build.d3d_objects(str(tmp_path), str(xdk))
    assert paths == [str(tmp_path / 'build' / 'd3d8ltcg' / f'{stem}.obj') for stem in build.D3D_OBJECTS]
    assert Path(paths[0]).read_bytes() == COFF + b'obj\\i386\\d3ddev.obj' and len(runs) == 26
    # Each extraction takes one /LIST and 25 /EXTRACT calls. Reuse takes none.
    assert build.d3d_objects(str(tmp_path), str(xdk)) == paths and len(runs) == 26
    Path(paths[-1]).write_bytes(COFF[:-1])
    assert build.d3d_objects(str(tmp_path), str(xdk)) == paths
    assert all(map(build.object_file_ok, paths)) and len(runs) == 52
    stat = library.stat()
    # Advance the modification time by one second to invalidate the extraction stamp.
    os.utime(library, ns=(stat.st_atime_ns, stat.st_mtime_ns + 10 ** 9))
    build.d3d_objects(str(tmp_path), str(xdk))
    assert len(runs) == 78


def test_d3d_objects_need_the_library_and_every_member(tmp_path, monkeypatch):
    xdk = tmp_path / 'xdk'
    with pytest.raises(SystemExit, match='d3d8ltcg.lib not found'):
        build.d3d_objects(str(tmp_path), str(xdk))
    (xdk / 'lib').mkdir(parents=True)
    (xdk / 'lib' / 'd3d8ltcg.lib').write_bytes(b'library')
    fake_lib_tool(monkeypatch, [f'obj\\i386\\{stem}.obj' for stem in build.D3D_OBJECTS if stem != 'pusher'])
    with pytest.raises(SystemExit, match='no member named pusher.obj'):
        build.d3d_objects(str(tmp_path), str(xdk))


def test_build_refuses_a_source_named_like_a_d3d_member(tmp_path):
    (tmp_path / 'xdk' / 'bin' / 'vc71').mkdir(parents=True)
    (tmp_path / 'xdk' / 'bin' / 'vc71' / 'CL.Exe').write_bytes(b'')
    (tmp_path / 'src').mkdir()
    (tmp_path / 'src' / 'pusher.cpp').write_text('')
    with pytest.raises(SystemExit, match='src/pusher.cpp'):
        build.build(root=str(tmp_path), xdk=str(tmp_path / 'xdk'))


# ------------------------------------------- objects and parallel builds

# Minimal objects for object_file_ok. Both use the i386 machine code 0x14C.
# COFF has a 20-byte header and one 40-byte section header. With no symbols,
# the string table starts at byte 60 and holds only its 4-byte length.
# The anonymous /GL object has a 32-byte header followed by 8 data bytes.
COFF = struct.pack('<HHIIIHH', 0x14C, 1, 0, 60, 0, 0, 0) + bytes(40) + struct.pack('<I', 4)
ANON = struct.pack('<HHHHI16sI', 0, 0xFFFF, 1, 0x14C, 0, bytes(16), 8) + bytes(8)
SOURCES = ['a', 'b', 'c', 'd', 'e', 'f']


def test_whole_objects_pass_and_empty_cut_or_foreign_ones_do_not(tmp_path):
    cases = {'coff': (COFF, True), 'anon': (ANON, True), 'coff_cut': (COFF[:-1], False),
             'anon_cut': (ANON[:-1], False), 'header_only': (COFF[:20], False), 'empty': (b'', False),
             'text': (b'error C2143: syntax error : missing ;', False),
             'x64': (struct.pack('<H', 0x8664) + COFF[2:], False)}
    for name, (data, whole) in cases.items():
        (tmp_path / f'{name}.obj').write_bytes(data)
        assert build.object_file_ok(str(tmp_path / f'{name}.obj')) == whole, name
    assert not build.object_file_ok(str(tmp_path / 'missing.obj'))


def fake_tree(tmp_path, monkeypatch, sources=SOURCES):
    """Create a .cpp file per source stem and one stub. Disable D3D extraction
    and return the source root and SDK directory as strings for build().
    """
    root = tmp_path / 'tree'
    (root / 'src' / 'stubs').mkdir(parents=True)
    for stem in sources:
        (root / 'src' / f'{stem}.cpp').write_text(f'int {stem};\n')
    (root / 'src' / 'stubs' / 's.cpp').write_text('int s;\n')
    (root / 'config').mkdir()
    (root / 'config' / 'files.json').write_text('{"default": ["/O2"], "files": {}}')
    xdk = tmp_path / 'xdk'
    (xdk / 'bin' / 'vc71').mkdir(parents=True)
    (xdk / 'bin' / 'vc71' / 'CL.Exe').write_bytes(b'')
    monkeypatch.setattr(build, 'd3d_objects', lambda root, xdk, **opts: [])
    return str(root), str(xdk)


class FakeTools:
    """Replace build.run_tool and record compile starts, finishes and links.

    For each compile, write(object_name, attempt) supplies the bytes for the
    /Fo path. Attempts start at one for each object. The callback can delay
    the compile, raise an error or return None to leave the output untouched.
    Each entry in links holds the linker arguments and response file lines.
    """

    def __init__(self, monkeypatch, write=lambda name, attempt: COFF):
        self.write, self.compiled, self.finished, self.links = write, [], [], []
        self.lock = threading.Lock()
        monkeypatch.setattr(build, 'run_tool', self.run)

    def run(self, tool, args, cwd, xdk, **options):
        if tool == 'Link.Exe':
            with open(os.path.join(cwd, 'build', 'link_objects.rsp')) as f:
                self.links.append((args, f.read().splitlines()))
            return ''
        obj = next(a[len('/Fo'):] for a in args if a.startswith('/Fo'))
        name = os.path.basename(obj)
        with self.lock:
            self.compiled.append(name)
            attempt = self.compiled.count(name)
        data = self.write(name, attempt)
        if data is not None:
            with open(obj, 'wb') as f:
                f.write(data)
        with self.lock:
            self.finished.append(name)
        return ''


def linked_names(link):
    """Return the object file names in order from one entry in FakeTools.links."""
    return [line.strip('"').replace('\\', '/').rsplit('/', 1)[-1] for line in link[1]]


def test_parallel_compiles_link_the_objects_in_the_order_of_a_sequential_build(tmp_path, monkeypatch):
    root, xdk = fake_tree(tmp_path, monkeypatch)

    def write(name, attempt):  # the earlier a source, the longer it takes: workers finish out of order
        stem = name[:-len('.obj')]
        time.sleep(0.04 * (len(SOURCES) - SOURCES.index(stem)) if stem in SOURCES else 0)
        return COFF

    tools = FakeTools(monkeypatch, write)
    build.build(root, xdk)
    sequential, compiled = tools.links[-1], sorted(tools.compiled)
    assert tools.finished == tools.compiled  # one at a time: in source order
    for jobs in (2, 4, 8):
        shutil.rmtree(os.path.join(root, 'build', 'obj'))
        tools.compiled.clear()
        tools.finished.clear()
        build.build(root, xdk, jobs=jobs)
        assert tools.finished != tools.compiled  # finished out of order ...
        assert sorted(tools.compiled) == compiled
        assert tools.links[-1] == sequential  # ... and linked in order all the same
    assert linked_names(sequential) == [*(f'{s}.obj' for s in SOURCES), 'stubs_s.obj', 'ltcg_ballast.obj', 'entry.obj']


def test_nonpositive_jobs_compile_sequentially(tmp_path, monkeypatch):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    tools = FakeTools(monkeypatch)
    for jobs in (0, -1):
        build.build(root, xdk, jobs=jobs)
    assert tools.finished == tools.compiled and len(tools.links) == 2


@pytest.mark.parametrize('jobs', [1, 3])
def test_a_compile_that_exits_0_without_a_whole_object_is_run_once_more(tmp_path, monkeypatch, capsys, jobs):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    first_outputs = {'c.obj': None, 'e.obj': COFF[:30]}
    tools = FakeTools(monkeypatch, lambda name, attempt: first_outputs.get(name) if attempt == 1 and
                      name in first_outputs else COFF)
    build.build(root, xdk, jobs=jobs)
    assert tools.compiled.count('c.obj') == tools.compiled.count('e.obj') == 2 and len(tools.links) == 1
    err = capsys.readouterr().err
    assert 'c.obj; compiling it once more' in err and 'e.obj; compiling it once more' in err


@pytest.mark.parametrize('jobs', [1, 3])
@pytest.mark.parametrize('output', [None, COFF[:30]])
def test_a_compile_that_never_writes_a_whole_object_stops_the_build_before_the_link(tmp_path, monkeypatch, jobs,
                                                                                    output):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    tools = FakeTools(monkeypatch, lambda name, attempt: output if name == 'c.obj' else COFF)
    with pytest.raises(SystemExit, match='exited 0 without writing a whole .*c.obj'):
        build.build(root, xdk, jobs=jobs)
    assert tools.compiled.count('c.obj') == 2 and not tools.links
    assert not os.path.exists(os.path.join(root, 'build', 'obj', 'c.obj'))


@pytest.mark.parametrize('jobs', [1, 3])
def test_a_failed_compile_removes_the_old_object_and_its_partial_one(tmp_path, monkeypatch, jobs):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    tools = FakeTools(monkeypatch)
    build.build(root, xdk)
    obj = os.path.join(root, 'build', 'obj', 'c.obj')
    source = os.path.join(root, 'src', 'c.cpp')
    later = os.path.getmtime(obj) + 10
    os.utime(source, (later, later))  # an edit
    seen = {}

    def write(name, attempt):
        if name != 'c.obj':
            return COFF
        seen['old object at the compile'] = os.path.exists(obj)
        with open(obj, 'wb') as f:
            f.write(COFF[:30])  # what a failing compiler left
        raise SystemExit('CL.Exe failed:\nc.cpp(1) : error C2143: syntax error')

    tools.write = write
    with pytest.raises(SystemExit, match='C2143'):
        build.build(root, xdk, jobs=jobs)
    assert seen == {'old object at the compile': False}
    assert not os.path.exists(obj) and len(tools.links) == 1  # only the first build linked


def test_an_interrupted_parallel_build_starts_no_more_compiles(tmp_path, monkeypatch):
    sources = [f's{k:02}' for k in range(20)]
    root, xdk = fake_tree(tmp_path, monkeypatch, sources)

    def write(name, attempt):
        if name == 's00.obj':
            raise KeyboardInterrupt
        time.sleep(0.2)
        return COFF

    tools = FakeTools(monkeypatch, write)
    with pytest.raises(KeyboardInterrupt):
        build.build(root, xdk, jobs=2)
    # Allow at most two batches of two starts before the interrupt stops submission.
    assert len(tools.compiled) <= 4 and not tools.links
    obj_dir = os.path.join(root, 'build', 'obj')
    assert all(build.object_file_ok(os.path.join(obj_dir, n)) for n in os.listdir(obj_dir) if n.endswith('.obj'))


def test_an_object_cut_short_is_compiled_again(tmp_path, monkeypatch):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    tools = FakeTools(monkeypatch)
    build.build(root, xdk)
    tools.compiled.clear()
    build.build(root, xdk)
    assert tools.compiled == []  # up to date
    with open(os.path.join(root, 'build', 'obj', 'b.obj'), 'wb') as f:
        f.write(COFF[:30])  # newer than its source, but not whole
    build.build(root, xdk)
    assert tools.compiled == ['b.obj']


def test_the_link_refuses_an_object_that_is_not_whole(tmp_path, monkeypatch):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    member = tmp_path / 'pusher.obj'
    member.write_bytes(ANON[:-1])
    monkeypatch.setattr(build, 'd3d_objects', lambda root, xdk, **opts: [str(member)])
    tools = FakeTools(monkeypatch)
    with pytest.raises(SystemExit, match='not linking: 1 object'):
        build.build(root, xdk)
    assert tools.compiled and not tools.links


def test_cleanup_uses_canonical_object_with_relative_root_and_source_output_flags(tmp_path, monkeypatch):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    monkeypatch.chdir(tmp_path)
    foreign = tmp_path / 'unrelated.obj'
    foreign.write_bytes(b'keep')
    (Path(root) / 'src/a.cpp').write_text('// @flags /O2 /Forelative.obj -Fo ' + str(foreign) + '\nint a;')
    tools = FakeTools(monkeypatch)
    def fail(name, attempt):
        if name == 'a.obj':
            raise SystemExit('original compiler error')
        return COFF
    tools.write = fail
    (tmp_path / 'relative.obj').write_bytes(b'caller')
    with pytest.raises(SystemExit, match='original compiler error'):
        build.build('tree', xdk)
    assert foreign.read_bytes() == b'keep'
    assert (tmp_path / 'relative.obj').read_bytes() == b'caller'
    assert not (Path(root) / 'build/obj/a.obj').exists()


def test_timeout_output_cannot_supply_a_later_empty_success(tmp_path, monkeypatch):
    obj = tmp_path / 'a.obj'
    launches = []
    def launch(*args, **opts):
        launches.append(obj.exists())
        if len(launches) == 1:
            obj.write_bytes(COFF)
            raise subprocess.TimeoutExpired('cl', 1)
        return 0, '', ''
    monkeypatch.setattr(sdk_tools, 'run_once', launch)
    with pytest.raises(SystemExit, match='two attempts'):
        build.compile_object(str(obj), [], str(tmp_path), str(tmp_path), None)
    assert launches == [False, False] and not obj.exists()


def test_cleanup_failure_preserves_compiler_error(tmp_path, monkeypatch):
    obj = tmp_path / 'a.obj'
    def fail(*args, **kwargs):
        obj.write_bytes(b'partial')
        raise SystemExit('primary diagnostic')
    remove = build.remove_if_present
    def locked(path):
        if obj.exists():
            raise PermissionError(path)
        remove(path)
    monkeypatch.setattr(build, 'run_tool', fail)
    monkeypatch.setattr(build, 'remove_if_present', locked)
    with pytest.raises(SystemExit, match='primary diagnostic'):
        build.compile_object(str(obj), [], str(tmp_path), str(tmp_path), None)


def test_impossible_object_bounds(tmp_path):
    obj = tmp_path / 'test.obj'
    # Reject a zero data size, a zero string table length, and symbol table
    # offsets that point into the header or beyond the file.
    for data in (ANON[:28] + bytes(4),
                 COFF[:-4] + bytes(4),
                 COFF[:8] + bytes(4) + COFF[12:],
                 COFF[:8] + struct.pack('<I', 0xffffffff) + COFF[12:]):
        obj.write_bytes(data)
        assert not build.object_file_ok(obj)


def test_later_worker_failure_does_not_refill_queue_behind_blocked_first(monkeypatch):
    release = threading.Event()
    seen = []
    original = build.ThreadPoolExecutor.shutdown
    def shutdown(pool, **options):
        release.set()  # the failure must be observed while the first job is still blocked
        return original(pool, **options)
    monkeypatch.setattr(build.ThreadPoolExecutor, 'shutdown', shutdown)
    def job(n):
        seen.append(n)
        if n == 0:
            assert release.wait(3)
        if n == 1:
            raise ValueError('later job')
    with pytest.raises(ValueError, match='later job'):
        build.parallel_compile([(i,) for i in range(20)], 2, job)
    assert sorted(seen) == [0, 1]


def test_interrupt_during_submission_joins_and_cancels(monkeypatch):
    events = []
    class Pool:
        def __init__(self, jobs):
            pass
        def submit(self, fn, *args):
            events.append('submit')
            if len(events) == 2:
                raise KeyboardInterrupt
            return object()
        def shutdown(self, **options):
            events.append(options)
    monkeypatch.setattr(build, 'ThreadPoolExecutor', Pool)
    with pytest.raises(KeyboardInterrupt):
        build.parallel_compile([(1,), (2,)], 2, lambda n: None)
    assert events == ['submit', 'submit', dict(wait=True, cancel_futures=True)]


def test_section_extent_and_short_read_are_refused(tmp_path, monkeypatch):
    obj = tmp_path / 'a.obj'
    data = bytearray(COFF)
    # At byte 36, give the section 40 bytes of raw data starting at byte 60,
    # where the symbol table is supposed to begin.
    struct.pack_into('<II', data, 36, 40, 60)
    obj.write_bytes(data)
    assert not build.object_file_ok(obj)
    obj.write_bytes(COFF)
    with obj.open('rb', buffering=0) as reader:
        # Simulate losing the four-byte string table length after the size check.
        class TruncatedDuringRead:
            def read(self, count):
                return reader.read(count) if count != 4 else b''
            fileno = reader.fileno
            seek = reader.seek
        import contextlib
        monkeypatch.setattr(build, 'open', lambda *args: contextlib.nullcontext(TruncatedDuringRead()), raising=False)
        assert not build.object_file_ok(obj)


def test_abandoned_link_disables_reuse(tmp_path, monkeypatch):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    tools = FakeTools(monkeypatch)
    build.build(root, xdk, reuse=True)
    image = Path(root) / 'build/halo2.exe'
    image.touch()
    image.with_suffix('.map').touch()
    build.build(root, xdk, reuse=True)
    assert len(tools.links) == 1
    Path(str(image) + '.building').touch()
    build.build(root, xdk, reuse=True)
    assert len(tools.links) == 2 and not Path(str(image) + '.building').exists()


def write_restart_driver(tmp_path):
    driver = tmp_path / 'driver.py'
    driver.write_text("""
import os, sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
import build
root, xdk, fake, run, delayed = sys.argv[2:]
build.d3d_objects = lambda *a, **kw: []
def command(tool, args, xdk):
    return [sys.executable, '-B', fake, root, run, delayed, tool, *args], os.environ.copy()
import sdk_tools
sdk_tools.sdk_tool_command = command
(Path(root) / (run + '-started')).touch()
build.build(root, xdk, reuse=True)
""")
    return driver


def write_delayed_sdk(tmp_path):
    fake = tmp_path / 'sdk.py'
    fake.write_text("""
import sys, time
from pathlib import Path
root, run, delayed, tool, *args = sys.argv[1:]
d = Path(root)
obj = d/'build/obj/a.obj'
if tool == 'CL.Exe':
    assert args[-1].startswith('/Fo')
    dest = Path(args[-1][len('/Fo'):])
    data = bytes.fromhex('COFF_HEX') + (d/'src/a.cpp').read_bytes()
else:
    dest = d/'build/halo2.exe'
    data = obj.read_bytes()
if tool == delayed and (tool == 'Link.Exe' or dest == obj):
    if run == 'old':
        (d/'ready').touch()
        deadline = time.monotonic() + 15
        while not (d/'release').exists():
            assert time.monotonic() < deadline
            time.sleep(.01)
    else:
        assert (d/'old-published').exists()
dest.write_bytes(data)
if tool == 'Link.Exe':
    dest.with_suffix('.map').write_text('map')
if run == 'old' and tool == delayed:
    (d/'old-published').touch()
""".replace("COFF_HEX", COFF.hex()))
    return fake


def await_file(path):
    deadline = time.monotonic() + 10
    while not path.exists():
        assert time.monotonic() < deadline, path
        time.sleep(.01)


def check_supervisor_locks(root_path, interrupted_tool):
    # Probe the live supervisor's lease before releasing its SDK stand-in.
    locks = [root_path/'build/.writer.lock']
    if interrupted_tool == 'Link.Exe':
        locks.append(root_path/'build/halo2.exe.lock')
    for lock in locks:
        if os.name == 'nt':
            import _winapi
            # The CRT's open() maps sharing violations to EACCES and can
            # discard the Win32 error code. Probe the open handle directly.
            with pytest.raises(PermissionError) as error:
                # Request GENERIC_READ (0x80000000) with all share modes (7),
                # OPEN_EXISTING (3) and FILE_ATTRIBUTE_NORMAL (0x80).
                # The supervisor's exclusive handle should still prevent the open.
                handle = _winapi.CreateFile(str(lock), 0x80000000, 7, 0, 3, 0x80, 0)
                _winapi.CloseHandle(handle)
            assert error.value.winerror == 32  # ERROR_SHARING_VIOLATION
        else:
            import fcntl
            with lock.open('rb') as probe, pytest.raises(BlockingIOError):
                fcntl.flock(probe, fcntl.LOCK_EX | fcntl.LOCK_NB)


@pytest.mark.parametrize('interrupted_tool', ['CL.Exe', 'Link.Exe'])
def test_immediate_restart_keeps_abandoned_writer_out_of_the_new_build(tmp_path, monkeypatch, interrupted_tool):
    """Check that a restarted build waits for the old writer and publishes fresh input.

    driver.py runs the build. sdk.py copies the source into the object and
    the object into the image. The selected tool signals ready after reading
    its input, then waits for release while the test kills the build driver
    and starts another build. The tool's supervisor stays alive.
    """
    import sys

    root, xdk = fake_tree(tmp_path, monkeypatch, sources=['a'])
    source = Path(root) / 'src/a.cpp'
    source.write_text('int first;')
    driver = write_restart_driver(tmp_path)
    fake = write_delayed_sdk(tmp_path)
    root_path = Path(root)

    def launch(run):
        return subprocess.Popen([sys.executable, '-B', str(driver), os.path.dirname(build.__file__), root,
                                 xdk, str(fake), run, interrupted_tool])

    old = launch('old')
    try:
        await_file(root_path/'ready')
        old.kill()
        assert old.wait(5) != 0
        check_supervisor_locks(root_path, interrupted_tool)
        source.write_text('int second;')
        new = launch('new')
        try:
            await_file(root_path/'new-started')
        finally:
            (root_path/'release').touch()
        assert new.wait(20) == 0
    finally:
        (root_path/'release').touch()
        if old.poll() is None:
            old.kill()
            old.wait(5)
    assert (root_path/'build/halo2.exe').read_bytes().endswith(b'int second;')
    assert not list((root_path/'build').rglob('*.building'))


def test_compiler_keeps_its_output_after_trailing_environment_flags(tmp_path, monkeypatch):
    obj = str(tmp_path / 'build output.obj')
    # CL reads _CL_ after the command line, so the build's /Fo must come last there too.
    original = '/O1 /Foforeign.obj'
    monkeypatch.setenv('_CL_', original)
    seen = []

    def launch(command, cwd, env):
        seen.append(env['_CL_'])
        Path(obj).write_bytes(COFF)
        return 0, '', ''

    monkeypatch.setattr(sdk_tools, 'run_once', launch)
    build.compile_object(obj, ['/c', 'a.cpp'], str(tmp_path), str(tmp_path), None)
    assert seen == [original + ' /Fo"' + build.tool_arg('/Fo' + obj)[3:] + '"']
    assert os.environ['_CL_'] == original


def test_build_returns_the_requested_relative_map_path(tmp_path, monkeypatch):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    monkeypatch.chdir(tmp_path)
    FakeTools(monkeypatch)
    assert build.build('tree', xdk) == os.path.join('tree', 'build', 'halo2.map')


def test_parallel_compile_bounds_submitted_futures_until_they_are_collected(monkeypatch):
    outstanding = set()
    collected = []
    workers = 3

    class CountingPool(build.ThreadPoolExecutor):
        def submit(self, fn, *args):
            assert len(outstanding) < workers
            future = super().submit(fn, *args)
            outstanding.add(future)
            return future

    wait = build.wait

    def collect(futures, return_when):
        assert futures == outstanding
        done, active = wait(futures, return_when=return_when)
        collected.extend(f.result() for f in done)
        outstanding.difference_update(done)
        return done, active

    monkeypatch.setattr(build, 'ThreadPoolExecutor', CountingPool)
    monkeypatch.setattr(build, 'wait', collect)
    build.parallel_compile([(n,) for n in range(20)], workers, lambda n: n)
    assert sorted(collected) == list(range(20))
    assert not outstanding


def test_permuter_scorer_builds_with_writer_leases_and_reuses_the_image(tmp_path, monkeypatch):
    root, xdk = fake_tree(tmp_path, monkeypatch, sources=['a', 'b'])
    tools = FakeTools(monkeypatch)
    # Use the real build path and writer leases with a synthetic SDK and a
    # caller-selected image outside the object root, as in a permuter run.
    scorer = scoring.Scorer.__new__(scoring.Scorer)
    scorer.root, scorer.xdk = root, xdk
    scorer.image = str(tmp_path / 'images' / 'permute.img')
    pair = str(tmp_path / 'images' / 'permute.map'), scorer.image

    def publish(tool, args, cwd, xdk, **kwargs):
        assert not kwargs['lease'].closed
        result = tools.run(tool, args, cwd, xdk, **kwargs)
        if tool == 'Link.Exe':
            assert not kwargs['input_lease'].closed
            assert kwargs['lease'] is not kwargs['input_lease']
            for path in pair:
                Path(path).write_bytes(b'linked')
        return result

    monkeypatch.setattr(build, 'run_tool', publish)
    assert scorer.build() == pair
    assert scorer.build() == pair
    assert len(tools.links) == 1 and {'a.obj', 'b.obj'} <= set(tools.compiled)


@pytest.mark.skipif(os.name != 'posix', reason='POSIX advisory locks')
def test_unsupported_flock_refuses_the_build_before_sdk_launch(tmp_path, monkeypatch):
    import errno
    import fcntl
    root, xdk = fake_tree(tmp_path, monkeypatch)
    tools = FakeTools(monkeypatch)
    def unsupported(file, flags):
        raise OSError(errno.ENOTSUP, 'filesystem does not support flock')
    monkeypatch.setattr(fcntl, 'flock', unsupported)
    with pytest.raises(OSError) as caught:
        build.build(root, xdk)
    assert caught.value.errno == errno.ENOTSUP and not tools.compiled and not tools.links


def test_parse_cache_round_trip(tmp_path, monkeypatch):
    """Check that a saved parse result is reused until the source changes.

    Clear the in-memory cache before loading the saved copy to simulate
    a new process.
    """
    source = tmp_path / 'a.cpp'
    source.write_text('// @retail 0x1000\nvoid f(void)\n{\n}\n')
    calls = []

    def derive(text):
        calls.append(text)
        return len(text)

    monkeypatch.setattr(build, '_FILES', {})
    assert build._read(str(source), 'size', derive) == len(source.read_text())
    build.save_parse_cache(str(tmp_path / 'cache' / 'parsed.pickle'))
    monkeypatch.setattr(build, '_FILES', {})
    build.load_parse_cache(str(tmp_path / 'cache' / 'parsed.pickle'))
    assert build._read(str(source), 'size', derive) == len(source.read_text()) and len(calls) == 1
    source.write_text('// changed\n')
    # Force a distinct modification time. Its direction is immaterial to the cache.
    os.utime(source, (5000, 5000))
    assert build._read(str(source), 'size', derive) == len('// changed\n') and len(calls) == 2
