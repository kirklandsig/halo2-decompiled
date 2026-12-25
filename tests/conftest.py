import os
import sys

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
    """Both source probes must reject edits before opening a dirty file."""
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
