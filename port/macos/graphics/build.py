#!/usr/bin/env python3
"""port/macos/graphics/build.py: compiles port/graphics and port/window
natively for arm64 macOS and runs those of the port's own tests that can run
there. No game data. No window on a screen, no sound; one test at a time.
Output under build/port/macos-gfx/ (summary.txt). A failed test does not change the script's exit status.

    python3 port/macos/graphics/build.py

Start at main for the two builds and the Vulkan probe. The "plain" build
uses the port's C as it is. It runs the host C tests and checks which
game-style C++ tests build. The probe then tries MoltenVK and writes its
output to out/vk_probe.txt if the probe compiles.

The translated function rebuilds the game-style tests and runs them under
"lp64+bias". This lets tests use video memory at game addresses below 4 GB.
It uses a copy of port/platform with native pointers in place of the game's
4-byte addresses. This differs from the shipping layout. The compiler applies
port/macos/pass/host_bias.cpp to the device and the tests.
"""
import concurrent.futures
import os
import pathlib
import re
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402  (where a file of the game lies)
HERE = pathlib.Path("port/macos/graphics")
OUT = ROOT / "build" / "port" / "macos-gfx"
LLVM = "/opt/homebrew/opt/llvm@22/bin/"
SDK = subprocess.check_output(["xcrun", "--show-sdk-path"], text=True).strip()
TARGET = ["--target=arm64-apple-macos14", "-isysroot", SDK]
CC = [LLVM + "clang"] + TARGET + [
    "-std=c99", "-O1", "-g", "-ffp-contract=off", "-Iport/compat/not_x86", "-Iport/platform",
    "-include", "port/compat/not_x86/x86_names.h", "-include", str(HERE / "mac_compat.h"),
    "-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-ignored-attributes"]
CXX = [LLVM + "clang++"] + TARGET + [
    "-std=gnu++11", "-fms-extensions", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics", "-fshort-wchar",
    "-fno-builtin", "-ffp-contract=off", "-DGAME_BUILD=1", "-O1", "-g", "-w",
    "-Iport/platform", "-Iport/graphics", "-Iport/compat/not_x86"]
JOBS = 3
CHECKED = ("pixel_test", "water_test", "merge_test", "draw_test", "frame_test", "combine_test", "division_test",
           "spread_test", "depth_test", "stipple_test", "outside_test", "twosided_test", "gamma_test", "frames_test",
           "faults_test")
HOST_TESTS = ["program", "wide", "stream", "limits", "shapes", "decode", "fraction", "code"]


def run(cmd, **more):
    return subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace", **more)


def compile_all(jobs):
    """Compile the sources in parallel and return a map from source names to object paths.
    Each job gives the command, source and object path. A failed compile gives None for that source.
    Each log goes beside its object."""
    def one(job):
        cmd, src, obj = job
        p = run(cmd + ["-c", str(src), "-o", str(obj)])
        obj.with_suffix(".log").write_text(p.stderr)
        return str(src), obj if p.returncode == 0 else None
    with concurrent.futures.ThreadPoolExecutor(JOBS) as pool:
        return dict(pool.map(one, jobs))


def error_excerpt(obj):
    """Return up to six compiler or linker errors with repository-relative paths."""
    text = obj.with_suffix(".log").read_text()
    lines = [l for l in text.splitlines() if "error:" in l or "Undefined" in l or '", referenced' in l]
    return "\n      ".join(l.replace(str(ROOT) + "/", "") for l in lines[:6])


