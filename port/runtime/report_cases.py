"""port/runtime/report_cases.py: what the file a player sends to a helper,
report.txt, must never hold, and the lines it is held to on both systems
(windows/report.c, tested by pc_check_test.py; names_out in linux/check-pc.sh,
which linux/make-report.sh starts, tested by linux/report_checks.py).

NEVER is the list: each entry is a kind of thing, with lines a log might have
that hold one, what the report must make of each line, and the words that may
then stand in no part of the file. A made-up person has a made-up PC and a
made-up copy of the game; their names, folders, numbers and files' bytes are
put into every place the report takes something from. unproved() says which
kind has no test on one of the systems.

KEPT is the other side: lines that must come through as they are, so that a
rule that takes out too much is found too.

Begin at lines(), which a test puts into a made-up log, and at problems(),
which looks at the report made from it.

without_a_step() has another subject: whether the lines of check-pc and of the
map packs that say something is wrong also say what to do next.
"""

import collections
import hashlib
import re
import subprocess

USER = "zyxolina"                     # the account's name
SHORT = "Quib"                        # a name of four letters: looked for only as a word
PERSON = "Zyxolina " + SHORT + " Quarrenby-\u00d6zil"  # the name the system shows for it
PC = "QUILLBOX-7Z"
# what the made-up copy's files hold
GAME_BYTES = b"Vexbytes\x9c\x1f of a level that is nobody's" * 40
GAME_BUILD = "77.66.55.vexbuild"      # what the head of one says of its build

# The copy can be a whole drive or share. The report does not take one of these
# for the copy's folder: a path there is left out like any other. ROOTS are for
# Windows, SHARE is for Linux.
ROOTS = ("E:\\", "\\\\wrenbox\\games\\")
SHARE = "//usr/share/"
# the beginning of the log's line that says where the player's copy is
COPY_LINE = "port runtime: your copy of the game: "
# A second name for the account and for the PC, each with a letter outside ASCII.
# The Linux test gives them to id and to /etc/hostname.
ACCENT_USER, ACCENT_PC = "Zyx\u00d6lina", "QUILLB\u00d6X"
FOLDER = "(a folder: the rest of this line is left out)"

# Map pack lines also checked against the runtime by map_pack_checks.py and map_pack_form_checks.py.
BAD_MAP = "a map file is incomplete or damaged. Copy the whole pack again."
PATCH_SIZE = "patch.lvl has 185340 bytes (space for 1 record and 0 extra bytes)"
FALLBACK = "no usable map record in patch_v3.lvl. Checking the other list. " + PATCH_SIZE + "."
MATCHED_MAP = "file name and map number match (path at byte %d, map number at byte %d, offset %d)"
PACK_FAULT = "port runtime: map packs: fault: pack 3: " + BAD_MAP
PACK_FILES = "port runtime: map packs: pack 2: " + PATCH_SIZE + ", there is no patch_v3.lvl; 1 map file. The folder: "

SHORT_HEADER = " has an incomplete map header. Copy it again. (Read 12 of 2048 bytes.)"

