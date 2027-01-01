"""Check the app's compiler targets and library layout without an Android SDK."""

import subprocess
import sys
import tempfile
from pathlib import Path
from unittest.mock import Mock, patch
from xml.etree import ElementTree
from zipfile import ZipFile

import build_app
import link


def check_build_inputs(folder):
    """Reject a stale library before preparing the output, even when scratch space is inside the tree."""
    out = folder / "out"
    command = [sys.executable, "-B", build_app.__file__, out, "--sdk", folder, "--jdk", folder,
               "--library", folder / "libgame.so"]
    header = "port/compat/msvc.h"
    build_app.made_of.write(folder, {header: "old"})
    stale = subprocess.run(command, capture_output=True, text=True)
    assert stale.returncode == 1 and "changed since then: " + header in stale.stderr
    assert not out.exists()

    # A current library still cannot be packaged inside the repository.
    build_app.made_of.write(folder, {header: build_app.made_of.checksum((build_app.ROOT / header).read_bytes())})
    current = subprocess.run(command, capture_output=True, text=True)
    assert current.returncode == 2 and "outside the repository" in current.stderr
    assert not out.exists()


def check_targets(folder):
    """Check that Clang and D8 target the minimum Android API level in the manifest."""
    manifest = ElementTree.parse(build_app.APP / "AndroidManifest.xml")
    minimum = manifest.find("uses-sdk").get("{http://schemas.android.com/apk/res/android}minSdkVersion")
    run = Mock()
    with patch.object(link, "check"):
        build_app.build_bridge(run, "clang", folder, folder / "libgame.so")
    assert "--target=aarch64-linux-android" + minimum in run.call_args.args
    tools = build_app.BuildTools(Mock(sdk=folder, ndk=folder, jdk=folder))
    build_app.compile_java(run, tools, folder)
    command = run.call_args.args
    assert command[command.index("--min-api") + 1] == minimum


def check_package(folder):
    """Check library names and order in the APK, even with a custom game library name."""
    base = folder / "base.apk"
    game, bridge = folder / "custom.so", folder / "libbridge.so"
    decoder = [folder / "libavutil.so", folder / "libavcodec.so", folder / "film-decoder.txt"]
    for file in [folder / "classes.dex", game, bridge, *decoder]:
        file.write_bytes(file.name.encode())
    build_app.add_code(base, folder, game, bridge, decoder)
    with ZipFile(base) as package:
        assert package.namelist() == [
            "classes.dex", "lib/arm64-v8a/libgame.so", "lib/arm64-v8a/libbridge.so",
            "lib/arm64-v8a/libavutil.so", "lib/arm64-v8a/libavcodec.so", "assets/film-decoder.txt"]
        assert package.read("lib/arm64-v8a/libgame.so") == b"custom.so"


def check_segments():
    """Check that the library checker accepts separate pages and rejects
    a page shared by code and writable data. The code segment has separate
    R and E flags and occupies more space in memory than in the file.
    It starts at 0x4000 and occupies 0x5000 bytes in memory. It therefore
    reaches into the 16 KiB page at 0x8000. Writable data at 0xc000 has
    a separate page. Moving it to 0x8000 makes it share a page with code.

    The texts stand for the output of llvm-readelf. A LOAD line has the offset
    in the file, the virtual and the physical address, the sizes in the file
    and in memory, the flags and the alignment. The empty text stands for
    llvm-nm's list of imports."""
    code = "AArch64\nLOAD 0 0x4000 0 0x100 0x5000 R E 0x4000\n"
    data = "LOAD 0 0xc000 0 0x100 0x100 RW 0x4000\n"
    with patch.object(subprocess, "check_output", side_effect=[code + data, ""]):
        assert link.check("clang", Path("sample.so")) == []
    with patch.object(subprocess, "check_output", return_value=code + data.replace("0xc000", "0x8000")):
        try:
            link.check("clang", Path("sample.so"))
        except SystemExit as error:
            assert "code and writable data on the same page" in str(error)
        else:
            raise AssertionError("accepted a writable code page")


def check_foreign_memory():
    """Check that the game image may not import getline, which can allocate a buffer on Bionic's heap.
    The image's free takes only blocks of the game's own heap."""
    segments = "AArch64\nLOAD 0 0x4000 0 0x100 0x5000 R E 0x4000\n"
    with patch.object(subprocess, "check_output", side_effect=[segments, "fgets U\ngetline U\n"]):
        try:
            link.check("clang", Path("image.elf"))
        except SystemExit as error:
            assert "memory from Bionic's heap: getline" in str(error)
        else:
            raise AssertionError("accepted memory that the image cannot free")


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    (build_app.ROOT / "build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build_app.ROOT / "build") as temp:
        check_build_inputs(Path(temp))
        check_targets(Path(temp))
        check_package(Path(temp))
    check_segments()
    check_foreign_memory()
