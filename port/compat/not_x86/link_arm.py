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

--keep-game leaves the game's objects of the last call as they are, for a change in the port's own files alone. It ends
with an error if a file that they were made of has changed. The list of all files that a program was made of lies beside it
(made_of.py), and the tests of the program ask for it first. --source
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
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402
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
# what the commands of the port's own files name beside them, and this program, which writes some of the source
OWN_HEADERS = [HERE + "/" + name for name in ("app_calls.h", "x86_names.h", "game_c.h", "link_arm.py")]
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


def arguments():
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
    if args.android:
        args.android = args.android.resolve()
        if not (args.app and args.arm64):
            ap.error("--android needs --arm64 --app")
    if (args.loader or args.app) and not args.arm64:
        ap.error("--loader and --app need --arm64")
    args.tag = args.tag or ("arm64-android" if args.android else "arm64-app" if args.app else "arm64-loader" if args.loader else
                            "arm64" if args.arm64 else "arm")
    return args


def without_number(path):
    """an object's name without the number a PC link puts in front of it"""
    return re.sub(r"^\d{5}_", "", path.stem)


class ArmLink:
    """One link: what is asked for, the folders and the commands that follow from it, and the steps."""

    def __init__(self, args):
        self.args = args
        self.embedded = args.loader or args.app     # the image goes into a program that puts it at a low address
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
        self.made = self.tree.read_files(self.own_sources())     # as the link begins: a later change counts as one
        self.work = None    # the function behind the sound work's entry, where the PC link has one

    def choose_commands(self):
        """the target, the C files' words and the linker"""
        args = self.args
        self.target, self.cc, self.linker, self.clang = "arm", PORT_CC[:], LINK[:], "clang"
        ENV.pop("PORT_ARM64_RESERVE_X18", None)
        if args.arm64:
            self.target, self.native, self.flags, _ = load("answers", HERE + "/same_answers.py").KINDS["arm64-32"]
            self.cc = self.native + PORT_CC[3:] + ["-DPORT_LOW_LINK"]
            self.linker = ["clang++", self.native[0]] + self.flags + LINK[3:] + ["-lgcc_s"]
        if args.android:
            ENV["PORT_ARM64_RESERVE_X18"] = "1"
            self.clang = str(args.android / "toolchains/llvm/prebuilt/linux-x86_64/bin/clang")
            self.native, self.flags = ["--target=aarch64-linux-android30", "-fsigned-char", "-ffile-prefix-map=%s=." % ROOT], []
            self.cc = self.native + PORT_CC[3:] + ["-DPORT_LOW_LINK", "-mno-outline-atomics"]
            self.linker = [self.clang, self.native[0], "-no-pie", "-Wl,--pack-dyn-relocs=none", "-Wl,--allow-multiple-definition",
                           "-lm", "-ldl", "-llog", "-laaudio"]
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
        """the port's own files as {object: file}, and the objects of the PC link that this program goes without"""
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
        """what this link compiles of the port, and the headers that its commands name"""
        app = ["app.c", "app_image.c", "app_threads.c"] if self.args.app else []
        android = ["port/android/link.py", "port/android/host/screen.c", "port/android/host/surface.c"] if self.args.android else []
        return [*self.own.values(), *OWN_HEADERS, *(HERE + "/" + name for name in ["low_memory.c", "loader.c", *app]), *android]

    # ---- the objects ----

    def make_game_objects(self):
        """the game's files, or the folder that --keep-game names"""
        args = self.args
        folder, own_folder = (self.out.with_name(tag + "-game") for tag in (args.keep_game or args.tag, args.tag))
        if args.android and not (folder / "reserved-x18").exists():
            folder = own_folder     # Never use or overwrite a Linux folder for an Android build.
        kept = args.keep_game is not None and (folder / "obj").exists() and \
            (not args.android or (folder / "reserved-x18").exists())
        self.game = (folder if kept else own_folder) / "obj"
        if kept:
            wrong = self.sources.fault(folder)
            if wrong:
                sys.exit("link_arm.py: build/port/%s has other objects of the game than the tree would give (%s): leave out "
                         "--keep-game" % (folder.name, wrong))
            self.made.update(self.sources.read(folder))
            return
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
        """one of the port's own files or of the units: (the file, the exit status, what the compiler says)"""
        source, obj = job
        args, original = self.args, self.files.get(obj.stem, source)
        defines = ["-DPORT_ONLINE_NATIVE"] if args.arm64 and original.startswith("port/online/") else []
        # The PC's inline units include the originals by absolute path.
        # Keep the build machine's directory out of __FILE__ strings.
        if args.android and source.endswith(".cpp"):
            defines.append("-ffile-prefix-map=%s=." % ROOT)
        # AArch64 passes the object in x0 before the size in w1. Without
        # the port's member adapters a relocated allocator would ask for
        # as many bytes as its own address, and free the wrong address.
        if args.app and original == self.link.MEMBER_TABLES_FILE:
            defines.append(self.link.MEMBER_TABLES_DEFINE)
        if args.arm64 and original in GAME_C:
            done = game_c(self.probe, source, obj)
        elif source.endswith(".cpp"):
            settings = argparse.Namespace(compiler="clang", target=self.target, std="gnu++11", cc="cdecl", compat="port/compat",
                                          platform="port/platform", host_dirs=[], game_build=True, no_game_build=False)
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
        jobs = [(f, self.out / "own" / (stem + ".o")) for stem, f in self.own.items()] + \
            [(f, self.out / "units" / (stem + ".o")) for stem, f in self.units.items()]
        bad = [done for done in self.pool.map(self.compile_one, jobs) if done[1]]
        print("the port's own files and the units: %d of %d compile" % (len(jobs) - len(bad), len(jobs)))
        if bad:
            sys.exit("\n".join("%s:\n%s" % (source, text[-1500:]) for source, _, text in bad))

    def make_work_call(self):
        """the entry of the sound's work. The PC's is assembler: it counts
        the call and goes on to a void function with no arguments. C can do
        both here."""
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
        """the objects in the PC link's order; a unit stands in its file's place"""
        own, units, self.objects = self.out / "own", self.out / "units", []
        for path in (Path(p) for p in (self.pc / "objects.rsp").read_text().split()):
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
        # what no PC link has
        more = ["app_image", "app_threads"] if self.args.app else ["port__runtime__arm_faults"]
        more += ["pads", "tilt", "android_window", "aaudio"] if self.args.android else []
        more += ["low_memory"] if self.args.arm64 else []
        self.objects += [own / (stem + ".o") for stem in more if own / (stem + ".o") not in self.objects]

    # ---- the names ----

    def read_names(self):
        """which object defines which name: {object: [(name, nm's letter)]} and {name: its objects}"""
        nm = tool("llvm-nm")

        def names(obj):
            text = subprocess.run([nm, "-P", str(obj)], capture_output=True, text=True).stdout
            return [tuple(line.split()[:2]) for line in text.splitlines()]

        self.names, self.where = dict(zip(self.objects, self.pool.map(names, self.objects))), {}
        for obj, found in self.names.items():
            for name, kind in found:
                if kind in "TDBRVWC":
                    self.where.setdefault(name, []).append(obj)

    def join_records(self):
        """the names that lie inside a larger record: the linker's lines for them. Their own definitions become weak"""
        records = {m.group(1): name for name in self.where for m in [re.match(r"\?(\w+)@@3", name)] if m}
        self.weak, joins = {}, []
        with open(self.pc / "inside.tsv") as f:
            rows = [row for row in csv.DictReader(f, delimiter="\t") if row["verdict"] == "joined"]
        for row in rows:
            if row["mangled"] not in self.where or row["record"] not in records:
                sys.exit("link_arm.py: %s cannot be joined to %s" % (row["name"], row["record"]))
            joins.append('"%s" = "%s" + %s;' % (row["mangled"], records[row["record"]], row["at"]))
            self.make_weak(row["mangled"])
        return joins

    def make_weak(self, name, but=None):
        for obj in self.where[name]:
            if obj.stem != but:
                self.weak.setdefault(obj, []).append(name)

    def set_aside(self):
        """the functions that the port has in the place of the game's: the game's become weak"""
        if self.args.app:
            for name in self.where:
                if name.startswith(("?g_virtual_memory_allocator@@", "?g_null_memory_allocator@@")):
                    self.make_weak(name, but="port__link__member_tables")
        aside = {without_number(path) for path in (self.pc / "aside").glob("*.o")}
        for obj in self.objects:
            if obj.stem in aside:
                self.weak.setdefault(obj, []).extend(name for name, kind in self.names[obj]
                                                     if kind in "TDBR" and len(self.where[name]) > 1)

    def new_names(self, obj, game_side):
        """{a name without its @: the name it gets} for an object of an app's library, whose C library is the app's"""
        if not self.args.app or obj.stem in ("app_image", "app_threads"):
            return {}
        if game_side:
            return {**APP_NAMES, **STREAMS, **{name: "port_checked_%d" % i for i, name in enumerate(RETURNS)}}
        # The native initializer stores an eight-byte char *. Its
        # game-side destination is only one word (see app_image.c).
        return {**APP_NAMES, "?g_46fbf0~~3PADA": "port_app_text"}

    def copy(self, number, obj):
        """an object's copy with the names a linker can take, some of them new or weak"""
        new, pairs = (self.out / "copies" / name for name in ("%05d_%s" % (number, obj.name), "%05d.map" % number))
        file, game_file = self.files.get(obj.stem, ""), obj.parent in (self.game, self.out / "units")
        game_side = game_file or file.endswith(".cpp") or file in GAME_C
        rename, lines = self.new_names(obj, game_side), []
        for name in sorted({name for name, _ in self.names[obj]}):
            plain = name.replace("@", "~")
            if rename.get(plain, plain) != name:
                lines.append("%s %s\n" % (name, rename.get(plain, plain)))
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
        source, obj = self.out / "stand-ins.c", self.out / "stand-ins.o"
        source.write_text(STAND_INS)
        words = (["-fPIC"] if self.embedded else []) + (["-Dabort=port_app_abort"] if self.args.app else [])
        subprocess.run([self.clang, self.cc[0]] + words + ["-c", "-o", str(obj), str(source)], check=True)
        return obj

    def link_program(self, copies, joins):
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

    def run(self):
        self.make_game_objects()
        self.compile_own()
        self.order_objects()
        self.read_names()
        joins = self.join_records()
        self.set_aside()
        self.link_program(list(self.pool.map(self.copy, range(len(self.objects)), self.objects)), joins)
        if self.embedded:
            build_loader(self.out, self.native, self.flags, self.args.app, self.clang if self.args.android else None)
        self.sources.write(self.out, self.made)


def main():
    args = arguments()
    os.chdir(ROOT)
    ArmLink(args).run()


if __name__ == "__main__":
    main()
