"""Each way that a player names the copy on Linux: a folder dropped on the start file, the desktop's windows, a terminal."""

import os
import shutil
import subprocess

from test_discs import game_files, make_folder, make_image, taken

from .common import CANNOT_OPEN, CHOOSER, COPIED, COPY_BEGUN, IN_PLACE, NO, OUT, START_WITH_COPY, YES, chosen, ended, Place, ran
from .images import ran_with_copy


class Copies:
    """What the player has in the checks that ask: folder, a copy of the game as a folder; iso, one as an image; notes, a file
    of another kind; bare, a folder without a copy"""

    def __init__(self):
        base = OUT / "cases" / "a copy"
        self.files = game_files()
        self.folder = make_folder(base / "my game", self.files)
        self.iso = base / "disc.iso"
        self.notes = base / "notes.txt"
        self.bare = base / "bare"
        self.odd = make_folder(base / "it's \\a \"b\" ", self.files)
        make_image(self.iso, self.files)
        self.notes.write_text("words")
        self.bare.mkdir()


def check_asking(check, test_program):
    have = Copies()
    check_given(check, test_program, have)
    check_nobody_to_ask(check, test_program, have)
    for program, more in (("zenity", {}), ("kdialog", {"XDG_CURRENT_DESKTOP": "KDE"})):
        check_desktop(check, test_program, have, program, more)
    check_copy_window(check, test_program, have)
    check_moved(check, test_program, have)


def reported_folder(got):
    """Read the folder from the test program's 'main ran [folder]' line, ignoring trailing slashes."""
    return got[1][len("main ran ["):-len("]\n")].rstrip("/")


def check_given(check, test_program, have):
    """A folder dropped on the start file, or what lies in it."""
    whole = have.folder
    for name, given in (("a folder", whole), ("its maps folder", whole / "maps"), ("its executable", whole / "default.xbe"),
                        ("one of its maps", whole / "maps" / "a.map"), ("with marks", '"%s" ' % whole),
                        ("a folder with a trailing slash", "%s/" % whole),
                        ("the maps folder with a trailing slash", "%s/maps/" % whole),
                        ("an address", "file://%s" % whole)):
        p = Place("given " + name, test_program)
        got = p.start("ask:%s" % given)
        remembered = p.memory()
        check("given: " + name, got[0] == 0 and reported_folder(got) == str(whole) and
              remembered is not None and remembered.rstrip("/\n") == str(whole) and not p.copy(), got, remembered)
        got = p.start()
        check("given: %s, and the next start" % name, got[0] == 0 and reported_folder(got) == str(whole), got)
    p = Place("given an odd name", test_program)
    got = p.start("ask:%s" % have.odd)
    remembered = p.memory()
    check("given: a name with marks of its own", ran(got, have.odd) and remembered == "%s\n" % have.odd, remembered)


def check_nobody_to_ask(check, test_program, have):
    """Check starts without a player, including the launcher's check of the copy before play."""
    got = Place("nobody", test_program).start()
    check("nobody to ask", ended(got, "SAY|", "The game needs the files of your own copy of Halo 2", START_WITH_COPY), got)
    # the look alone, as the Windows launcher uses it: the program copies the given image,
    # checks the files and ends before the game starts
    p = Place("look", test_program)
    got = p.start("ask:%s" % have.iso, HALO2_PORT_DATA_CHECK="1", **COPIED)
    check("the look alone", got[0] in (0, 1) and got[1] == "" and p.copy() == taken(have.files) and p.memory(), got)
    p = Place("look in place", test_program)
    got = p.start("ask:%s" % have.iso, HALO2_PORT_DATA_CHECK="1")
    check("the look alone, at an image", got[0] == 0 and got[1] == "" and not p.copy() and
          p.memory().startswith("%s\n" % have.iso), got)
    got = Place("bare", test_program).start("ask:%s" % have.bare)
    check("a folder with no maps folder", ended(got, "There is no maps folder in"))


