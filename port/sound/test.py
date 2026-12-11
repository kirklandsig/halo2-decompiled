"""Build the silent device, verify its ABI against game objects and run its callers."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
SOUND = ROOT / "port" / "sound"
OUT = ROOT / "build" / "port" / "sound"
CALLERS = ("unknown_21e4b0", "unknown_21e330", "unknown_221490", "unknown_191270",
           "unknown_21fa80", "unknown_124f90", "unknown_2ae170", "sound_stream_flush")
GAME_SUPPORT = ("unknown_21e230", "unknown_21e270", "unknown_12c040", "unknown_0e4050",
                "crc", "unknown_218850", "unknown_13b390", "unknown_17ca10")
FAMILIES = ("startup", "frame", "buffer", "stream", "decoder", "effects", "game")
# Lane 7 reads this literal for a whole-game build. The first include
# directory holds a C view only while the platform header needs one.
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-m32", "-std=c99", "-O1", "-mstackrealign",
              "-fms-extensions", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64",
              "-Ibuild/port/sound/include", "-Iport/platform"]
GAME_CXX = ["clang++", "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10",
            "-msse", "-msse2", "-std=gnu++11", "-fms-extensions", "-fms-compatibility",
            "-fasm-blocks", "-Xclang", "-fno-wchar", "-Wno-error=address-of-temporary",
            "-Wno-c++11-narrowing", "-fno-exceptions", "-fno-rtti", "-fcheck-new", "-w",
            "-Xclang", "-fdefault-calling-conv=fastcall", "-DGAME_BUILD=1", "-O1"]
LINK = ["clang", "--target=i686-linux-gnu", "-m32", "-no-pie", "-Wl,--gc-sections"]
SECTIONS = ["-ffunction-sections", "-fdata-sections"]
RESET_COUNTER = "g_dwDirectSoundDeltaPanicCount"


def run(cmd, log, **kwargs):
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace",
                       timeout=60, **kwargs)
    log.write("$ " + " ".join(map(str, cmd)) + "\n" + p.stdout + p.stderr)
    if p.returncode:
        raise RuntimeError((p.stdout + p.stderr)[-5000:] or f"{cmd[0]} exited {p.returncode}")
    return p.stdout


def compile_one(command, source, prefix, log):
    obj = OUT / "obj" / (prefix + source.stem + ".o")
    run(command + SECTIONS + ["-c", source, "-o", obj], log)
    return obj


def llvm_nm():
    for name in ["llvm-nm"] + [f"llvm-nm-{n}" for n in range(24, 13, -1)]:
        if shutil.which(name):
            return name
    raise RuntimeError("llvm-nm is required to measure the game objects")


def symbols(nm, obj, flag, log):
    lines = run([nm, flag, "--extern-only", "--format=posix", obj], log).splitlines()
    return {line.split()[0] for line in lines if line.split()}


def strip_comments(source):
    return re.sub(r"/\*.*?\*/|//[^\n]*", " ", source, flags=re.S)


def prepare_header(platform):
    """Expose the same records and declarations to C until the four object bodies are guarded."""
    original = (platform / "sound_device.h").read_text()
    directory = OUT / "include"
    directory.mkdir(parents=True, exist_ok=True)
    dest = directory / "sound_device.h"
    clean = strip_comments(original)
    probe = subprocess.run(RUNTIME_CC[:7] + ["-I" + str(platform), "-x", "c", "-fsyntax-only", "-"],
                           input="#include <sound_device.h>\n", text=True, capture_output=True)
    if probe.returncode == 0:
        dest.unlink(missing_ok=True)
        return clean
    pattern = r"(?ms)^(struct (?:XMediaObject|IDirectSound(?:Buffer|Stream)?))\s*\{.*?^\};"
    view, count = re.subn(pattern, r"\1;", clean)
    if count != 4:
        raise RuntimeError(probe.stderr)
    content = "/* C view of the selected platform sound declarations. */\n" + view
    if not dest.exists() or dest.read_text() != content:
        dest.write_text(content)
    return clean


def inventory(header, nm, callers, log):
    declared = set(re.findall(r"\bWINAPI\s+(\w+)\s*\(", header))
    virtual = set()
    for tag, kind in (("IDirectSoundStream", "stream"), ("XMediaObject", "decoder")):
        body = re.search(r"struct " + tag + r"\s*\{(.*?)\n\};", header, re.S).group(1)
        for method in re.findall(r"virtual\s+\w+\s+(\w+)\(", body):
            if not method.startswith("port_slot"):
                virtual.add(kind + "." + method)
    imports = set().union(*(symbols(nm, obj, "--undefined-only", log) for obj in callers))
    if RESET_COUNTER not in imports:
        raise RuntimeError("the frame caller no longer references the reset counter")
    direct = {}
    for symbol in imports:
        match = re.fullmatch(r"_(\w+)@\d+", symbol)
        if match and match[1] in declared:
            direct[match[1]] = symbol
    if declared != direct.keys():
        raise RuntimeError("sound declarations missing from the compiled callers: " +
                           ", ".join(sorted(declared - direct.keys())))
    # Member forms in the game compile to their named entry. Ignore comments.
    patterns = set()
    for folder in (ROOT / "src", ROOT / "include"):
        for path in folder.rglob("*"):
            if path.suffix in (".cpp", ".c", ".h", ".inl"):
                source = strip_comments(path.read_text(errors="replace"))
                patterns.update(re.findall(r"\b(\w+)\s*\(", source))
    for call in declared | virtual:
        member = call.rsplit("_", 1)[-1].rsplit(".", 1)[-1]
        if call not in patterns and member not in patterns:
            raise RuntimeError(f"no source call for {call}")
    media = strip_comments((ROOT / "src/unknown_2ae170.cpp").read_text())
    driver = strip_comments((ROOT / "src/unknown_21e330.cpp").read_text())
    receivers = {"decoder": r"\bm_decoder", "stream": r"(?:\bstream->stream|\(\*stream\))"}
    for key in virtual:
        kind, method = key.split(".")
        if not re.search(receivers[kind] + r"->" + method + r"\s*\(", media + driver):
            raise RuntimeError(f"no call through the {kind} table for {method}")
    return direct, virtual


def link_objects(objects, nm, log):
    """Give each complete Microsoft name a distinct ELF name, as the whole-game link does."""
    names = set()
    for obj in objects:
        names.update(symbols(nm, obj, "--defined-only", log))
        names.update(symbols(nm, obj, "--undefined-only", log))
    mapping = OUT / "names.map"
    mapping.write_text("".join(f"{name} {name.replace('@', '~')}\n" for name in sorted(names) if "@" in name))
    result = {}
    for obj in objects:
        dest = OUT / "link" / obj.name
        run(["objcopy", "--redefine-syms=" + str(mapping), obj, dest], log)
        result[obj] = dest
    return result


def game_support(game, name, log):
    # The ratio helper and one virtual send exist only inline in their own
    # units. Force their ordinary out-of-line copies for the real callers.
    if name in ("unknown_0e4050", "unknown_2ae170"):
        path = OUT / ("keep_" + name + ".cpp")
        body = '/* Retain the inline game helper referenced by another unit. */\n'
        if name == "unknown_2ae170":
            body += '#define __forceinline inline\n'
        body += f'#include "{name}.cpp"\n'
        if name == "unknown_0e4050":
            body += 'auto *volatile keep_ratio = &function_12aff0;\n'
        else:
            body += ('void keep_send(c_sound_effects *e, s_mixbin_settings *bins) {\n'
                     '    e->c_sound_effects::add_send(0, 0, s_decibels(0ul), bins);\n}\n')
        path.write_text(body)
        return compile_one(game + ["-fno-inline-functions", "-I" + str(ROOT / "src")], path, "game_", log)
    return compile_one(game, ROOT / "src" / (name + ".cpp"), "game_", log)


def measure(args, log):
    header = prepare_header(args.platform)
    host = RUNTIME_CC[:-2] + ["-I" + str(OUT / "include"), "-I" + str(args.platform),
                              "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter"]
    game = GAME_CXX + ["-include", args.compat / "msvc.h", "-I" + str(args.compat),
                       "-I" + str(args.platform), "-I" + str(ROOT / "include")]
    nm = llvm_nm()
    callers = {s: compile_one(game, ROOT / "src" / (s + ".cpp"), "game_", log) for s in CALLERS}
    direct, virtual = inventory(header, nm, callers.values(), log)
    expected = set(direct) | virtual
    census = f"{len(direct)} named calls from {len(callers)} game objects and {len(virtual)} virtual methods"
    if args.baseline:
        return [census, f"Start: 0 of {len(expected)} sound calls checked"], True

    native = [compile_one(host, p, "sound_", log) for p in sorted(SOUND.glob("*.c"))
              if "_test" not in p.stem]
    defined = set().union(*(symbols(nm, obj, "--defined-only", log) for obj in native))
    exports = {n for n in defined if re.fullmatch(r"[_@]\w+@\d+", n)}
    unexpected = {n for n in defined - exports - {RESET_COUNTER} if not n.startswith("sound_")}
    if unexpected:
        raise RuntimeError("unexpected device exports: " + ", ".join(sorted(unexpected)))
    if exports != set(direct.values()) or RESET_COUNTER not in defined:
        raise RuntimeError("game and device symbols differ: " + ", ".join(sorted(exports ^ set(direct.values()))) +
                           ("; missing reset counter" if RESET_COUNTER not in defined else ""))

    families = FAMILIES[:FAMILIES.index(args.through) + 1]
    runtime = [compile_one(host, p, "runtime_", log) for p in sorted(args.runtime.glob("*.c"))
               if "_test" not in p.stem]
    if not runtime:
        raise RuntimeError("no runtime sources in " + str(args.runtime))
    runtime.append(compile_one(host, args.compat / "msvc_runtime.c", "compat_", log))
    observe = compile_one(host, SOUND / "observe_test.c", "inspect_", log)
    tests = {f: compile_one(game, SOUND / (f + "_test.cpp"), "test_", log) for f in families}
    support = []
    if "game" in families:
        support = [callers[n] for n in ("unknown_21e4b0", "unknown_21e330", "unknown_221490",
                                        "unknown_191270", "sound_stream_flush")]
        support.extend(game_support(game, name, log) for name in (*GAME_SUPPORT, "unknown_2ae170"))
    objects = link_objects([*native, *runtime, observe, *tests.values(), *support], nm, log)
    report = [census, f"ABI: {len(exports)} named calls and the per-frame counter match the game objects"]
    passed, failed = set(), set()
    ok = True
    for family, test in tests.items():
        binary = OUT / (family + "_test")
        inputs = [test, observe, *native, *runtime] + (support if family == "game" else [])
        wrap = ["-Wl,--wrap=?function_1915f0~~YIXXZ"] if family == "game" else []
        run(LINK + wrap + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-o", binary] +
            [objects[obj] for obj in inputs] + ["-lpthread", "-lm"], log)
        env = dict(os.environ, HALO2_PORT_ROOT=str(OUT / "host"), HALO2_PORT_GAMEPADS="0")
        p = subprocess.run([binary], cwd=OUT, env=env, capture_output=True, text=True, timeout=15)
        log.write(p.stdout + p.stderr)
        group, group_failed = set(), set()
        done = False
        for line in p.stdout.splitlines():
            if line == "DONE":
                done = True
                continue
            fields = line.split(" ", 2)
            if len(fields) == 3 and fields[0] in ("PASS", "FAIL"):
                label = fields[1]
                if fields[0] == "FAIL":
                    failed.add(label)
                    group_failed.add(label)
                    report.append(line)
                elif label in expected:
                    group.add(label)
                elif not label.startswith("test."):
                    raise RuntimeError("unrecognized check: " + line)
        if not done or (p.returncode and not (p.returncode == 1 and group_failed)):
            ok = False
            report.append(f"{family}: stopped with exit {p.returncode}; see test.log")
        else:
            passed.update(group)
        report.append(f"{family}: {len(group - failed)} distinct calls passing, "
                      f"{p.stdout.count('PASS ')} checks passed")
    passed -= failed
    missing = sorted(expected - passed)
    report.append(f"End: {len(passed)} of {len(expected)} sound calls implemented and passing")
    if missing:
        report.append("without passing checks: " + ", ".join(missing))
    return report, ok and not failed and (args.through != FAMILIES[-1] or not missing)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for folder in ("platform", "compat", "runtime"):
        parser.add_argument("--" + folder, type=Path, default=SOUND.parent / folder)
    parser.add_argument("--through", choices=FAMILIES, default=FAMILIES[-1])
    parser.add_argument("--baseline", action="store_true", help="count calls using only the game objects")
    parser.add_argument("--prepare", action="store_true", help="prepare the current platform header for a C build")
    args = parser.parse_args()
    for folder in ("platform", "compat", "runtime"):
        setattr(args, folder, getattr(args, folder).resolve())
    if args.prepare:
        prepare_header(args.platform)
        return 0
    for folder in ("obj", "link", "host"):
        (OUT / folder).mkdir(parents=True, exist_ok=True)
    with (OUT / "test.log").open("w") as log:
        try:
            report, ok = measure(args, log)
        except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
            report, ok = [str(error)], False
    summary = "\n".join(report) + "\n"
    (OUT / "summary.txt").write_text(summary)
    print(summary, end="")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
