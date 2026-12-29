"""port/runtime/disc_checks.py: the made-up copies of the game for disc_files_test.cpp and lost_files_test.cpp, and what a
run of the first has to leave of them.

make_disc_folder makes them before each run (port/test_discs.py): for disc_files_test.cpp one set of files as a folder and
as images, for lost_files_test.cpp a folder and an image on the stick that it pulls out. After disc_files_test.cpp image_file_checks
looks at the images, which nobody may have changed, and player_line_checks at the lines for the player. Each gives a list
of (PASS or FAIL, the call, what)."""

import hashlib
import os
from pathlib import Path
import sys

sys.path.append(str(Path(__file__).resolve().parents[1]))
import map_pack_checks  # noqa: E402
import test_discs  # noqa: E402  (port/test_discs.py)

STEM, LOST_STEM = "disc_files_test", "lost_files_test"
IMAGES = {"disc.iso": 0, "whole.iso": test_discs.WHOLE_DISC, "other.iso": 0}
WHEN = 1_700_000_000        # when every file was changed: an image has one time for all of its files


def make_stick(root):
    """Make two copies of the game with one map each, a folder and a disc's image, in the folder "stick", which
    lost_files_test.cpp pulls out like a stick. The map has a page of 4096 bytes for each letter from a to h."""
    files = {"default.xbe": b"XBEH", "maps/own.map": b"".join(bytes([letter]) * 0x1000 for letter in b"abcdefgh")}
    test_discs.make_folder(root / "stick" / "copy", files)
    test_discs.make_image(root / "stick" / "disc.iso", files)


def make_disc_folder(root, stem):
    """Make what the test STEM needs in ROOT: for disc_files_test the folder copy, the images, and map packs in the two
    places beside an image; for lost_files_test the stick; for any other test nothing."""
    if stem == LOST_STEM:
        make_stick(root)
    if stem != STEM:
        return
    files = test_discs.game_files()
    test_discs.make_folder(root / "copy", test_discs.taken(files))
    for name, base in IMAGES.items():
        # (the one that stands in for another has the same length and other files: its first folder lies elsewhere)
        test_discs.make_image(root / name, files, base, last=name == "other.iso")
    for path in [*(root / "copy").rglob("*"), *(root / name for name in IMAGES)]:
        os.utime(path, (WHEN, WHEN))
    for number, folder in enumerate(("d/content/a pack", "packs/one", "packs/two")):
        map_pack_checks.make_look_pack(root / folder, number)


def sum_of(path):
    with open(path, "rb") as image:
        return hashlib.file_digest(image, "sha256").hexdigest() if hasattr(hashlib, "file_digest") else \
            hashlib.sha256(image.read()).hexdigest()


def image_file_checks(root, _output, _mode):
    """After the run every image is as it was made."""
    made = root.with_name(root.name + "-again")
    made.mkdir(exist_ok=True)
    same = True
    for name, base in IMAGES.items():
        test_discs.make_image(made / name, test_discs.game_files(), base, last=name == "other.iso")
        same = same and (root / name).exists() and sum_of(made / name) == sum_of(root / name) and \
            int((root / name).stat().st_mtime) == WHEN
        (made / name).unlink()
    made.rmdir()
    return [("PASS" if same else "FAIL", "WriteFile", "the images are as they were before the run")]


def player_line_checks(output, errors, _mode):
    """The one line about an image that went away. (Windows lets nobody open a folder as a file, and the folder copy has a line
    for that.) On Linux also the one about a map pack whose map may not be read. Only there does the output name the check
    "a pack's map that may not be read fails" (map_packs in disc_files_test.cpp)."""
    lines = [line for line in errors.splitlines() if "drives: " in line and ".iso" in line]
    good = len(lines) == 1 and "the image of your disc, " in lines[0] and "disc.iso, is no longer there: its drive was unplugged" \
        in lines[0]
    checks = [("PASS" if good else "FAIL", "CreateFileA", "one line says that the image is no longer there%s" % (
        "" if good else ": %s" % lines))]
    if "a pack's map that may not be read" in output:
        lines = [line for line in errors.splitlines() if "could not be opened for reading" in line]
        good = len(lines) == 1 and "/packs/one could not be opened" in lines[0]
        checks.append(("PASS" if good else "FAIL", "CreateFileA", "a line names the pack's own folder%s" % ("" if good else ": %s" % lines)))
    return checks
