#!/usr/bin/env python3
"""port/macos/link_game.py: the whole game as one arm64 image for port/macos/loader, built on a Mac.

    python3 port/macos/link_game.py            (after port/macos/test/run.sh and port/macos/link_pc.sh)

Reuse the PC build's object order, inline function sources and choices of symbol definitions.
The LLVM pass in port/macos/pass moves the game's memory accesses into the loader's address window.

The loader starts the game and connects missing functions to their Mac implementations.
A call through an empty slot stops the run. Missing data gets zero-filled storage.

Start at main for the steps from compiling the sources to linking game.elf."""

import argparse
import concurrent.futures
import csv
import os
import re
import shutil
import subprocess
import sys
from collections import namedtuple
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "port"))
from linker.common import load_file  # noqa: E402


# Plain C sources the Mac adds to the game image.
GUEST_C = ["port/macos/guest/strings.c"]

# llvm-nm type letters. Weak and common definitions count when joining fields.
STRONG_DEFINITIONS = "TDBR"
DEFINITIONS = STRONG_DEFINITIONS + "VWC"
UNDEFINED_WEAK = "wv"

MISSING_DATA_BYTES = 4096  # zero-filled space for each undefined data symbol
SHARED_SPACING = 4096  # host_bias.cpp advances one 4 KB page per name in pass/shared.h

BuildTools = namedtuple("BuildTools", "probe link arm env")
CompiledSources = namedtuple("CompiledSources", "port_sources inline_sources failed")


def run(command):
    """Return the command's output or stop with the end of its diagnostics."""
    done = subprocess.run([str(c) for c in command], capture_output=True, text=True)
    if done.returncode:
        sys.exit("link_game.py: %s failed:\n%s" % (Path(str(command[0])).name, (done.stdout + done.stderr)[-3000:]))
    return done.stdout


def load_build_tools(pc, out):
    """Check the PC link and load the build scripts with the Mac's compiler pass enabled."""
    plugin = out / "guest_bias.dylib"
    if not (pc / "objects.rsp").exists() or not plugin.exists():
        sys.exit("link_game.py: run port/macos/test/run.sh and port/macos/link_pc.sh first")
    os.environ["HALO2_PORT_ARM64_BIAS"] = str(plugin)
    probe = load_file(ROOT / "port/probe.py", "port_probe")
    link = load_file(ROOT / "port/link.py", "port_link")
    arm = load_file(ROOT / "port/compat/not_x86/link_arm.py", "link_arm")
    env = dict(os.environ, LC_ALL="C", LANG="C")
    arm.ENV = env
    return BuildTools(probe, link, arm, env)


def compile_game(out, jobs):
    """Rebuild the game's arm64 objects and prepare the folders for the rest of the link."""
    # Clear old objects first. The link takes a game object just because the file exists.
    game = ROOT / "build/port/macos-game/obj"
    shutil.rmtree(game, ignore_errors=True)
    print(run([sys.executable, "port/probe.py", "--compiler", "clang", "--target", "arm64-32", "--objects", "--opt", "2",
               "--tag", "macos-game", "--jobs", jobs]).split("\n")[0])
    for name in ("own", "units", "copies"):
        (out / name).mkdir(parents=True, exist_ok=True)
    return game


def compile_port_and_units(pc, out, tools, pool):
    """Compile the port files that run in the image and the PC link's inline function sources."""
    probe, link, arm, env = tools
    settings = argparse.Namespace(compiler="clang", target="arm64-32", std="gnu++11", cc="cdecl", compat="port/compat",
                                  platform="port/platform", host_dirs=[], game_build=True, no_game_build=False)

    def compile_one(job):
        """Compile one source with the flags for its language and role in the image."""
        source, obj = job
        if source in GUEST_C:
            done = probe.arm_object(["clang", "--target=thumbv7-pc-windows-msvc", "-D__ELF__=1", "-DPORT_ARM64_32=1",
                                     "-ffreestanding", "-fno-builtin", "-std=gnu11", "-O2", source], obj, env)
        elif source in arm.GAME_C:
            done = arm.game_c(probe, source, obj)
        else:
            cmd = [c for c in probe.command(settings, source, out) if c != "-fsyntax-only"]
            defines = ["-DPORT_ONLINE_NATIVE"] if source.startswith("port/online/") else []
            if source.endswith("member_tables.cpp"):
                defines.append(link.MEMBER_TABLES_DEFINE)  # this member call passes the object first, too
            done = probe.arm_object(cmd[:-1] + defines + ["-O2", cmd[-1]], obj, env)
        return source, done.returncode, done.stderr

    files = {link.port_object_stem(f): f for f in link.port_link_files()}
    port_sources = {stem: f for stem, f in files.items() if f.endswith(".cpp") or f in arm.GAME_C}
    inline_sources = {f.stem: str(f) for f in (pc / "keep").glob("*.cpp")}
    jobs = [(f, out / "own" / (stem + ".o")) for stem, f in port_sources.items()] + \
        [(f, out / "units" / (stem + ".o")) for stem, f in inline_sources.items()] + \
        [(f, out / "own" / (Path(f).stem + ".o")) for f in GUEST_C]
    bad = [done for done in pool.map(compile_one, jobs) if done[1]]
    print("units and the port's game-side files: %d of %d compile" % (len(jobs) - len(bad), len(jobs)))
    for source, _, text in bad:
        print("  not built: %s: %s" % (source, next((line for line in text.split("\n") if "error" in line), "")[:200]))
    failed = {source for source, _, _ in bad}
    return CompiledSources(port_sources, inline_sources, failed)


