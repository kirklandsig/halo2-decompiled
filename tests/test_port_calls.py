"""Test that the game's source also builds without the port.

Run pytest tests/test_port_calls.py. A few places in src/ ask the port something. The header that declares
such a function also has to answer in a program without the port, such as the one tools/game_build.py makes.
"""
import glob
import os
import re

from xbe import ROOT


def read_all(folder):
    texts = []
    for path in sorted(glob.glob(os.path.join(ROOT, folder, '*'))):
        if path.endswith(('.cpp', '.h')):
            with open(path, encoding='utf-8') as file:
                texts.append(file.read())
    return '\n'.join(texts)


def test_every_call_into_the_port_has_an_answer_without_it():
    called = set(re.findall(r'\b(port_\w+)\s*\(', read_all('src')))
    answered = set(re.findall(r'^inline [^\n(]*\b(port_\w+)\s*\(', read_all('include'), re.M))

    assert called, 'no call found: has the prefix changed?'
    assert called <= answered, f'no answer in include/ for a program without the port: {sorted(called - answered)}'
