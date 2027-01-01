"""The page for the player, READ ME FIRST.txt, which player_folder.py puts into each folder.

PAGE_TEXT is the page. A word between two @ marks a place to fill in. WINDOWS_PAGE and LINUX_PAGE supply the
words specific to each system. page supplies SOURCE, LINE, OPENING and CONTROLS and puts them together.
Begin with page, at the end. It does not fill @FILMS@ in WINDOWS_PAGE: windows_files in player_folder.py
does that first, from FILMS."""

import re
import textwrap

PAGE_TEXT = """\
Halo 2 (native port) for @SYSTEM@
@LINE@

This is the game as a program of your PC's own. It is free, and none of the
game's data is in it: you need your own copy of Halo 2 for the Xbox, as one of
these:

- the image of your disc: one file, whose name mostly ends in .iso
- a folder with the disc's files: the file default.xbe, the folder maps, and the
  folder bink, which has the films

To play

@UNPACK@
2. Double-click @START@.@START_MORE@
3. The first time, a window asks for your copy. Choose the disc's image, or the
   file default.xbe in the folder of the disc's files. The game looks at it and
   says in plain words when something is missing, cut short or of another game.
   With an image it asks once more: play straight from the image, or copy its
   files. Playing from it is the usual way: nothing is copied, and the image has
   to stay where it is. Copy when the image is on a slow disk or on one that you
   take out: that is 4 to 5 GB and some minutes, and you can delete the image after
   it. Then the game asks where to: into the folder "game files" beside the program,
   which moves along with this folder, or to your saves. A folder is used where it
   is. The game only reads your copy. Its own files and your saves take 2 GB beside
   that.
4. The next time the game starts at once.

The game begins with a film of about 19 seconds. A key that is a button of the
gamepad ends it (Escape, Enter), once the menu behind it is loaded. Where the films
or their decoder are missing it begins with its loading screen instead, for some
seconds at every start. After three dark seconds the title comes. When its words are
there, press Escape. In menus use W, A, S, D or the arrows to move, Space, Enter
or a left click to choose, and Escape, Backspace or B to go back. Tab or Y presses
Y, X presses X, Q presses white and E presses black.

For a new profile use the arrows and Enter to pick letters on the screen's
keyboard. Escape accepts the name. When the game asks about an account for
online play, take the first line, "Don't Sign In", with Enter.

@OPENING@

To leave a level of the campaign press Escape, go down to the last line of the menu
that opens, which saves, and press Enter. In a game of several players the line that
leaves is the first. Both ask once more, with the way back chosen: up, then Enter.
The main menu has no line that ends the program: close the game's window there.
Closed in a level of a campaign that you play alone, the game first saves it at its
last checkpoint and is gone some seconds later. A campaign for several players keeps
no checkpoint, and the game ends at once.
@LEAVE@
If it does not start

@CHECK@

The game needs a graphics card with a Vulkan driver for 32-bit programs, which the
card's current driver brings. Without one the processor draws, many times slower.
@MUSIC@
Where things are

@PLACES@

In it, u has the profiles and saved games: the folder to keep a copy of. d has
the files copied from your disc's image, if you had them copied there and not into
"game files" beside the program. When you need room: the files
cache000 to cache005 in z and n, 1.5 GB together, are made again when you delete
them. Open "what is in here.txt" in the saves folder for the exact names.

@FOLDER_ACTIONS@
A newer version
@UPDATE@
Unpack it into a new folder, anywhere. When this folder has a folder named "game
files" or drives, move both into the new one: the files of your disc's image are in
the first, your saved games in the second. Then start the game there. It finds your
copy of the game and your saved games by itself, and you can delete this folder.
@OLD_SAVES@
Everything in one folder

Make an empty folder named drives in this one before you start the game. Your
profiles, your saved games, settings.txt and the game's cache are then in it and
no longer in the place named above. What you have there already you can move into
it while no game runs. Your copy of the game may lie in this folder too: as the
folders maps and bink with default.xbe, or as "game files", where the game puts the
files of your disc's image when you choose that. Such a folder can be carried to
another disk or PC and plays there at once.

Two games at once on this PC

Each needs a folder for its saves. Unpack this a second time into another folder,
and make an empty folder named drives in that one: the game started there keeps
its saves in it and does not disturb the first. It asks for your copy of the
game once more: choose default.xbe in the folder the first one uses. (Whoever
knows the settings can give HALO2_PORT_ROOT another folder instead.)

Map packs

The game's downloaded map packs work here too, from your own console. Make a folder
named content beside the maps folder of your copy, in "game files" for example. If
you play straight from an image, make it in the folder d of your saves instead (make
d too where there is none). Put each pack into it as a folder of its own, with all
its files as they are. Then start the game: the maps are in the list of a custom game. In a system link game everybody
needs the same pack.

Playing with others at home

System Link in the main menu finds other PCs on the same network that play this
version of the port. The firewall has to let the UDP ports 31000 to 31006 through
(and 31100 to 31106 for a second game on the same PC):
@FIREWALL@
The controls

Whoever presses first at the title is player one: with the keyboard and the mouse,
or with a gamepad, on which start opens the game. The others can join on the split
screen. A fourth gamepad plays for the player at the keyboard.

@CONTROLS@

Settings

The game speaks the language your PC does, where it has it, and has a window of
the largest size that fits. The port's settings change that and much more.
@SETTINGS_WINDOW@
All settings are in the file settings.txt, which the first start makes beside your
saves ("Where things are" names the folder). Open it in a text editor. It says what
each line does: take the # away from the front of a line, put your value after the =,
save the file and start the game again. When the mouse is too slow, for example:

    HALO2_PORT_WINDOW_MOUSE = 2

The mouse stands for the gamepad's right stick, with the game's own help for it. To
aim with the mouse itself, as other PC games have it, and without that help:

    HALO2_PORT_WINDOW_MOUSE_AIM = 1

Your own keys are a line of that file too: a button of the gamepad (the table above
says what each one does), a colon and the key, with commas between:

    HALO2_PORT_WINDOW_MAP = lefttrigger:f, white:v, rightstick:mouseright

F throws the grenade now, V is the light and the right mouse button zooms. A button
you name has just the keys you give it, a key you give away is taken from the button
that had it, and all else stays as it is. A button with two keys is named twice,
as in a:f, a:enter. Use back:none to leave a button without a key.

Unless you set HALO2_PORT_WINDOW_MENU_MAP, a key you assign to a button
also presses that button in menus, overriding the key's usual menu action.
Other keys keep their menu defaults.

On foot, this example uses a right click to zoom with one weapon or fire the
left weapon with two. The game uses the first action on that key that fits
the situation. With one weapon, G throws a grenade.

    HALO2_PORT_WINDOW_MAP = leftweapon:mouseright, zoom:mouseright, grenade:g

    The buttons    a, b, x, y, black, white, lefttrigger, righttrigger, start, back,
                   leftstick and rightstick (the sticks pressed), leftstickup,
                   leftstickdown, leftstickleft, leftstickright (move), the same
                   with rightstick (look), dpup, dpdown, dpleft, dpright (the
                   directions), walk
    The keys       a to z, 0 to 9, f1 to f12, space, enter, tab, lshift, rshift,
                   lctrl, rctrl, lalt, ralt, up, down, left, right, mouseleft,
                   mousemiddle, mouseright, mouse4, mouse5, wheelup, wheeldown,
                   none (no key)

When a key does not do what you wrote, log.txt says which part of the line the game
could not use, and names all the keys there are.

The picture has the shape of an old television, 4:3, as on a console that was told
nothing else, so a wide display has black bars at its sides. For the console's
wide picture, 16:9, which shows more of a level at the sides:

    HALO2_PORT_WIDESCREEN = 1

Two can play the campaign on one screen, as in the original game. Three or four can
as an experiment. The levels are made for two: where one has machines for two
alone, as in the seventh level's flight, players three and four wait until one of
the two gets out. In tests that kept some or all of them from harm, four have played
the seventh to the tenth level, each to its end. For four players, a gamepad each or
the keyboard for one of them:

    HALO2_PORT_CAMPAIGN_PLAYERS = 4

F11 or Alt and Enter switch to the full screen and back.

The list of all settings is port/docs/settings.md in the source.

The source

The port is free software under the GNU General Public License, version 3, which
is in LICENSE.txt. built-from.txt names the source it was made from. Faults and
questions can be told at @SOURCE@/issues
Whoever wants to help to try the port: by-hand.txt lists what only a person at a
real PC can see.
"""


