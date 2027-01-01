"""Test how the program copies disc images and handles images it cannot use.

Start with check_images for a complete copy and the next start.
check_wrong tests incomplete, damaged and unsuitable images.
check_random changes bytes in directory tables and the root entry.
check_stopped tests interrupted copies, lack of disk space and write restrictions. It also tests a file that another
program holds, a disk that cannot flush and a second start during the copy."""

import concurrent.futures
import os
import random
import shutil
import signal
import struct
import time

from test_discs import ENTRY_HEADER, MAP_LENGTH_OFFSET, MARK, SECTOR, WHOLE_DISC, game_files, made_map, make_image, taken

from .common import COPIED, COPY_BEGUN, NO_COPY, NO_IMAGE, OUT, SAID, START_WITH_COPY, ended, image_cases, listing, Place, ran

# Map types passed to test_discs.made_map (include/maps/map_types.h).
MAIN_MENU_MAP, SHARED_MAP, CAMPAIGN_SHARED_MAP = 2, 3, 4

# The film partition starts its ISO 9660 primary volume descriptor with these bytes.
ISO_PRIMARY_DESCRIPTOR_SECTOR = 16
ISO_PRIMARY_DESCRIPTOR_SIGNATURE = b"\1CD001\1"

# The root entry follows the game partition's mark and gives the sector and size of its directory.
MARK_SECTOR = 32
ROOT_ENTRY = MARK_SECTOR * SECTOR + len(MARK), 8
DIRECTORY_LINKS = struct.Struct("<HH")  # left and right links at the start of each directory entry
# A list of files counts the places in it in units of so many bytes.
DIRECTORY_LINK_UNIT_BYTES = 4


def make_image_case(name, test_program, files, base, far):
    """Make an image for copying or playing in place and return the case, path and original modification time."""
    p = Place(name, test_program)
    iso = p.base / "my disc (1).iso"
    make_image(iso, files, base, far=far)
    return p, iso, iso.stat().st_mtime_ns


def make_copy_case(name, test_program, files):
    """Make a fresh test folder with the disc image x.iso that Place.start_image uses."""
    p = Place(name, test_program)
    make_image(p.base / "x.iso", files)
    return p


def ran_with_copy(got, place, files):
    """Return whether the game started from the copy and every copied file matches the image."""
    return ran(got, place.root / "d") and place.copy() == taken(files)


def check_images(check, test_program):
    files = game_files()
    for name, held, base, far in image_cases(files):
        p, iso, before = make_image_case(name, test_program, held, base, far)
        got = p.start("ask:%s" % iso, **COPIED)
        check(name, ran(got, p.root / "d"), got)
        copied, remembered = p.copy(), p.memory()
        check(name + ": the copy", copied == taken(held), sorted(copied))
        check(name + ": remembered", remembered == "%s\n" % (p.root / "d"), remembered)
        lines = [x for x in got[2].splitlines() if x.startswith(SAID)]
        steps = [int(x[len(SAID):].split("%")[0]) for x in lines if x.endswith("% copied")]
        check(name + ": its lines", len(lines) == len(steps) + 2 and steps == sorted(set(steps)) and steps[-1] == 100 and
              "my disc (1).iso" in lines[0] and "whole" in lines[-1], got[2])
        check(name + ": the image is as it was", iso.stat().st_mtime_ns == before)
        iso.unlink()
        times = {f: f.stat().st_mtime_ns for f in p.root.rglob("*")}
        got = p.start()
        check(name + ": the next start", ran(got, p.root / "d") and SAID not in got[2] and
              times == {f: f.stat().st_mtime_ns for f in p.root.rglob("*")}, got)
    # With copying enabled, a plain image name also gives a copy. The program records its source in copied-from.txt
    # but leaves data-folder.txt alone. A plain folder name leaves the drive unchanged.
    p = make_copy_case("plain name", test_program, files)
    got = p.start(p.base / "x.iso", **COPIED)
    check("an image's plain name", ran_with_copy(got, p, files) and p.memory() is None, got)
    # each later start uses the copy as it is, also once the image is gone, but not for another image at that place
    (p.root / "d" / "maps" / "a.map").write_bytes(b"read no more")
    again = p.start(p.base / "x.iso", **COPIED)
    check("and at the next start, with the image still there", ran(again, p.root / "d") and SAID not in again[2] and
          p.copy()["maps/a.map"] == b"read no more", again)
    (p.base / "x.iso").rename(p.base / "aside.iso")
    gone = p.start(p.base / "x.iso", **COPIED)
    check("and with the image gone", ran(gone, p.root / "d") and SAID not in gone[2], gone)
    folder = p.base / "x.iso"
    (folder / "maps").mkdir(parents=True)
    got = p.start(folder, **COPIED)
    check("a plain folder in the image's place", ran(got, folder) and p.memory() is None, got)
    folder.rename(p.base / "folder")
    other = {**files, "maps/c.map": files["maps/b.map"]}
    make_image(p.base / "x.iso", other)
    got = p.start(p.base / "x.iso", **COPIED)
    check("another image there is copied", ran_with_copy(got, p, other), got)
    # The game plays from the image first. The second start requests a copy.
    # The third uses the remembered folder without the copy setting.
    p = make_copy_case("copied later", test_program, files)
    first = p.start("ask:%s" % (p.base / "x.iso"))
    second = p.start(**COPIED)
    third = p.start()
    check("an image that is played in place and copied later", ran(first, p.base / "x.iso") and ran(second, p.root / "d") and
          ran_with_copy(third, p, files), first, second, third)
    for setting in (None, "", p.root / "d", p.base / "nowhere"):
        before = listing(p.base)
        got = p.start(setting)
        check("the setting %s" % setting, ran(got, setting or "") and before == listing(p.base) and SAID not in got[2], got)
    # first_start.c leaves this file alone because it is neither an image nor in a game folder.
    # The look at the game's data then reports it (data_folder.c).
    (p.base / "notes.txt").write_text("words")
    got = p.start(p.base / "notes.txt")
    check("a plain file is the look's", got[0] == 0 and "is a file, not a folder" in got[2], got)


