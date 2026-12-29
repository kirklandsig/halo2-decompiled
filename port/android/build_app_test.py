"""Check the app's compiler targets and library layout without an Android SDK."""

import subprocess
import tempfile
from pathlib import Path
from unittest.mock import Mock, patch
from xml.etree import ElementTree

import build_app
import link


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


if __name__ == "__main__":
    (build_app.ROOT / "build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build_app.ROOT / "build") as temp:
        check_targets(Path(temp))
    check_segments()
