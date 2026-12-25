"""Check the command that loads the permute package."""
import subprocess
import sys
from pathlib import Path


def test_permute_launcher_finds_package(tmp_path):
    script = Path(__file__).resolve().parents[1] / 'tools' / 'matching' / 'permute.py'
    result = subprocess.run([sys.executable, str(script), '--help'], cwd=tmp_path,
                            capture_output=True, text=True, check=True)
    assert result.stdout.startswith('usage: permute.py ')
    assert '--check-mutations' in result.stdout
