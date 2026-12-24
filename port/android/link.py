"""The Android exports used by the two links, and their addresses for the image."""

import subprocess
import sys
from pathlib import Path


def symbols(nm, path, option):
    rows = subprocess.check_output([nm, "-D", "-P", option, path], text=True)
    return {line.split()[0].split("@")[0]: line.split()[1] for line in rows.splitlines()}


def check(compiler, path, bundled=None):
    tools = Path(compiler).parent
    nm = tools / "llvm-nm"
    stubs = tools.parent / "sysroot/usr/lib/aarch64-linux-android/30"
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
            flags = "".join(fields[6:-1])
            if int(fields[-1], 0) != 16384 or ("W" in flags and "E" in flags):
                sys.exit("%s: bad load segment: %s" % (path.name, line))
            start, size = int(fields[2], 0), int(fields[5], 0)
            pages = range(start // 16384, (start + size + 16383) // 16384)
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
    # The executable's optional port hooks have no owner in the app.
    hooks = {"port_host_end_limit", "port_link_signal_end", "port_link_thread_main",
             "port_link_time_ready", "port_settings_place", "port_sse_fixup_moves"}
    optional = {name for name, kind in imports.items()
                if path.name == "image.elf" and kind == "w" and name in hooks}
    required = sorted(set(imports) - optional)
    missing = sorted(set(required) - available)
    if missing:
        sys.exit("%s: missing from API 30: %s" % (path.name, ", ".join(missing)))
    print("%s: %d imports checked against API 30" % (path.name, len(required)))
    return required


def table(compiler, out):
    # Let the system linker bind the addresses in the outer link. This
    # also works with a local dlopen and with static Bionic under qemu.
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