def pc_object_stem(path):
    """Remove the PC link's five-digit object number, if present."""
    return re.sub(r"^\d{5}_", "", path.stem)


def collect_objects(pc, out, game, sources):
    """Follow the PC link order, then append the remaining port objects and the Mac's guest C objects."""
    port_sources, inline_sources, failed = sources
    objects, seen = [], set()
    for path in map(Path, (pc / "objects.rsp").read_text().split()):
        stem = pc_object_stem(path)
        if stem in port_sources:
            obj = out / "own" / (stem + ".o") if port_sources[stem] not in failed else None
        elif stem in inline_sources:
            obj = out / "units" / (stem + ".o") if inline_sources[stem] not in failed else None
        else:
            obj = game / (stem + ".o") if (game / (stem + ".o")).exists() else None
        if obj:
            objects.append(obj)
            seen.add(stem)
    left = [s for s in port_sources if s not in seen and port_sources[s] not in failed]
    print("port files the PC list does not name:", " ".join(port_sources[s] for s in left))
    objects += [out / "own" / (s + ".o") for s in left]
    objects += [out / "own" / (Path(f).stem + ".o") for f in GUEST_C if f not in failed]
    return objects


def read_symbols(obj):
    """Read the symbol names and type letters from one object."""
    lines = run(["llvm-nm", "-P", obj]).splitlines()
    return [(words[0], words[1]) for words in map(str.split, lines)]


def index_definitions(tables):
    """List the objects that define each symbol in link order."""
    where = {}
    for obj, names in tables.items():
        for name, kind in names:
            if kind in DEFINITIONS:
                where.setdefault(name, []).append(obj)
    return where


def join_fields(pc, where):
    """Recreate the PC link's aliases for fields at fixed offsets inside larger records."""
    records = {m.group(1): name for name in where for m in [re.match(r"\?(\w+)@@3", name)] if m}
    weak, joins, unjoined = {}, [], 0
    with open(pc / "inside.tsv") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            if row["verdict"] != "joined":
                continue
            if row["mangled"] not in where or row["record"] not in records:
                unjoined += 1
                continue
            joins.append('"%s" = "%s" + %s;' % (row["mangled"], records[row["record"]], row["at"]))
            # Weaken the field's separate definition so the linker can use the alias.
            for obj in where[row["mangled"]]:
                weak.setdefault(obj, []).append(row["mangled"])
    return weak, joins, unjoined


def mark_port_replacements(tables, weak):
    """Weaken definitions that compete with the port's replacements, including decorated names."""
    # The object marked port_link_replaces_NAME supplies NAME.
    replaced = 0
    for marked, table in tables.items():
        for mark in [n[len("port_link_replaces_"):] for n, k in table if n.startswith("port_link_replaces_")]:
            own_name = re.compile(r"(_?%s(@\d+)?|\?%s@.*)$" % (mark, mark))
            for obj, names in tables.items():
                hits = [n for n, k in names if k in DEFINITIONS and obj != marked and own_name.match(n)]
                weak.setdefault(obj, []).extend(hits)
                replaced += len(hits)
    print("%d names replaced by the port's" % replaced)


def mark_duplicates(pc, objects, tables, where, weak):
    """Weaken duplicate definitions in the objects the PC link set aside."""
    for path in (pc / "aside").glob("*.o"):
        stem = pc_object_stem(path)
        for obj in objects:
            if obj.stem == stem:
                weak.setdefault(obj, []).extend(n for n, k in tables[obj] if k in STRONG_DEFINITIONS and len(where[n]) > 1)


def prepare_link_objects(pc, out, arm, pool, objects):
    """Apply the PC link's symbol choices to numbered arm64 copies and write the linker aliases."""
    tables = dict(zip(objects, pool.map(read_symbols, objects)))
    where = index_definitions(tables)
    weak, joins, unjoined = join_fields(pc, where)
    mark_port_replacements(tables, weak)
    mark_duplicates(pc, objects, tables, where, weak)

    def copy_object(numbered):
        """Copy one object with the selected definitions weakened and decorated names rewritten."""
        number, obj = numbered
        new, names = out / "copies" / ("%05d_%s" % (number, obj.name)), out / "copies" / ("%05d.map" % number)
        # Use the same spelling for decorated names in the objects, joins.ld and the shared symbol table.
        names.write_text("".join("%s %s\n" % (n, n.replace("@", "~"))
                                 for n in sorted({n for n, _ in tables[obj]}) if "@" in n))
        run(["llvm-objcopy"] + arm.GAME_COPY + ["--weaken-symbol=" + n for n in weak.get(obj, [])] +
            ["--redefine-syms=" + str(names), obj, new])
        names.unlink()
        return new

    copies = list(pool.map(copy_object, enumerate(objects)))
    memory = out / "memory.o"
    run(["clang", "--target=aarch64-linux-gnu", "-c", "port/macos/memory.s", "-o", memory])
    copies.append(memory)
    (out / "joins.ld").write_text("\n".join(joins).replace("@", "~") + "\n")
    return copies, joins, unjoined