def check_desktop(check, test_program, have, program, more):
    """The windows of one desktop, by the program that shows them."""
    # Both desktops use zenity for copy progress. Supply a stand-in so the real program never needs a display.
    programs = ("zenity",) if program == "zenity" else (program, "zenity")

    def start(place, answers, **settings):
        """Start with a player who gives these answers to the desktop's windows."""
        return place.start(**dict(place.desktop(answers, *programs), **settings, **more))

    p = Place("desktop " + program, test_program)
    got = start(p, [YES, chosen(have.notes), YES, chosen(have.iso), YES])
    asked = [x for x in p.asked() if "--progress" not in x]
    check("%s: a wrong file, then the image" % program, ran_with_copy(got, p, have.files), got, asked)
    check("%s: what it is asked" % program, len(asked) == 5 and "Copy the files?" in asked[4] and "Play from the image" in asked[4] and
          "0.0 GB" in asked[4] and str(p.root / "d") in asked[4] and all(x.startswith(program + "|") for x in asked) and
          "The game needs the files of your own copy" in asked[0] and str(p.root / "d") in asked[0] and
          CHOOSER in asked[1] and ".iso" in asked[1] and "default.xbe" in asked[1] and
          "notes.txt is no image of an Xbox disc" in asked[2] and "no maps folder beside it" in asked[2], asked)
    got = start(p, [])
    asked = p.asked()
    check("%s: not asked again" % program, ran(got, p.root / "d") and not asked, got, asked)
    p = Place("desktop in place " + program, test_program)
    got = start(p, [YES, chosen(have.iso), NO])
    check("%s: the player wants no copy" % program, ran(got, have.iso) and not p.copy() and len(p.asked()) == 3 and
          IN_PLACE % have.iso in got[2], got, p.asked())
    got = start(p, [])
    check("%s: and the next start asks nothing" % program, ran(got, have.iso) and not p.asked(), got, p.asked())
    p = Place("desktop by the setting " + program, test_program)
    got = start(p, [YES, chosen(have.iso)], HALO2_PORT_COPY_IMAGE="0")
    check("%s: no question where the setting has the answer" % program, ran(got, have.iso) and len(p.asked()) == 2, got, p.asked())
    p = Place("desktop none " + program, test_program)
    got = start(p, [])
    check("%s: the player ends it" % program, ended(got, "no copy of the game was given") and "SAY|" not in got[2], got)
    got = start(p, [YES])
    check("%s: no file is chosen" % program, ended(got, "no copy of the game was given"), got)