# A kind of thing that the report must not hold. what: its name in a failure.
# lines: pairs for both systems, a line of the log and what the report makes of
# it. windows, linux: pairs for that system alone. secrets: the words that no
# part of the report may hold, in small or capital letters. A secret can also be
# a piece of a line: "quib," has its comma so that it does not find quibble,
# which has to stay.
#
# The numbers in the answers, as in (address 3), count the different things of
# one sort in the order of the lines. So a new line can move the numbers in the
# lines after it.
#
# in every text: {own} the program's folder, {saves}, {copy} the player's copy
# of the game, {home}, {s} what is between the parts of a path, {at} the sign
# in a mailbox's address (so that this file holds none)
Kind = collections.namedtuple("Kind", "what lines windows linux secrets")
NEVER = [
    Kind("the player's name, in whatever form the PC has it", [
        ("opened by " + USER + ", and by " + USER.upper() + "'s other program", "opened by (user), and by (user)'s other program"),
        ("a word around it: my" + USER + "2", "a word around it: my(user)2"),
        (PC + " by " + USER, "(this PC) by (user)"),
        ("Quar\x01renby", "(user)"),
        ("written by " + PERSON + ".", "written by (user)."),
        ("written by Quarrenby, not by a quarry", "written by (user), not by a quarry"),
        ("a file of " + SHORT + ", no quibble", "a file of (user), no quibble"),
        ("in the other letters: \u00f6zil, \u00d6ZIL, \u00d6zil", "in the other letters: (user), (user), (user)"),
    ], [], [
        (ACCENT_USER.lower() + " on " + ACCENT_PC.lower() + " for " + PERSON.lower(), "(user) on (this PC) for (user)"),
        (b"in older letters: Joh\xf6lina and \xc3\x96zil".decode("utf-8", "surrogateescape"), "in older letters: (a word left out) and (user)"),
    ], (USER, "quarrenby", "\u00f6zil", "quib,", "lina and")),
    Kind("the PC's name, and another PC's", [
        ("the devices of " + PC.lower() + " and " + PC + ".example", "the devices of (this PC) and (this PC).example"),
        ("a sound server on wrenbox.local, and wrenbox-2.lan: none", "a sound server on (address 1), and (address 2): none"),
    ], [], [], (PC, "wrenbox")),
    Kind("a name somebody gave a thing: a gamepad's map, a file", [
        ("port runtime: gamepads: the gamepad in port 1 follows the map for \"Pad of Tomasz\" (17 elements)",
         "port runtime: gamepads: the gamepad in port 1 follows the map for \"(its name is left out)\" (17 elements)"),
        ("port window: 640 x 480 (scale 1); keyboard and mouse map \"Tomasz, left hand\" (24 bindings) as a gamepad",
         "port window: 640 x 480 (scale 1); keyboard and mouse map \"(its name is left out)\" (24 bindings) as a gamepad"),
    ], [], [], ("tomasz",)),
    Kind("a folder's name", [
        ("the program {own}{s}a file.bin is here", "the program (the port's folder){s}a file.bin is here"),
        ("the file {saves}{s}n{s}cache is new", "the file (saves){s}n{s}cache is new"),
        ("port runtime: settings: {saves}/settings.txt: the game reads this file, and not the settings.txt beside its program",
         "port runtime: settings: (saves)/settings.txt: the game reads this file, and not the settings.txt beside its program"),
        ("the file \"{copy}{s}maps{s}shared.map\" is there", "the file \"(your copy of the game){s}maps{s}shared.map\" is there"),
        ("the file {home}{s}Quarrel with Bob{s}notes.txt is not", "the file (home){s}" + FOLDER),
        ("{copy}{s}bink and {copy}{s}default.xbe", "(your copy of the game){s}bink and (your copy of the game){s}default.xbe"),
        ("{copy}{s}maps{s}fonts", "(your copy of the game){s}maps{s}fonts"),
        ("{own}{s}wrenbox works{s}notes.txt", "(the port's folder){s}" + FOLDER),
        ("[{saves}{s}wrenbox{s}cache]", "[(saves){s}" + FOLDER),
        ("{copy}{s}maps{s}wrenbox{s}a.txt", "(your copy of the game){s}" + FOLDER),
        ("{copy}{s}Quarrenby.txt", "(your copy of the game){s}" + FOLDER),
        ("{own}{s}wrenbox", "(the port's folder){s}" + FOLDER),
        ("{home}.old{s}wrenbox{s}notes.txt", FOLDER),
        ("{saves}.old{s}wrenbox{s}notes.txt", FOLDER),
        ("'{own}.QUILLBOX-7Z{s}wrenbox'", "'" + FOLDER),
        ("{copy} old{s}wrenbox", FOLDER),
        ("{own} (old){s}wrenbox", FOLDER),
        ("{home} old.2{s}wrenbox", FOLDER),
        ("{home}{s} wrenbox{s}a.txt", "(home){s}" + FOLDER),
        ("{own}{s}log.txt and {own}{s}log.txt.", "(the port's folder){s}log.txt and (the port's folder){s}log.txt."),
        ("{copy}{s}MAPS/fonts and {copy}. ", "(your copy of the game){s}MAPS/fonts and (your copy of the game). "),
        ("nothing in {home}, and no more", "nothing in (home), and no more"),
        ("[" + SHARE + "wrenbox]", "[" + FOLDER),
        ("//wrenbox/games", FOLDER),
        (PACK_FILES + "{copy}{s}content{s}Bob's quarrel", PACK_FILES + "(your copy of the game){s}" + FOLDER),
        (PACK_FAULT + " The folder: {copy}{s}content{s}Bob's quarrel",
         PACK_FAULT + " The folder: (your copy of the game){s}" + FOLDER),
        ("port runtime: map packs: fault: the game does not read the folder content beside its program. Its place is beside the maps "
         "folder of your copy of the game: move it there. The folder: {copy}{s}content",
         "port runtime: map packs: fault: the game does not read the folder content beside its program. Its place is beside the maps "
         "folder of your copy of the game: move it there. The folder: (your copy of the game){s}" + FOLDER),
        (r"\\?\uNc\wrenbox\games\x", FOLDER),
        (r"\/wrenbox/games\x", FOLDER),
        (r"\\wrenbox\games\x", FOLDER),
        (r"E:\wrenbox/notes.txt", FOLDER),
        ("'/var/games/wrenbox'", "'" + FOLDER),
        ("[/var/run/media/wrenbox/disk]", "[" + FOLDER),
        ("/USR/wrenbox", FOLDER),
        ("/opt/games/wrenbox", FOLDER),
        ("/srv/games/wrenbox", FOLDER),
        ("/data/wrenbox/Halo 2", FOLDER),
        ("opened file:///media/bob/disk/x", "opened " + FOLDER),
    ], [
        ("no space before it: \u3067E:\\Games of Bob\\copy", "no space before it: \u3067" + FOLDER),
        ("a copy in E:\\Games of Bob\\copy one, and more", "a copy in " + FOLDER),
        ("a copy in e:/games/bob", "a copy in " + FOLDER),
        ("a copy in \\\\NAS-of-Bob\\games\\copy", "a copy in " + FOLDER),
        ("a copy in \\\\?\\D:\\Bob", "a copy in \\\\?\\" + FOLDER),
        ("under Wine a copy in /media/bob/disk", "under Wine a copy in " + FOLDER),
    ], [
        ("a copy in /media/bob/My Disk/copy, and more", "a copy in " + FOLDER),
        ("a copy in '/run/media/bob/disk'", "a copy in '" + FOLDER),
        ("a copy in ~/games/bob", "a copy in ~" + FOLDER),
        ("a copy in //media/bob//copy", "a copy in " + FOLDER),
        ("no space before it: \u3067/media/bob/copy", "no space before it: \u3067" + FOLDER),
        ("a copy in C:\\Users\\" + USER + "\\copy", "a copy in " + FOLDER),
    ], ("bob", "quarrel")),
    Kind("an address: of a network, of a card in it, of a mailbox, of a page", [
        ("a game on 192.0.2.7:1001, one on 198.51.100.23 and again 192.0.2.7.",
         "a game on (address 3):1001, one on (address 4) and again (address 3)."),
        ("a game on 2001:db8:0:1:2:3:4:5, one on [2001:db8::12ab:3]:1001 and ::ffff:192.0.2.9",
         "a game on (address 5), one on [(address 6)]:1001 and (address 7)"),
        ("no spaces around them: \u3067192.0.2.7\u306b2001:db8:0:1:2:3:4:5\u3067vexlevel_4.map\u306b",
         "no spaces around them: \u3067(address 3)\u306b(address 5)\u3067(map file 1)\u306b"),
        ("the card 02:00:5e:10:20:30: found; 02-00-5E-10-20-31", "the card (address 8): found; (address 9)"),
        ("mail to some.body+game{at}mail.example.org.", "mail to (address 10)."),
        ("the headset bluez_output.02_00_5E_10_20_32.1 is on", "the headset bluez_output.(address 11).1 is on"),
        ("asked https://some.body:pw{at}page.example.org/a?b=c, and no more", "asked (address 12), and no more"),
    ], [], [], ("192.0.2", "198.51.100", "2001:db8", "12ab", "5e:10", "5e-10", "5e_10", "mail.example", "page.example", "some.body")),
    Kind("a serial number, or another number only one disk, device or account has", [
        ("the disk 5AD1-C0FE, again 5ad1-c0fe", "the disk (number 1), again (number 1)"),
        ("the disk {5ad1c0fe-1b2c-4d3e-8f90-0123456789ab} is whole", "the disk {(number 2)} is whole"),
        ("the account S-1-5-21-1004336348-1177238915-682003330-1001 has it", "the account (number 3) has it"),
        ("Serial number: VX93KQ-7, serial=vx93kq8; S/N 'VX93KQ9'", "Serial number: (number 4), serial=(number 5); S/N '(number 6)'"),
        ('{"SN":"VX93KQ9"}', '{"SN":"(number 6)"}'),
        ("sn\tVX93KQ9", "sn\t(number 6)"),
        ("'SN'\tVX93KQ9", "'SN'\t(number 6)"),
        ("s-1-5-21-1004336348-1177238915-682003330-1001", "(number 3)"),
        ("the license 00330-80000-00000-AAVX9 counts", "the license (number 7) counts"),
        ("the card's maker says VX93KQ7M2T04, no more", "the card's maker says (number 8), no more"),
        ("a pad HID\\VID_045E&PID_028E&IG_00\\7&5AD1C0F&0&0000 came", "a pad HID\\VID_045E&PID_028E(number 9) came"),
        ("the device alsa_output.usb-Maker_Pods_VX93KQ-00.stereo is the one", "the device alsa_output.usb-(number 10) is the one"),
        ("a serial number is not needed, and no serial: none", "a serial number is not needed, and no serial: none"),
    ], [], [
        ("the disk /dev/disk/by-id/ata-Maker_VX93KQ7 is slow", "the disk /dev/disk/by-(number 11) is slow"),
    ], ("5ad1", "c0fe", "1004336348", "vx93kq", "aavx9", "maker_")),
    Kind("the game's own files: what they are called and any byte of them", [
        ("packet to 192.0.2.7:1001 [0200c0a801070200c0a8]", "packet to (address 3):1001 [(bytes left out)]"),
        ("read 56 65 78 62 79 74 65 73 and 0x56, 0x65, 0x78, 0x62; 0x5665786279746573", "read (bytes left out) and (bytes left out); (bytes left out)"),
        ("port link: game data: vexlevel one.map is of another build of the game (" + GAME_BUILD + "): this program loads only the maps of build 02.09.27.09809",
         "port link: game data: (map file 2) is of another build of the game (left out): this program loads only the maps of build 02.09.27.09809"),
        ("port link: game data: 3 of the 9 map files (vexlevel two.map and others) are of another build of the game (" + GAME_BUILD + "): this program",
         "port link: game data: 3 of the 9 map files ((map file 3) and others) are of another build of the game (left out): this program"),
        ("port link: game data: vexlevel two.map" + SHORT_HEADER,
         "port link: game data: (map file 3)" + SHORT_HEADER),
        ("port link: game data: the font vexfont-12, which vextable.txt names, is missing from {copy}{s}maps{s}fonts: the game's text needs it.",
         "port link: game data: the font (its name is left out) is missing from (your copy of the game){s}maps{s}fonts: the game's text needs it."),
        ("port link: game data: the font vexfont-12 in {copy}{s}maps{s}fonts is not whole", "port link: game data: the font (its name is left out) in "
         "(your copy of the game){s}maps{s}fonts is not whole"),
        ("film: d:\\bink\\vexfilm_60.bik: the game closed it at picture 5 of 9, 1.2 s after it opened it; buttons down: none",
         "film: (film file 1): the game closed it at picture 5 of 9, 1.2 s after it opened it; buttons down: none"),
        ("film: d:\\bink\\vexfilm.bik: the system has no decoder for it", "film: (film file 2): the system has no decoder for it"),
        ("the level vexlevel_3.map was opened, then mainmenu.map and single_player_shared.map",
         "the level (map file 4) was opened, then mainmenu.map and single_player_shared.map"),
    ], [
        ("port windows: thread 0x00000024 at 0x00401000 (image base 0x00400000); stack pointer 0x0019ff00, top 0x001a0000; "
         "stack words: 0x62786556 0x00401002 0x0019ff40",
         "port windows: thread 0x00000024 at 0x00401000 (image base 0x00400000); stack pointer 0x0019ff00, top 0x001a0000; "
         "stack words: 0x00401002 (2 that are no place in the program are left out)"),
        # (Windows had put the program elsewhere in that run than its file says)
        ("port windows: thread 0x00000028 at 0x00e51000 (image base 0x00e50000); stack pointer 0x0019ff00, top 0x001a0000; "
         "stack words: 0x00e51002 0x00401002 0x62786556",
         "port windows: thread 0x00000028 at 0x00e51000 (image base 0x00e50000); stack pointer 0x0019ff00, top 0x001a0000; "
         "stack words: 0x00e51002 (2 that are no place in the program are left out)"),
    ], [], ("c0a80107", "56 65 78", "0x56", "56657862", "62786556", "vexlevel", "vexfilm", "vexfont", "vextable", "vexbytes", "vexbuild", "77.66.55")),
    Kind("other PCs on a home network", [
        ("wrenbox.fritz.box", "(address 13)"),
        ("WRENBOX.LOCALDOMAIN", "(address 14)"),
        ("[wrenbox.internal]:1001", "[(address 15)]:1001"),
        ("wrenbox.home.arpa.", "(address 16)."),
        ("wrenbox.lan.private", "(address 17)"),
        ("wrenbox.localnet, wrenbox.mshome.net, wrenbox.speedport.ip", "(address 18), (address 19), (address 20)"),
        ("wrenbox.router", "(address 21)"),
        ("WRENBOX.LOCAL", "(address 1)"),
        ("wrenbox.local{at}wrenbox.internal", "(address 22)"),
    ], [], [], ("wrenbox",)),
]
KEPT = [
    "module c:/WINDOWS/SysWOW64/ntdll.dll + 0x1234",
    "files x.box, x.private and module.localhost.dll",
    "the local file module.local.dll is here",
    "serial number: none, SN: none",
    "module C:\\Windows\\SysWOW64\\ntdll.dll + 0x1234",
    "module C:\\Program Files (x86)\\Overlay\\overlay.dll + 0x12",
    "module /usr/lib/i386-linux-gnu/libSDL2-2.0.so.0 + 0x1234",
    "devices /dev/dri/renderD128, /proc/self/maps",
    "port runtime: a line with nothing to take out: 0x08048000, 24-bit, 1/2 and/or 12:30:45, std::thing",
    "driver version 580.95.05, 32.0.15.7270, build 26100.1.2, made on 2026-01-02",
    "graphics: 30 30 29 30 31 frames; the format R16G16B16A16, the state ad 12 of 14",
    "callers 0x08048000 0x08049123 0x0804a456; map \"default\" (24 bindings)",
    "port window: 640 x 480 (scale 1); keyboard and mouse map \"default\" (24 bindings) as a gamepad",
    "port build: test build 5",
    "what to compare is 31 in by-hand.txt, beside the program",
    "port runtime: this game's settings: HALO2_PORT_XBE (given), HALO2_PORT_GRAPHICS=vulkan, HALO2_PORT_VULKAN_PIPELINES=1024,2.5, "
    "HALO2_PORT_LOG_MB=4 (settings.txt), PORT_ONLINE_ADDRESS (given) (settings.txt) and 2 more",
    "port runtime: gamepads: Windows has a gamepad or joystick (1234:5678) that its gamepad library does not know and the port has no list of buttons for, "
    "so the game cannot use it as it is.",
    "port runtime: gamepads: a gamepad that Windows's gamepad library does not know (054c:0ce6) is in port 1 all the same, by a list of its buttons.",
    "port runtime: gamepads: a gamepad is plugged in (event17) that your account may not read, so the game cannot use it.",
    "port runtime: gamepads: a gamepad or joystick is plugged in (0079:0006) that numbers its buttons in a way of its own, so the game cannot use it as it is.",
    "port runtime: gamepads: HALO2_PORT_GAMEPAD_MAP has lines for another system alone. Copy the gamepad's line that has platform:Windows in it",
    "port runtime: map packs: 4 found with 10 maps, 9 of them good. The menu hides 1 until the player has finished the campaign's last level. "
    "Something is wrong with 1 of the packs, and the menu says so.",
    PACK_FAULT,
    "port runtime: map packs: pack 3, patch_v3.lvl: valid record (byte 741360, type 2, kind 1, map 4294967295). Map file 5. "
    "File size 83886080 bytes (incomplete, expected 83886081). The map exceeds the limit of 83886080 bytes. "
    "Map version 9 (expected 8). Made for a different build of the game. The required mainmenu.map is 204 days newer than your copy. "
    "The required shared.map is 12 days older than your copy. Cannot read the required file single_player_shared.map. "
    "The menu lists it. You cannot start a match on this map.",
    "port runtime: map packs: pack 3, patch_v3.lvl: skipped data outside standard records (byte 185340, 185660 bytes). "
    "Checksum matches (type 4294967295, kind 1, start byte 185340, length 185660 bytes).",
    "port runtime: map packs: pack 4, patch_v3.lvl: skipped data outside standard records (byte 0, 926728 bytes). "
    "Checksum matches without the header (type 3, kind 3, start byte 8, length 926720 bytes).",
    "port runtime: map packs: pack 4: " + FALLBACK,
    "port runtime: map packs: pack 4, patch_v3.lvl: first numbers: 3, 2217943569, 3, letters.",
    "port runtime: map packs: pack 4, map file 2, patch_v3.lvl: " + MATCHED_MAP % (185356, 185612, 256) + ".",
    "port runtime: map packs: pack 4, map file 2: no standard record lists this file. File size 52428800 bytes. Map version 8. "
    "Game build matches. Shared files match. Cannot use the map file for the menu entry because the menu picture is missing or unreadable. "
    "Used patch_v3.lvl for the menu entry (map 70002). The menu lists it.",
    "port link: game data: the map of a map pack is missing, and the game wanted to play it. The game's own words for it are a dirty or damaged disc.",
    "port link: game data: the map of a map pack was made for other shared map files than the ones in your maps folder.",
    "the last line: 8 threads, 30 frames",
]
# paths that only one of the systems has
WINDOWS_KEPT = [r"module C:\ProgramData\Microsoft\Windows\x.dll"]
LINUX_KEPT = ["port runtime: files: d:\\maps opened"]


