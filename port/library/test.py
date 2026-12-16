# Build native library leaves and run fixtures against the game objects.
import argparse
import importlib.util
import os
import runpy
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
LIBRARY = ROOT / "port" / "library"
OUT = ROOT / "build" / "port" / "library"
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-m32", "-std=c99", "-O1",
              "-mstackrealign", "-fms-extensions"]
SECTIONS = ["-ffunction-sections", "-fdata-sections"]
FAMILIES = ("movie", "compression", "pages", "startup")
SOURCES = {"movie": ("movie",), "compression": ("encode", "blocks", "checksum"), "pages": ("pages",)}
CALLERS = {"movie": ("unknown_155ea0", "unknown_01e930", "unknown_03d380"),
           "compression": ("unknown_199560", "unknown_2cb5b0", "unknown_2cc9d0"),
           "pages": ("unknown_081780", "unknown_096e90", "unknown_1a1940")}
IMPORT_COUNTS = {"movie": 11, "compression": 3, "pages": 3}


def run(command, log, cwd=ROOT):
    args = list(map(str, command))
    result = subprocess.run(args, cwd=cwd, capture_output=True, text=True,
                            errors="replace", timeout=90)
    log.write(" ".join(args) + "\n" + result.stdout + result.stderr)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr or f"{args[0]} exited {result.returncode}")
    return result.stdout


def compile_one(flags, source, log):
    obj = OUT / (source.stem + ".o")
    run(flags + SECTIONS + ["-c", source, "-o", obj], log)
    return obj


def names(obj, flag, log):
    out = run(["nm", "-g", flag, "-P", obj], log)
    return {line.split()[0] for line in out.splitlines() if line.split()}


def game_flags(base):
    sys.dont_write_bytecode = True
    spec = importlib.util.spec_from_file_location("game_probe", base / "probe.py")
    probe = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(probe)
    settings = argparse.Namespace(compiler="clang", cc="fastcall", std="gnu++11", target="msvc-elf",
                                  compat=str(base / "compat"), platform=str(base / "platform"),
                                  host_dirs=[], game_build=True)
    cmd = probe.command(settings, "-", OUT)
    return [s for s in cmd[:-1] if s != "-fsyntax-only"] + ["-O1", "-I" + str(ROOT / "src")]


def link(family, objects, log):
    # ELF linkers reserve the at sign for symbol versions. Keep every byte of each
    # game name distinguishable through the same substitution as the whole game link.
    decorated = set()
    for obj in objects:
        decorated.update(n for n in names(obj, "--no-sort", log) if "@" in n)
    mapping = OUT / (family + ".map")
    mapping.write_text("".join(f"{n} {n.replace('@', '~')}\n" for n in sorted(decorated)))
    renamed = []
    for obj in objects:
        dest = OUT / ("link_" + obj.name)
        flags = ["--redefine-syms=" + str(mapping)]
        if obj.stem == "movie":
            flags += ["--globalize-symbol=allocation_hook", "--globalize-symbol=release_hook"]
        run(["objcopy", *flags, obj, dest], log)
        renamed.append(dest)
    binary = OUT / (family + "_test")
    run(["clang", "--target=i686-linux-gnu", "-m32", "-no-pie", "-Wl,--gc-sections",
         "-o", binary, *renamed, "-lm", "-lpthread"], log)
    return binary


def measure(family, game, base, log):
    native = [compile_one(RUNTIME_CC + ["-Wall", "-Wextra", "-Werror"], LIBRARY / (n + ".c"), log)
              for n in SOURCES[family]]
    callers = [compile_one(game, ROOT / "src" / (n + ".cpp"), log) for n in CALLERS[family]]
    exports = set.union(*(names(o, "--defined-only", log) for o in native))
    imports = set.union(*(names(o, "--undefined-only", log) for o in callers))
    game_names = imports | set.union(*(names(o, "--defined-only", log) for o in callers))
    if exports - game_names or len(exports & imports) != IMPORT_COUNTS[family]:
        raise RuntimeError(f"{family} export mismatch: {sorted(exports - game_names)}, "
                           f"{len(exports & imports)} matching imports")
    host = RUNTIME_CC + ["-I" + str(base / "platform")]
    support = []
    if family == "movie":
        for n in ("memory", "errors"):
            support.append(compile_one(host, base / "runtime" / (n + ".c"), log))
    if family == "compression":
        for n in ("loop_allocator", "unknown_24f850"):
            support.append(compile_one(game, ROOT / "src" / (n + ".cpp"), log))
        support.append(compile_one(host, base / "runtime" / "clock_threads.c", log))
    if family == "pages":
        support.append(compile_one(host, base / "compat" / "msvc_runtime.c", log))
    fixture = compile_one(game, LIBRARY / (family + "_test.cpp"), log)
    # Construct the private holder in its declaring unit, as the game does.
    if family == "pages":
        callers = [o for o in callers if o.stem != "unknown_081780"]
        support.append(compile_one(game, LIBRARY / "pages_test_factory.cpp", log))
    binary = link(family, [fixture, *native, *callers, *support], log)
    lines = run([binary], log, cwd=OUT).splitlines()
    if not lines or lines[-1] != "DONE" or any(line.startswith("FAIL ") for line in lines):
        raise RuntimeError(f"{family} did not finish its checks")
    count = sum(line.startswith("PASS ") for line in lines)
    if not count:
        raise RuntimeError(f"no checks ran for {family}")
    return count


def measure_startup(game, base, log):
    native = compile_one(RUNTIME_CC + ["-Wall", "-Wextra", "-Werror"], LIBRARY / "startup.c", log)
    units = ("unknown_31c520", "unknown_31c540", "unknown_31c7d0", "unknown_31c940", "unknown_3724f0")
    callers = [compile_one(game, ROOT / "src" / (name + ".cpp"), log) for name in units]
    runtime = compile_one(RUNTIME_CC + ["-I" + str(base / "platform")], base / "compat/msvc_runtime.c", log)
    fixture = compile_one(game, LIBRARY / "startup_test.cpp", log)
    binary = link("startup", [native, fixture, *callers, runtime], log)
    cases = runpy.run_path(str(LIBRARY / "startup_test.py"))
    return cases["measure"](binary, OUT)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port-base", type=Path, default=ROOT / "port")
    parser.add_argument("--through", choices=FAMILIES, default=FAMILIES[-1])
    args = parser.parse_args()
    base = args.port_base.resolve()
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "host").mkdir(exist_ok=True)
    (OUT / "tmp").mkdir(exist_ok=True)
    os.environ["TMPDIR"] = str(OUT / "tmp")
    os.environ["HALO2_PORT_ROOT"] = str(OUT / "host")
    game = game_flags(base)
    result = []
    total = 0
    with (OUT / "test.log").open("w") as log:
        try:
            for family in FAMILIES[:FAMILIES.index(args.through) + 1]:
                if family == "startup":
                    count, detail = measure_startup(game, base, log)
                else:
                    count = measure(family, game, base, log)
                    detail = f"{IMPORT_COUNTS[family]} game imports"
                total += count
                result.append(f"{family}: {count} checks passed, {detail}")
        except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
            print("\n".join([*result, str(error)]), file=sys.stderr)
            return 1
    result.append(f"Total: {total} library checks passed")
    summary = "\n".join(result) + "\n"
    (OUT / "summary.txt").write_text(summary)
    print(summary, end="")
    return 0


if __name__ == "__main__":
    sys.exit(main())
