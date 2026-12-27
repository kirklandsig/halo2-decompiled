"""Check the shared graphics test settings and the lines read from each program."""

from pathlib import Path

import pytest


@pytest.fixture
def pictures(monkeypatch, tmp_path):
    port = Path(__file__).resolve().parents[1] / "port"
    monkeypatch.syspath_prepend(str(port))
    monkeypatch.syspath_prepend(str(port / "graphics"))
    monkeypatch.setenv("HALO2_PORT_ROOT", str(tmp_path))
    import picture_tests
    return picture_tests


def test_picture_modes_start_with_fresh_settings(pictures, monkeypatch):
    monkeypatch.setenv("HALO2_PORT_GRAPHICS_CHECK", "1")
    monkeypatch.setenv("HALO2_PORT_VULKAN_DEVICE", "selected")
    headless = pictures.picture_environment("headless")
    vulkan = pictures.picture_environment("vulkan")
    checked = pictures.picture_environment("vulkan-check")
    assert "HALO2_PORT_GRAPHICS" not in headless
    assert "HALO2_PORT_VULKAN_DEVICE" not in headless
    assert "HALO2_PORT_GRAPHICS_CHECK" not in headless
    assert headless["HALO2_PORT_RASTER_THREADS"] == "4"
    assert vulkan == dict(headless, HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_VULKAN_DEVICE="selected")
    assert checked == dict(vulkan, HALO2_PORT_GRAPHICS_CHECK="1")
    monkeypatch.delenv("HALO2_PORT_VULKAN_DEVICE")
    assert pictures.picture_environment("vulkan")["HALO2_PORT_VULKAN_DEVICE"] == pictures.SOFTWARE_VULKAN_DEVICE


def test_missing_picture_reports(pictures):
    lines = ["stderr: backend vulkan", "done 0 failures"]
    assert pictures.backend_name(lines) == "none"
    assert pictures.frames_checked(lines) == [0, 0]
    assert pictures.frames_checked(lines, missing=4) == [0, 0, 0, 0]


def test_first_picture_reports_keep_all_fields(pictures):
    lines = ["backend vulkan, checked against the device's memory: card", "backend headless",
             "frames checked 18, different 1, draws 1248, on the backend 1247",
             "frames checked 0, different 0"]
    assert pictures.backend_name(lines) == "vulkan, checked against the device's memory: card"
    assert pictures.frames_checked(lines) == [18, 1, 1248, 1247]
    assert pictures.frames_checked(lines[-1:]) == [0, 0]
