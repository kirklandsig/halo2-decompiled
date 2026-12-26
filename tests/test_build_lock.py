"""Test SDK process supervision, output capture and exclusive build locks.

Run with pytest tests/test_build_lock.py. Python subprocesses stand in for
the SDK tools and their descendants.
"""
import os
import subprocess
import sys
import threading

import pytest

import build
import build_lock
import sdk_tools


def test_sdk_exit_while_descendant_still_has_both_output_handles(tmp_path):
    # Model a Wine service that inherits both output handles. The SDK must
    # return within four seconds even though the service can wait eight
    # seconds for the release file.
    release = tmp_path / 'release'
    service = ("import pathlib,sys,time; p=pathlib.Path(sys.argv[1]); "
               "end=time.monotonic()+8\nwhile not p.exists() and time.monotonic()<end: time.sleep(.02)")
    sdk = ("import subprocess,sys; subprocess.Popen([sys.executable,'-c',sys.argv[1],sys.argv[2]], "
           "stdout=sys.stdout, stderr=sys.stderr); print('tool output'); "
           "print('tool diagnostic',file=sys.stderr); sys.exit(7)")
    try:
        assert build_lock.run_once([sys.executable, '-c', sdk, service, str(release)], None, None, 4) == (
            7, 'tool output\n', 'tool diagnostic\n')
    finally:
        release.touch()


@pytest.mark.skipif(os.name != 'posix', reason='POSIX process groups')
@pytest.mark.parametrize('error', [PermissionError, ProcessLookupError])
def test_group_signal_race_preserves_diagnostic_and_reaps_tool(monkeypatch, error):
    # The tool outlives its 0.3-second deadline but exits on its own during
    # the extra wait allowed when the process group cannot be killed.
    def failed_signal(pid, sig):
        raise error()
    monkeypatch.setattr(os, 'killpg', failed_signal)
    with pytest.raises(subprocess.TimeoutExpired) as exc:
        build_lock.run_once([sys.executable, '-c', "import time; print('started',flush=True); time.sleep(.6)"],
                                  None, None, .3)
    assert exc.value.output == 'started\n'


@pytest.mark.parametrize('mode', ['success', 'error', 'timeout', 'missing'])
def test_sdk_capture_files_close_on_every_exit(tmp_path, monkeypatch, mode):
    captures = []
    temporary_file = build_lock.tempfile.TemporaryFile

    def capture(**kwargs):
        file = temporary_file(dir=tmp_path, **kwargs)
        captures.append(file)
        return file

    monkeypatch.setattr(build_lock.tempfile, 'TemporaryFile', capture)
    if mode == 'missing':
        with pytest.raises(FileNotFoundError):
            build_lock.run_once([str(tmp_path / 'no-such-tool')], None, None, 2)
    elif mode == 'timeout':
        with pytest.raises(subprocess.TimeoutExpired) as caught:
            build_lock.run_once([sys.executable, '-c', "import time; print('busy',flush=True); time.sleep(30)"],
                                      None, None, 1)
        assert caught.value.output == 'busy\n'
    else:
        code = 0 if mode == 'success' else 3
        assert build_lock.run_once([sys.executable, '-c', f'import sys;sys.exit({code})'], None, None, 5) == (
            code, '', '')
    assert len(captures) == 2 and all(file.closed for file in captures)
    assert list(tmp_path.iterdir()) == []


def test_supervisor_deadline_is_a_build_failure_without_retry(tmp_path, monkeypatch):
    # The supervisor may still hold the image lock when its reply times out.
    # Retrying the link could start a second writer on the same image.
    import io

    calls = []
    class Stuck:
        stdout = io.StringIO()

        def communicate(self, timeout):
            calls.append(timeout)
            raise subprocess.TimeoutExpired('stuck', timeout)

    monkeypatch.setattr(subprocess, 'Popen', lambda *args, **kw: Stuck())
    with (tmp_path / 'lease').open('w+b') as lease, pytest.raises(RuntimeError, match='did not confirm exit'):
        build.run_tool('Link.Exe', [], str(tmp_path), str(tmp_path), lease=lease)
    assert calls == [sdk_tools.TOOL_TIMEOUT + 2 * build_lock.STOP_TIMEOUT]


def test_waiting_writer_reports_contention_once(tmp_path):
    lock = str(tmp_path / 'writer.lock')
    script = ('import sys;sys.path.insert(0,sys.argv[1]);import build_lock;'
              'ctx=build_lock.writer(sys.argv[2]);ctx.__enter__();ctx.__exit__(None,None,None)')
    with build_lock.writer(lock):
        waiter = subprocess.Popen([sys.executable, '-B', '-c', script, os.path.dirname(build.__file__), lock],
                                  stderr=subprocess.PIPE, text=True)
        lines = []
        # Read in a separate thread so a missing diagnostic cannot leave the
        # parent holding the lock indefinitely while the child waits for it.
        ready = threading.Event()
        def first_line():
            lines.append(waiter.stderr.readline())
            ready.set()
        reader = threading.Thread(target=first_line, daemon=True)
        reader.start()
        observed = ready.wait(5) and waiter.poll() is None
    try:
        assert observed
        reader.join(5)
        assert waiter.wait(5) == 0
        assert lines == [f'waiting for another build on {lock}\n'] and waiter.stderr.read() == ''
    finally:
        if waiter.poll() is None:
            waiter.kill()
            waiter.wait(5)
        waiter.stderr.close()
