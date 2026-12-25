#!/usr/bin/env python3
"""port/compat/not_x86/link_arm.py: the whole game for ARM Linux or Android.

    python3 port/link.py --compiler clang --game-opt 2 --port-opt 3 --tag TAG      # the PC's program first
    python3 port/compat/not_x86/link_arm.py --pc TAG [--arm64] [--tag arm] [--jobs 8] [--keep-game]
    python3 port/compat/not_x86/link_arm.py --pc TAG --arm64 --loader --keep-game arm64
    python3 port/compat/not_x86/link_arm.py --pc TAG --arm64 --app --keep-game arm64
    python3 port/compat/not_x86/link_arm.py --pc TAG --arm64 --app --android NDK

port/link.py works out what a whole game is made of: the order of the objects, a unit for each file whose inline
functions other files call, the names that lie inside a larger record, the functions that the port has in the place of the
game's. This program takes all that from the folder of a PC link (build/port/TAG) and makes the same from ARM objects:

1. the game's files by port/probe.py --target arm --objects, which puts C calls in the place of the assembly blocks
   (source.py) in its copies;
2. the units, the same way, and the port's own files with the commands their folders name, turned to ARM;
3. a copy of each object with ~ for @ in its names, since a linker takes @ for a version, and with the joined names weak;
4. the link, with lld.

The program is build/port/arm/game-arm.elf (arm64 with --arm64). With --loader it is build/port/arm64-loader/game-pie.elf.
With --app the result is build/port/arm64-app/libgame.so (arm64-android with --android). The host includes app.h.
README.md beside this file says how to run it and how far it comes.

--keep-game leaves the game's objects of the last call as they are, for a change in the port's own files alone. --source
and --link-flag are for a program that measures itself, as port/link.py's options of those names.
Needs clang, lld, llvm-objcopy and llvm-nm, and an ARM C library (Debian and Ubuntu: libc6-dev-armhf-cross and
libstdc++-13-dev-armhf-cross). The exit status is 0 when the program was linked with no name missing."""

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

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
ENV = dict(os.environ, LC_ALL="C", LANG="C")

# Only the four-byte objects need the other constructor list and the low main.
GAME_COPY = ["--rename-section=.init_array=game_starts", "--redefine-sym=main=port_low_main"]

# the port's own C files: the folder's command without what names an x86, and this
PORT_CC = ["--target=arm-linux-gnueabihf", "-mfpu=vfpv3", "-fsigned-char", "-ffp-contract=off", "-O2", "-gline-tables-only",
           "-Wno-ignored-attributes"]
X86_ONLY = ("-m32", "-msse", "-msse2", "-mssse3", "-mfpmath=sse", "-mstackrealign", "-g", "-O1")
LINK = ["clang++", "--target=arm-linux-gnueabihf", "-fuse-ld=lld", "-no-pie", "-pthread", "-static-libgcc",
        "-static-libstdc++", "-Wl,--allow-multiple-definition", "-Wl,--no-demangle", "-Wl,--error-limit=0",
        "-Wl,--wrap=pthread_create", "-lm", "-ldl"]
# the functions of the game's own block packer that no build has: nothing calls them (port/link/missing_known.tsv)
STAND_INS = """#include <stdio.h>
#include <stdlib.h>
#define MISSING(name, symbol) int name(void) __asm__(symbol); \\
int name(void) { fprintf(stderr, "port/compat/not_x86: %s is not in this program\\n", #name); abort(); }
MISSING(zlib_deflate_stream_initialize, "?zlib_deflate_stream_initialize~~YAJPAUs_deflate_stream~~JJJJJPBDJ~Z")
MISSING(zlib_deflate_stream_compress, "?zlib_deflate_stream_compress~~YAJPAUs_deflate_stream~~J~Z")
"""


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def tool(name):
    """an LLVM tool by its plain name or with the version Debian adds"""
    for found in [shutil.which(name)] + sorted(map(str, Path("/usr/lib").glob("llvm-*/bin/" + name)), reverse=True):
        if found:
            return found
    sys.exit("link_arm.py: no %s found" % name)


HERE = "port/compat/not_x86"
# These four files exchange whole lists and method tables with the game.
# No system structures cross here. The one mutex stays in low_memory.c.
GAME_C = {"port/library/" + stem + ".c" for stem in ("blocks", "checksum", "encode", "pages")}


