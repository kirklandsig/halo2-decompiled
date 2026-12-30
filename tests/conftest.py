"""Pytest loads this file before collecting tests.

Add tools to the import path and provide fixtures for the retail executable,
the Xbox SDK, command-line checks and online scripts.
"""
import os
import sys
from pathlib import Path

import pytest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'tools'))

import xbe  # noqa: E402


@pytest.fixture
def retail_xbe():
    path = xbe.retail_xbe_path()
    if not os.path.exists(path):
        pytest.skip('retail XBE not present')
    return path


@pytest.fixture
def xdk_dir():
    path = xbe.xdk_dir()
    if not os.path.exists(os.path.join(path, 'bin', 'vc71', 'CL.Exe')):
        pytest.skip('Xbox SDK 5849 not present')
    return path


@pytest.fixture
def check_probe_status(monkeypatch):
    """Return a check for frame_probe or flag_sweep.

    Simulate Git reporting a modified source and check that the command
    exits. Then check that an empty status marks the source as clean.
    """
    def check(command):
        class Done:
            stdout = ' M src/x.cpp\n'

        monkeypatch.setattr(command.probes.subprocess, 'run', lambda *a, **k: Done())
        assert command.probes.dirty('src/x.cpp')
        monkeypatch.setattr(command, 'read_rows', lambda path: {0x1000: {'source': 'src/x.cpp'}})
        monkeypatch.setattr(sys, 'argv', [command.__file__, '1000'])
        with pytest.raises(SystemExit, match='has uncommitted changes'):
            command.main()
        Done.stdout = ''
        assert not command.probes.dirty('src/x.cpp')

    return check


@pytest.fixture
def lint_edit(tmp_path, monkeypatch, capsys):
    """Return a function that runs steer_lint on two source texts and reports its exit code and output."""
    from matching import steer_lint

    def run(before, after):
        old, new = tmp_path / 'old.cpp', tmp_path / 'new.cpp'
        old.write_text(before)
        new.write_text(after)
        monkeypatch.setattr(sys, 'argv', ['tools/matching/steer_lint.py', '--old', str(old), '--new', str(new)])
        with pytest.raises(SystemExit) as exit_:
            steer_lint.main()
        return exit_.value.code, capsys.readouterr().out

    return run


@pytest.fixture
def xiso_error(tmp_path, monkeypatch):
    """Return a function that checks for a clean exit without extraction and returns the error message."""
    import xiso_extract

    def run(iso, extract):
        out = tmp_path / 'out'
        argv = ['xiso_extract.py', str(iso)] + ([str(out)] if extract else [])
        monkeypatch.setattr(sys, 'argv', argv)
        with pytest.raises(SystemExit) as exc:
            xiso_extract.main()
        assert not out.exists()
        return exc.value.code

    return run


@pytest.fixture
def online_path(monkeypatch):
    """Let online scripts import their neighbors as they do when run from port/online."""
    monkeypatch.syspath_prepend(str(Path(__file__).resolve().parents[1] / "port" / "online"))
