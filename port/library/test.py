"""Tests port/library: links its C files with the game files that call them and runs the test programs.
measure takes the families movie, compression and pages, measure_startup the start-up values.
measure_films plays made-up films last. The results go to build/port/library/summary.txt.

base, in the functions here, is the folder port/ that gives probe.py, compat/, platform/ and runtime/. --port-base names
another copy of it. The files of port/library itself are always this copy's."""
import argparse
import importlib.util
import os
import runpy
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path += [str(ROOT / "port"), str(ROOT / "tools")]
import source_tree  # noqa: E402  (tools/source_tree.py)
import test_settings  # noqa: E402  (port/test_settings.py)
LIBRARY = ROOT / "port" / "library"
OUT = ROOT / "build" / "port" / "library"
# The command for this folder's C files, here and in the whole game. Keep it a literal list:
# port/linker/commands.py reads it without running this file.
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-m32", "-std=c99", "-O1",
              "-mstackrealign", "-fms-extensions", "-msse2", "-mfpmath=sse"]
STRICT_CC = RUNTIME_CC + ["-Wall", "-Wextra", "-Werror"]
SECTIONS = ["-ffunction-sections", "-fdata-sections"]
# the runtime's reader of the player's copy, a folder or the image of the disc: the films and the start-up values come through it
DISC = ("disc_files", "disc_image")
FAMILIES = ("movie", "compression", "pages", "startup")
SOURCES = {"movie": ("movie",), "compression": ("encode", "blocks", "checksum"), "pages": ("pages",)}
CALLERS = {"movie": ("bink_initialization", "movie_player", "game_state_module_callbacks"),
           "compression": ("zlib_block_compress", "zlib_inflate_streams", "zlib_inflate_loop"),
           "pages": ("network_memory_initialize", "replication_event_channel", "page_heap")}
# how many of this folder's functions the files in CALLERS ask for
IMPORT_COUNTS = {"movie": 11, "compression": 3, "pages": 3}
MICROSOFT_SCALAR_DELETE = "??3@YAXPAX@Z"
# The one setting of the caller's that reaches the test programs: a player's executable named
# for the loader's last case, which is read there alone.
KEPT_SETTING = "HALO2_PORT_XBE"
# The folder of a copy of the game: where it has the copy's films, the film cases play them too.
FILMS_SETTING = "HALO2_PORT_DRIVE_D"


def run(command, log, cwd=ROOT):
    args = list(map(str, command))
    result = subprocess.run(args, cwd=cwd, capture_output=True, text=True,
                            errors="replace", timeout=90)
    log.write(" ".join(args) + "\n" + result.stdout + result.stderr)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr or f"{args[0]} exited {result.returncode}")
    return result.stdout


def compile_one(flags, source, log, suffix=""):
    obj = OUT / (source.stem + suffix + ".o")
    run(flags + SECTIONS + ["-c", source, "-o", obj], log)
    return obj


def names(obj, flag, log):
    out = run(["nm", "-g", flag, "-P", obj], log)
    return {line.split()[0] for line in out.splitlines() if line.split()}


def game_file(name):
    return ROOT / source_tree.path_of(name + ".cpp")


def game_flags(base, target="msvc-elf"):
    sys.dont_write_bytecode = True
    spec = importlib.util.spec_from_file_location("game_probe", base / "probe.py")
    probe = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(probe)
    settings = argparse.Namespace(compiler="clang", cc="fastcall", std="gnu++11", target=target,
                                  compat=str(base / "compat"), platform=str(base / "platform"),
                                  host_dirs=[], game_build=True)
    cmd = probe.command(settings, "-", OUT)
    return [s for s in cmd[:-1] if s != "-fsyntax-only"] + ["-O1"]