def game_c(probe, source, obj):
    cmd = ["clang", "--target=thumbv7-pc-windows-msvc", "-D__ELF__=1", "-DPORT_ARM64_32=1", "-ffreestanding",
           "-std=gnu11", "-O2", "-I" + HERE, "-Iport/compat", "-include", HERE + "/game_c.h", source]
    return probe.arm_object(cmd, obj, ENV)


# Both sets of segments must have separate pages on a 16 KB kernel.
IMAGE_PAGES = "-Wl,-z,max-page-size=16384,-z,common-page-size=16384,-z,now"


# Apply these names only to the private link's references. In particular
# the shared object's own libc calls and all other DSOs stay untouched.
APP_NAMES = {name: "port_app_" + name for name in """
    malloc calloc realloc free memalign aligned_alloc malloc_usable_size posix_memalign strdup strndup scandir64
    pthread_create pthread_join pthread_detach pthread_cond_wait pthread_cond_clockwait pthread_mutex_clocklock
    clock_gettime clock_nanosleep time nanosleep getenv setenv environ stderr fflush
    mmap munmap mprotect exit abort atexit on_exit
""".split()}
APP_NAMES.update(_exit="port_app_exit", mmap64="port_app_mmap")
STREAMS = {name: "port_stream_" + name for name in "fclose fflush fread fwrite ftell fgets".split()}
STREAMS.update(port_fopen="port_stream_open", port_fseek="port_stream_fseek")

# Pointer results of the native entries called from the four-byte side.
# All arguments fit in registers. Check x0 *before* a game caller can
# take w0, including for an interior pointer returned by libc.
RETURNS = """
    malloc calloc memset memcpy memmove strcpy strncpy strchr strrchr strpbrk strstr
    CreateThread CreateMutexA CreateSemaphoreA CreateFileA FindFirstFileA XFindFirstContent XFindFirstSaveGame
    XCalculateSignatureBegin XInputOpen
    port_memcpy port_wcsncpy port_wcsncat port_wcschr port_fopen fgets
    ??2~YAPAXI~Z ??_U~YAPAXI~Z XLoadSection VirtualAlloc XMemAllocDefault
    D3DDevice_GetBackBuffer2 D3DDevice_MakeSpace D3DDevice_BeginPush
    ?MakeRequestedSpace~D3D~~YAPCKKK~Z D3DDevice_CreatePalette2 D3DPalette_Lock2
    D3DDevice_CreateTexture2 D3DTexture_GetSurfaceLevel2
    ?bink_open_movie~~YAPAXPBDK~Z ?bink_on_direct_sound_open~~YAPAXPAX~Z
""".split()


def app_checks(out, target):
    lines = [".text"]
    for i, name in enumerate(RETURNS):
        entry = STREAMS.get(name, APP_NAMES.get(name, name))
        label = "port_checked_%d" % i
        lines += [".globl " + label, label + ":", "stp x29, x30, [sp, #-16]!", 'bl "%s"' % entry,
                  "ldp x29, x30, [sp], #16", "lsr x1, x0, #32", "cbnz x1, 1f", "ret", "1: adr x1, 2f",
                  "b port_app_word", '2: .asciz "%s"' % name, ".balign 4"]
    source = out / "returns.s"
    source.write_text("\n".join(lines) + "\n")
    subprocess.run(["clang", target, "-c", source, "-o", out / "returns.o"], check=True)
    return out / "returns.o"


