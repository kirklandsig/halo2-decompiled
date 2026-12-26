"""Build the libraries from host/ that simulate a clock jump or a sound card disconnect on Linux and under Wine."""

import argparse
import importlib.util
import os
import pathlib
import re
import subprocess
import sys

HOST = pathlib.Path(__file__).resolve().parents[1] / "host"
ROOT = HOST.parents[2]


def build(out):
    """Build the 32-bit Linux card.so and clock.so in OUT."""
    flags = ["clang", "--target=i686-linux-gnu", "-O1", "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror",
             "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64"]
    subprocess.run(flags + ["-std=c99", "-DSTAND_IN_PULSE", str(HOST / "stand_in_card.c"),
                            "-o", str(out / "card.so"), "-lpthread"], check=True)
    subprocess.run(flags + ["-std=gnu99", str(HOST / "stand_in_clock.c"),
                            "-o", str(out / "clock.so"), "-ldl"], check=True)


def load(name, path):
    """Load PATH as module NAME, temporarily making its sibling modules available for import."""
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    sys.path.insert(0, str(path.parent))
    try:
        spec.loader.exec_module(module)
    finally:
        sys.path.remove(str(path.parent))
    return module


def quiet(command):
    """What a tool printed; the script ends where one fails."""
    p = subprocess.run([str(c) for c in command], cwd=str(ROOT), capture_output=True, text=True, errors="replace")
    if p.returncode:
        sys.exit("port/longrun: %s\n%s" % (" ".join(map(str, command)), (p.stdout + p.stderr)[-2000:]))
    return p.stdout


def build_windows(out):
    """Build card.dll for Windows wave output and clock64.so for Wine's 64-bit processes, including its server."""
    probe, sound = load("probe", ROOT / "port" / "probe.py"), \
        load("sound_test_build", ROOT / "port" / "sound" / "test_build.py")
    tools, libraries = probe.windows_tools(), probe.windows_dll_dir(argparse.Namespace(windows_dlls=None))
    if not tools or not libraries:
        sys.exit(
            "port/longrun: the stand-in card for Windows needs lld-link, llvm-readobj, llvm-dlltool and a folder of 32-bit "
            "Windows DLLs")

    quiet(["clang", "-O1", "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror", "-std=gnu99",
           HOST / "stand_in_clock.c", "-o", out / "clock64.so", "-ldl"])

    layer = probe.load_runtime_test().WINDOWS_HOST_LAYER
    card, host = out / "card.obj", [out / name.replace(".c", ".obj") for name in layer]
    quiet(probe.WINDOWS_PORT_CC + ["-I" + probe.WINDOWS_HOST_HEADERS, "-DSTAND_IN_WAVE",
                                   "-c", HOST / "stand_in_card.c", "-o", card])
    for name, made in zip(layer, host):
        quiet(probe.WINDOWS_START_CC + ["-c", "port/runtime/" + name, "-o", made])

    # Export only the sound test's entry points that this card defines.
    symbols = quiet([tools["nm"], card]).splitlines()
    card_functions = {line.split()[-1] for line in symbols if " T " in line}
    symbols += quiet([tools["nm"], *host]).splitlines()
    # Imported symbols encode the argument size in bytes after @.
    wanted = dict(re.findall(r" U __imp__(\w+)@(\d+)$", "\n".join(symbols), re.M))
    imports = [import_library(out, tools, name, os.path.join(libraries, name + ".dll"),
                              {} if name == "msvcrt" else wanted)
               for name in ("msvcrt",) + tuple(probe.WINDOWS_DECORATED_LIBRARIES)]
    exports = ["/EXPORT:%s=%s" % (name, at)
               for name, at in sorted(sound.WINDOWS_STAND_IN_EXPORTS.items()) if at in card_functions]

    quiet([tools["lld"], "/NOLOGO", "/MACHINE:X86", "/DLL", "/NOENTRY", "/NODEFAULTLIB", "/SAFESEH:NO",
           "/OUT:%s" % (out / "card.dll")] +
          exports + [card, *host] + imports)


def import_library(out, tools, name, dll, wanted):
    """Build and return the path to NAME.lib for DLL's exports.
    WANTED maps function names to the argument byte counts used in their @N suffixes."""
    names = re.findall(r"^\s*Name: (\S+)$", quiet([tools["readobj"], "--coff-exports", dll]), re.M)
    definition, library = out / (name + ".def"), out / (name + ".lib")
    definition.write_text("LIBRARY %s.dll\nEXPORTS\n%s\n" % (name, "\n".join(
        "%s@%s" % (e, wanted[e]) if e in wanted else e for e in names)))
    quiet([tools["dlltool"], "-m", "i386", "-k", "-d", definition, "-l", library, "-D", name + ".dll"])
    return library
