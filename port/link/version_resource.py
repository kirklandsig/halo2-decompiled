"""port/link/version_resource.py: builds the version resource that gives each Windows
program of the port its details under Properties, Details.

    version_info(build, program, what) -> version resource bytes
    start_words(folder, build, program, what) -> the words for the compiler

build is the build name, program the executable's file name and what says in a
few words what it is for. start_words writes the bytes into a folder.
port/runtime/windows/start_image.h embeds the resource beside the manifest.
Writing the bytes here lets the link run without a resource compiler.

The resource consists of nested blocks aligned to four bytes. Each block
holds its length, value length, type, key, value and any child blocks.
"""
import re
import struct

LANGUAGE, CODE_PAGE = 0x0409, 1200          # English, UTF-16
# VS_FIXEDFILEINFO, the numeric part of the version resource.
SIGNATURE, STRUCTURE_VERSION = 0xFEEF04BD, 0x10000
FLAG_MASK, PRERELEASE = 0x3F, 0x2
WINDOWS32, APPLICATION = 0x4, 0x1
FILE_SUBTYPE, FILE_DATE_HIGH, FILE_DATE_LOW = 0, 0, 0
SOURCE = "https://github.com/kirklandsig/halo2-decompiled"
GAME = "Halo 2, a native port made from the project's own source"


def padded(data):
    return data + b"\0" * (-len(data) % 4)


def block(key, value=b"", children=(), text=False):
    """Build one resource block. Count binary values in bytes and text in UTF-16 code units,
    including the terminating zero supplied by the caller."""
    head = padded(struct.pack("<HHH", 0, len(value) // 2 if text else len(value), int(text)) +
                  key.encode("utf-16-le") + b"\0\0")
    body = head + value
    for child in children:
        body = padded(body) + child
    return struct.pack("<H", len(body)) + body[2:]


def numbers(build):
    """four numbers for the build's name: "test build 5" is 0.5.0.0"""
    found = [min(int(n), 65535) for n in re.findall(r"\d+", build)][:3]
    return [0] + found + [0] * (3 - len(found))


def version_info(build, program, what=GAME):
    a, b, c, d = numbers(build)
    version = a << 16 | b, c << 16 | d
    fixed = struct.pack("<13I", SIGNATURE, STRUCTURE_VERSION, *version, *version,
                        FLAG_MASK, PRERELEASE, WINDOWS32, APPLICATION, FILE_SUBTYPE, FILE_DATE_HIGH, FILE_DATE_LOW)
    texts = (("CompanyName", "the halo2-decompiled project (not affiliated with the game's makers)"),
             ("FileDescription", what),
             ("FileVersion", build), ("InternalName", program.rsplit(".", 1)[0]),
             ("LegalCopyright", "GNU General Public License, version 3 or later"), ("OriginalFilename", program),
             ("ProductName", "Halo 2 (native port)"), ("ProductVersion", build), ("Comments", SOURCE))
    table = block("%04x%04x" % (LANGUAGE, CODE_PAGE), text=True, children=[
        block(name, value.encode("utf-16-le") + b"\0\0", text=True) for name, value in texts])
    words = block("Translation", struct.pack("<HH", LANGUAGE, CODE_PAGE))
    return block("VS_VERSION_INFO", fixed, [block("StringFileInfo", text=True, children=[table]),
                                            block("VarFileInfo", text=True, children=[words])])


def start_words(folder, build, program, what=GAME):
    """Write the details into a folder and name them to a program's start-up (start_image.h).
    A build without a name has none."""
    if not build:
        return []
    file = folder / "version.bin"
    file.write_bytes(version_info(build, program, what))
    return ['-DPORT_VERSION_FILE="%s"' % file.as_posix()]
