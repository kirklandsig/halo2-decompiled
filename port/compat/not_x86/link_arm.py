#!/usr/bin/env python3
"""port/compat/not_x86/link_arm.py: the whole game for ARM Linux or Android.

Start at ArmLink.run. See choose_commands for the compiler and linker options.

    python3 port/link.py --compiler clang --game-opt 2 --port-opt 3 --tag TAG      # the PC's program first
    python3 port/compat/not_x86/link_arm.py --pc TAG [--arm64] [--tag OUT] [--jobs 8] [--keep-game]
    python3 port/compat/not_x86/link_arm.py --pc TAG --arm64 --loader --keep-game arm64
    python3 port/compat/not_x86/link_arm.py --pc TAG --arm64 --app --keep-game arm64
    python3 port/compat/not_x86/link_arm.py --pc TAG --arm64 --app --android NDK

The PC link supplies the object order, inline units, names inside larger records and definitions the port
replaces. For the game and the units, port/probe.py uses source.py to replace assembly blocks with C calls.

Under build/port, look for arm/game-arm.elf, arm64/game-arm.elf or arm64-loader/game-pie.elf.
An app includes app.h and loads arm64-app/libgame.so or arm64-android/libgame.so.
See README.md for the tools and how to run each build.

After port-only changes, --keep-game reuses game objects. Like the tests, it checks the inputs in made-of.tsv.
For measurements use --source and --link-flag as in port/link.py. Exit status 0 means the link succeeded."""

import argparse
import concurrent.futures
import csv
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
HERE = "port/compat/not_x86"
sys.dont_write_bytecode = True
sys.path.append(str(ROOT / "port"))
from linker.common import load_file  # noqa: E402
import source_tree  # noqa: E402

ENV = dict(os.environ, LC_ALL="C", LANG="C")

# Options to add to each folder's C command on ARM, and x86 options to drop.
PORT_CC_ALL = ["-ffp-contract=off", "-O2", "-gline-tables-only", "-Wno-ignored-attributes"]
X86_ONLY = ("-m32", "-msse", "-msse2", "-mssse3", "-mfpmath=sse", "-mstackrealign", "-g", "-O1")

# Linker options shared by both ARM Linux targets.
LINK_ALL = ["-no-pie", "-pthread", "-static-libgcc", "-static-libstdc++", "-Wl,--allow-multiple-definition",
            "-Wl,--no-demangle", "-Wl,--error-limit=0", "-Wl,--wrap=pthread_create", "-lm", "-ldl"]

# Keep segments on separate 16 KB pages in both the low image and the program or library around it.
IMAGE_PAGES = "-Wl,-z,max-page-size=16384,-z,common-page-size=16384,-z,now"

# Extra inputs to track in made_of.py, including this script because it generates source.
OWN_HEADERS = [HERE + "/" + name for name in ("app_calls.h", "x86_names.h", "game_c.h", "link_arm.py")]

# On ARM64 compile these C files with the game's four-byte addresses. They share lists and method
# tables with the game. No system structures cross here. The mutex stays in low_memory.c.
GAME_C = {"port/library/" + stem + ".c" for stem in ("blocks", "checksum", "encode", "pages")}

# llvm-objcopy options for copying a game-side ARM64 object. Constructors and main run on a low stack.
GAME_COPY = ["--rename-section=.init_array=game_starts", "--redefine-sym=main=port_low_main"]