def cases(windows):
    """Return [(a log's line, what the report makes of it)] for one system, in the order they are written: the lines of NEVER, then
    those that are kept. KEPT's last line comes after all others: the tests' logs end with it, and with no line end behind it."""
    kept = KEPT[:-1] + (WINDOWS_KEPT if windows else LINUX_KEPT) + KEPT[-1:]
    return [pair for kind in NEVER for pair in kind.lines + (kind.windows if windows else kind.linux)] + [(line, line) for line in kept]


def unproved():
    """Return what the list leaves untested, as texts. Each word of a kind has
    to stand in a line of some kind, for either system, or in the game's
    bytes, and in no answer. Each kind needs a line with one of its words on
    each system."""
    wrong = []
    for windows in (True, False):
        for kind in NEVER:
            pairs = kind.lines + (kind.windows if windows else kind.linux)
            for word in kind.secrets:
                everywhere = any(word.lower() in line.lower() for other in NEVER for line, _ in other.lines + other.windows + other.linux)
                if any(word.lower() in want.lower() for _, want in cases(windows)):
                    wrong.append("%s: an answer has %r" % (kind.what, word))
                if not everywhere and word.lower() not in repr(GAME_BYTES).lower():
                    wrong.append("%s: no line has %r" % (kind.what, word))
            if not any(word.lower() in line.lower() for word in kind.secrets for line, _ in pairs):
                wrong.append("%s: no line for %s" % (kind.what, "Windows" if windows else "Linux"))
    return wrong


