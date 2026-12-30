"""Pytest runs ltcg_probe on synthetic XBEs and checks its printed call and register counts.

These tests require neither the retail disc nor the SDK.
"""
import sys

from image_samples import OFF_RAW, build_xbe
from matching.ltcg_probe import main


def run_probe(path, code, monkeypatch, capsys):
    """Run ltcg_probe on a single .text section and return its output."""
    text = ('.text', 0x11000, len(code), OFF_RAW, len(code), code)
    build_xbe(path, sections=[text], libraries=())
    monkeypatch.setattr(sys, 'argv', ['tools/matching/ltcg_probe.py', str(path)])
    main()
    return capsys.readouterr().out


def test_no_direct_calls_prints_zero_percent(tmp_path, monkeypatch, capsys):
    # The indirect call through eax leaves the direct target set empty.
    out = run_probe(tmp_path / 'nocalls.xbe', bytes.fromhex('ffd0c3'), monkeypatch, capsys)
    assert 'direct call targets in .text: 0\n' in out
    assert 'reading eax/ebx/esi/edi at entry: 0 (0.0%)\n' in out


def test_direct_call_still_reports_a_register_argument(tmp_path, monkeypatch, capsys):
    # The call at 0x11000 lands at 0x11006, where mov eax, ebx reads ebx.
    out = run_probe(tmp_path / 'onecall.xbe', bytes.fromhex('e801000000908bc3c3'), monkeypatch, capsys)
    assert 'direct call targets in .text: 1\n' in out
    assert 'reading eax/ebx/esi/edi at entry: 1 (100.0%)\n' in out
    assert 'ebx: 1, e.g. 0x11006' in out
