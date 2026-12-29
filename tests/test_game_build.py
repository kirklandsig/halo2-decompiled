"""Test game_build's linker diagnostics and handling of failed SDK commands.

Run pytest tests/test_game_build.py. The tests replace sdk_tools.run_once
so they can check failures and timeouts without running the linker.
"""
import re
import subprocess
from pathlib import Path

import pytest

import game_build
import sdk_tools
import source_tree
from game_build import unresolved

LINK = '''object_surface_lighting.obj : error LNK2001: unresolved external symbol "void __fastcall depth_range_apply_parameters(void)" (?depth_range_apply_parameters@@YIXXZ)
looping_sounds.obj : error LNK2001: unresolved external symbol "void __fastcall depth_range_apply_parameters(void)" (?depth_range_apply_parameters@@YIXXZ)
game_main.obj : error LNK2019: unresolved external symbol _external_routine@8 referenced in function "void __fastcall program_run(void)" (?program_run@@YIXXZ)
game.exe : fatal error LNK1120: 2 unresolved externals
'''


def test_unresolved_reads_quoted_and_plain_symbols():
    assert unresolved(LINK) == {
        '?depth_range_apply_parameters@@YIXXZ': 'void __fastcall depth_range_apply_parameters(void)',
        '_external_routine@8': '_external_routine@8',
    }


def test_unresolved_is_empty_for_a_clean_link():
    assert unresolved('') == {}


def test_tool_returns_failed_status_and_output(tmp_path, monkeypatch):
    calls = []

    def fake_once(command, cwd, env):
        calls.append(command)
        return 2, 'link output\n', 'link error\n'

    monkeypatch.setattr(sdk_tools, 'run_once', fake_once)
    assert game_build.tool('Link.Exe', [], str(tmp_path)) == (2, 'link output\nlink error\n')
    assert len(calls) == 1


def test_tool_propagates_timeout_without_retrying(tmp_path, monkeypatch):
    calls = []

    def fake_once(command, cwd, env):
        calls.append(command)
        raise subprocess.TimeoutExpired(command, sdk_tools.TOOL_TIMEOUT)

    monkeypatch.setattr(sdk_tools, 'run_once', fake_once)
    with pytest.raises(subprocess.TimeoutExpired):
        game_build.tool('Link.Exe', [], str(tmp_path))
    assert len(calls) == 1


def test_the_whole_game_build_finds_what_the_stand_ins_hide_from_it():
    """The whole-game build defines GAME_BUILD, so it skips CONSOLE_ONLY in src/stubs. The game's own source has to
    define such a value for it. Otherwise the link ends with an unresolved symbol, which no check of a function sees."""
    source = Path(game_build.ROOT, 'src')
    hidden = [name for path in sorted(source.glob('stubs/*.cpp'))
              for name in re.findall(r'^CONSOLE_ONLY\([^=\n]*?(\w+)\s*=', path.read_text(encoding='utf-8'), re.M)]
    assert hidden, 'src/stubs hides nothing any more: this test can go'
    game = '\n'.join(Path(game_build.ROOT, path).read_text(encoding='utf-8') for path in source_tree.sources())
    assert [name for name in hidden if not re.search(rf'PORT_ONLY\([^=\n]*\b{name}\s*=', game)] == []