class ArmLink:
    """Build one ARM program or library from the choices recorded by the PC link."""

    def __init__(self, args):
        """Check the PC link, choose the commands and record the port files before compilation."""
        self.args = args
        self.embedded = args.loader or args.app
        self.pc, self.out = (ROOT / "build" / "port" / tag for tag in (args.pc, args.tag))
        if not (self.pc / "objects.rsp").exists():
            sys.exit("link_arm.py: build/port/%s has no link of port/link.py's" % args.pc)
        self.probe, self.link = load("port_probe", ROOT / "port/probe.py"), load("port_link", ROOT / "port/link.py")
        others = self.link.other_files(self.pc)
        if others:
            sys.exit("link_arm.py: the program in build/port/%s was made of other files than the tree has now (%s): link %s again "
                     "first, with port/link.py" % (args.pc, others, args.pc))
        self.pool = concurrent.futures.ThreadPoolExecutor(args.jobs)
        self.choose_commands()
        for name in ("own", "units", "copies"):
            (self.out / name).mkdir(parents=True, exist_ok=True)
        self.files = {self.link.port_object_stem(f): f for f in self.link.port_link_files()}
        self.own, self.omit = self.choose_own_files()
        self.units = {f.stem: str(f) for f in (self.pc / "keep").glob("*.cpp")}
        self.sources = load("made_of", ROOT / HERE / "made_of.py")
        self.tree = self.sources.Tree()
        self.sources.forget(self.out)
        self.made = self.tree.read_files(self.own_sources())
        self.work = None    # Sound function called by the generated counter, if the PC link has one.

    def run(self):
        """Build the objects, resolve names and link the copies with lld in PC order."""
        self.make_game_objects()
        self.compile_own()
        self.order_objects()
        self.read_names()
        joins = self.join_records()
        self.set_aside()
        copies = self.pool.map(self.copy, range(len(self.objects)), self.objects)
        self.link_program(list(copies), joins)
        if self.embedded:
            build_loader(self.out, self.native, self.flags, self.args.app, self.clang if self.args.android else None)
        self.sources.write(self.out, self.made)

    def choose_commands(self):
        """Choose the game target, the port's C flags and the link command."""
        args = self.args
        self.clang = "clang"
        ENV.pop("PORT_ARM64_RESERVE_X18", None)
        if not args.arm64:
            self.target = "arm"
            target = "--target=arm-linux-gnueabihf"
            self.cc = [target, "-mfpu=vfpv3", "-fsigned-char"] + PORT_CC_ALL
            self.linker = ["clang++", target, "-fuse-ld=lld"] + LINK_ALL
            return

        self.target, self.native, self.flags, _ = load("answers", HERE + "/same_answers.py").KINDS["arm64-32"]
        if args.android:
            ENV["PORT_ARM64_RESERVE_X18"] = "1"
            self.clang = str(args.android / "toolchains/llvm/prebuilt/linux-x86_64/bin/clang")
            self.native = ["--target=aarch64-linux-android30", "-fsigned-char", "-ffile-prefix-map=%s=." % ROOT]
            self.flags = []
            self.linker = [self.clang, self.native[0], "-no-pie", "-Wl,--pack-dyn-relocs=none", "-Wl,--allow-multiple-definition",
                           "-lm", "-ldl", "-llog", "-laaudio"]
        else:
            self.linker = ["clang++", self.native[0]] + self.flags + LINK_ALL + ["-lgcc_s"]

        self.cc = self.native + PORT_CC_ALL + ["-DPORT_LOW_LINK"]
        if args.android:
            self.cc.append("-mno-outline-atomics")
        if self.embedded:
            # The system linker will never see the low image's thread variables.
            # Keep them in pthread keys, and address libc's variables via the GOT.
            self.cc += ["-femulated-tls", "-DPORT_LOW_IMAGE"]
            entry = "port_image_start" if args.app else "main"
            self.linker += ["-nostartfiles", "-Wl,-e," + entry + ",--emit-relocs,-z,nocopyreloc", IMAGE_PAGES]
        if args.app:
            self.cc += ["-DPORT_APP", "-include", HERE + "/app_calls.h"]
            if not args.android:
                self.linker.remove("-Wl,--wrap=pthread_create")

    def choose_own_files(self):
        """Map object names to port sources and list the PC objects this target omits."""
        instead = dict(pair.split("=", 1) for pair in self.args.source)
        own, omit = {stem: instead.pop(f, f) for stem, f in self.files.items()}, set()
        if instead:
            sys.exit("link_arm.py: --source: no such file of the port: %s" % ", ".join(instead))
        if self.args.arm64:
            own["low_memory"] = HERE + "/low_memory.c"
        if self.args.app:
            own.update({name: HERE + "/" + name + ".c" for name in ("app_image", "app_threads")})
            # Process hooks, relaunch and the desktop chooser belong to the executables.
            omit = {"port__link__thread_start", "port__link__time_limit", "port__runtime__arm_faults",
                    "port__runtime__start_beside", "port__link__first_start", "port__link__ask_player"}
        if self.args.android:
            own.update(android_window="port/android/host/window.c", aaudio="port/sound/android/aaudio.c",
                       pads="port/android/host/pads.c", tilt="port/android/host/tilt.c")
            omit |= {"port__sound__alsa", "port__sound__pulse"}
            omit |= {stem for stem in own if stem.startswith(("port__runtime__gamepad_evdev", "port__window__window_library"))}
        return {stem: f for stem, f in own.items() if stem not in omit}, omit

    def own_sources(self):
        """List the port sources, forced headers and build scripts for made_of.py."""
        app = ["app.c", "app_image.c", "app_threads.c"] if self.args.app else []
        android = ["port/android/link.py", "port/android/host/screen.c", "port/android/host/surface.c"] if self.args.android else []
        return [*self.own.values(), *OWN_HEADERS, *(HERE + "/" + name for name in ["low_memory.c", "loader.c", *app]), *android]

    # ---- the objects ----

    def make_game_objects(self):
        """Build game objects with probe.py or validate and reuse them for --keep-game."""
        args = self.args
        own_folder = self.out.with_name(args.tag + "-game")
        folder = self.out.with_name(args.keep_game + "-game") if args.keep_game else own_folder
        # reserved-x18 marks objects that leave register x18 to Android's shadow call stack (arm64.py).
        if args.android and not (folder / "reserved-x18").exists():
            folder = own_folder
        if (args.keep_game is not None and (folder / "obj").exists()
                and (not args.android or (folder / "reserved-x18").exists())):
            self.game = folder / "obj"
            wrong = self.sources.fault(folder)
            if wrong:
                sys.exit("link_arm.py: build/port/%s has other objects of the game than the tree would give (%s): leave out "
                         "--keep-game" % (folder.name, wrong))
            self.made.update(self.sources.read(folder))
            return
        self.game = own_folder / "obj"
        self.sources.forget(own_folder)
        made = self.tree.read_files(source_tree.sources())
        (own_folder / "reserved-x18").unlink(missing_ok=True)
        done = subprocess.run([sys.executable, "port/probe.py", "--compiler", "clang", "--target", self.target, "--objects",
                               "--opt", "2", "--tag", own_folder.name, "--jobs", str(args.jobs)],
                              env=ENV, capture_output=True, text=True)
        print(done.stdout.split("\n")[0])
        if done.returncode:
            sys.exit(done.stdout[-3000:] + done.stderr[-3000:])
        if args.android:
            (own_folder / "reserved-x18").touch()
        self.sources.write(own_folder, made)
        self.made.update(made)

    def compile_one(self, job):
        """Compile a port file or inline unit and return its path, exit status and diagnostics."""
        source, obj = job
        args, original = self.args, self.files.get(obj.stem, source)
        defines = ["-DPORT_ONLINE_NATIVE"] if args.arm64 and original.startswith("port/online/") else []
        # Keep absolute paths from the PC's inline units out of __FILE__ strings.
        if args.android and source.endswith(".cpp"):
            defines.append("-ffile-prefix-map=%s=." % ROOT)
        # AArch64 passes the object in x0 before the size in w1. Without the member adapters
        # a relocated allocator would take its own address for the size and free the wrong address.
        if args.app and original == self.link.MEMBER_TABLES_FILE:
            defines.append(self.link.MEMBER_TABLES_DEFINE)
        if args.arm64 and original in GAME_C:
            done = game_c(self.probe, source, obj)
        elif source.endswith(".cpp"):
            settings = self.probe.settings(target=self.target, cc="cdecl", game_build=True)
            cmd = [c for c in self.probe.command(settings, source, self.out) if c != "-fsyntax-only"]
            done = self.probe.arm_object(cmd[:-1] + defines + ["-O2", cmd[-1]], obj, ENV)
        else:
            words = self.link.folder_c_command(os.path.dirname(original)) or ["clang"] + self.link.PORT_C_FLAGS
            cmd = [self.clang if args.android else words[0]] + self.cc + defines
            cmd += [w for w in words[1:] if w not in X86_ONLY and not w.startswith("--target")]
            cmd += ["-fPIC"] if self.embedded else []   # after the folder's -fno-pic
            done = subprocess.run(cmd + ["-I", HERE, "-include", HERE + "/x86_names.h", "-w", "-c", source, "-o", str(obj)],
                                  env=ENV, capture_output=True, text=True)
        return source, done.returncode, done.stderr

    def compile_own(self):
        """Compile port files and inline units in parallel and report all failures."""
        jobs = [(f, self.out / "own" / (stem + ".o")) for stem, f in self.own.items()] + \
            [(f, self.out / "units" / (stem + ".o")) for stem, f in self.units.items()]
        bad = [done for done in self.pool.map(self.compile_one, jobs) if done[1]]
        print("the port's own files and the units: %d of %d compile" % (len(jobs) - len(bad), len(jobs)))
        if bad:
            sys.exit("\n".join("%s:\n%s" % (source, text[-1500:]) for source, _, text in bad))

    def make_work_call(self):
        """Replace the PC's assembly entry with C that counts and forwards each sound update."""
        self.work = self.link.sound_work_call()
        if not self.work:
            sys.exit("cannot find the sound work call")
        entry = self.out / "work-call.c"
        entry.write_text("void %s(void);\nunsigned %s;\nvoid %s(void)\n{\n"
                         "\t__atomic_fetch_add(&%s, 1, __ATOMIC_RELAXED);\n\t%s();\n}\n" %
                         (self.work, self.link.WORK_COUNTER, self.link.WORK_ENTRY, self.link.WORK_COUNTER, self.work))
        obj = entry.with_suffix(".o")
        subprocess.run([self.clang, self.cc[0], "-O2", "-c", entry, "-o", obj], check=True)
        return obj

    def order_objects(self):
        """Follow the PC link order, substituting inline units and appending ARM-only objects."""
        own, units, self.objects = self.out / "own", self.out / "units", []
        for path in map(Path, (self.pc / "objects.rsp").read_text().split()):
            stem = without_number(path)
            if stem in self.omit:
                continue
            if stem in self.own:
                self.objects.append(own / (stem + ".o"))
            elif stem in self.units:
                self.objects.append(units / (stem + ".o"))
            elif (self.game / (stem + ".o")).exists():
                self.objects.append(self.game / (stem + ".o"))
            elif not self.args.arm64:
                print("no ARM form of %s: left out" % path.name)
            elif stem == "work-call":
                self.objects.append(self.make_work_call())
            else:
                sys.exit("no ARM form of " + path.name)
        more = ["app_image", "app_threads"] if self.args.app else ["port__runtime__arm_faults"]
        more += ["pads", "tilt", "android_window", "aaudio"] if self.args.android else []
        more += ["low_memory"] if self.args.arm64 else []
        self.objects += [own / (stem + ".o") for stem in more if own / (stem + ".o") not in self.objects]

    # ---- the names ----

    def read_names(self):
        """Read the symbols of each object and index their definitions by name."""
        nm = tool("llvm-nm")

        def names(obj):
            """Return each symbol name and its llvm-nm type letter."""
            text = subprocess.run([nm, "-P", str(obj)], capture_output=True, text=True).stdout
            return [tuple(line.split()[:2]) for line in text.splitlines()]

        self.names, self.where = dict(zip(self.objects, self.pool.map(names, self.objects))), {}
        for obj, found in self.names.items():
            for name, kind in found:
                if kind in "TDBRVWC":
                    self.where.setdefault(name, []).append(obj)

    def join_records(self):
        """Place names at their offsets inside larger records and weaken their separate definitions."""
        records = {m.group(1): name for name in self.where if (m := re.match(r"\?(\w+)@@3", name))}
        self.weak, joins = {}, []
        with open(self.pc / "inside.tsv") as f:
            rows = [row for row in csv.DictReader(f, delimiter="\t") if row["verdict"] == "joined"]
        for row in rows:
            if row["mangled"] not in self.where or row["record"] not in records:
                sys.exit("link_arm.py: %s cannot be joined to %s" % (row["name"], row["record"]))
            joins.append('"%s" = "%s" + %s;' % (row["mangled"], records[row["record"]], row["at"]))
            self.make_weak(row["mangled"])
        return joins

    def make_weak(self, name, keep=None):
        """Weaken every definition of name outside the object named by keep."""
        for obj in self.where[name]:
            if obj.stem != keep:
                self.weak.setdefault(obj, []).append(name)

    def set_aside(self):
        """Weaken game definitions so the linker takes the port's replacements."""
        if self.args.app:
            # For an app, member_tables.cpp supplies both allocators with the ARM64 member calling convention.
            for name in self.where:
                if name.startswith(("?g_virtual_memory_allocator@@", "?g_null_memory_allocator@@")):
                    self.make_weak(name, keep="port__link__member_tables")
        aside = {without_number(path) for path in (self.pc / "aside").glob("*.o")}
        for obj in self.objects:
            if obj.stem in aside:
                self.weak.setdefault(obj, []).extend(name for name, kind in self.names[obj]
                                                     if kind in "TDBR" and len(self.where[name]) > 1)

    def new_names(self, obj, game_side):
        """Map calls in the app's private image to their replacements, using ~ in place of @."""
        if not self.args.app or obj.stem in ("app_image", "app_threads"):
            return {}
        if game_side:
            return {**APP_NAMES, **STREAMS, **CHECKED}
        # The native initializer writes an eight-byte char * into a four-byte slot without this rename (app_image.c).
        return {**APP_NAMES, "?g_46fbf0~~3PADA": "port_app_text"}

    def copy(self, number, obj):
        """Rename and weaken symbols in a copy and return its path."""
        new, pairs = (self.out / "copies" / name for name in ("%05d_%s" % (number, obj.name), "%05d.map" % number))
        file, game_file = self.files.get(obj.stem, ""), obj.parent in (self.game, self.out / "units")
        game_side = game_file or file.endswith(".cpp") or file in GAME_C
        rename, lines = self.new_names(obj, game_side), []
        for name in sorted({name for name, _ in self.names[obj]}):
            plain = name.replace("@", "~")  # The ELF linker reads @ as a symbol version.
            replacement = rename.get(plain, plain)
            if replacement != name:
                lines.append("%s %s\n" % (name, replacement))
        pairs.write_text("".join(lines))
        flags = GAME_COPY[:] if self.args.arm64 and game_side else []
        if self.work and game_file and (self.work, "U") in self.names[obj]:
            flags.append("--redefine-sym=" + self.work + "=" + self.link.WORK_ENTRY)
        done = subprocess.run([tool("llvm-objcopy")] + flags + ["--weaken-symbol=" + name for name in self.weak.get(obj, [])] +
                              ["--redefine-syms=" + str(pairs), str(obj), str(new)], capture_output=True, text=True)
        pairs.unlink()
        if done.returncode:
            raise RuntimeError(done.stderr)
        return str(new)

    # ---- the link ----

    def make_stand_ins(self):
        """Compile stand-ins for the two missing compression functions."""
        source, obj = self.out / "stand-ins.c", self.out / "stand-ins.o"
        source.write_text(STAND_INS)
        words = (["-fPIC"] if self.embedded else []) + (["-Dabort=port_app_abort"] if self.args.app else [])
        subprocess.run([self.clang, self.cc[0]] + words + ["-c", "-o", str(obj), str(source)], check=True)
        return obj

    def link_program(self, copies, joins):
        """Link the executable or low image and report any missing symbols."""
        out, program = self.out, self.out / ("image.elf" if self.embedded else "game-arm.elf")
        if self.args.app:
            copies.append(str(app_checks(out, self.cc[0])))
        (out / "objects.rsp").write_text("\n".join(copies + [str(self.make_stand_ins())]) + "\n")
        (out / "joins.ld").write_text("\n".join(joins).replace("@", "~") + "\n")
        program.unlink(missing_ok=True)
        done = subprocess.run(self.linker + ["@" + str(out / "objects.rsp"), str(out / "joins.ld"), "-o", str(program)] +
                              self.args.link_flag, capture_output=True, text=True)
        (out / "link.log").write_text(done.stdout + done.stderr)
        missing = sorted(set(re.findall(r"undefined symbol: (.*)", done.stderr)))
        print("%d objects, %d names joined into records, %d names missing%s" % (
            len(copies), len(joins), len(missing), ": " + ", ".join(missing[:20]) if missing else ""))
        if done.returncode or not program.exists():
            sys.exit("the link failed: build/port/%s/link.log" % self.args.tag)
        print("%s: %d bytes" % (program.relative_to(ROOT), program.stat().st_size))


