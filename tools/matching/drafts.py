"""Find draft functions that the checker build leaves out.

ready.py and open_work.py call disabled_addresses() to exclude these drafts.

Run python tools/matching/drafts.py [--root src] to list their addresses.
"""
import argparse
import os
import re
import sys
from pathlib import Path

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from xbe import ROOT

DESCRIPTION = """List the addresses and source files of disabled drafts that
ready.py and open_work.py skip. The scan needs only the source tree, no SDK or retail XBE."""

MARKER = re.compile(r'^\s*//\s*(?:@retail|retail)\s+(0x[0-9a-fA-F]+)\b', re.IGNORECASE)
DISABLED_COMMENT = re.compile(r'//\s*disabled implementation for\s+(0x[0-9a-fA-F]+)', re.IGNORECASE)
# Recognize an unmarked function_<address> definition by its return type
# and opening brace. The signature can span several lines.
DEFINITION = re.compile(
    r'^[ \t]*(?!return\b)(?:[A-Za-z_]\w*[\s*&]+)+function_([0-9a-fA-F]+)\s*\([^;{}]*\)\s*(?:\r?\n[ \t]*)?\{',
    re.MULTILINE)
_CONDITIONAL = re.compile(r'^\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)$')
_COMMENT = re.compile(r'/\*.*?\*/|//.*$')


def _expression(text):
    """A conditional's expression without its trailing comment."""
    return _COMMENT.sub('', text).strip()


def disabled_lines(path):
    """Yield (line number, line) for source lines treated as disabled.

    Only 0 and GAME_BUILD count as false in #if and #elif. Each #elif
    tests its own expression. #else reverses the preceding branch.
    A disabled parent disables all its nested branches."""
    stack = []  # one bool per open conditional: is its current branch disabled?
    with open(path, encoding='utf-8', errors='replace') as fh:
        for number, line in enumerate(fh, 1):
            m = _CONDITIONAL.match(line)
            if m:
                word, rest = m.group(1), _expression(m.group(2))
                if word in ('if', 'ifdef', 'ifndef'):
                    parent = any(stack)
                    # tools/game_build.py defines GAME_BUILD, but the checker sees 0
                    zero = word == 'if' and rest in ('0', 'GAME_BUILD')
                    stack.append(parent or zero)
                elif word == 'elif':
                    if stack:
                        parent = any(stack[:-1])
                        stack[-1] = parent or rest in ('0', 'GAME_BUILD')
                elif word == 'else':
                    if stack:
                        parent = any(stack[:-1])
                        stack[-1] = parent or not stack[-1]
                elif stack:
                    stack.pop()
                continue
            if stack and stack[-1]:
                yield number, line


def disabled_addresses(root=os.path.join(ROOT, 'src')):
    """Map retail addresses to .cpp paths under root. Scan the lines from
    disabled_lines for retail markers, disabled implementation comments
    and function_<address> definitions."""
    found = {}
    for directory, _, names in os.walk(root):
        for name in sorted(names):
            if not name.endswith('.cpp'):
                continue
            path = os.path.join(directory, name)
            lines = list(disabled_lines(path))
            for _, line in lines:
                m = MARKER.match(line) or DISABLED_COMMENT.search(line)
                if m:
                    found[int(m.group(1), 16)] = path
            text = ''.join(line for _, line in lines)
            for m in DEFINITION.finditer(text):
                found[int(m.group(1), 16)] = path
    return found


def main(argv=None):
    ap = argparse.ArgumentParser(description=DESCRIPTION,
                                 epilog='For example, run python3 tools/matching/drafts.py --root src')
    ap.add_argument('--root', default=os.path.join(ROOT, 'src'),
                    help='source tree to scan (default: src)')
    args = ap.parse_args(argv)
    found = disabled_addresses(args.root)
    for va in sorted(found):
        print(f'0x{va:x} {found[va]}')
    print(f'{len(found)} disabled drafts', file=sys.stderr)
    return 0


if __name__ == '__main__':
    sys.exit(main())
