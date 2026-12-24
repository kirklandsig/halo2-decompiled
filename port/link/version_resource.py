"""port/link/version_resource.py: what Windows shows under Properties, Details.

    version_resource(build, program) -> the bytes of a .res file for lld-link

A Windows program without this has no name but its file's, and to a virus
scanner's guess it is one more unknown. The file is written here, byte for
byte, so that the link needs no resource compiler. The layout is the
system's own: a VERSIONINFO of nested blocks, each with its length, its
value's length, its kind, its key and what it holds, on 4-byte places.
"""
import re
import struct

LANGUAGE, CODE_PAGE = 0x0409, 1200          # English, UTF-16
VERSION_TYPE = 16
SOURCE = "https://github.com/kirklandsig/halo2-decompiled"


def padded(data):
    return data + b"\0" * (-len(data) % 4)


def block(key, value=b"", children=(), text=False):
    """one block; the value's length of a text is in letters, its end's too"""
    head = padded(struct.pack("<HHH", 0, len(value) // 2 if text else len(value), int(text)) +
                  key.encode("utf-16-le") + b"\0\0")
    body = padded(head + value) if children else head + value
    for child in children:
        body = padded(body) + child
    return struct.pack("<H", len(body)) + body[2:]


def numbers(build):
    """four numbers for the build's name: "test build 5" is 0.5.0.0"""
    found = [min(int(n), 65535) for n in re.findall(r"\d+", build)][:3]
    return [0] + found + [0] * (3 - len(found))


def version_info(build, program):
    a, b, c, d = numbers(build)
    fixed = struct.pack("<13I", 0xFEEF04BD, 0x10000, a << 16 | b, c << 16 | d, a << 16 | b, c << 16 | d,
                        0x3F, 0x2, 0x4, 0x1, 0, 0, 0)      # a pre-release, for Windows NT, a program
    texts = (("CompanyName", "the halo2-decompiled project (not affiliated with the game's makers)"),
             ("FileDescription", "Halo 2, a native port made from the project's own source"),
             ("FileVersion", build), ("InternalName", program.rsplit(".", 1)[0]),
             ("LegalCopyright", "GNU General Public License, version 3 or later"), ("OriginalFilename", program),
             ("ProductName", "Halo 2 (native port)"), ("ProductVersion", build), ("Comments", SOURCE))
    table = block("%04x%04x" % (LANGUAGE, CODE_PAGE), text=True, children=[
        block(name, value.encode("utf-16-le") + b"\0\0", text=True) for name, value in texts])
    words = block("Translation", struct.pack("<HH", LANGUAGE, CODE_PAGE))
    return block("VS_VERSION_INFO", fixed, [block("StringFileInfo", text=True, children=[table]),
                                            block("VarFileInfo", text=True, children=[words])])


def resource(kind, name, data):
    head = struct.pack("<HHHH", 0xFFFF, kind, 0xFFFF, name) + struct.pack("<IHHII", 0, 0x30, LANGUAGE if data else 0, 0, 0)
    return padded(struct.pack("<II", len(data), len(head) + 8) + head + data)


def version_resource(build, program):
    # an empty resource first marks the 32-bit form of the file
    empty = struct.pack("<IIHHHHIHHII", 0, 32, 0xFFFF, 0, 0xFFFF, 0, 0, 0, 0, 0, 0)
    return empty + resource(VERSION_TYPE, 1, version_info(build, program))
