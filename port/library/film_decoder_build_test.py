"""Check both make failures in film_decoder_build.sh without building a decoder."""

import os
from pathlib import Path
import subprocess
import tarfile
import tempfile

SCRIPT = Path(__file__).with_name("film_decoder_build.sh").resolve()
LOG_TAIL_LINES = 20


def test_make_failures():
    build = SCRIPT.parents[2] / "build"
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as folder:
        root = Path(folder)
        source = root / "source"
        source.mkdir()
        (source / "COPYING.LGPLv2.1").touch()
        configure = source / "configure"
        configure.write_text("#!/bin/sh\necho 'License: LGPL version 2.1 or later'\n")
        configure.chmod(0o755)
        with tarfile.open(root / "source.tar.xz", "w:xz") as archive:
            archive.add(source, "source")

        # A stand-in for make, found first on PATH. It fails in the step that FAIL names.
        # The build must finish before installation can fail. It prints 21 lines, one more
        # than the build script repeats from a log.
        lines = [str(i + 1) for i in range(LOG_TAIL_LINES + 1)]
        make = root / "make"
        make.write_text(f"""#!/bin/sh
set -eu
[ "$1" = -C ] && [ "$2" = "$WORK/build" ] || exit 2
case "$3" in
    -j3) [ "$FAIL" = build ] || exit 0 ;;
    install) [ "$4" = "DESTDIR=$WORK/install" ] || exit 2 ;;
    *) exit 2 ;;
esac
printf '%s\\n' {' '.join(lines)}
exit 1
""")
        make.chmod(0o755)
        for step, label in (("build", "build"), ("install", "install step")):
            work = root / ("work " + step)
            env = dict(os.environ, PATH=str(root) + os.pathsep + os.environ["PATH"], FAIL=step, WORK=str(work))
            result = subprocess.run(["sh", SCRIPT, "linux", "source.tar.xz", work, "out", "--jobs", "3"],
                                    cwd=root, env=env, capture_output=True, text=True)
            log = work / "build" / ("make.out" if step == "build" else "install.out")
            assert result.returncode == 1 and not result.stdout
            assert log.read_text().splitlines() == lines
            assert result.stderr.splitlines() == lines[-LOG_TAIL_LINES:] + [
                f"film_decoder_build: the {label} failed (its output: {log})"]


if __name__ == "__main__":
    test_make_failures()