def root_lines(root):
    """Return two lines of a log for a copy at root: the line that tells the
    report where the copy was, and a path below it."""
    return COPY_LINE + root + "\r\n" + root + "wrenbox\\notes.txt\r\n"


def long_version(version):
    """Return version with a person's name behind it that lies across the end of
    the 2000 bytes check-pc.sh reads of version.txt."""
    return version.ljust(1996) + "Quarrenby\n"


def put_game(copy):
    """Write the made-up copy's files. Return what of them may be in no report:
    each file's checksum (cksum), the same in hexadecimal, and the first 16
    digits of its MD5, SHA-1 and SHA-256."""
    secrets = []
    (copy / "maps" / "fonts").mkdir(parents=True, exist_ok=True)
    for i, name in enumerate(("maps/mainmenu.map", "maps/vexlevel one.map", "maps/fonts/vexfont-12", "default.xbe")):
        data = GAME_BYTES + bytes([i])
        (copy / name).write_bytes(data)
        total = subprocess.run(["cksum"], input=data, capture_output=True).stdout.split()[0].decode()
        secrets += [total, "%08x" % int(total)] + [hashlib.new(how, data).hexdigest()[:16] for how in ("md5", "sha1", "sha256")]
    return secrets


def lines(windows, places):
    """Return [(a line for the made-up log, what the report must make of it)] for one system: cases() with the folders filled in.
    places has the path of each folder by its name: own, saves, copy and home."""
    parts = {"s": "\\" if windows else "/", "at": "@"}
    fill = lambda text: re.sub(r"\{(own|saves|copy|home|s|at)\}", lambda m: parts.get(m.group(1)) or places[m.group(1)], text)
    pairs = []
    for line, want in cases(windows):
        # When the program's folder is the home too, the report calls it the
        # port's folder. The rest of the line is still left out, as for any
        # path below the home.
        if places["own"] == places["home"]:
            want = want.replace("(home)", "(the port's folder)")
            if "{own}{s}" in line:
                want = want.split("{s}", 1)[0] + "{s}" + FOLDER
        pairs.append((fill(line), fill(want)))
    return pairs


