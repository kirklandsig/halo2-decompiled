#!/usr/bin/env python3
"""port/macos/link_game.py: the whole game as one arm64 image for port/macos/loader, built on a Mac.

    python3 port/macos/link_game.py            (after port/macos/link_pc.sh)

port/compat/not_x86/link_arm.py does the same for ARM Linux, and this takes what it takes from a PC link's folder: the
order of the objects, the units for inline functions, the joined names and the names set aside. The differences: the
game's objects take the window's pass (port/macos/pass), the port's C files that need Linux are not there, and every name
the image lacks gets a stand-in (a function that stops the run, so the loader can say its name; data of zeros). The
image starts no game yet: it is for finding what a Mac has to supply, in the order the game asks."""

import argparse
import concurrent.futures
import csv
import importlib.util
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.dont_write_bytecode = True


# plain C inside the image, by its file name
GUEST_C = ["port/macos/guest/strings.c", "port/macos/guest/vblank_wait.c"]
# the functions a file of port/macos/guest stands before, the game's own or the port's in its place: they take this name
BEFORE = {"?main_time_wait_for_vblank@@YAXXZ": "port_mac_vblank_original"}


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def run(command, **more):
    done = subprocess.run([str(c) for c in command], capture_output=True, text=True, **more)
    if done.returncode:
        sys.exit("link_game.py: %s failed:\n%s" % (Path(str(command[0])).name, (done.stdout + done.stderr)[-3000:]))
    return done.stdout


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--pc", default="mac", help="the PC pass's folder under build/port (mac)")
    ap.add_argument("--jobs", type=int, default=8)
    args = ap.parse_args()
    os.chdir(ROOT)
    pc, out = ROOT / "build/port" / args.pc, ROOT / "build/port/macos"
    plugin = out / "guest_bias.dylib"
    if not (pc / "objects.rsp").exists() or not plugin.exists():
        sys.exit("link_game.py: run port/macos/test/run.sh and port/macos/link_pc.sh first")
    os.environ["HALO2_PORT_ARM64_BIAS"] = str(plugin)
    probe, link = load("port_probe", ROOT / "port/probe.py"), load("port_link", ROOT / "port/link.py")
    arm = load("link_arm", ROOT / "port/compat/not_x86/link_arm.py")
    env = dict(os.environ, LC_ALL="C", LANG="C")
    arm.ENV = env
    pool = concurrent.futures.ThreadPoolExecutor(args.jobs)

    # every time, and from nothing: an object kept from an earlier build holds the game as it was before an update
    game = ROOT / "build/port/macos-game/obj"
    shutil.rmtree(game, ignore_errors=True)
    print(run([sys.executable, "port/probe.py", "--compiler", "clang", "--target", "arm64-32", "--objects", "--opt", "2",
               "--tag", "macos-game", "--jobs", args.jobs]).split("\n")[0])
    for name in ("own", "units", "copies"):
        (out / name).mkdir(parents=True, exist_ok=True)

    # ---- the units, the port's C++ and the four C files that take the game's side
    settings = argparse.Namespace(compiler="clang", target="arm64-32", std="gnu++11", cc="cdecl", compat="port/compat",
                                  platform="port/platform", host_dirs=[], game_build=True, no_game_build=False)

    def compile_one(job):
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
    own = {stem: f for stem, f in files.items() if f.endswith(".cpp") or f in arm.GAME_C}
    units = {f.stem: str(f) for f in (pc / "keep").glob("*.cpp")}
    jobs = [(f, out / "own" / (stem + ".o")) for stem, f in own.items()] + \
        [(f, out / "units" / (stem + ".o")) for stem, f in units.items()] + [(f, out / "own" / (Path(f).stem + ".o")) for f in GUEST_C]
    bad = [done for done in pool.map(compile_one, jobs) if done[1]]
    print("units and the port's game-side files: %d of %d compile" % (len(jobs) - len(bad), len(jobs)))
    for source, _, text in bad:
        print("  not built: %s: %s" % (source, next((l for l in text.split("\n") if "error" in l), "")[:200]))
    failed = {source for source, _, _ in bad}

    objects, seen = [], set()
    for path in map(Path, (pc / "objects.rsp").read_text().split()):
        stem = re.sub(r"^\d{5}_", "", path.stem)
        if stem in own:
            obj = out / "own" / (stem + ".o") if own[stem] not in failed else None
        elif stem in units:
            obj = out / "units" / (stem + ".o") if units[stem] not in failed else None
        else:
            obj = game / (stem + ".o") if (game / (stem + ".o")).exists() else None
        if obj:
            objects.append(obj)
            seen.add(stem)
    left = [s for s in own if s not in seen and own[s] not in failed]
    print("port files the PC list does not name:", " ".join(own[s] for s in left))
    objects += [out / "own" / (s + ".o") for s in left]

    objects += [out / "own" / (Path(f).stem + ".o") for f in GUEST_C if f not in failed]

    # ---- names: joins and what the PC link set aside (as link_arm.py)
    def symbols(obj):
        return [(line.split()[0], line.split()[1]) for line in run(["llvm-nm", "-P", obj]).splitlines()]

    tables = dict(zip(objects, pool.map(symbols, objects)))
    where = {}
    for obj, names in tables.items():
        for name, kind in names:
            if kind in "TDBRVWC":
                where.setdefault(name, []).append(obj)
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
            for obj in where[row["mangled"]]:
                weak.setdefault(obj, []).append(row["mangled"])
    # the port's replacements (port/link/*.cpp): an object marked port_link_replaces_NAME has the NAME that wins.
    # port/link.py applies the marks as it links; the pass this link starts from stops short of that
    replaced = 0
    for marked, table in tables.items():
        for mark in [n[len("port_link_replaces_"):] for n, k in table if n.startswith("port_link_replaces_")]:
            own_name = re.compile(r"(_?%s(@\d+)?|\?%s@.*)$" % (mark, mark))
            for obj, names in tables.items():
                hits = [n for n, k in names if k in "TDBRVWC" and obj != marked and own_name.match(n)]
                weak.setdefault(obj, []).extend(hits)
                replaced += len(hits)
    print("%d names replaced by the port's" % replaced)
    for path in (pc / "aside").glob("*.o"):
        stem = re.sub(r"^\d{5}_", "", path.stem)
        for obj in objects:
            if obj.stem == stem:
                weak.setdefault(obj, []).extend(n for n, k in tables[obj] if k in "TDBR" and len(where[n]) > 1)

    guests = {out / "own" / (Path(f).stem + ".o") for f in GUEST_C}

    def copy(numbered):
        number, obj = numbered
        new, names = out / "copies" / ("%05d_%s" % (number, obj.name)), out / "copies" / ("%05d.map" % number)
        # a definition another file stands before is renamed; who calls the name reaches that file
        own_names = {n for n, k in tables[obj] if k in "TW"} if obj not in guests else set()
        names.write_text("".join("%s %s\n" % (n, n in own_names and BEFORE.get(n) or n.replace("@", "~"))
                                 for n in sorted({n for n, _ in tables[obj]}) if "@" in n))
        run(["llvm-objcopy"] + arm.GAME_COPY + ["--weaken-symbol=" + n for n in weak.get(obj, [])] +
            ["--redefine-syms=" + str(names), obj, new])
        names.unlink()
        return new

    copies = list(pool.map(copy, enumerate(objects)))
    memory = out / "memory.o"
    run(["clang", "--target=aarch64-linux-gnu", "-c", "port/macos/memory.s", "-o", memory])
    copies.append(memory)
    (out / "joins.ld").write_text("\n".join(joins).replace("@", "~") + "\n")

    # ---- a stand-in for every name that is still missing
    defined, wanted = set(), set()
    for names in pool.map(symbols, copies):
        for name, kind in names:
            if kind == "U":
                wanted.add(name)
            elif kind not in "wv":
                defined.add(name)
    defined |= {j.split('"')[1].replace("@", "~") for j in joins} | {"__start_game_starts", "__stop_game_starts"}
    shared = re.findall(r'^SHARED\("(.*)"\)', Path("port/macos/pass/shared.h").read_text(), re.M)
    places = {n.replace("@", "~"): 0x1f000000 + i * 0x1000 for i, n in enumerate(shared)}
    missing = sorted(wanted - defined - set(places))
    data = [n for n in missing if re.search(r"~~3|^\?\?_(?![UV])", n)]
    text = []
    for name in missing:
        if name in data:
            text.append('.section ".bss.stand_in","aw",%%nobits\n.p2align 4\n.globl "%s"\n"%s":\n.skip 4096\n' % (name, name))
        else:
            # through a slot the loader fills with the Mac's function of that name; an empty one stops the run
            text.append('.section ".text.stand_in","ax"\n.globl "{0}"\n.type "{0}",%function\n"{0}":\n'
                        'adrp x16, "port_mac_slot.{0}"\nldr x16, [x16, :lo12:"port_mac_slot.{0}"]\n'
                        'cbz x16, 1f\nbr x16\n1:\nbrk #1\n'
                        '.section ".data.port_mac_slots","aw"\n.p2align 3\n.globl "port_mac_slot.{0}"\n'
                        '"port_mac_slot.{0}":\n.quad 0\n'.format(name))
    # the linker gives the constructor list's two ends only to a program that asks for them
    text += ['.globl "%s"\n.set "%s", %#x\n' % (n, n, at) for n, at in places.items()]
    text.append('.section ".data.port_mac_starts","aw"\n.word __start_game_starts, __stop_game_starts\n')
    (out / "stand_ins.s").write_text("".join(text))
    run(["clang", "--target=aarch64-linux-gnu", "-c", out / "stand_ins.s", "-o", out / "stand_ins.o"])
    (out / "stand_ins.txt").write_text("\n".join(missing) + "\n")

    (out / "objects.rsp").write_text("\n".join(map(str, copies + [out / "stand_ins.o"])) + "\n")
    program = out / "game.elf"
    program.unlink(missing_ok=True)
    run(["ld.lld", "-static", "--allow-multiple-definition", "--no-demangle", "-e", "0", "--image-base=0x20000000",
         "-z", "max-page-size=0x4000", "-z", "separate-loadable-segments", "@" + str(out / "objects.rsp"),
         out / "joins.ld", "-o", program])
    print("%d objects, %d names joined (%d rows had no such name here), %d stand-ins (%d of them data)" %
          (len(copies), len(joins), unjoined, len(missing), len(data)))
    print("%s: %d bytes" % (program.relative_to(ROOT), program.stat().st_size))


if __name__ == "__main__":
    main()
