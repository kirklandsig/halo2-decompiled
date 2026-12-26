"""Run check.py on temporary source variants for flag_sweep and frame_probe.

Both commands check dirty before probing. They read the original source
with read_source and write variants inside a restore_source block.
The source keeps its line endings. A hard kill can bypass restoration.
"""
import os
import re
import subprocess
import sys
from contextlib import contextmanager

from xbe import ROOT

RESULT = re.compile(r'^(MATCH|DIFF)\s+(?P<va>[0-9a-f]{8})\b')
SCORE = re.compile(r'score (\d+)')


def dirty(path):
    """Return whether git status lists changes for path relative to ROOT."""
    done = subprocess.run(['git', 'status', '--porcelain', '--', path],
                          cwd=ROOT, capture_output=True, text=True)
    return bool(done.stdout.strip())


def read_source(path):
    with open(path, encoding='utf-8', newline='') as f:
        return f.read()


def write_source(path, text):
    with open(path, 'w', encoding='utf-8', newline='') as f:
        f.write(text)


@contextmanager
def restore_source(path, original):
    """Write the caller's original text back on leaving the block, even on an exception."""
    try:
        yield
    finally:
        write_source(path, original)


def run_check(targets, full, timeout):
    """Check the integer retail addresses in targets, using --fast unless full.
    Return stdout followed by stderr even when the checker exits with an
    error, or None if the check exceeds timeout seconds."""
    command = [sys.executable, os.path.join(ROOT, 'tools', 'check.py')]
    if not full:
        command.append('--fast')
    command.extend(f'{va:08x}' for va in targets)
    try:
        done = subprocess.run(command, capture_output=True, text=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        return None
    return done.stdout + done.stderr


def result_lines(output):
    """Yield (integer address, (status, score)) for each MATCH or DIFF line
    in checker order. A missing score counts as zero."""
    for line in output.splitlines():
        match = RESULT.match(line)
        if match:
            score = SCORE.search(line)
            yield int(match['va'], 16), (match[1], int(score[1]) if score else 0)


def failure(output, limit):
    """Return the first recognized compiler error, clipped to limit characters,
    or 'timed out' for None and 'no result' for other output."""
    if output is None:
        return 'timed out'
    for line in output.splitlines():
        if 'error C' in line or 'fatal error' in line or 'CL.Exe failed' in line:
            return line.strip()[:limit]
    return 'no result'


def progress(stream, label, message):
    """Flush each result immediately, using the probes' 44-character label column."""
    stream.write(f'{label:44}  {message}\n')
    stream.flush()