# what a player can do about a line that says something is wrong: every such
# line of the two checks has one of these words
NEXT_STEP = r"\b([Cc]opy|[Uu]npack|[Ii]nstall|[Aa]llow|Write|[Ee]nd (?:it|such|that|other|programs)|Restart|Make room|Move|Give|Choose|Switch|" \
            r"[Pp]lug|[Ss]tart|Take (?:out|the)|Keep|Put|Look|Run|[Pp]lay with|[Ss]end|ask|deleted?|chmod|Add it|close the|wait|needs a 64-bit|cannot run)\b"


def without_a_step(texts):
    """Return a message for each of texts that does not say what the player can do: it has no word of NEXT_STEP. A line that begins
    with "Map packs: " is left out, since its words come from the game's program. map_pack_checks.py tests those words with this
    function."""
    return ["a line does not say what to do next: %s" % text for text in texts
            if not re.search(NEXT_STEP, text) and not text.startswith("Map packs: ")]


def section(text, title):
    """a part of a report, by its title's beginning; None where it is not"""
    m = re.search(r"^==== %s[^\n]* ====\n(.*?)(?=^==== |\Z)" % re.escape(title), text, re.M | re.S)
    return m.group(1) if m else None


def problems(text, windows, places, more_secrets=(), log="The last game"):
    """Return what is wrong with a report, as texts: an empty list when nothing
    is. The log it was made from had lines(windows, places). The part whose
    title begins with log must have their answers in the same order. Without
    that part nothing else is looked at. No part may hold a secret of NEVER or
    one of more_secrets, and the five parts named below must be there. What
    unproved() finds is in the list too."""
    wrong = unproved()
    part = section(text, log)
    if part is None:
        return ["the report has no part \"%s\"" % log]
    got = part.splitlines()
    at = 0
    for line, want in lines(windows, places):
        if want in got[at:]:
            at = got.index(want, at) + 1
        else:
            near = [row for row in got if row[:12] == want[:12]]
            wrong.append("no line %r (there is %r)" % (want, near[:2]))
    low = text.lower()
    for what, words in [(kind.what, kind.secrets) for kind in NEVER] + [("a name, a number or a file of this run", more_secrets)]:
        for word in words:
            if word.lower() in low:
                where = low.index(word.lower())
                wrong.append("%s comes through, %r: %r" % (what, word, text[max(where - 60, 0):where + 40]))
    for title in ("The build", "Settings that are not the game's own", "The last game", "The game before it", "The check of this PC"):
        if section(text, title) is None:
            wrong.append("the report has no part \"%s\"" % title)
    return wrong


def same_texts(header, script):
    """Return what differs between the two systems, as texts: an empty list when
    nothing does. Compared are the first lines of the report and the plain
    words, the names of users and PCs that a report leaves as they are.
    header: windows/report.h's text, script: check-pc.sh's"""
    wrong = []
    c_text = lambda name: "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', re.search(r"#define %s \\\n((?:\t.*\n)+)" % name, header).group(1)))
    head = c_text("REPORT_HEAD").replace("\\n", "\n")
    if 'put_file "' + head not in script:
        wrong.append("the head of the file is not the same on both systems")
    words = re.search(r'^plain_words="((?:[^"\\]|\\\n)*)"', script, re.M)
    if not words or words.group(1).replace("\\\n", "").split() != c_text("REPORT_PLAIN_WORDS").split():
        wrong.append("the words that are no names are not the same on both systems")
    return wrong