def load(name, path):
    """Load a script with the name-first argument order the ARM tests use."""
    return load_file(path, name)


def tool(name):
    """Find an LLVM tool on PATH or in Debian's versioned LLVM folders."""
    for found in [shutil.which(name)] + sorted(map(str, Path("/usr/lib").glob("llvm-*/bin/" + name)), reverse=True):
        if found:
            return found
    sys.exit("link_arm.py: no %s found" % name)


def game_c(probe, source, obj):
    """Compile a game-side C file for ARM64 with four-byte addresses."""
    cmd = ["clang", "--target=thumbv7-pc-windows-msvc", "-D__ELF__=1", "-DPORT_ARM64_32=1", "-ffreestanding",
           "-std=gnu11", "-O2", "-I" + HERE, "-Iport/compat", "-include", HERE + "/game_c.h", source]
    return probe.arm_object(cmd, obj, ENV)


def without_number(path):
    """Remove the PC link's five-digit prefix from an object stem."""
    return re.sub(r"^\d{5}_", "", path.stem)


# Stand-ins for two functions of the game's block packer that no build calls (port/link/missing_known.tsv).
STAND_INS = """#include <stdio.h>
#include <stdlib.h>
#define MISSING(name, symbol) int name(void) __asm__(symbol); \\
int name(void) { fprintf(stderr, "port/compat/not_x86: %s is not in this program\\n", #name); abort(); }
MISSING(zlib_deflate_stream_initialize, "?zlib_deflate_stream_initialize~~YAJPAUs_deflate_stream~~JJJJJPBDJ~Z")
MISSING(zlib_deflate_stream_compress, "?zlib_deflate_stream_compress~~YAJPAUs_deflate_stream~~J~Z")
"""


