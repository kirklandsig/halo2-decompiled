"""What the parts of port/link/player_folder_test.py share: made-up programs, folders and systems, the marks (labels) of a batch file,
and a terminal that is read.
The folder a part works in is first.OUT."""

import os
import re
import select
import signal
import struct
import time
import types
from pathlib import Path

import player_folder as maker
import whole
from first_start_tests import common as first

ROOT = Path(__file__).resolve().parents[3]
NT_GNU_BUILD_ID = 3
COMMIT = types.SimpleNamespace(name="0123456789" * 4, time=1800000000, changes=[])
WINDOWS_FILES = {"halo2-port.exe", "play.cmd", "check-pc.exe", "halo2-settings.exe", "by-hand.txt", "READ ME FIRST.txt", "LICENSE.txt",
                 "built-from.txt", "recomplauncher.json", "make-report.cmd", "update.cmd", "version.txt"}
LINUX_FILES = {"halo2-port", "play.sh", "check-pc.sh", "by-hand.txt", "make-report.sh", "version.txt", "READ ME FIRST.txt", "LICENSE.txt", "built-from.txt"}
GIVEN_NONE = "The game needs your copy of its files, so it did not start."
AWKWARD_NAME = "a \"b\" $c `d` 100% \\e '\u0418'"                       # a folder's name that a careless script trips over
SYSTEMS = {
    "Debian": 'ID=debian\nVERSION_ID="13"\nVERSION_CODENAME=trixie\nPRETTY_NAME="Debian GNU/Linux 13 (trixie)"\n',
    "Ubuntu": 'ID=ubuntu\nID_LIKE=debian\nVERSION_ID="24.04"\nUBUNTU_CODENAME=noble\nPRETTY_NAME="Ubuntu 24.04 LTS"\n',
    "Fedora": 'ID=fedora\nVERSION_ID=43\nPRETTY_NAME="Fedora Linux 43 (Workstation Edition)"\n',
    "Arch": 'ID=arch\nPRETTY_NAME="Arch Linux"\n',
    "openSUSE": 'ID="opensuse-tumbleweed"\nID_LIKE="opensuse suse"\nPRETTY_NAME="openSUSE Tumbleweed"\nVERSION_ID="20261220"\n'}


def refused(call, *words):
    """whether a call is refused, with these words"""
    try:
        call()
    except maker.Refused as e:
        return all(word in str(e) for word in words)
    return False


def windows_program(stamp):
    """the head of a Windows program with the linker's time in it"""
    header = 0x80
    dos = b"MZ".ljust(whole.PE_HEADER_OFFSET, b"\0") + whole.PE_HEADER_POINTER.pack(header)
    # The first three COFF fields give the processor, section count and link time.
    coff = struct.pack("<HHI", whole.COFF_I386, 3, stamp)
    return dos.ljust(header, b"\0") + whole.PE_SIGNATURE + coff + bytes(200)


def windows_programs(turn=1):
    """The programs of a Windows folder, each with a time of its own that turn changes."""
    names = (maker.WINDOWS_PROGRAM, maker.WINDOWS_CHECK, maker.WINDOWS_SETTINGS_WINDOW)
    return {name: windows_program(turn + 5 * i) for i, name in enumerate(names)}


def linux_program(turn=1, libraries=("libc.so.6", "libm.so.6"), version=34, code=b"code"):
    """Return a made-up ELF image with the given code, libraries and required GLIBC_2.version.
    The value of turn sets both the 20-byte build ID and the debug file checksum."""
    names = b"\0.names\0.note.gnu.build-id\0.gnu_debuglink\0"
    needs = b"\0" + b"".join(x.encode() + b"\0" for x in libraries) + b"GLIBC_2.4\0GLIBC_2.%d\0" % version
    owner = b"GNU\0"
    build_id = bytes([turn]) * 20
    note = struct.pack("<3I", len(owner), len(build_id), NT_GNU_BUILD_ID) + owner + build_id
    debug_link = b"a.debug\0" + struct.pack("<I", turn)
    dynamic = b"".join(struct.pack("<II", maker.DT_NEEDED, needs.index(x.encode() + b"\0")) for x in libraries) + bytes(8)
    parts = [(0, b""), (names.index(b".names"), names), (names.index(b".note.gnu.build-id"), note),
             (names.index(b".gnu_debuglink"), debug_link), (0, code), (0, needs), (0, dynamic)]
    name_table, strings, loader = 1, 5, 6
    head = bytearray(b"\x7fELF\x01\x01\x01".ljust(whole.ELF_HEADER_SIZE, b"\0"))
    body, table = b"", b""
    for i, (name, data) in enumerate(parts):
        kind, link = (whole.ELF_DYNAMIC, strings) if i == loader else (whole.ELF_PROGBITS, 0)
        table += whole.ELF_SECTION_HEADER.pack(name, kind, 0, 0, len(head) + len(body), len(data), link, 0, 4, 0)
        body += data
    struct.pack_into("<H", head, whole.ELF_MACHINE_OFFSET, whole.ELF_I386)
    struct.pack_into("<I", head, whole.ELF_SECTION_TABLE_OFFSET, len(head) + len(body))
    struct.pack_into("<3H", head, whole.ELF_SECTION_STRIDE_OFFSET, whole.ELF_SECTION_HEADER.size, len(parts), name_table)
    return bytes(head) + body + table


def marks(text):
    """Return two sets of a batch file's marks, which are its labels: (those it goes to or calls, those it has).
    The names are in small letters. Skip lines starting with lowercase rem or echo followed by a space."""
    lines = [line for line in text.splitlines() if not line.lstrip().startswith(("rem ", "echo "))]
    return {name.lower() for line in lines for name in re.findall(r"(?:goto :?|call :)(\w+)", line)}, \
        {line[1:].lower() for line in lines if line.startswith(":")}


def script(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    first.test_programs.write_program(path, "#!/bin/sh\n" + text)


def make_linux_folder(name, program):
    """Make a Linux player's folder under first.OUT with this program in it, and its archive beside it.
    Return the folder's path."""
    folder = first.OUT / name
    files = maker.linux_files(program, {}, COMMIT, "a command")
    maker.write(folder, files, "linux", COMMIT.time)
    return folder


def read_terminal(child, terminal, at=None, typed=b"", seconds=60):
    """Return (exit status, terminal output as bytes). Send typed once when the output contains at.
    Kill the child if the terminal stays open past the time limit. Close the terminal and reap the child."""
    seen, until = b"", time.time() + seconds
    while time.time() < until:
        if not select.select([terminal], [], [], 1)[0]:
            continue
        try:
            part = os.read(terminal, 4096)
        except OSError:                                          # its end, on Linux
            break
        if not part:
            break
        seen += part
        if at is not None and at in seen:
            os.write(terminal, typed)
            at = None
    else:
        os.kill(child, signal.SIGKILL)
    os.close(terminal)
    return os.waitstatus_to_exitcode(os.waitpid(child, 0)[1]), seen
