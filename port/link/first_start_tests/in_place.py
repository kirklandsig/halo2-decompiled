"""A disc image that the game plays from where it lies: what drive d: shows then, the next start, and an image that is gone."""

import os

from test_discs import FAR, SECTOR, WHOLE_DISC, game_files, made_map, make_folder, make_image

from .common import IN_PLACE, NO, NO_IMAGE, YES, chosen, ended, image_cases, listed, listing, Place, ran
from .images import make_image_case

MULTIPLAYER_MAP = 1  # test_discs.made_map (include/maps/map_types.h)
NO_FILMS = "the image of your disc has no films"


def check_in_place(check, test_program):
    """The game plays from an image where it lies: drive d: shows the same files as a copy would hold, and nothing is
    copied. The next start takes the same image, and says so when it is gone, moved, or another one."""
    files = game_files()
    for name, held, base, far in image_cases(files):
        name = "in place: " + name
        p, iso, before = make_image_case(name.replace(":", ""), test_program, held, base, far)
        # (a folder that is there in two spellings, as with these capitals, is one)
        wanted = {row.lower() for row in listed(held)}
        expected_lines = [IN_PLACE % iso]
        if not any(file.lower().startswith("bink/") for file in held):
            expected_lines.append("port link: %s, and the game leaves them out." % NO_FILMS)
        for start, setting in (("", "ask:%s" % iso), (", the next start", "ask"), (", by its plain name", iso)):
            got = p.start(setting, PORT_TEST_LIST="1")
            rows = got[1].splitlines()
            check(name + start, got[0] == 0 and rows[:1] == ["main ran [%s]" % iso] and len(rows) == len(wanted) + 1 and
                  {row.lower() for row in rows[1:]} == wanted, got)
            said = got[2].splitlines()
            check(name + start + ": what it says", said == expected_lines, said)
        check(name + ": nothing is copied", not p.copy() and iso.stat().st_mtime_ns == before and
              sorted(listing(p.root)) == ["data-folder.txt"], sorted(listing(p.root)))
        memory = p.memory().splitlines()
        check(name + ": remembered", memory[0] == str(iso) and memory[1].startswith("image %d " % iso.stat().st_size), memory)
        if (base, far) == (WHOLE_DISC, FAR):    # (the kind of image that check_image_gone puts in its place)
            check_image_gone(check, p, iso, files)
    # a copy that is there already stays the one that the game plays from
    p = Place("in place, a copy is there", test_program)
    whole = make_folder(p.root / "d", files)
    (p.root / "data-folder.txt").write_text("%s\n" % whole)
    got = p.start()
    check("a copy of an earlier version is used as before", ran(got, whole) and got[2] == "" and
          p.memory() == "%s\n" % whole, got)


def check_image_gone(check, p, iso, files):
    """The image of last time is not there any more, or is another one. iso is a whole disc of 7 GB that p has started from."""
    moved = iso.with_name("moved.iso")
    iso.rename(moved)
    got = p.start()
    check("an image that is gone", ended(got, "The image of your disc is not what or where it was last time", "There is no file %s." % iso,
                                         "If it is on a drive that is not connected"), got)
    got = p.start(**p.desktop([YES, chosen(moved), NO]))
    check("an image that was moved, chosen again", ran(got, moved) and p.memory().startswith("%s\nimage " % moved), got, p.asked())
    os.truncate(moved, moved.stat().st_size - SECTOR)
    got = p.start()
    check("an image that got shorter is another one", ended(got, "%s is another image than last time" % moved), got)
    make_image(moved, {**files, "maps/b.map": made_map(80, MULTIPLAYER_MAP, seed=6)}, WHOLE_DISC, far=FAR)
    got = p.start()
    check("another image of the same name", ended(got, "%s is another image than last time" % moved), got)
    got = p.start(**p.desktop([YES, chosen(moved), NO]))
    check("the other image, chosen once more", ran(got, moved), got, p.asked())
    got = p.start()
    check("and the next start with it", ran(got, moved), got)
    moved.write_bytes(b"words " * 9000)
    got = p.start()
    check("another file of that name", ended(got, NO_IMAGE), got)
    got = p.start("ask:%s" % moved)
    check("another file that is dropped", ended(got, NO_IMAGE, "no maps folder beside it"), got)