def link(family, objects, log, wrapped=()):
    # ELF linkers reserve the at sign for symbol versions. Keep every byte of each
    # game name distinguishable through the same substitution as the whole game link.
    decorated = set()
    for obj in objects:
        decorated.update(n for n in names(obj, "--no-sort", log) if "@" in n)
    mapping = OUT / (family + ".map")
    mapping.write_text("".join(f"{n} {n.replace('@', '~')}\n" for n in sorted(decorated)))
    renamed = []
    # The page test counts the game's calls of scalar delete. The linker's --wrap sends them to its
    # observe_page_delete, which calls the real one as real_page_delete.
    page_delete = MICROSOFT_SCALAR_DELETE.replace("@", "~")
    for obj in objects:
        dest = OUT / ("link_" + obj.name)
        flags = ["--redefine-syms=" + str(mapping)]
        if obj.stem == "pages_test":
            flags += ["--redefine-sym", "observe_page_delete=__wrap_" + page_delete,
                      "--redefine-sym", "real_page_delete=__real_" + page_delete]
        run(["objcopy", *flags, obj, dest], log)
        renamed.append(dest)
    binary = OUT / (family + "_test")
    wrap = ["-Wl,--wrap=" + name for name in ([page_delete] if family == "pages" else wrapped)]
    run(["clang", "--target=i686-linux-gnu", "-m32", "-no-pie", "-Wl,--gc-sections", *wrap,
         "-o", binary, *renamed, "-lm", "-lpthread"], log)
    return binary


def page_delete_checks(base, pages, holder, log):
    # Checks that pages.c frees its allocator with the scalar delete (the operator for one object) that goes
    # with the new in network_memory_initialize.cpp, once with Microsoft's names and once with Linux names.
    # Returns the number of pairs checked. pages and holder are the objects of these two files. The game's
    # s_allocator_holder, in the second, owns the allocator.
    # The whole-game link selects the host member convention for Linux-named objects.
    linux_pages = compile_one(RUNTIME_CC + ["-D__thiscall=__attribute__((cdecl))"],
                              LIBRARY / "pages.c", log, "-linux")
    linux_holder = compile_one(game_flags(base, "linux"), game_file("network_memory_initialize"), log, "-linux")
    pairs = ((pages, holder, "??2@YAPAXI@Z", MICROSOFT_SCALAR_DELETE),
             (linux_pages, linux_holder, "_Znwj", "_ZdlPv"))
    delete_names = {delete_name for _, _, _, delete_name in pairs}
    for allocator, caller, new_name, delete_name in pairs:
        relocations = run(["objdump", "-r", "-j", ".text.dispose", allocator], log)
        calls = {row.split()[-1] for row in relocations.splitlines() if "R_386_" in row}
        if new_name not in names(caller, "--undefined-only", log) or (calls & delete_names) != {delete_name}:
            raise RuntimeError("Page disposal and the game holder use different scalar allocator names")
    return len(pairs)


def disc_objects(base, log):
    return [compile_one(STRICT_CC, base / "runtime" / (name + ".c"), log) for name in DISC]


def measure(family, game, base, log):
    native = [compile_one(STRICT_CC, LIBRARY / (n + ".c"), log) for n in SOURCES[family]]
    callers = [compile_one(game, game_file(n), log) for n in CALLERS[family]]
    exports = set.union(*(names(o, "--defined-only", log) for o in native))
    imports = set.union(*(names(o, "--undefined-only", log) for o in callers))
    game_names = imports | set.union(*(names(o, "--defined-only", log) for o in callers))
    if exports - game_names or len(exports & imports) != IMPORT_COUNTS[family]:
        raise RuntimeError(f"{family} export mismatch: {sorted(exports - game_names)}, "
                           f"{len(exports & imports)} matching imports")
    host = RUNTIME_CC + ["-I" + str(base / "platform")]
    support = []
    if family == "movie":
        for n in ("memory", "code_memory", "places_linux", "errors"):
            support.append(compile_one(host, base / "runtime" / (n + ".c"), log))
        support.append(compile_one(host, base / "compat" / "msvc_runtime.c", log))
        support += disc_objects(base, log)
    if family == "compression":
        for n in ("loop_allocator", "loop_allocator_zlib"):
            support.append(compile_one(game, game_file(n), log))
        for n in ("clock_threads", "game_waits"):
            support.append(compile_one(host, base / "runtime" / (n + ".c"), log))
    if family == "pages":
        support.append(compile_one(host, base / "compat" / "msvc_runtime.c", log))
    fixture = compile_one(game, LIBRARY / (family + "_test.cpp"), log)
    # The page test makes the game's holder itself. Its class is private to network_memory_initialize.cpp,
    # so pages_test_factory.cpp includes that file, and the file's own object is left out.
    pair_checks = 0
    if family == "pages":
        pair_checks = page_delete_checks(base, native[0], callers[0], log)
        callers = [o for o in callers if o.stem != "network_memory_initialize"]
        support.append(compile_one(game, LIBRARY / "pages_test_factory.cpp", log))
    binary = link(family, [fixture, *native, *callers, *support], log)
    lines = run([binary], log, cwd=OUT).splitlines()
    if not lines or lines[-1] != "DONE" or any(line.startswith("FAIL ") for line in lines):
        raise RuntimeError(f"{family} did not finish its checks")
    count = sum(line.startswith("PASS ") for line in lines)
    if not count:
        raise RuntimeError(f"no checks ran for {family}")
    return count + pair_checks


