"""Check Android libraries and generate the game image's import table."""

import subprocess
import sys
from pathlib import Path

MIN_API = "30"
PAGE_BYTES = 16 * 1024


def symbols(nm, path, option):
    """Map each dynamic symbol's name, without its version suffix, to its nm type letter."""
    rows = subprocess.check_output([nm, "-D", "-P", option, path], text=True)
    return {line.split()[0].split("@")[0]: line.split()[1] for line in rows.splitlines()}


def check(compiler, path, bundled=None):
    """Check the ELF layout and dependencies. Exit on failure. Return the required imports in name order.

    bundled maps required library names to the files shipped with the app.
    Check other dependencies against the Android API 30 stubs beside the compiler.
    """
    tools = Path(compiler).parent
    nm = tools / "llvm-nm"
    stubs = tools.parent / "sysroot/usr/lib/aarch64-linux-android" / MIN_API
    dynamic = subprocess.check_output([tools / "llvm-readelf", "-hlWd", path], text=True)
    if "AArch64" not in dynamic or "TEXTREL" in dynamic:
        sys.exit("%s: expected AArch64 without text relocations" % path.name)
    decoder = path.name in ("libavcodec.so", "libavutil.so")
    soname = None
    needed = set()
    available = set()
    writable, executable = set(), set()
    for line in dynamic.splitlines():
        fields = line.split()
        if fields and fields[0] == "LOAD":
            _, _, virtual_address, _, _, memory_size, *permissions, alignment = fields
            flags = "".join(permissions)
            if int(alignment, 0) != PAGE_BYTES or ("W" in flags and "E" in flags):
                sys.exit("%s: bad load segment: %s" % (path.name, line))
            start, size = int(virtual_address, 0), int(memory_size, 0)
            # Separate load segments can still share part of a 16 KiB page.
            pages = range(start // PAGE_BYTES, (start + size + PAGE_BYTES - 1) // PAGE_BYTES)
            if "W" in flags:
                writable.update(pages)
            if "E" in flags:
                executable.update(pages)
        if "(SONAME)" in line:
            soname = line.split("[")[1].split("]")[0]
        if "(NEEDED)" in line:
            library = line.split("[")[1].split("]")[0]
            needed.add(library)
            if bundled and library in bundled:
                source = bundled[library]
            else:
                source = stubs / library
                allowed = not decoder or library in {"libc.so", "libm.so", "libdl.so"}
                if not allowed or "/" in library or library == "libc++_shared.so" or not source.is_file():
                    sys.exit("%s: unexpected dependency %s" % (path.name, library))
            available.update(symbols(nm, source, "--defined-only"))
    if decoder and soname != path.name:
        sys.exit("%s: unexpected SONAME %s" % (path.name, soname))
    for name in bundled or ():
        if name not in needed:
            sys.exit("%s: missing dependency %s" % (path.name, name))
    if writable & executable:
        sys.exit("%s: code and writable data on the same page" % path.name)
    imports = symbols(nm, path, "--undefined-only")
    # Only the game image may leave these hooks unresolved, and only as weak imports.
    hooks = {"port_host_end_limit", "port_link_signal_end", "port_link_thread_main",
             "port_link_time_ready", "port_settings_place", "port_sse_fixup_count"}
    optional = {name for name, kind in imports.items()
                if path.name == "image.elf" and kind == "w" and name in hooks}
    # The game's own heap answers malloc and free in the image. It cannot free what these allocate in Bionic's.
    foreign = {"getline", "getdelim", "asprintf", "vasprintf", "open_memstream"} & set(imports)
    if path.name == "image.elf" and foreign:
        sys.exit("%s: memory from Bionic's heap: %s" % (path.name, ", ".join(sorted(foreign))))
    required = sorted(set(imports) - optional)
    missing = sorted(set(required) - available)
    if missing:
        sys.exit("%s: missing from API %s: %s" % (path.name, MIN_API, ", ".join(missing)))
    print("%s: %d imports checked against API %s" % (path.name, len(required), MIN_API))
    return required


def table(compiler, out):
    """Write imports.s and return its path. Each entry pairs a name with its address."""
    # The system linker resolves the addresses in libgame.so, which carries the game image, or in the test program.
    # This also works with a local dlopen and with static Bionic under QEMU.
    names = check(compiler, out / "image.elf")
    lines = ['.section .data.rel.ro,"aw"', '.balign 8', '.global port_imports', '.hidden port_imports',
             'port_imports:']
    for i, name in enumerate(names):
        lines.append('.quad .Lname%d, %s' % (i, name))
    lines += ['.quad 0, 0', '.section .rodata,"a"']
    for i, name in enumerate(names):
        lines.append('.Lname%d: .asciz "%s"' % (i, name))
    source = out / "imports.s"
    source.write_text("\n".join(lines) + "\n")
    return source
