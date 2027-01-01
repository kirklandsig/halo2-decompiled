"""Run all three network card tests on 64-bit Linux without opening a socket."""
from pathlib import Path
import subprocess
import tempfile

import build_test
import test_settings


def main():
    build = build_test.ROOT / "build"
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as folder:
        test_settings.own(Path(folder) / "host")
        binary = Path(folder) / build_test.CARDS_TEST
        sources = [name for name in build_test.PORT_HOST_SOURCES if name.startswith("online_host")]
        wrapped = (*build_test.CARDS_WRAPS, "port_net_host_way_to")
        subprocess.run(["clang", "-std=c99", "-pthread", build_test.NATIVE_FLAG, "-DCARD_TEST_NO_SOCKETS",
                        "-ffunction-sections", "-Wl,--gc-sections", "network_cards_test.c", *sources,
                        *["-Wl,--wrap=" + name for name in wrapped], "-o", binary],
                       cwd=build_test.HERE, env=test_settings.fresh(TMPDIR=folder), check=True)

        def start(words, settings):
            """Supply a fixed base so the port never tries to reserve game ports."""
            run = subprocess.run([binary, *words], env=test_settings.fresh(**settings), text=True,
                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
            return run.returncode, run.stdout

        return int(not build_test.cards_runs(start))


if __name__ == "__main__":
    raise SystemExit(main())