# C library names and their replacements in the private image. Other libraries keep their libc calls.
APP_NAMES = {name: "port_app_" + name for name in """
    malloc calloc realloc free memalign aligned_alloc malloc_usable_size posix_memalign strdup strndup scandir64
    pthread_create pthread_join pthread_detach pthread_cond_wait pthread_cond_clockwait pthread_mutex_clocklock
    clock_gettime clock_nanosleep time nanosleep getenv setenv environ stderr fflush
    mmap munmap mprotect exit abort atexit on_exit
""".split()}
APP_NAMES.update(_exit="port_app_exit", mmap64="port_app_mmap")

# Game-side stream calls use the four-byte stream handles in app_image.c.
STREAMS = {name: "port_stream_" + name for name in "fclose fflush fread fwrite ftell fgets".split()}
STREAMS.update(port_fopen="port_stream_open", port_fseek="port_stream_fseek")

# The game calls these native functions for a pointer. All their arguments fit in registers.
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
# Both the game-side renames and the assembly entries use these labels.
CHECKED = {name: "port_checked_%d" % i for i, name in enumerate(RETURNS)}


def app_checks(out, target):
    """Build one entry per function in RETURNS that rejects addresses at or above 4 GB."""
    # Check all of x0 before the game reads only w0, even for a pointer into the middle of a buffer.
    lines = [".text"]
    for name, label in CHECKED.items():
        entry = STREAMS.get(name, APP_NAMES.get(name, name))
        lines += [".globl " + label, label + ":", "stp x29, x30, [sp, #-16]!", 'bl "%s"' % entry,
                  "ldp x29, x30, [sp], #16", "lsr x1, x0, #32", "cbnz x1, 1f", "ret", "1: adr x1, 2f",
                  "b port_app_word", '2: .asciz "%s"' % name, ".balign 4"]
    source = out / "returns.s"
    source.write_text("\n".join(lines) + "\n")
    subprocess.run(["clang", target, "-c", source, "-o", out / "returns.o"], check=True)
    return out / "returns.o"


