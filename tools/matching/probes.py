"""Run check.py on temporary source variants for flag_sweep and frame_probe.

restore_source preserves the original line endings. A hard kill can bypass
cleanup, so both commands require a clean source before writing.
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
    try:
        yield
    finally:
        write_source(path, original)


def run_check(targets, full, timeout):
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
    """Yield addresses and (status, score) pairs in checker order."""
    for line in output.splitlines():
        match = RESULT.match(line)
        if match:
            score = SCORE.search(line)
            yield int(match['va'], 16), (match[1], int(score[1]) if score else 0)


def failure(output, limit):
    if output is None:
        return 'timed out'
    for line in output.splitlines():
        if 'error C' in line or 'fatal error' in line or 'CL.Exe failed' in line:
            return line.strip()[:limit]
    return 'no result'


def progress(stream, label, message):
    stream.write(f'{label:44}  {message}\n')
    stream.flush()