def report_instructions(command):
    """Wrap the help paragraph for the player's page with this system's command."""
    return textwrap.fill(
        "To ask for help, " + command + " and send the file it leaves here, report.txt: which build this is, "
        "the settings you changed, what the last two games said, and the check's answer. Your name, your folders "
        "and network addresses are left out of it, and so is everything of the game's own files. Read it before "
        "you send it. Make it before you play twice more: the words of two games are kept.", width=82)


WINDOWS_PAGE = {
    "SYSTEM": "Windows", "START": "halo2-port.exe",
    "UNPACK": """\
1. Unpack the whole ZIP file into a folder of your own; nothing here runs from
   inside it. A folder that is not synced to the net is best.""",
    "START_MORE": """ If Windows asks whether to start a program
   it does not know, choose "More info" and then "Run anyway".""",
    "LEAVE": """\
The text window belongs to the game. Do not close it while the game runs: the game
would end at once. It closes by itself after the game, but when something went wrong
it stays and says what. (A start by play.cmd is the same, and keeps it open always.)
""",
    "CHECK": """\
Double-click check-pc.exe. In half a minute it says what this PC lacks and what to
do about it, and leaves the same in pc-check.txt.

""" + report_instructions("double-click make-report.cmd") + """

If a virus scanner takes the program away, leave the scanner on. In Windows
Security, look under Protection history to see what it found.

If you built the program yourself, your ZIP file has its own checksum. Skip the
comparison below. Check the source and the tools you used to build it.

If you downloaded a release, compare the ZIP file with the release page before
you restore anything. In a command prompt, run

    certutil -hashfile "%USERPROFILE%\\Downloads\\NAME.zip" SHA256

Use the name and location of your ZIP file. If its checksum differs from the one
on the release page, or the page lists none, delete the ZIP file and this folder.
A match tells you that you have the published file. It cannot tell you whether
the file is safe.""",
    "SETTINGS_WINDOW": """
Double-click halo2-settings.exe to change them in a window: choose, save, and start
the game again. It writes into the file below, and only the lines you changed.
""",
    "MUSIC": """\
The music needs a decoder that the editions of Windows with an N in their name do
not have: add the Media Feature Pack, one of Windows's optional features.
@FILMS@
""",
    "PLACES": """\
Your profiles, your saved games, the game's cache and the files copied from an
image, if you had them copied there, are in the folder

    %LOCALAPPDATA%\\halo2-port

(type that into the address line of the file manager).""",
    "FOLDER_ACTIONS": """\
To remove everything, delete that folder and this one.

To play from another copy of the game, or from an image that you moved, drop the
image or the folder on halo2-port.exe, or delete data-folder.txt in that folder, and
you are asked again. While "game files" is beside the program, every start without
such a drop plays from it: give it another name first.
""",
    "OLD_SAVES": """\

The first test version kept the saved games in a folder named drives beside its
play.cmd. Unpack this version near that one, in the same folder for example, and
the first start copies them. Or move that drives folder here, beside
halo2-port.exe: then they are used where they are.
""",
    "UPDATE": """
If you built the program yourself, build it again from the newer source and
unpack it as described below. Leave update.cmd alone. It would replace your
build with a release.

If you downloaded a release, you can use the updater or unpack a new release by hand.
Double-click update.cmd. If Windows says that it cannot verify the publisher, choose
"Run" when you have the folder from this project's releases page, else "Cancel". The
file says which build this folder has and which one is the newest, and asks. If you
type yes, it fetches the newest and puts it in this folder, where "game files",
your saves, settings and map packs stay as they are. If an update was stopped in the
middle, start update.cmd again: it first puts the build from before back, without a
question.
The game itself never looks for a newer build.

To install a new build by hand
""",
    "FIREWALL": """\
when Windows asks at the first start, allow private networks.
"""}
LINUX_PAGE = {
    "SYSTEM": "Linux", "START": "halo2-port",
    "UNPACK": """\
1. Unpack the whole file into your home folder. A USB stick or a disk shared
   with Windows may refuse to run programs.""",
    "START_MORE": """ If nothing happens, right-click play.sh and choose
   "Run as a Program" (other desktops say "Run" or "Execute").""",
    "LEAVE": "",
    "SETTINGS_WINDOW": "",
    "CHECK": """\
Right-click check-pc.sh and choose "Run as a Program", or type sh check-pc.sh in a
terminal in this folder. It says what this PC lacks and leaves the same in
pc-check.txt, which you can send to whoever helps you. After a game that ended with
a fault log.txt, the link beside play.sh, says why: that helps too, but it can hold
names of folders on this PC, so look before you send it. When the check ends with a
command to install something:

1. Open the program named Terminal (on some desktops Konsole or Console).
2. Copy one line of the command at a time. In a terminal, paste is
   Ctrl+Shift+V. Press Enter.
3. It asks for the password you log in with. Nothing shows while you type it, not
   even dots: type it and press Enter.
4. When it asks whether to go on, answer y and press Enter.
5. Start the game again.

""" + report_instructions('right-click make-report.sh and choose "Run as a Program",'),
    "MUSIC": """\
The music and the films need the system's decoder for them, libavcodec, in its
32-bit form. Without it the game plays, silent where the music is, and passes the
films over.
""",
    "PLACES": """\
Your profiles, your saved games, the game's cache, the files copied from an image,
if you had them copied there, and log.txt, what the game said the last time, are in a
hidden folder of your home folder. Beside play.sh is a link to log.txt, and one to log-before.txt, the game
before that.

    .local/share/halo2-port

(in the file manager press Ctrl+H to see hidden folders).""",
    "FOLDER_ACTIONS": """\
To remove everything, delete that folder and this one, and the entry in the
desktop's menu, if you made one: .local/share/applications/halo2-port.desktop

To play from another copy of the game, or from an image that you moved, delete
data-folder.txt in that folder, and you are asked again. While "game files" is beside
the program, every start plays from it: give it another name first.

To put the game into the desktop's menu, type sh play.sh --menu in a terminal in
this folder. If you move the folder later, start the game once from its new place,
and the menu's entry starts it there too.
""",
    "OLD_SAVES": "", "UPDATE": "",
    "FIREWALL": """\
where one is on, type one of these in a terminal:

    sudo ufw allow 31000:31006/udp
    sudo firewall-cmd --add-port=31000-31006/udp
"""}