AGAIN = "make it again from your disc"


BAD_LIST = ["the list of its files does not read"]


class WrongImages:
    """Images that the program has to refuse, in a folder.
    cases: [(name, the image, the words its sentence has, the file whose fault shows only as it is copied, or None)]"""

    def __init__(self, folder):
        self.folder, self.files, self.cases = folder, game_files(), []

    def add(self, name, words, copy_failure_file=None):
        path = self.folder / ("%d.iso" % len(self.cases))
        self.cases.append((name, path, words, copy_failure_file))
        return path

    def image(self, name, words, held=None, base=0, cut=None, change=None, last=False, copy_failure_file=None,
              bytes_at=None):
        """Register a bad image and build it from held or the default game files.
        cut is the new length in bytes or a function of the file offsets returned by make_image.
        bytes_at maps each file name to an offset within the file and the bytes to write there after the cut.
        Pass base, change and last through to make_image.
        """
        path = self.add(name, words, copy_failure_file)
        at = make_image(path, self.files if held is None else held, base, change, last=last)
        if cut is not None:
            os.truncate(path, cut(at) if callable(cut) else cut)
        if bytes_at:
            with open(path, "r+b") as f:
                for file, (place, data) in bytes_at.items():
                    f.seek(at[file] + place)
                    f.write(data)

    def raw(self, name, words, data, size=None):
        path = self.add(name, words)
        path.write_bytes(data)
        if size:
            os.truncate(path, size)

    def without(self, *names):
        return {name: data for name, data in self.files.items() if name not in names}