def build_loader(out, native, flags, app, android):
    # Keep the ELF and its relocation sections in the PIE's read-only data.
    # The embedded copy needs no line tables. Keep image.elf for the debugger.
    subprocess.run([tool("llvm-objcopy"), "--strip-debug", "image.elf", "image.bin"], cwd=out, check=True)
    embed = out / "image.s"
    embed.write_text('.section .rodata,"a"\n.balign 16\n.global port_image,port_image_end\n'
                     '.hidden port_image,port_image_end\n'
                     'port_image: .incbin "image.bin"\nport_image_end:\n')
    options = ["-fPIE", "-pie", "-DPORT_LOW_HEAP", HERE + "/low_memory.c"]
    if app:
        options = ["-fPIC", "-shared", "-DPORT_APP", "-fvisibility=hidden", "-Wl,-z,defs", HERE + "/app.c"]
    pie = out / ("libgame.so" if app else "game-pie.elf")
    pie.unlink(missing_ok=True)
    libraries = ["-ldl", "-lm", "-lgcc_s"]
    if android:
        bionic = load("android_link", "port/android/link.py")
        options += [bionic.table(android, out), "-I" + HERE, "port/android/host/screen.c",
                    "port/android/host/surface.c", "-lvulkan"]
        libraries = ["-ldl", "-lm", "-llog", "-landroid", "-lnativewindow", "-laaudio", "-Wl,-soname,libgame.so"]
    subprocess.run([android or "clang"] + native + flags + ["-O2", "-Wall", "-Wextra", *options,
                   IMAGE_PAGES, "-Wl,--no-as-needed",
                   "-Xassembler", "-I" + str(out), str(embed), HERE + "/loader.c",
                   *libraries, "-o", str(pie)], check=True)
    if android:
        bionic.check(android, pie)
    print("%s: %d bytes" % (pie.relative_to(ROOT), pie.stat().st_size))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--android", type=Path, metavar="NDK", help="Android API 30 library (with --arm64 --app)")
    ap.add_argument("--pc", metavar="TAG", help="the PC link's folder under build/port (default for --app: link)")
    ap.add_argument("--arm64", action="store_true", help="AArch64 with four-byte game addresses")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--app", action="store_true", help="build a shared library with a private low image")
    mode.add_argument("--loader", action="store_true", help="build a PIE with the low ARM64 image inside")
    ap.add_argument("--tag", help="this program's folder under build/port (arm)")
    ap.add_argument("--jobs", type=int, default=8, help="files compiled at once (8)")
    ap.add_argument("--keep-game", metavar="TAG", nargs="?", const="", help="keep the game's objects of the last call, or "
                    "take those of TAG's")
    ap.add_argument("--source", action="append", default=[], metavar="PORTFILE=FILE", help="FILE in a port file's place")
    ap.add_argument("--link-flag", action="append", default=[], metavar="FLAG", help="one more word for the link")
    args = ap.parse_args()
    if args.pc is None:
        if not args.app:
            ap.error("the following arguments are required: --pc")
        args.pc = "link"
    android = None
    ENV.pop("PORT_ARM64_RESERVE_X18", None)
    if args.android:
        ENV["PORT_ARM64_RESERVE_X18"] = "1"
        if not args.app or not args.arm64:
            ap.error("--android needs --arm64 --app")
        android = str(args.android.resolve() / "toolchains/llvm/prebuilt/linux-x86_64/bin/clang")
        args.tag = args.tag or "arm64-android"
    os.chdir(ROOT)
    target, cc, linker = "arm", PORT_CC, LINK
    if args.arm64:
        target, native, flags, _ = load("answers", HERE + "/same_answers.py").KINDS["arm64-32"]
        cc = native + PORT_CC[3:] + ["-DPORT_LOW_LINK"]
        linker = ["clang++", native[0]] + flags + LINK[3:] + ["-lgcc_s"]
    if android:
        native = ["--target=aarch64-linux-android30", "-fsigned-char", "-ffile-prefix-map=%s=." % ROOT]
        flags = []
        cc = native + PORT_CC[3:] + ["-DPORT_LOW_LINK", "-mno-outline-atomics"]
        linker = [android, native[0], "-no-pie", "-Wl,--pack-dyn-relocs=none", "-Wl,--allow-multiple-definition",
                  "-lm", "-ldl", "-llog", "-laaudio"]
    embedded = args.loader or args.app
    if embedded:
        if not args.arm64:
            ap.error("--loader and --app need --arm64")
        # The system linker will never see the low image's thread variables.
        # Keep them in pthread keys, and address libc's variables via the GOT.
        cc += ["-femulated-tls", "-DPORT_LOW_IMAGE"]
        entry = "port_image_start" if args.app else "main"
        linker += ["-nostartfiles", "-Wl,-e," + entry + ",--emit-relocs,-z,nocopyreloc", IMAGE_PAGES]
        if args.app:
            cc += ["-DPORT_APP", "-include", HERE + "/app_calls.h"]
            if not android:
                linker.remove("-Wl,--wrap=pthread_create")
            args.tag = args.tag or "arm64-app"
        args.tag = args.tag or "arm64-loader"
    args.tag = args.tag or ("arm64" if args.arm64 else "arm")
    pc, out = ROOT / "build" / "port" / args.pc, ROOT / "build" / "port" / args.tag
    if not (pc / "objects.rsp").exists():
        sys.exit("link_arm.py: build/port/%s has no link of port/link.py's" % args.pc)
    probe, link = load("port_probe", ROOT / "port/probe.py"), load("port_link", ROOT / "port/link.py")
    objcopy, nm = tool("llvm-objcopy"), tool("llvm-nm")
    pool = concurrent.futures.ThreadPoolExecutor(args.jobs)
    game = ROOT / "build" / "port" / ((args.keep_game or args.tag) + "-game") / "obj"
    instead = dict(pair.split("=", 1) for pair in args.source)
    if android and not (game.parent / "reserved-x18").exists():
        # Never use or overwrite a Linux folder for an Android build.
        game = out.with_name(args.tag + "-game") / "obj"
    if args.keep_game is None or not game.exists() or (android and not (game.parent / "reserved-x18").exists()):
        game = out.with_name(args.tag + "-game") / "obj"
        (game.parent / "reserved-x18").unlink(missing_ok=True)
        done = subprocess.run([sys.executable, "port/probe.py", "--compiler", "clang", "--target", target, "--objects",
                               "--opt", "2", "--tag", args.tag + "-game", "--jobs", str(args.jobs)],
                              env=ENV, capture_output=True, text=True)
        print(done.stdout.split("\n")[0])
        if done.returncode:
            sys.exit(done.stdout[-3000:] + done.stderr[-3000:])
        if android:
            (game.parent / "reserved-x18").touch()
    for name in ("own", "units", "copies"):
        (out / name).mkdir(parents=True, exist_ok=True)

    # ---- the port's own files and the units
    settings = argparse.Namespace(compiler="clang", target=target, std="gnu++11", cc="cdecl", compat="port/compat",
                                  platform="port/platform", host_dirs=[], game_build=True, no_game_build=False)

    def compile_one(job):
        source, obj = job
        original = files.get(obj.stem, source)
        defines = ["-DPORT_ONLINE_NATIVE"] if args.arm64 and original.startswith("port/online/") else []
        # The PC's inline units include the originals by absolute path.
        # Keep the build machine's directory out of __FILE__ strings.
        if android and source.endswith(".cpp"):
            defines.append("-ffile-prefix-map=%s=." % ROOT)
        # AArch64 passes the object in x0 before the size in w1. Without
        # the port's member adapters a relocated allocator would ask for
        # as many bytes as its own address, and free the wrong address.
        if args.app and original == link.MEMBER_TABLES_FILE:
            defines.append(link.MEMBER_TABLES_DEFINE)
        if args.arm64 and original in GAME_C:
            done = game_c(probe, source, obj)
        elif source.endswith(".cpp"):
            cmd = [c for c in probe.command(settings, source, out) if c != "-fsyntax-only"]
            done = probe.arm_object(cmd[:-1] + defines + ["-O2", cmd[-1]], obj, ENV)
        else:
            words = link.folder_c_command(os.path.dirname(original)) or ["clang"] + link.PORT_C_FLAGS
            cmd = [android or words[0]] + cc + defines + [w for w in words[1:] if w not in X86_ONLY and not w.startswith("--target")]
            if embedded:
                cmd.append("-fPIC")  # after the folder's -fno-pic
            done = subprocess.run(cmd + ["-I", "port/compat/not_x86", "-include", "port/compat/not_x86/x86_names.h", "-w",
                                         "-c", source, "-o", str(obj)], env=ENV,
                                  capture_output=True, text=True)
        return source, done.returncode, done.stderr

    files = {link.port_object_stem(f): f for f in link.port_link_files()}
    own = {stem: instead.pop(f, f) for stem, f in files.items()}
    if args.arm64:
        own["low_memory"] = HERE + "/low_memory.c"
    omit = set()
    if args.app:
        # Process hooks, relaunch and the desktop chooser belong to the executables.
        omit = {"port__link__thread_start", "port__link__time_limit", "port__runtime__arm_faults",
                "port__runtime__start_beside", "port__link__first_start"}
        if android:
            omit.update(("port__runtime__gamepad_evdev", "port__sound__alsa", "port__sound__pulse",
                         "port__window__window_library"))
            own["android_window"] = "port/android/host/window.c"
            own["aaudio"] = "port/sound/android/aaudio.c"
            own["pads"] = "port/android/host/pads.c"
        for name in omit:
            own.pop(name, None)
        for name in ("app_image", "app_threads"):
            own[name] = HERE + "/" + name + ".c"
    if instead:
        sys.exit("link_arm.py: --source: no such file of the port: %s" % ", ".join(instead))
    units = {f.stem: str(f) for f in (pc / "keep").glob("*.cpp")}
    jobs = [(f, out / "own" / (stem + ".o")) for stem, f in own.items()] + \
        [(f, out / "units" / (stem + ".o")) for stem, f in units.items()]
    bad = [done for done in pool.map(compile_one, jobs) if done[1]]
    print("the port's own files and the units: %d of %d compile" % (len(jobs) - len(bad), len(jobs)))
    if bad:
        sys.exit("\n".join("%s:\n%s" % (source, text[-1500:]) for source, _, text in bad))

    # ---- the objects in the PC link's order; a unit stands in its file's place
    objects, port_objects = [], set()
    work = None
    for path in (Path(p) for p in (pc / "objects.rsp").read_text().split()):
        stem = re.sub(r"^\d{5}_", "", path.stem)
        if stem in omit:
            continue
        if stem in own:
            objects.append(out / "own" / (stem + ".o"))
            port_objects.add(stem)
        elif stem in units:
            objects.append(out / "units" / (stem + ".o"))
        elif (game / (stem + ".o")).exists():
            objects.append(game / (stem + ".o"))
        elif args.arm64 and stem == "work-call":
            # The PC's assembler entry increments a counter and tail calls
            # a void function with no arguments. C can do both here.
            work = link.sound_work_call()
            if not work:
                sys.exit("cannot find the sound work call")
            entry = out / "work-call.c"
            entry.write_text("void %s(void);\nunsigned %s;\nvoid %s(void)\n{\n"
                             "\t__atomic_fetch_add(&%s, 1, __ATOMIC_RELAXED);\n\t%s();\n}\n" %
                             (work, link.WORK_COUNTER, link.WORK_ENTRY, link.WORK_COUNTER, work))
            objects.append(entry.with_suffix(".o"))
            subprocess.run([android or "clang", cc[0], "-O2", "-c", entry, "-o", objects[-1]], check=True)
        elif args.arm64:
            sys.exit("no ARM form of " + path.name)
        else:
            print("no ARM form of %s: left out" % path.name)
    if args.app:
        objects += [out / "own/app_image.o", out / "own/app_threads.o"]
        if android:
            objects += [out / "own" / (name + ".o") for name in ("pads", "android_window", "aaudio")]
    else:
        objects += [out / "own" / (stem + ".o") for stem in own if stem not in port_objects and stem == "port__runtime__arm_faults"]

    if args.arm64:
        objects.append(out / "own/low_memory.o")
        missing = set(own) - {obj.stem for obj in objects}
        if missing:
            sys.exit("port objects missing from the PC list: " + ", ".join(sorted(missing)))

    # ---- the names: which object defines which, the joins, the functions set aside
    def defined(obj):
        text = subprocess.run([nm, "-P", str(obj)], capture_output=True, text=True).stdout
        return [(line.split()[0], line.split()[1]) for line in text.splitlines()]

    tables = dict(zip(objects, pool.map(defined, objects)))
    where = {}
    for obj, names in tables.items():
        for name, kind in names:
            if kind in "TDBRVWC":
                where.setdefault(name, []).append(obj)
    records = {m.group(1): name for name in where for m in [re.match(r"\?(\w+)@@3", name)] if m}
    weak, joins = {}, []
    with open(pc / "inside.tsv") as f:
        rows = [row for row in csv.DictReader(f, delimiter="\t") if row["verdict"] == "joined"]
    for row in rows:
        if row["mangled"] not in where or row["record"] not in records:
            sys.exit("link_arm.py: %s cannot be joined to %s" % (row["name"], row["record"]))
        joins.append('"%s" = "%s" + %s;' % (row["mangled"], records[row["record"]], row["at"]))
        for obj in where[row["mangled"]]:
            weak.setdefault(obj, []).append(row["mangled"])
    if args.app:
        for name, owners in where.items():
            if name.startswith(("?g_virtual_memory_allocator@@", "?g_null_memory_allocator@@")):
                for obj in owners:
                    if obj.stem != "port__link__member_tables":
                        weak.setdefault(obj, []).append(name)
    for path in (pc / "aside").glob("*.o"):
        # what the PC link set aside in this object for the port's own
        stem = re.sub(r"^\d{5}_", "", path.stem)
        for obj in objects:
            if obj.stem == stem:
                weak.setdefault(obj, []).extend(name for name, kind in tables[obj] if kind in "TDBR" and len(where[name]) > 1)

    def copy(numbered):
        number, obj = numbered
        new, names = out / "copies" / ("%05d_%s" % (number, obj.name)), out / "copies" / ("%05d.map" % number)
        game_file = obj.parent in (game, out / "units")
        game_side = game_file or files.get(obj.stem, "").endswith(".cpp") or files.get(obj.stem) in GAME_C
        rename = {}
        if args.app and obj.stem not in ("app_image", "app_threads"):
            rename.update(APP_NAMES)
            if game_side:
                rename.update(STREAMS)
                rename.update({name: "port_checked_%d" % i for i, name in enumerate(RETURNS)})
            else:
                # The native initializer stores an eight-byte char *. Its
                # game-side destination is only one word (see app_image.c).
                rename["?g_46fbf0~~3PADA"] = "port_app_text"
        with names.open("w") as f:
            for name in sorted({name for name, _ in tables[obj]}):
                plain = name.replace("@", "~")
                new_name = rename.get(plain, plain)
                if new_name != name:
                    f.write("%s %s\n" % (name, new_name))
        flags = GAME_COPY[:] if args.arm64 and game_side else []
        if work and game_file and (work, "U") in tables[obj]:
            flags += ["--redefine-sym=" + work + "=" + link.WORK_ENTRY]
        done = subprocess.run([objcopy] + flags + ["--weaken-symbol=" + name for name in weak.get(obj, [])] +
                              ["--redefine-syms=" + str(names), str(obj), str(new)], capture_output=True, text=True)
        names.unlink()
        if done.returncode:
            raise RuntimeError(done.stderr)
        return str(new)

    copies = list(pool.map(copy, enumerate(objects)))
    (out / "stand-ins.c").write_text(STAND_INS)
    stand_ins = [android or "clang", cc[0]] + (["-fPIC"] if embedded else [])
    if args.app:
        copies.append(str(app_checks(out, cc[0])))
        stand_ins.append("-Dabort=port_app_abort")
    subprocess.run(stand_ins + ["-c", "-o", str(out / "stand-ins.o"), str(out / "stand-ins.c")], check=True)
    (out / "objects.rsp").write_text("\n".join(copies + [str(out / "stand-ins.o")]) + "\n")
    (out / "joins.ld").write_text("\n".join(joins).replace("@", "~") + "\n")
    program = out / ("image.elf" if embedded else "game-arm.elf")
    program.unlink(missing_ok=True)
    done = subprocess.run(linker + ["@" + str(out / "objects.rsp"), str(out / "joins.ld"), "-o", str(program)] + args.link_flag,
                          capture_output=True, text=True)
    (out / "link.log").write_text(done.stdout + done.stderr)
    missing = sorted(set(re.findall(r"undefined symbol: (.*)", done.stderr)))
    print("%d objects, %d names joined into records, %d names missing%s" % (
        len(copies), len(joins), len(missing), ": " + ", ".join(missing[:20]) if missing else ""))
    if done.returncode or not program.exists():
        sys.exit("the link failed: build/port/%s/link.log" % args.tag)
    print("%s: %d bytes" % (program.relative_to(ROOT), program.stat().st_size))
    if embedded:
        build_loader(out, native, flags, args.app, android)


if __name__ == "__main__":
    main()