def environment():
    env = {k: v for k, v in os.environ.items() if not k.startswith("HALO2_PORT_")}
    env.update(HALO2_PORT_SHAPES="0", HALO2_PORT_DRIVER_CODE="0",
               SHAPES_TEST_FILE=str(OUT / "out" / "shapes-host.bin"), CODE_TEST_FOLDER=str(OUT / "out" / "code-host"))
    # nothing may reach the screen or the speakers
    env.update(SDL_VIDEODRIVER="dummy", SDL_VIDEO_DRIVER="dummy", SDL_AUDIODRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
    return env


def run_test(say, name, exe, words=(), **more):
    """one program, alone; its output under out/"""
    try:
        p = run([str(exe)] + list(words), timeout=240, env=dict(environment(), **more))
        text, status = p.stdout + p.stderr, p.returncode
    except subprocess.TimeoutExpired as e:  # (run() has killed it)
        text, status = str(e.stdout), "timeout"
    (OUT / "out" / (name + ".out")).write_text(text)
    lines = text.splitlines()
    passed = sum(l.startswith("PASS ") for l in lines)
    failed = [l for l in lines if l.startswith("FAIL ")]
    done = any(l.startswith("done ") for l in lines)
    verdict = "OK  " if status == 0 and done and not failed else "FAIL"
    say.append("%s %s: exit %s, %d PASS, %d FAIL%s" % (verdict, name, status, passed, len(failed),
                                                    "" if done else ", not finished"))
    if "check" in name:
        say.extend("      " + l[:220] for l in lines if l.startswith("frames checked "))
    if verdict == "FAIL":
        say.extend("      " + l[:220] for l in (failed[:3] + [l for l in lines if "graphics:" in l][:3] or lines[-3:]))


def device_sources():
    sources = sorted((ROOT / "port" / "graphics").glob("*.c"))
    sources += [s for s in sorted((ROOT / "port" / "window").glob("*.c"))
                if "_test" not in s.name and not s.name.startswith("window_system")]
    sources += [ROOT / "port" / "runtime" / "errors.c"]
    return [s.relative_to(ROOT) for s in sources]


def game_test_sources():
    """List the game-style C++ tests in build order, relative to the repository root."""
    return [s.relative_to(ROOT) for s in sorted((ROOT / "port/graphics").glob("*_test.cpp"))]


def build_device(say, where, cc, base):
    """the device and window as one archive; None when a file does not compile"""
    (where / "obj").mkdir(parents=True, exist_ok=True)
    jobs = [(cc, s, where / "obj" / (s.stem + ".o")) for s in device_sources()]
    plain = [c for c in cc if not c.startswith("-fpass-plugin")]
    jobs.append((plain + ["-DPORT_MACOS_BASE=%s" % base], HERE / "runtime_mac.c", where / "obj" / "runtime_mac.o"))
    built = compile_all(jobs)
    say.append("device, window, runtime: %d of %d files compile" % (sum(1 for o in built.values() if o), len(built)))
    for (_, src, obj) in jobs:
        if not built[str(src)]:
            say.append("  FAIL %s\n      %s" % (src, error_excerpt(obj)))
    if None in built.values():
        return None
    library = where / "obj" / "device.a"
    run([LLVM + "llvm-ar", "rcs", str(library)] + [str(o) for o in built.values()])
    return library


def defined(path):
    out = run([LLVM + "llvm-nm", "-g", "--defined-only", "-P", str(path)]).stdout
    return [w[0] for w in (l.split() for l in out.splitlines()) if len(w) > 1 and w[1] in "TDSBC"]


def build_tests(say, where, tests, library, link_more=()):
    """Compile and link each test and return the successful (source, program) pairs.
    Each test gives a compiler command and a source path. Append failures to say."""
    (where / "test").mkdir(parents=True, exist_ok=True)
    jobs = [(cc, src, where / "test" / (src.stem + ".o")) for cc, src in tests]
    built = compile_all(jobs)
    programs = []
    for (_, src, obj) in jobs:
        if not built[str(src)]:
            say.append("NOT COMPILED %s\n      %s" % (src, error_excerpt(obj)))
            continue
        exe = where / "test" / src.stem
        # (every object of the device: -force_load, as test.py links them all)
        p = run([LLVM + "clang++"] + TARGET + [str(obj), "-Wl,-force_load," + str(library)] + list(link_more) +
                ["-o", str(exe)])
        if p.returncode:
            obj.with_suffix(".log").write_text(p.stderr)
            say.append("NOT LINKED %s\n      %s" % (src, error_excerpt(obj)))
            continue
        programs.append((src, exe))
    return programs


def write_game_program():
    """Write the game's built-in vertex program to OUT/game_program.h.
    Read the source's name and the array's from GAME_PROGRAM in port/graphics/test.py."""
    text = (ROOT / "port" / "graphics" / "test.py").read_text()
    file, name = re.search(r'^GAME_PROGRAM = \("([^"]+)", "(\w+)"\)', text, re.M).groups()
    source = (ROOT / source_tree.path_of(file)).read_text(errors="replace")
    m = re.search(r"\b%s\[(\d+)\]\s*=\s*\{([^}]*)\}" % name, source)
    words = re.findall(r"0x[0-9a-fA-F]+", m.group(2))
    (OUT / "game_program.h").write_text("static DWORD const game_program[%s] = {\n%s\n};\n" % (m.group(1), ", ".join(words)))


TABLE = "struct { long stream, offset, format;"


def narrowed(src, where):
    """a test that declares the game's vertex attribute table with long (8 bytes here, 4 in the game): a copy with int"""
    text = (ROOT / src).read_text()
    if TABLE not in text:
        return src
    copy = where / "src" / src.name
    copy.parent.mkdir(exist_ok=True)
    copy.write_text(text.replace(TABLE, "struct { int stream, offset, format;"))
    return copy


def settings_of(name, mode, where):
    """the settings for these Mac runs beside the backend's switches: [(label, words, environment)]"""
    env = {}
    if name == "merge_test":
        env = {"HALO2_PORT_RASTER_THREADS": "4", "HALO2_PORT_VULKAN_TEXTURE_ROOM": "256"}
    elif name == "behind_test":
        env = {"HALO2_PORT_RASTER_THREADS": "1", "HALO2_PORT_FRAME_FILE": str(where / "behind.bmp"),
               "HALO2_PORT_FRAME_FILE_SECONDS": "0"}
    elif name == "frames_test":
        env = {"HALO2_PORT_RASTER_THREADS": "4"}
    if name == "faults_test":
        text = (ROOT / "port" / "graphics" / "test.py").read_text()
        block = re.search(r"^FAULTS_PARTS = (\{.*?\})", text, re.M | re.S).group(1)
        parts = re.findall(r'"(\w+)"', re.search(r'"%s": \[(.*?)\]' % ("headless" if mode == "software" else "vulkan"),
                                                block, re.S).group(1))
        return [(" " + part, [part], {"HALO2_PORT_RASTER_THREADS": "8"}) for part in parts]
    return [("", ["levels", "2"] if name == "levels_test" else [], env)]


def prepare_headers(where):
    """Copy platform headers for native pointers and return the test include folders in trial order."""
    (where / "platform").mkdir(parents=True, exist_ok=True)
    for header in (ROOT / "port" / "platform").glob("*.h"):
        text = header.read_text()
        if header.name == "game_address.h":
            text = text.replace("#if defined(__aarch64__)", "#if 0 /* port/macos/graphics/build.py: native pointers */")
        (where / "platform" / header.name).write_text(text)
    # Some tests declare library calls with 32-bit sizes. Supply only the declarations each test lacks.
    base = ('#pragma once\nextern "C" void *memcpy(void *to, const void *from, __SIZE_TYPE__ size);\n'
            'extern "C" void free(void *block);\n')
    memcmp = 'extern "C" int memcmp(const void *a, const void *b, __SIZE_TYPE__ size);\n'
    memset = 'extern "C" void *memset(void *to, int byte, __SIZE_TYPE__ size);\n'
    variants = (("base", ""), ("with_memcmp", memcmp), ("with_both", memcmp + memset), ("with_memset", memset))
    folders = []
    for name, declarations in variants:
        folder = where / name
        folder.mkdir(exist_ok=True)
        (folder / "string.h").write_text(base + declarations)
        (folder / "stdlib.h").write_text("#pragma once\n")
        folders.append(folder)
    return folders


def build_pass(say, where):
    """Build the address translation pass and return its compiler flag and window base on success."""
    source = ROOT / "port/macos/pass"
    plugin = where / "host_bias.dylib"
    flags = run([LLVM + "llvm-config", "--cxxflags"]).stdout.split()
    p = run([LLVM + "clang++"] + flags + ["-shared", "-fPIC", "-undefined", "dynamic_lookup",
                                          str(source / "host_bias.cpp"), "-o", str(plugin)])
    if p.returncode:
        say.append("the pass did not build: " + p.stderr[-1000:])
        return
    base = re.search(r"GUEST_BIAS (0x[0-9a-fA-F]+ULL)", (source / "guest_bias.h").read_text()).group(1)
    return "-fpass-plugin=" + str(plugin), base


def write_aliases(where, library):
    """Give the device's exported functions the names the Mac linker expects from the tests."""
    # the device's names are the game's as they are; Mach-O's C and C++ names have an underscore more
    device = defined(library)
    aliases = ["%s _%s" % (n, n) for n in device if re.match(r"(Direct3D|D3D|XG)\w*$", n)]
    cxx_names = {"__ZN3D3D18MakeRequestedSpaceEjj": "?MakeRequestedSpace@D3D@@YAPCKKK@Z",
                 "__ZN3D3D7CDevice17m_PushSegmentSizeE": "?m_PushSegmentSize@CDevice@D3D@@2KA",
                 "__ZN3D3D8SetFenceEj": "?SetFence@D3D@@YAKK@Z",
                 "__ZN3D3D15BlockOnResourceEP11D3DResource": "?BlockOnResource@D3D@@YAXPAUD3DResource@@@Z",
                 "__ZN3D3D7CDevice14LazySetStateVBEj": "?LazySetStateVB@CDevice@D3D@@QAAXK@Z",
                 "__ZN3D3D8PixelJar24FindSurfaceWithinTextureEP17D3DPixelContainerjjPPhPjS5_S5_S5_":
                     "?FindSurfaceWithinTexture@PixelJar@D3D@@YAXPAUD3DPixelContainer@@KIPAPAEPAK222@Z"}
    aliases += ["%s %s" % (old, new) for new, old in cxx_names.items() if old in device]
    (where / "aliases.txt").write_text("\n".join(aliases) + "\n")
    return ["-Wl,-alias_list," + str(where / "aliases.txt")]


def build_translated_tests(say, where, headers, plugin, library, link_more):
    """Try headers in order for each test and report only the first success or the last failure."""
    programs = []
    flags = [c for c in CXX if c != "-Iport/platform"]
    for source in game_test_sources():
        src = narrowed(source, where)
        for folder in headers:
            cxx = flags + ["-I" + str(folder), "-I" + str(where / "platform"), "-I" + str(OUT), plugin]
            trial = []
            got = build_tests(trial, where, [(cxx, src)], library, link_more)
            if got:
                break
        say.extend(trial)
        programs += got
    say.append("lp64+bias: %d game-style test programs built" % len(programs))
    return programs


def run_test_mode(say, where, program, mode, suffix="", **extra):
    """Run each part of a test with the settings for its graphics mode and any extra overrides."""
    src, exe = program
    for label, words, env in settings_of(src.stem, mode, where):
        if mode != "software":
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
        if mode == "vulkan-check":
            env["HALO2_PORT_GRAPHICS_CHECK"] = "1"
        env.update(extra)
        run_test(say, "%s%s (%s%s)" % (src.stem, label, mode, suffix), exe, words, **env)


def run_translated_tests(say, where, programs):
    """Run the software and Vulkan tests, then repeat four comparisons with fast math disabled."""
    for program in programs:
        run_test_mode(say, where, program, "software")
        run_test_mode(say, where, program, "vulkan")
        if program[0].stem in CHECKED:
            run_test_mode(say, where, program, "vulkan-check")

    say.append("== vulkan-check again with MVK_CONFIG_FAST_MATH_ENABLED=0")
    for program in programs:
        if program[0].stem in ("pixel_test", "merge_test", "water_test", "draw_test"):
            run_test_mode(say, where, program, "vulkan-check", ", no fast math", MVK_CONFIG_FAST_MATH_ENABLED="0")


def translated(say):
    """Build and run the game-style graphics tests with native pointers and translated game addresses."""
    where = OUT / "bias"
    headers = prepare_headers(where)
    built = build_pass(say, where)
    if built is None:
        return
    plugin, base = built
    cc = [c if c != "-Iport/platform" else "-I" + str(where / "platform") for c in CC] + [plugin]
    library = build_device(say, where, cc, base)
    if library is None:
        return
    write_game_program()
    link_more = write_aliases(where, library)
    programs = build_translated_tests(say, where, headers, plugin, library, link_more)
    run_translated_tests(say, where, programs)


def main():
    shutil.rmtree(OUT, ignore_errors=True)
    (OUT / "out").mkdir(parents=True)
    say = ["== plain build"]
    library = build_device(say, OUT, CC, "0ull")
    if library is None:
        return finish(say, 1)
    # build and run the host C tests, then build the game-style C++ tests (with the game's own 4-byte layout)
    tests = [(CC, pathlib.Path("port/graphics/host") / (n + "_test.c")) for n in HOST_TESTS]
    for src, exe in build_tests(say, OUT, tests, library):
        run_test(say, src.stem, exe)
    say.append("== plain build, game-style tests")
    cxx = game_test_sources()
    got = build_tests(say, OUT, [(CXX, s) for s in cxx], library)
    say.append("%d of %d build" % (len(got), len(cxx)))
    say.append("== Vulkan probe (out/vk_probe.txt)")
    probe = OUT / "vk_probe"
    p = run([LLVM + "clang"] + TARGET + ["-I/opt/homebrew/include", str(HERE / "vk_probe.c"), "-o", str(probe)])
    if p.returncode == 0:
        p = run([str(probe), "/opt/homebrew/lib/libMoltenVK.dylib"], timeout=60)
        (OUT / "out" / "vk_probe.txt").write_text(p.stdout)
        say.append(p.stdout.rstrip())
    else:
        say.append(p.stderr[-1000:])
    say.append("== lp64+bias build")
    translated(say)
    return finish(say, 0)


def finish(say, status):
    text = "\n".join(say) + "\n"
    (OUT / "summary.txt").write_text(text)
    print(text)
    return status


if __name__ == "__main__":
    raise SystemExit(main())
