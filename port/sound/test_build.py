"""What the sound test builds with: the compilers' commands, the steps that compile and rename objects, and the pieces of
the game that the programs need. See inventory for the check of the calls that the game makes to the device."""
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402
SOUND = ROOT / "port" / "sound"
OUT = ROOT / "build" / "port" / "sound"

# port/linker/commands.py reads this list as a literal. Both builds use SSE2 for double
# arithmetic. The first include directory holds prepare_header's C version
# of sound_device.h when the selected header does not compile as C.
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-m32", "-std=c99", "-O1", "-mstackrealign",
              "-fms-extensions", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64", "-msse2", "-mfpmath=sse",
              "-Ibuild/port/sound/include", "-Iport/platform"]
# Check only the selected platform header, before adding any generated include directory.
HEADER_CC = ["clang", "--target=i686-linux-gnu", "-m32", "-std=c99", "-O1", "-mstackrealign", "-fms-extensions"]
GAME_CXX = ["clang++", "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10",
            "-msse", "-msse2", "-std=gnu++11", "-fms-extensions", "-fms-compatibility",
            "-fasm-blocks", "-Xclang", "-fno-wchar", "-Wno-error=address-of-temporary",
            "-Wno-c++11-narrowing", "-fno-exceptions", "-fno-rtti", "-fcheck-new", "-w",
            "-Xclang", "-fdefault-calling-conv=fastcall", "-DGAME_BUILD=1", "-O1"]
LINK = ["clang", "--target=i686-linux-gnu", "-m32", "-no-pie", "-Wl,--gc-sections"]
SECTIONS = ["-ffunction-sections", "-fdata-sections"]

# The game's files that the programs with the game's own sound driver link beside the driver (test.py).
GAME_SUPPORT = ("sound_mixbins", "sound_filter_coefficients", "sound_driver_static_block", "clamped_inverse_lerp",
                "crc", "sound_cache", "tag_function", "curve_tables")
# The game reloads its effects when this counter changes. The device defines it and never changes it (device.c).
RESET_COUNTER = "g_sound_processor_restart_count"

# The stand-ins of the hosts' sound libraries (outputs_test_*.c). For Windows it is a DLL, whose calls go out under
# the names host_windows.c finds for wave output and output_windows.c finds for the four calls of the speaker question.
STAND_IN_CC = ["clang", "--target=i686-linux-gnu", "-m32", "-std=c99", "-O1", "-shared", "-fPIC", "-Wall", "-Wextra",
               "-Werror", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64"]
WINDOWS_STAND_IN = "port_test_sound_wave.dll"
WINDOWS_STAND_IN_EXPORTS = {"waveOutOpen": "_stand_in_open@24", "waveOutPrepareHeader": "_stand_in_prepare@12",
                            "waveOutUnprepareHeader": "_stand_in_unprepare@12", "waveOutWrite": "_stand_in_write@12",
                            "waveOutReset": "_stand_in_reset@4", "waveOutClose": "_stand_in_close@4",
                            "waveOutPause": "_stand_in_pause@4", "waveOutRestart": "_stand_in_restart@4",
                            "waveOutGetPosition": "_stand_in_position@12",
                            "CoInitializeEx": "_stand_in_setup@8", "CoUninitialize": "_stand_in_let_go@0",
                            "CoCreateInstance": "_stand_in_make@20", "CoTaskMemFree": "_stand_in_free@4",
                            # and the music decoder's class lookup (music_test_windows.c)
                            "DllGetClassObject": "_stand_in_class@12"}


def run(cmd, log, **kwargs):
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace",
                       timeout=60, **kwargs)
    log.write("$ " + " ".join(map(str, cmd)) + "\n" + p.stdout + p.stderr)
    if p.returncode:
        raise RuntimeError((p.stdout + p.stderr)[-5000:] or f"{cmd[0]} exited {p.returncode}")
    return p.stdout


def fresh_folder(path):
    """Delete any existing directory and its contents, then return the empty directory's path."""
    if path.exists():
        shutil.rmtree(path)
    path.mkdir(parents=True)
    return path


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
    """Return the original header without comments for inventory().
    If C cannot read it, write a separate header with the four C++ structs declared by name only.
    """
    original = (platform / "sound_device.h").read_text()
    directory = OUT / "include"
    directory.mkdir(parents=True, exist_ok=True)
    dest = directory / "sound_device.h"
    clean = strip_comments(original)
    probe = subprocess.run(HEADER_CC + ["-I" + str(platform), "-x", "c", "-fsyntax-only", "-"],
                           input="#include <sound_device.h>\n", text=True, capture_output=True)
    if probe.returncode == 0:
        dest.unlink(missing_ok=True)
        return clean
    pattern = r"(?ms)^(struct (?:XWmaFileMediaObject|IDirectSound(?:Buffer|Stream)?))\s*\{.*?^\};"
    view, count = re.subn(pattern, r"\1;", clean)
    if count != 4:
        raise RuntimeError(probe.stderr)
    content = "/* C view of the selected platform sound declarations. */\n" + view
    if not dest.exists() or dest.read_text() != content:
        dest.write_text(content)
    return clean