def build_loader(out, native, flags, app, android):
    """Build the program or library that loads the embedded image at a low address."""
    # Embed the ELF and its relocations without line tables. Keep image.elf for the debugger.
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


def arguments():
    """Check the build options and choose the default PC and ARM folders."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--android", type=Path, metavar="NDK", help="Android API 30 library (with --arm64 --app)")
    ap.add_argument("--pc", metavar="TAG", help="the PC link's folder under build/port (default for --app: link)")
    ap.add_argument("--arm64", action="store_true", help="AArch64 with four-byte game addresses")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--app", action="store_true", help="build a shared library with a private low image")
    mode.add_argument("--loader", action="store_true", help="build a PIE with the low ARM64 image inside")
    ap.add_argument("--tag", help="output folder under build/port (default arm, arm64 with --arm64, "
                    "arm64-loader with --loader, arm64-app with --app, arm64-android with --android)")
    ap.add_argument("--jobs", type=int, default=8, help="files compiled at once (8)")
    ap.add_argument("--keep-game", metavar="TAG", nargs="?", const="", help="reuse game objects from the last build or TAG")
    ap.add_argument("--source", action="append", default=[], metavar="PORTFILE=FILE", help="FILE in a port file's place")
    ap.add_argument("--link-flag", action="append", default=[], metavar="FLAG", help="one more word for the link")
    args = ap.parse_args()
    if args.pc is None:
        if not args.app:
            ap.error("the following arguments are required: --pc")
        args.pc = "link"
    if args.android:
        args.android = args.android.resolve()
        if not (args.app and args.arm64):
            ap.error("--android needs --arm64 --app")
    if (args.loader or args.app) and not args.arm64:
        ap.error("--loader and --app need --arm64")
    args.tag = args.tag or ("arm64-android" if args.android else "arm64-app" if args.app else "arm64-loader" if args.loader else
                            "arm64" if args.arm64 else "arm")
    return args


def main():
    """Read the command line and run the link from the repository root."""
    args = arguments()
    os.chdir(ROOT)
    ArmLink(args).run()


if __name__ == "__main__":
    main()
