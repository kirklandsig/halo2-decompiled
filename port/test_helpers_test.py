"""Check the helpers that other tests use: test_programs.write_program, repeated calls to test_settings.own, and the
hook that stops a program from starting without a test root.

    python3 port/test_helpers_test.py

Run it as a process of its own: the hook is installed only once in a process."""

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
            test_settings.own(folder / "first")
            root = test_settings.own(folder / "second")
            install.assert_called_once_with(test_settings._check)
        program = test_programs.write_program(folder / "show", '#!/bin/sh\necho "$HALO2_PORT_ROOT"\n')
        assert subprocess.check_output([program], text=True).strip() == str(root)

        # The hook recognises executables by their headers, so use a real binary here.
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
