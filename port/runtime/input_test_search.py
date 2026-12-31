"""Search input orders on 64-bit Linux. Run python3 -B port/runtime/input_test_search.py.

Only the host calls are stand-ins. Use the Windows pad declarations with
POSIX threads, and give the Windows joystick packet its 32-bit words.
"""
from pathlib import Path
import argparse
import os
import subprocess

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[1] / "build" / "input-search"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--strict", action="store_true", help="fail also on differences from one read per tap and remembered ports")
    args = parser.parse_args()
    if not os.environ.get("JAVA_HOME"):
        parser.error("set JAVA_HOME to the JDK 21 folder used for port/android/app/test/run.sh")
    OUT.mkdir(parents=True, exist_ok=True)
    host = (HERE / "host_windows.h").read_text()
    pads = host[host.index("#define PORT_HOST_PADS"):host.index("/* ---- math")]
    (OUT / "windows_pads.h").write_text(pads)
    maps = (HERE / "gamepad_windows_maps.c").read_text()
    start = maps.index("struct port_joy_state\n")
    end = maps.index("};", start)
    (OUT / "windows_maps.c").write_text(maps[:start] + maps[start:end].replace("unsigned long", "uint32_t") + maps[end:])
    jdk = Path(os.environ["JAVA_HOME"])
    app = HERE.parent / "android/app"
    package = "io.github.kirklandsig.halo2port.InputSearch"
    subprocess.run([jdk / "bin/javac", "-h", OUT, "-d", OUT, app / "test/InputSearch.java",
                    *(app / "java" / (name + ".java") for name in ("Pad", "Touch", "TouchLayout", "Slots", "Pads",
                         "Pushes", "PadList", "ButtonChoice", "ConsoleButton")), *sorted((app / "test/pads").glob("*.java"))],
                   check=True)
    subprocess.run(["clang", "-std=gnu11", "-O2", "-Wall", "-Wno-ignored-attributes", "-Wno-pointer-bool-conversion", "-fms-extensions",
                    "-ffunction-sections", "-fdata-sections", "-I", OUT, "-I", HERE, "-I", HERE.parent / "platform",
                    "-I", HERE.parent / "compat/not_x86", "-I", jdk / "include", "-I", jdk / "include/linux",
                    "-x", "c", HERE / "input_test_sources.h", "-shared", "-fPIC", "-fvisibility=hidden",
                    "-Wl,--gc-sections,-z,defs", "-pthread", "-lm", "-o", OUT / "liborders.so"], check=True)
    env = {key: value for key, value in os.environ.items() if not key.startswith("HALO2_PORT_")}
    subprocess.run([jdk / "bin/java", "-ea", "-Xmx256m", f"-Dstrict={args.strict}",
                    f"-Djava.library.path={OUT}", "-cp", OUT, package], env=env, check=True, timeout=20)


if __name__ == "__main__":
    main()