def find_missing_symbols(pool, copies, joins):
    """Find the names still missing after accounting for aliases, constructors and shared variables.
    Return all missing names, the ones treated as data, and the addresses of shared variables.
    In the image's spelling, names containing ~~3 or starting with ??_ count as data, except
    for the ??_U and ??_V prefixes in the second test. Other missing names get function slots."""
    defined, wanted = set(), set()
    for names in pool.map(read_symbols, copies):
        for name, kind in names:
            if kind == "U":
                wanted.add(name)
            elif kind not in UNDEFINED_WEAK:
                defined.add(name)
    defined |= {j.split('"')[1].replace("@", "~") for j in joins} | {"__start_game_starts", "__stop_game_starts"}
    header = Path("port/macos/pass/shared.h").read_text()
    shared_at = int(re.search(r"^#define\s+SHARED_AT\s+(0x[0-9a-fA-F]+)", header, re.M).group(1), 16)
    shared = re.findall(r'^SHARED\("(.*)"\)', header, re.M)
    places = {n.replace("@", "~"): shared_at + i * SHARED_SPACING for i, n in enumerate(shared)}
    missing = sorted(wanted - defined - set(places))
    data = [n for n in missing if re.search(r"~~3|^\?\?_(?![UV])", n)]
    return missing, data, places


def build_stand_ins(out, missing, data, places):
    """Assemble storage for missing data and calls through loader slots for missing functions."""
    text = []
    for name in missing:
        if name in data:
            text.append('.section ".bss.stand_in","aw",%%nobits\n.p2align 4\n.globl "%s"\n"%s":\n.skip %d\n'
                        % (name, name, MISSING_DATA_BYTES))
        else:
            # The loader fills the slot with the Mac function of that name. An empty slot stops the run.
            text.append('.section ".text.stand_in","ax"\n.globl "{0}"\n.type "{0}",%function\n"{0}":\n'
                        'adrp x16, "port_mac_slot.{0}"\nldr x16, [x16, :lo12:"port_mac_slot.{0}"]\n'
                        'cbz x16, 1f\nbr x16\n1:\nbrk #1\n'
                        '.section ".data.port_mac_slots","aw"\n.p2align 3\n.globl "port_mac_slot.{0}"\n'
                        '"port_mac_slot.{0}":\n.quad 0\n'.format(name))

    # Give each shared variable the same address that host_bias.cpp assigns it from shared.h.
    text += ['.globl "%s"\n.set "%s", %#x\n' % (n, n, at) for n, at in places.items()]
    # Reference both ends of the constructor list so the linker defines them for the loader.
    text.append('.section ".data.port_mac_starts","aw"\n.word __start_game_starts, __stop_game_starts\n')
    (out / "stand_ins.s").write_text("".join(text))
    run(["clang", "--target=aarch64-linux-gnu", "-c", out / "stand_ins.s", "-o", out / "stand_ins.o"])
    (out / "stand_ins.txt").write_text("\n".join(missing) + "\n")


def link_image(out, copies):
    """Link the ordered objects and stand-ins into the loader's arm64 image."""
    (out / "objects.rsp").write_text("\n".join(map(str, copies + [out / "stand_ins.o"])) + "\n")
    program = out / "game.elf"
    program.unlink(missing_ok=True)
    run(["ld.lld", "-static", "--allow-multiple-definition", "--no-demangle", "-e", "0", "--image-base=0x20000000",
         "-z", "max-page-size=0x4000", "-z", "separate-loadable-segments", "@" + str(out / "objects.rsp"),
         out / "joins.ld", "-o", program])
    return program


def main():
    """Build the Mac game image from the PC link's lists and report what went into it."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--pc", default="mac", help="the PC pass's folder under build/port (mac)")
    ap.add_argument("--jobs", type=int, default=8)
    args = ap.parse_args()
    os.chdir(ROOT)
    pc, out = ROOT / "build/port" / args.pc, ROOT / "build/port/macos"
    tools = load_build_tools(pc, out)
    pool = concurrent.futures.ThreadPoolExecutor(args.jobs)

    game = compile_game(out, args.jobs)
    sources = compile_port_and_units(pc, out, tools, pool)
    objects = collect_objects(pc, out, game, sources)
    copies, joins, unjoined = prepare_link_objects(pc, out, tools.arm, pool, objects)
    missing, data, places = find_missing_symbols(pool, copies, joins)
    build_stand_ins(out, missing, data, places)
    program = link_image(out, copies)

    print("%d objects, %d names joined (%d rows had no such name here), %d stand-ins (%d of them data)" %
          (len(copies), len(joins), unjoined, len(missing), len(data)))
    print("%s: %d bytes" % (program.relative_to(ROOT), program.stat().st_size))


if __name__ == "__main__":
    main()