def measure_startup(game, base, log):
    native = compile_one(STRICT_CC, LIBRARY / "startup.c", log)
    units = ("physlib_solver_operation_writers", "physlib_solver_startup_values", "physlib_solver_startup", "physlib_iterative_constraint_solver", "physlib_system_time")
    callers = [compile_one(game, game_file(name), log) for name in units]
    runtime = compile_one(RUNTIME_CC + ["-I" + str(base / "platform")], base / "compat/msvc_runtime.c", log)
    fixture = compile_one(game, LIBRARY / "startup_test.cpp", log)
    binary = link("startup", [native, fixture, *callers, runtime, *disc_objects(base, log)], log)
    cases = runpy.run_path(str(LIBRARY / "startup_test.py"))
    return cases["measure"](binary, OUT)


def measure_films(drive, base, log):
    """The film player against made-up films (movie_test.py): the player and its fixture as a host
    program with a made-up sound device and a clock of its own, and a stand-in for the system's loader
    call in front of it."""
    native = compile_one(STRICT_CC, LIBRARY / "movie.c", log)
    fixture = compile_one(STRICT_CC, LIBRARY / "movie_film_test.c", log)
    clock = compile_one(STRICT_CC, LIBRARY / "movie_clock_test.c", log)
    wrapped = ("clock_gettime", "nanosleep", "pthread_create", "pthread_join", "port_disc_open", "port_disc_read")
    disc = disc_objects(base, log)
    binary = link("movie_film", [fixture, clock, native, *disc], log, wrapped=wrapped)
    # the player with the Mac's parts in it, for what it tells a player there
    mac = compile_one(STRICT_CC + ["-D__APPLE__"], LIBRARY / "movie.c", log, "-mac")
    mac = link("movie_film_mac", [fixture, clock, mac, *disc], log, wrapped=wrapped)
    shim = OUT / "movie_loader_test.so"
    run(STRICT_CC + ["-shared", "-fPIC", LIBRARY / "movie_loader_test.c", "-o", shim], log)
    cases = runpy.run_path(str(LIBRARY / "movie_test.py"))
    result = cases["measure"](binary, mac, shim, OUT, drive, log)
    # Check the test's own frame index reader even when no game films are available.
    run([sys.executable, "-B", LIBRARY / "movie_index_test.py", binary], log)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--port-base", type=Path, default=ROOT / "port", help="the copy of port/ that gives probe.py, compat/, "
                        "platform/ and runtime/ (this one)")
    parser.add_argument("--through", choices=FAMILIES, default=FAMILIES[-1], help="the last family to run, in this order; "
                        "the made-up films are played only after the last of them (%s)" % FAMILIES[-1])
    args = parser.parse_args()
    base = args.port_base.resolve()
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "tmp").mkdir(exist_ok=True)
    os.environ["TMPDIR"] = str(OUT / "tmp")
    # the folder of a copy of the game, read before the caller's settings are set aside: the film
    # cases play the copy's own films from it, in place, when it has them
    drive = os.environ.get(FILMS_SETTING)
    test_settings.own(OUT / "host", keep=(KEPT_SETTING,))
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
            if args.through == FAMILIES[-1]:
                count, detail = measure_films(drive, base, log)
                total += count
                result.append(f"films: {count} checks passed, {detail}")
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