# what the Windows page says of the films, by whether their decoder is in the folder
FILMS = {True: """\
The films play with the decoder beside the game: the two files whose names begin
with av. film-decoder.txt says what they are made from.""", False: """\
This folder has no film decoder. The game skips the films unless it finds a
decoder in the Windows system folder."""}


def page(words, source, demo):
    """Return the player's page for one system.
    For Linux, pass LINUX_PAGE as words. For Windows, pass a copy of WINDOWS_PAGE
    with @FILMS@ in MUSIC replaced by the entry in FILMS for this build.
    source is the project's address. demo is port/window/demo.py, which supplies
    the words on a level's opening scene and the table of keys. The table names
    demo.py's option --walk. The page names the setting that the option sets,
    HALO2_PORT_WINDOW_WALK.
    Raises KeyError if SYSTEM is missing and ValueError if a placeholder
    remains after substitution. A replacement may be empty."""
    text = PAGE_TEXT
    title = text.split("\n", 1)[0].replace("@SYSTEM@", words["SYSTEM"])
    values = dict(words, SOURCE=source, LINE="=" * len(title), OPENING="\n".join(demo.OPENING_SCENE))
    controls = "\n".join("    " + line for line in demo.controls_table())
    values["CONTROLS"] = controls.replace("(--walk for", "(HALO2_PORT_WINDOW_WALK for")
    for name, value in values.items():
        text = text.replace("@%s@" % name, value)
    left = re.search(r"@[A-Z_]+@", text)
    if left:
        raise ValueError("the page for the player has no words for %s" % left.group(0))
    return text
