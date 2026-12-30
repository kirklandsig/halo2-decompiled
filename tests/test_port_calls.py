"""Test the functions that the game's source and the port call of each other.

Run pytest tests/test_port_calls.py. A few places in src/ ask the port something. The header that declares
such a function also has to answer in a program without the port, such as the one tools/game_build.py makes.
And what a header declares for the PC version alone says how it is called.
"""
import os
import re

import source_tree
from xbe import ROOT


def read(path):
    with open(os.path.join(ROOT, path), encoding='utf-8') as file:
        return file.read()


def read_all(paths):
    return '\n'.join(map(read, paths))


def test_every_call_into_the_port_has_an_answer_without_it():
    called = set(re.findall(r'\b(port_\w+)\s*\(', read_all(source_tree.sources())))
    answered = set(re.findall(r'^inline [^\n(]*\b(port_\w+)\s*\(', read_all(source_tree.headers()), re.M))

    assert called, 'no call found: has the prefix changed?'
    assert called <= answered, f'no answer in include/ for a program without the port: {sorted(called - answered)}'


def port_only_declarations(text):
    """Return function declarations inside the header's #if GAME_BUILD block.
    A function can also have an inline definition in another branch.

    A line that begins with a tab continues the line before it. A name that begins with g_ is no function:
    it is a variable with constructor arguments, which looks the same.
    """
    text = re.sub(r'//[^\n]*|/\*.*?\*/', '', text, flags=re.S)
    found, open_blocks = [], []  # Each flag marks the first branch of an #if GAME_BUILD.
    for line in re.sub(r'\n(?=\t)', ' ', text).split('\n'):
        word = re.match(r'#\s*(ifdef|ifndef|if|else|elif|endif)\b', line)
        if not word:
            declares = re.match(r'(?!inline|static|typedef|return)\w[\w "*&]*[ *&](?!g_)\w+\([^{}]*\);', line)
            if declares and any(open_blocks):
                found.append(' '.join(line.split()))
        elif word[1] in ('if', 'ifdef', 'ifndef'):
            open_blocks.append(word[1] == 'if' and line[word.end():].strip() == 'GAME_BUILD')
        elif word[1] == 'endif':
            open_blocks.pop()
        else:
            open_blocks[-1] = False
    return found


def test_port_declarations_follow_nested_directives():
    text = """# if GAME_BUILD
#ifdef FEATURE
void enabled();
#else
void fallback();
#endif
#ifndef OTHER
void extra();
#endif
# else
void stub();
# endif
#ifdef GAME_BUILD
void defined_even_when_zero();
#endif
"""
    assert port_only_declarations(text) == ['void enabled();', 'void fallback();', 'void extra();']


def test_the_pc_versions_headers_say_how_each_function_is_called():
    """Check that each function declaration inside #if GAME_BUILD in a header names its calling convention.

    The game normally passes arguments in registers. A different compiler default can change
    the name the linker looks up or where the caller puts the arguments.
    """
    declared = []
    for path in source_tree.headers():
        declared += [(os.path.basename(path), function) for function in port_only_declarations(read(path))]

    assert len(declared) > 20, 'hardly a declaration found: has the form of the headers changed?'
    silent = [f'{name}: {function}' for name, function in declared
              if not re.search(r'\b__(?:fastcall|stdcall|cdecl)\b', function)]
    assert not silent, 'no calling convention: ' + '; '.join(silent)