def check_copy_window(check, test_program, have):
    """The window that says how far the copy is, and a desktop that can show none."""
    def start_with_window(place, iso):
        """Copy an image. The first large write waits for the window: a small game would be copied before it is there."""
        return place.start(**place.desktop([YES, chosen(iso), YES]), PORT_TEST_OPENED=str(place.bin / "opened"))

    p = Place("desktop broken", test_program)
    got = p.start(**p.desktop([CANNOT_OPEN], "zenity"))
    check("a desktop's program that cannot open its window", ended(got, START_WITH_COPY), got)
    p = Place("progress", test_program)
    got = start_with_window(p, have.iso)
    shown = [int(x) for x in (p.bin / "progress").read_text().split()]
    # At 100 zenity would close the window. ask_player.c stops at 99 and closes the pipe when the copy ends.
    check("the copy's window", ran(got, p.root / "d") and shown == sorted(set(shown)) and shown[-1] == 99 and len(shown) > 3,
          got, shown)
    p = Place("progress with an odd name", test_program)
    odd = p.base / "A & <b> 100% \\n.iso"
    shutil.copyfile(have.iso, odd)
    got = start_with_window(p, odd)
    asked = [x for x in p.asked() if "--progress" in x]
    check("the copy's window: a name with the signs of markup", ran(got, p.root / "d") and len(asked) == 1 and
          "copied from A &amp; &lt;b> 100% \\\\n.iso to " in asked[0] and "no-markup" not in asked[0], got, asked)
    p = Place("progress closed", test_program)
    env = p.desktop([YES, chosen(have.iso), YES])
    (p.bin / "close").write_text(str(shown[1]))
    # Wait for the window to close once writes of at least 1024 bytes
    # total more than three quarters of the disc image's size.
    got = p.start(**dict(env, PORT_TEST_CLOSED="%d %s" % (os.path.getsize(have.iso) * 3 // 4, p.bin / "closed")))
    asked = [x for x in p.asked() if "--question" in x]
    check("the copy's window closed: asked again", ended(got, "no copy of the game was given") and len(asked) == 3 and
          "The copy was stopped" in asked[2] and p.memory() is None, got, asked)
    # Only one small file remains. Close the window at 99% while the last rename waits.
    p = Place("cancel at rename", test_program)
    files = taken(have.files)
    del files["default.xbe"]
    make_folder(p.root / "d", files)
    env = p.desktop([])
    (p.bin / "close").write_text("99")
    got = p.start(have.iso, **COPIED, **env, PORT_TEST_CANCEL_RENAME="1", PORT_TEST_HELD="1 default.xbe.part")
    left = p.copy()
    check("cancel while the last rename waits", ended(got, "The copy was stopped") and left.pop(COPY_BEGUN, None) and left == files, got)


def check_moved(check, test_program, have):
    """Check that the program reports a moved game folder and remembers its new location
    when the player chooses default.xbe there."""
    p = Place("moved", test_program)
    old, new = make_folder(p.base / "old place", have.files), p.base / "new place"
    p.start("ask:%s" % old)
    old.rename(new)
    got = p.start(**p.desktop([YES, chosen(new / "default.xbe")]))
    asked = p.asked()
    check("a folder that was moved", ran(got, new) and p.memory() == "%s\n" % new and
          "is not where it was last time: there is no maps folder in %s" % old in asked[0], got, asked)


def in_terminal(p, typed):
    """A start in a terminal, with a line typed for each question. One question more gets Enter alone: the start then ends, or
    plays from the image, and does not wait for good. Returns (the status, the output, what the terminal showed)."""
    questions = (b"nothing to end:", b"nothing to play from the image:", b"nothing to put them beside the game:",
                 b"nothing for your user's folder:")
    import pty    # (not on Windows, where the tests that need no terminal still run)
    master, slave = pty.openpty()
    child = subprocess.Popen([str(p.image)], env=p.environment("ask", {}), stdin=slave, stdout=subprocess.PIPE, stderr=slave,
                             close_fds=True, start_new_session=True, cwd=str(p.base))
    os.close(slave)
    said, left = b"", [*typed, ""]
    while True:
        try:
            got = os.read(master, 4096)
        except OSError:
            break
        if not got:
            break
        said += got
        if left and said.rstrip().endswith(questions):
            os.write(master, left.pop(0).encode() + b"\n")
            # Separate the prompt from the reply in the transcript printed on failure.
            said += b"\n"
    os.close(master)
    return child.wait(), child.stdout.read().decode(), said.decode()


def check_terminal(check, test_program):
    files = game_files()
    p = Place("terminal", test_program)
    whole = make_folder(p.base / "it's my game", files)
    iso = p.base / "my disc.iso"
    make_image(iso, files)
    got = in_terminal(p, ["nothing here", "%s/it\\'s\\ my\\ game" % p.base])
    check("a terminal: a wrong name, then a folder dropped into it", ran(got, whole) and "There is no file nothing here." in
          got[2] and got[2].count("nothing to end:") == 2, got)
    p = Place("terminal marks", test_program)
    marked = make_folder(p.base / "it's my game, isn't it", files)
    got = in_terminal(p, ["'%s'" % str(marked).replace("'", "'\\''")])
    check("a terminal: a name with marks around it and a ' in it, as a terminal writes a dropped file's", ran(got, marked), got)
    p = Place("terminal near", test_program)
    near = make_folder(p.base / "near", files)
    got = in_terminal(p, ["near/default.xbe"])
    remembered = p.memory()
    check("a terminal: a name that starts from its folder", ran(got, near) and remembered == "%s\n" % near, remembered)
    p = Place("terminal image", test_program)
    got = in_terminal(p, ["'%s'" % iso, "copy"])
    check("a terminal: an image in quotation marks, copied", ran_with_copy(got, p, files), got)
    p = Place("terminal image in place", test_program)
    got = in_terminal(p, ["'%s'" % iso, ""])
    check("a terminal: an image that is not copied", ran(got, iso) and not p.copy(), got)
    p = Place("terminal none", test_program)
    got = in_terminal(p, [""])
    check("a terminal: nothing", ended(got, "no copy of the game was given"), got)
