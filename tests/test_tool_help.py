"""Public commands should explain themselves before looking for the SDK or the game."""
import os
import subprocess
import sys
from pathlib import Path

import pytest


def run_help(script, switch, tmp_path):
    path = Path(__file__).resolve().parents[1] / 'tools' / script
    env = dict(os.environ, XDK_DIR=str(tmp_path), RETAIL_XBE=str(tmp_path / 'absent.xbe'))
    result = subprocess.run([sys.executable, str(path), switch], cwd=tmp_path, env=env,
                            capture_output=True, text=True, check=True)
    assert not result.stderr
    usage, description, _ = result.stdout.split('\n\n', 2)
    assert path.name in usage and description.endswith('.')
    return ' '.join(result.stdout.split())


@pytest.mark.parametrize('script', [
    'build.py', 'disasm.py', 'functions.py', 'libsig.py', 'check.py',
    'matching/ready.py', 'matching/signature_scan.py', 'matching/steer_lint.py',
])
def test_help_prints_usage_and_a_complete_description(script, tmp_path):
    run_help(script, '--help', tmp_path)


@pytest.mark.parametrize('switch', ['-h', '--help'])
@pytest.mark.parametrize('script, result, needs', [
    ('inventory.py', 'counts by owner', 'XDK_DIR'),
    ('matching/drafts.py', 'addresses and source files', 'only the source tree'),
    ('matching/frame_probe.py', 'rank the variants', 'XDK_DIR'),
    ('matching/retail_inlines.py', 'ranked by', 'no SDK'),
    ('matching/ltcg_probe.py', 'Count direct call targets', 'no SDK'),
    ('matching/match.py', 'match counts', 'XDK_DIR'),
])
def test_help_explains_results_inputs_and_example(script, result, needs, switch, tmp_path):
    help_text = run_help(script, switch, tmp_path)
    assert result in help_text and needs in help_text and 'XBE' in help_text
    assert f'python3 tools/{script} ' in help_text
