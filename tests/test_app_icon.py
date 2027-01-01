"""tests/test_app_icon.py: checks the port's icon (port/link/app_icon.py): the images for Windows and the Android app's files."""
from pathlib import Path
import struct
import sys
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "port" / "link"))
import app_icon  # noqa: E402


ANDROID_FILES = {"icon.xml", "icon_sky.xml", "icon_ring.xml"}
WINDOWS_SIZES = (16, 24, 32, 48, 64, 256)


def test_android_files_are_up_to_date():
    assert set(app_icon.android_files()) == ANDROID_FILES
    assert app_icon.stale() == [], "run python3 port/link/app_icon.py --write"


def test_android_files_can_be_read():
    files = app_icon.android_files()
    assert set(files) == ANDROID_FILES
    for text in files.values():
        ElementTree.fromstring(text)


def test_windows_list_names_every_image():
    listed, images = app_icon.windows_icon()
    assert app_icon.SIZES == WINDOWS_SIZES
    assert struct.unpack_from("<HHH", listed) == (0, 1, len(WINDOWS_SIZES))
    assert len(listed) == 6 + 14 * len(images)
    for k, (size, image) in enumerate(zip(WINDOWS_SIZES, images, strict=True)):
        width, height, _, _, planes, bits, length, number = struct.unpack_from("<BBBBHHIH", listed, 6 + 14 * k)
        assert (width or 256, height or 256, planes, bits, length, number) == (size, size, 1, 32, len(image), k + 1)
        if size == 256:
            assert image.startswith(b"\x89PNG")
        else:                               # a bitmap's height counts its mask, too
            assert struct.unpack_from("<Iii", image) == (40, size, 2 * size)


def test_corners_are_clear_and_the_middle_is_not():
    assert app_icon.SIZES == WINDOWS_SIZES
    for size in WINDOWS_SIZES[:-1]:
        rows = app_icon.image(size)
        assert [rows[y][x][3] for y in (0, -1) for x in (0, -1)] == [0] * 4
        assert rows[size // 2][size // 2][3] == 255
