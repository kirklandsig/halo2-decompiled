"""What the tools build for a run: the sampler, and the graphics card that takes no time."""
import os
import re
import shutil
import subprocess

from measure.folders import HOST, ROOT, write

CLANG_32 = ["clang", "--target=i686-linux-gnu", "-shared", "-fPIC", "-O2", "-Wall", "-Wextra"]
SAMPLER = os.path.join(HOST, "sampler.c")
# LD_PRELOAD names the sampler with the loader's $LIB, which each program fills in with its own library folder: the
# 32-bit game finds the sampler there, and the 64-bit programs that a run starts (Python, the compilers) an empty library
LIB_32, LIB_64 = os.path.join("lib", "i386-linux-gnu"), os.path.join("lib", "x86_64-linux-gnu")
SAMPLER_LIBRARY = "sampler.so"

QUIET_CARD = os.path.join(HOST, "quiet_card.c")
QUIET_CC = CLANG_32 + ["-std=gnu99", "-I" + os.path.join(ROOT, "port", "platform")]
# for Windows: every function a standard-call one unless it says otherwise, and the calls it makes, by their library
QUIET_WINDOWS_CC = ["clang", "--target=i686-pc-windows-msvc", "-mrtd", "-ffreestanding", "-O2", "-std=gnu99", "-Wall",
                    "-Wextra", "-c"]
QUIET_WINDOWS_CALLS = {
    "kernel32": ["VirtualAlloc@16", "VirtualFree@12"],
    "msvcrt": ["_snprintf", "calloc", "fclose", "fopen", "fprintf", "free", "getenv", "memcpy", "memset", "strcmp",
               "strcpy", "strtoul"]}
LLVM_RELEASES = ("", "-18", "-19", "-20")       # Debian's names have the release behind them


def build(what, command, text=None):
    """Runs a compiler or a linker, TEXT its input; where it fails the tool ends with what it said."""
    p = subprocess.run(command, input=text, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    if p.returncode != 0:
        raise SystemExit("speed: %s did not build:\n%s" % (what, p.stdout))


def sampler_path(folder):
    """The LD_PRELOAD of the sampler built in FOLDER."""
    return os.path.join(folder, "$LIB", SAMPLER_LIBRARY)


def build_sampler(folder):
    """Builds the sampler and the empty library beside it; the run's LD_PRELOAD."""
    folder = os.path.abspath(folder)
    for lib in (LIB_32, LIB_64):
        os.makedirs(os.path.join(folder, lib), exist_ok=True)
    build("the sampler", CLANG_32 + ["-std=c99", "-o", os.path.join(folder, LIB_32, SAMPLER_LIBRARY), SAMPLER, "-lpthread",
                                     "-ldl", "-lrt"])
    build("the 64-bit stand-in", ["clang", "-shared", "-fPIC", "-x", "c", "-o",
                                  os.path.join(folder, LIB_64, SAMPLER_LIBRARY), "-"], "/* empty */\n")
    return sampler_path(folder)


def build_quiet_card(folder):
    """Builds the card as the library the Vulkan path loads, in a folder of its own; that folder, for the front of the
    run's library path."""
    folder = os.path.join(os.path.abspath(folder), "quiet")
    os.makedirs(folder, exist_ok=True)
    build("the quiet card", QUIET_CC + ["-o", os.path.join(folder, "libvulkan.so.1"), QUIET_CARD])
    return folder


def llvm_tool(name):
    return next((name + release for release in LLVM_RELEASES if shutil.which(name + release)), name)


def build_quiet_card_windows(folder):
    """The same card for the Windows program: vulkan-1.dll in FOLDER, to stand beside the program, where the system
    looks first. LLVM's tools alone make it, from no library of Windows: a .def file names what each one has."""
    folder, work = os.path.abspath(folder), os.path.join(folder, "quiet")
    os.makedirs(work, exist_ok=True)
    libraries, card = [], os.path.join(work, "card.obj")
    for name, calls in sorted(QUIET_WINDOWS_CALLS.items()):
        definition, library = os.path.join(work, name + ".def"), os.path.join(work, name + ".lib")
        write(definition, "LIBRARY %s.dll\nEXPORTS\n%s\n" % (name, "\n".join(calls)))
        build("the quiet card", [llvm_tool("llvm-dlltool"), "-m", "i386", "-k", "-d", definition, "-l", library])
        libraries.append(library)
    build("the quiet card", QUIET_WINDOWS_CC + ["-o", card, QUIET_CARD])
    # each of its calls under its plain name, as a loader's are (the object has _NAME@BYTES)
    names = subprocess.run([llvm_tool("llvm-nm"), "--defined-only", card], stdout=subprocess.PIPE,
                           universal_newlines=True).stdout
    build("the quiet card", [llvm_tool("lld-link"), "/NOLOGO", "/MACHINE:X86", "/DLL", "/ENTRY:DllMain@12", "/NODEFAULTLIB",
                             "/SAFESEH:NO", "/OUT:" + os.path.join(folder, "vulkan-1.dll"),
                             "/IMPLIB:" + os.path.join(work, "card.lib"), card] + libraries +
          ["/EXPORT:%s=%s" % (m.group(1), m.group(0)) for m in re.finditer(r"_(vk\w+)@\d+", names)])