def inventory(header, nm, callers, log):
    """Check named calls against the game objects and virtual calls against the game source.
    Return a map from call names to imported symbols and a set of virtual method names.
    """
    declared = set(re.findall(r"\bWINAPI\s+(\w+)\s*\(", header))
    virtual = set()
    for tag, kind in (("IDirectSoundStream", "stream"), ("XWmaFileMediaObject", "decoder")):
        body = re.search(r"struct " + tag + r"\s*\{(.*?)\n\};", header, re.S).group(1)
        for method in re.findall(r"virtual\s+\w+\s+(\w+)\(", body):
            if not method.startswith("port_slot"):
                virtual.add(kind + "." + method)
    imports = set().union(*(symbols(nm, obj, "--undefined-only", log) for obj in callers))
    if RESET_COUNTER not in imports:
        raise RuntimeError("none of the compiled callers references the reset counter")
    direct = {}
    for symbol in imports:
        match = re.fullmatch(r"_(\w+)@\d+", symbol)
        if match and match[1] in declared:
            direct[match[1]] = symbol
    if declared != direct.keys():
        raise RuntimeError("sound declarations missing from the compiled callers: " +
                           ", ".join(sorted(declared - direct.keys())))
    check_source_calls(declared, virtual)
    return direct, virtual


def check_source_calls(declared, virtual):
    """Raise RuntimeError unless the game's source calls every declared function and every virtual method.
    A call is the full or the member name followed by an opening parenthesis.
    A virtual method must also be called on the expected receiver."""
    called = set()
    for path in source_tree.by_name().values():
        called.update(re.findall(r"\b(\w+)\s*\(", strip_comments((ROOT / path).read_text(errors="replace"))))
    for call in declared | virtual:
        member = call.rsplit("_", 1)[-1].rsplit(".", 1)[-1]
        if call not in called and member not in called:
            raise RuntimeError(f"no source call for {call}")
    media = strip_comments((ROOT / source_tree.path_of("sound_stream_codecs.cpp")).read_text())
    driver = strip_comments((ROOT / source_tree.path_of("sound_driver_channels.cpp")).read_text())
    receivers = {"decoder": r"\bm_decoder", "stream": r"(?:\bstream->stream|\(\*stream\))"}
    for key in virtual:
        kind, method = key.split(".")
        if not re.search(receivers[kind] + r"->" + method + r"\s*\(", media + driver):
            raise RuntimeError(f"no call through the {kind} table for {method}")


def link_objects(objects, nm, log):
    """Prepare copies of the objects for the ELF link, replacing @ with ~ in symbol definitions and references.
    ELF linkers reserve the @ for symbol versions.
    Map each original object to its copy."""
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
    # Compiles the game's source file NAME and returns its object.
    # The ratio helper and one virtual send exist only inline in their own
    # units. For these two a small file includes the source and forces
    # ordinary out-of-line copies for the real callers.
    if name in ("clamped_inverse_lerp", "sound_stream_codecs"):
        path = OUT / ("keep_" + name + ".cpp")
        body = '/* Retain the inline game helper referenced by another unit. */\n'
        if name == "sound_stream_codecs":
            body += '#define __forceinline inline\n'
        body += f'#include "{name}.cpp"\n'
        if name == "clamped_inverse_lerp":
            body += 'auto *volatile keep_ratio = &real_inverse_lerp_clamped;\n'
        else:
            body += ('void keep_send(c_sound_effects *e, s_mixbin_settings *bins) {\n'
                     '    e->c_sound_effects::add_send(0, 0, s_decibels(0ul), bins);\n}\n')
        path.write_text(body)
        return compile_one(game + ["-fno-inline-functions"], path, "game_", log)
    return compile_one(game, ROOT / source_tree.path_of(name + ".cpp"), "game_", log)


def startup_constants(game, log):
    # Compiles a copy of the game's float constants and returns the object.
    # Some game units start a writable global from a read-only constant that
    # src/main/globals.cpp defines. The tests link those units without that file,
    # so they get its float constants, copied here as the file gives them.
    lines = re.findall(r"^extern real const g_\w+ = [^;\n]+;$",
                       (ROOT / source_tree.path_of("globals.cpp")).read_text(errors="replace"), re.M)
    path = OUT / "keep_startup_constants.cpp"
    path.write_text("/* The game's start-up constants, as src/main/globals.cpp defines them. */\n"
                    '#include "base_definitions.h"\n' + "".join(line + "\n" for line in lines))
    return compile_one(game, path, "game_", log)
