"""Check the helpers that other tests use: test_programs.write_program, repeated calls to test_settings.own, and the
hook that stops a program from starting without a test root.

    python3 port/test_helpers_test.py

Run it as a process of its own: the hook is installed only once in a process."""

import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from unittest.mock import patch

import test_programs
import test_settings


def main():
    test_settings.BUILD.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=test_settings.BUILD) as temp:
        folder = Path(temp)
        with patch.object(sys, "addaudithook", wraps=sys.addaudithook) as install:
            os.environ.update(HALO2_PORT_WINDOW="1", PORT_TEST="", XDG_DATA_HOME="elsewhere", UNRELATED="stay")
            test_settings.own(folder / "first", keep=("HALO2_PORT_WINDOW",))
            assert os.environ["HALO2_PORT_WINDOW"] == "1" and os.environ["UNRELATED"] == "stay"
            assert "PORT_TEST" not in os.environ and "XDG_DATA_HOME" not in os.environ
            root = test_settings.own(folder / "second")
            assert "HALO2_PORT_WINDOW" not in os.environ
            install.assert_called_once_with(test_settings._check)
        program = test_programs.write_program(folder / "show", '#!/bin/sh\necho "$HALO2_PORT_ROOT"\n')
        assert subprocess.check_output([program], text=True).strip() == str(root)

        # The hook recognizes executables by their headers, so use a real binary here.
        native = shutil.copyfile(shutil.which("true"), folder / "native")
        native.chmod(0o755)
        try:
            subprocess.run([native], env={}, check=True)
        except test_settings.NoRoot:
            pass
        else:
            raise AssertionError("the hook allowed a start without a test root")


if __name__ == "__main__":
    main()