def cut_images(wrong):
    wrong.image("cut in the mark's sector", ["is cut short", "before the game's files", AGAIN], cut=MARK_SECTOR * SECTOR + 100)
    wrong.image("cut before the list", ["cut short or damaged", "list of its files", AGAIN], cut=(MARK_SECTOR + 1) * SECTOR)
    wrong.image("cut in the files", ["is cut short.", AGAIN, "Image size"], cut=lambda at: at["maps/shared.map"] + 5000)
    files = wrong.files
    wrong.image("cut one byte before the end", ["is cut short"], held=wrong.without("extras/title.bik"),
                cut=lambda at: max(at[n] + len(files[n]) for n in taken(files)) - 1)
    wrong.image("cut before a list that follows the files", ["cut short or damaged", "list of its files"], last=True,
                cut=lambda at: at["maps/shared.map"])
    wrong.image("a whole disc, cut", ["is the image of a disc, but the game is not in it"], base=WHOLE_DISC, cut=WHOLE_DISC // 2)
    wrong.image("a whole disc, cut in the files", ["is cut short.", AGAIN, "Image size"], base=WHOLE_DISC,
                cut=lambda at: at["maps/shared.map"] + 5000)


def files_of_another_kind(wrong):
    film = bytes(ISO_PRIMARY_DESCRIPTOR_SECTOR * SECTOR) + ISO_PRIMARY_DESCRIPTOR_SIGNATURE
    wrong.raw("the film part alone", ["reads only the small film part"], film, 60 * SECTOR)
    wrong.raw("empty", ["is empty", AGAIN], b"")
    wrong.raw("another file", [NO_IMAGE], b"words " * 9000)
    wrong.raw("a short file", [NO_IMAGE], b"x")
    for name, head in (("zip", b"PK\3\4"), ("7z", b"7z\xbc\xaf\x27\x1c"), ("rar", b"Rar!\x1a"), ("gz", b"\x1f\x8b\x08")):
        wrong.raw("packed, " + name, ["is a packed file. Unpack it first"], head + b"\1" * 90000)
    for name, head in (("cso", b"CISO"), ("cci", b"CCIM"), ("chd", b"MComprHD")):
        wrong.raw("made smaller, " + name, ["made smaller", "plain one (.iso)"], head + b"\1" * 90000)


def other_discs(wrong):
    files = wrong.files
    wrong.image("another game", ["missing maps/mainmenu.map", "Choose a complete Halo 2 Xbox disc image"],
                held={name: files[name] for name in ("default.xbe", "maps/a.map")})
    wrong.image("no maps at all", ["missing maps/mainmenu.map"], held={"default.xbe": files["default.xbe"]})
    wrong.image("no executable", ["missing default.xbe"], held=wrong.without("default.xbe"))
    wrong.image("no fonts", ["missing maps/fonts/font_table.txt"], held=wrong.without(*[n for n in files if "fonts" in n]))
    wrong.image("no level", ["has no level maps"], held=wrong.without("maps/a.map", "maps/b.map"))
    wrong.image("another build", ["maps/mainmenu.map needs another build of the game", "map build 01.02.03.4567"],
                held={**files, "maps/mainmenu.map": made_map(3000, MAIN_MENU_MAP, build=b"01.02.03.4567")})


def damaged_maps(wrong):
    wrong.image("a short header", ["maps/a.map has an incomplete map header", AGAIN],
                held={**wrong.files, "maps/a.map": b"short"})
    wrong.image("a map with extra bytes", ["size of maps/a.map disagrees", AGAIN],
                held={**wrong.files, "maps/a.map": wrong.files["maps/a.map"] + b"extra"})
    wrong.image("a map's head", ["maps/a.map has an invalid map header", AGAIN], bytes_at={"maps/a.map": (0, b"xx")})
    wrong.image("a map's length", ["size of maps/a.map disagrees", "header 900000", AGAIN],
                bytes_at={"maps/a.map": (MAP_LENGTH_OFFSET, struct.pack("<I", 900000))})
    shared_bytes, end = len(wrong.files["maps/shared.map"]), b"\0" * 4096
    wrong.image("a map's end", ["maps/shared.map ends in empty data", "Last 4096 bytes are zero", AGAIN],
                bytes_at={"maps/shared.map": (shared_bytes - len(end), end)})
    # (a map's contents are held to its checksum as they are copied; played in place, the game does that itself)
    wrong.image("a map's middle", ["maps/shared.map does not match its checksum"],
                copy_failure_file="maps/shared.map", bytes_at={"maps/shared.map": (shared_bytes // 2, b"\5\6\7")})


def damaged_lists(wrong):
    """Lists of files that name what no disc has, or that lead in a circle or outside."""
    def renamed(old, new):
        def change(folder, table, places):
            if folder == "maps":
                start = places[old] + ENTRY_HEADER.size
                table[start:start + len(new)] = new
            return table
        return change

    def led_to(place_of):
        def change(folder, table, places):
            if folder == "maps":
                at = places["b.map"]
                DIRECTORY_LINKS.pack_into(table, at, place_of(at), 0)
            return table
        return change
    for name, old, new in (("a name that leads up", "xx", b".."), ("a name with a folder in it", "x-y", b"x/y"),
                           ("a name with a drive", "x-y", b"c:y"), ("a name with other letters", "x-y", b"x\xe9y")):
        wrong.image(name, BAD_LIST, held={**wrong.files, "maps/" + old: b"1"}, change=renamed(old, new))
    wrong.image("a list in a circle", BAD_LIST, change=led_to(lambda at: at // DIRECTORY_LINK_UNIT_BYTES))
    wrong.image("a list that leads outside", BAD_LIST, change=led_to(lambda at: 0xfff0))
    # Make the fonts entry point back to the maps folder. Write the sector and size of the maps list
    # immediately after the entry's two 2-byte links.
    places, tables = {}, {}

    def keep_places(folder, table, places_there):
        places[folder] = dict(places_there)
        return table
    path = wrong.add("a folder in itself", BAD_LIST)
    make_image(path, wrong.files, change=keep_places, tables=tables)
    place, size = tables["maps"]
    with open(path, "r+b") as f:
        f.seek(place + places["maps"]["fonts"] + DIRECTORY_LINKS.size)
        f.write(struct.pack("<II", place // SECTOR, size))


def wrong_images(folder):
    wrong = WrongImages(folder)
    for kind in (cut_images, files_of_another_kind, other_discs, damaged_maps, damaged_lists):
        kind(wrong)
    return wrong.cases


def check_wrong(check, test_program):
    folder = OUT / "cases" / "wrong images"
    folder.mkdir()
    for i, (name, path, words, copy_failure_file) in enumerate(wrong_images(folder)):
        p = Place("wrong %d" % i, test_program)
        how = COPIED if copy_failure_file else {}
        got = p.start("ask:%s" % path, **how)
        # with nobody to ask it ends, and says how to start it with another
        check(name, ended(got, "SAY|port link: ", START_WITH_COPY, *words), name, got)
        copied, remembered = p.copy(), p.memory()
        # Rejection leaves no files. A failure during copying may leave completed files.
        if copy_failure_file:
            good = copy_failure_file not in copied and not any(n.endswith(".part") for n in copied)
            check(name + ": no damaged file or partial copy kept", good, sorted(copied))
        else:
            check(name + ": no files copied", not copied, sorted(copied))
        check(name + ": not remembered", remembered is None, remembered)
        got = p.start(path, **how)
        check(name + ", by its plain name", ended(got, *words) or
              (got[0] == 0 and "is a file, not a folder" in got[2] and words == [NO_IMAGE]), got)
    p = Place("missing", test_program)
    got = p.start("ask:%s" % (p.base / "gone.iso"))
    check("a missing image", ended(got, "There is no file %s." % (p.base / "gone.iso")), got)
    if os.getuid():
        shut = p.base / "shut.iso"
        shut.write_bytes(b"x")
        shut.chmod(0)
        got = p.start("ask:%s" % shut)
        check("one that may not be opened", ended(got, "your account has no right to read it"), got)


def check_random(check, checked, rounds=240):
    """Check how the program handles random changes to a disc's directory tables and root entry. Every second image is
    copied, the others are played in place, with every file on drive d: read.
    It must accept some images and refuse others. Only success and NO_COPY are valid exit statuses.
    New files must stay under saves/d or be saves/data-folder.txt.
    Return the number of successful starts and the number of images tried."""
    folder = OUT / "cases" / "random"
    folder.mkdir()
    files = game_files()
    files.update({"maps/shared.map": made_map(900, SHARED_MAP),
                  "maps/single_player_shared.map": made_map(800, CAMPAIGN_SHARED_MAP)})
    tables = {}
    make_image(folder / "whole.iso", files, tables=tables)
    whole = (folder / "whole.iso").read_bytes()

    def one(seed):
        dice, data = random.Random(seed), bytearray(whole)
        for _ in range(dice.choice((1, 1, 2, 4, 30))):
            place, size = dice.choice(sorted(tables.values()) + [ROOT_ENTRY])
            at = place + dice.randrange(min(size, 400))
            data[at] = dice.choice((0, 0xff, dice.randrange(256), data[at] ^ (1 << dice.randrange(8))))
        p = Place("random %d" % seed, checked)
        (p.base / "x.iso").write_bytes(data)
        got = p.start("ask:x.iso", ASAN_OPTIONS="exitcode=99:detect_leaks=0", **(COPIED if seed % 2 else {"PORT_TEST_LIST": "1"}))
        outside = [n for n in listing(p.base) if n != "x.iso" and not n.startswith("saves/d/") and
                   n != "saves/data-folder.txt"]
        status = got[0]
        if status not in (0, NO_COPY) or outside:
            return status, (seed, got, outside)
        shutil.rmtree(p.base)
        return status, None

    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        results = list(pool.map(one, range(rounds)))
    faults = [failure for _, failure in results if failure is not None]
    check("lists of files changed at random", not faults, faults[:2])
    reads = sum(status == 0 for status, _ in results)
    check("some of them still read, others not", 0 < reads < rounds, reads)
    return reads, rounds


def check_stopped(check, test_program):
    files = game_files()
    p = make_copy_case("stopped", test_program, files)
    # as it writes one of the large maps: some files are whole then, that one is not, and others are not there yet
    dead = p.start_image(PORT_TEST_KILLED=str(p.killed_at(files)))
    held = p.copy()
    check("killed in the middle", dead[0] == -signal.SIGKILL and held.pop(COPY_BEGUN, None) and len(held) > 1 and
          any(n.endswith(".part") for n in held) and p.memory() is None and
          all(files.get(n) == d for n, d in held.items() if not n.endswith(".part")), sorted(held))
    got = p.start()
    check("the next start says that a copy was begun", ended(got, "are files of a copy that was begun earlier"), got)
    whole = {n: (p.root / "d" / n).stat().st_mtime_ns for n in held if not n.endswith(".part")}
    got = p.start_image()
    copied = p.copy()
    check("and the same image goes on with it", ran(got, p.root / "d") and copied == taken(files) and
          all((p.root / "d" / n).stat().st_mtime_ns == t for n, t in whole.items()), got, sorted(copied))
    # a file that is there and is not whole is copied again; the others stay
    (p.root / "d" / "maps" / "a.map").write_bytes(files["maps/a.map"][:-1] + b"\7")
    (p.root / "d" / "default.xbe").write_bytes(files["default.xbe"][:-1] + b"\7")
    got = p.start_image()
    check("a file that is not whole is copied again", ran_with_copy(got, p, files), got)
    p = make_copy_case("full", test_program, files)
    got = p.start_image(PORT_TEST_FULL="1500000")
    copied = p.copy()
    check("a disk that gets full", ended(got, "is full. Make room on it", "what was copied stays") and
          not any(n.endswith(".part") for n in copied), got, sorted(copied))
    got = p.start_image(PORT_TEST_ROOM="1000000")
    check("one with too little room", ended(got, "has too little room", "are free"), got)
    got = p.start_image()
    check("and with room again", ran_with_copy(got, p, files), got)
    p = make_copy_case("held", test_program, files)
    got = p.start_image(PORT_TEST_HELD="5 a.map.part")
    check("a new file that another program holds for a moment", ran_with_copy(got, p, files), got)
    p = make_copy_case("no flush", test_program, files)
    got = p.start_image(PORT_TEST_NO_FLUSH="1")
    check("a folder on a disk that knows no flush", ran_with_copy(got, p, files), got)
    # the first start waits at its first large write until the file go_on is there (PORT_TEST_OPENED); the second comes meanwhile
    p = make_copy_case("started twice", test_program, files)
    go_on = p.base / "go on"
    with concurrent.futures.ThreadPoolExecutor(1) as pool:
        first = pool.submit(p.start_image, PORT_TEST_OPENED=str(go_on))
        until = time.monotonic() + 60
        # (the note copy-begun.txt has such a name for a moment too, before the copy begins)
        while all(f.name.startswith(COPY_BEGUN) for f in p.root.rglob("*.part")) and time.monotonic() < until:
            time.sleep(0.02)
        second = p.start_image()
        go_on.write_text("")
        got = first.result()
    check("a second start while the first one copies", ended(second, "that start is copying the disc's files", "Wait until it is done"),
          second)
    check("and the first one's copy is whole", ran_with_copy(got, p, files), got)
    p = make_copy_case("protected", test_program, files)
    p.root.mkdir()
    p.root.chmod(0o555)
    got = p.start_image()
    check("a folder that cannot be written to", ended(got, "cannot be written to") or not os.getuid(), got)
    p.root.chmod(0o755)
