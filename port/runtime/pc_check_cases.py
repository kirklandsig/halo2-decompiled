"""port/runtime/pc_check_cases.py defines the cases that pc_check_test.py runs
and the messages it expects from check-pc.exe.

Start with GOOD for the messages that normally pass. Each entry in CASES
says what to change, which messages to expect and which of GOOD to leave out.
"""

# These are the names of the gamepad library, the two files of the film
# decoder and the file that occupies part of the graphics memory.
# In a "sits" setting, a final "*" tells the program that it has used
# all its restarts. A final "+" skips the mapping and tells the program
# that a library of that name caused one restart.
PAD_LIBRARY = "port_test_gamepad.dll"
DECODER = ("avcodec-62.dll", "avutil-60.dll")
SITS_FILE = "port_test_overlay.dll"
# The sound stand-in has no device from the start in the "absent" case.
# "absent" and "taken" ignore the write count. In "stuck", 0 makes the
# device stop playing on the first write. In each SOUND_STAND_IN_LOSE
# setting, 600000 is the time in milliseconds before another device can open.
SOUND_AWAY = "0:600000:absent"

# lines that pass in a run without a fault; a case may turn some of them
# into others (its last list names the lines that do not come then)
GOOD = {
    "windows": "A 64-bit Windows, version",
    "letters": "Folders with letters of any language in their names can be used.",
    "memory": "10 of 10 starts got the game's memory and the graphics memory where they must be.",
    "program": "The game's program is here and can be opened.",
    "start": "The game's program starts here: 3 of 3 times",
    "left": "Earlier games left no half-written files.",
    "break": "Ctrl+C in the text window ends a program of the port, after it has put its things away",
    "pad": "Gamepads found: 1.",
    "keys": "The keyboard layouts have no key that means two things to the game.",
    "data": "The game's folder and its maps folder are there, and every file can be opened.",
    "executable": "Your copy of the game's executable is beside the maps folder",
    "films": "Your copy has the game's films, and the decoder beside the game can play them.",
    "drives": "one with a space and letters of other languages in its name works.",
    "replaced": "A file can be replaced while it is open.",
    "files": "200 small files were written",
    "room": "There is room for the game's copies and saves",
    "lock": "Two copies on one folder take turns",
    "card": "A graphics card can draw the game.",
    "sound": "The sound device opened in",
    "music": "Windows has its decoder for the game's music, and it starts.",
    "ports": "A second copy of the game on this PC is told when the port is taken.",
    "packets": "Packets arrive inside this PC, also after another copy has gone.",
    "free": "The game's ports (%d to %d) are free.",
}
# lines that come only in the case that asks for them
ONLY_WHEN_ASKED = ("This folder is in a synced one", "The settings file", "There is a settings.txt",
                   "This program runs from Windows's temporary folder", "Windows has marked the game's program as downloaded",
                   "The last game ", "The processor drew the last game",
                   "Windows's firewall ", "Windows's privacy settings", "The microphone is switched off",
                   "This is test build", "The battery saver is on", "The battery is low", "A keyboard layout of this PC", "This is a remote desktop",
                   "The way out of this PC is a tunnel", "Windows keeps programs from writing here", "In 10 of the 10 ",
                   "If you want the files of your disc's image copied", "The game cannot write in \"halo2-port\"",
                   "Windows does not let a program write into the game's own folder")
# what depends on the host the test runs on, not on the check: how evenly it
# waits under load, how fast it writes files and the kind of network it is on
HOST_LINES = ("Short waits are short", "200 waits of a millisecond took", "This PC is on ", "200 small files were written, but")

# Windows's settings for the test ("settings": lines of the file the check
# then reads in their place): the microphone's switches, the protected
# folders' and the firewall's rules, with the game's program as @IMAGE@
MICROPHONE = "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\microphone"
PROTECTED = "HKLM|SOFTWARE\\Microsoft\\Windows Defender\\Windows Defender Exploit Guard\\Controlled Folder Access|" \
            "EnableControlledFolderAccess|%d"
FIREWALL = "HKLM|SYSTEM\\CurrentControlSet\\Services\\SharedAccess\\Parameters\\FirewallPolicy\\FirewallRules|{%d}|v2.31|" \
           "Action=%s|Active=%s|Dir=%s|Protocol=17|Profile=Private|App=%s|Name=a rule|"
# what a yes to the firewall's question for private networks alone leaves beside the rule that allows
FIREWALL_PUBLIC = (FIREWALL % (6, "Block", "TRUE", "In", "@IMAGE@")).replace("Private", "Public")
OTHER_RULES = [FIREWALL % (1, "Block", "TRUE", "In", "C:\\other\\halo2-port.exe"),
               FIREWALL % (2, "Block", "FALSE", "In", "@IMAGE@"), FIREWALL % (3, "Block", "TRUE", "Out", "@IMAGE@")]
DESKTOP_MICROPHONE = "HKCU|" + MICROPHONE + "\\NonPackaged|Value|%s"


def registry_settings(desktop_microphone):
    """Allow the game through the firewall and set microphone access for desktop programs."""
    return ["HKLM|%s|Value|Allow" % MICROPHONE, "HKCU|%s|Value|Allow" % MICROPHONE,
            DESKTOP_MICROPHONE % desktop_microphone, PROTECTED % 0, *OTHER_RULES,
            FIREWALL % (4, "Allow", "TRUE", "In", "@IMAGE@")]


# the last game's log.txt and window.txt ("log", "window")
LOG_START = "port runtime: this game's settings: HALO2_PORT_GRAPHICS=vulkan\n"
LOG_CARD = "graphics: Vulkan backend on (a card of @USER@), depth buffer: 24-bit depth and 8-bit stencil\n"
# a line of the player's for the one of the stand-in's pads that the game has no list for
PAD_MAP = "03000000341200007956000000000000,Pad,a:b1,b:b2,platform:Windows,"
# one for its PlayStation pad, which the game reads without a line too
PAD_MAP_PLAYSTATION = "030000004c050000e60c000000000000,Pad,a:b1,b:b2,platform:Windows,"
# and one for the right half of a gamepad in two
PAD_MAP_HALF = "030000007e0500000720000000000000,Pad,a:b1,b:b2,platform:Windows,"
# its pictures stop, and come again
STOPPED = "port link: no new picture for 10 s\n"
GOES_ON = "port link: a new picture again, after 12 s\n"
LOG_KEYS = "port window: map: \"lefttriger:f\" is left out: the part before the colon is no button of the gamepad.\n"
LOG_KEYS_FILE = "port window: map: the file C:\\Users\\@USER@\\keys.txt cannot be read, so its keys do not count.\n"
LOG_FAULT = "port windows: crash: exception 0xc0000005 at 0x00401000 in C:\\Users\\@USER@\n"

NO_LOOK = "not checked:The game's own look at these files did not come to its end"
DEFAULT_PORT_HELD = "to know:1 of the 7 ports the game takes first (31000 to 31006) are held by another program"
CARD_NAME_OMITTED = "to know:Vulkan offers a graphics card: (its name is left out)."

# Each case gives a name, changes to the test setup, expected messages and
# the keys of GOOD whose passing messages must be absent.
# MadeFolders and CaseRun in pc_check_test.py read the keys of the setup:
#   "folder"      a change to the made folders, by its name in FOLDER_CHANGES,
#                 or "read only"
#   "data"        what the check is given as the game's files. None gives
#                 nothing. Without this key it is the whole made copy
#   "layout"      "player": the saves lie in the user's folder for programs'
#                 data, not in a folder drives beside the program
#   "temp"        "own": TEMP is a folder of its own, and the report must come
#                 there. "around": TEMP is the folder around the program's
#   "desktop"     the check runs on a desktop of Wine's that no display shows
#   "build"       the build's name in the game's program and in play.cmd
#   "log", "window"  the text of log.txt and of window.txt
#   "file"        the text of settings.txt among the saves
#   "file beside" the text of a settings.txt beside the program
#   "settings"    Windows's settings, in place of the PC's (see above)
#   "copies"      how many of the game's copies of its maps are there
#   "last copy"   the folder the last start wrote down: "whole" is the made
#                 copy, any other word a folder that is not there
#   "decoder"     which files of the films' decoder are there (default: both)
#   "sits"        the file in the graphics memory's place (see above)
#   "synced"      the variable that names the folder around the program's
#   "synced elsewhere"  a variable that names another folder
#   "hold port"   a port that the test holds during the run
#   "aloud"       words on the copy that must stand at the window's end
# A key in capitals is an environment variable. Words such as @USER@ and
# @DATA@ stand for the names of the run.
# The game's seven ports begin 1000 above PORT_ONLINE_PORT_BASE. The highest
# base is 64529, so 64530 names none.
# Each expected message is part of a "DID NOT PASS" line unless a label
# before a colon says otherwise. "spared" gives the exact list of by-hand.txt
# item numbers the report says to skip. The runner adds item 17 on a PC
# with one display.
# Independent changes share a run when each has its own expected message.
# screen.txt in a run's folder is the file that takes the check's output
# (pc_check_test.py), so no folder can be made in it.
CASES = [
    ("as it is", {}, ["not checked:No game was played from this folder yet."], []),
    ("a PC in order, after a good game", {
        "build": ("test build 5", "test build 5"), "settings": registry_settings("Allow"),
        "log": LOG_START + LOG_CARD, "window": "open: 640 x 480\n", "PORT_PC_CHECK_NETWORK": "one"},
     ["passed:This is test build 5: the program and play.cmd are of one build.",
      "passed:The last game opened its window.", "passed:The last game was drawn through the graphics driver.",
      "passed:Windows's privacy settings let the game use a microphone.",
      "passed:Windows's firewall lets the game's program take part in network games.", "spared:16, 21, 22"], []),
    ("a notebook on two networks, a no to the firewall", {
        "settings": registry_settings("Deny") + [
            FIREWALL % (5, "Block", "TRUE", "In", "@IMAGE@")],
        "PORT_PC_CHECK_NETWORK": "two", "PORT_PC_CHECK_PC": "saver german pad-low remote abrupt"},
     ["The microphone is switched off for programs", "Windows's firewall keeps other PCs and consoles from the game",
      "to know:The battery saver is on", "to know:One keyboard layout uses Right Alt to type some characters",
      "to know:The battery is low in 1 of them.", "to know:This is a remote desktop", "to know:This PC is on 2 networks at once",
      "Ctrl+C did not end a program of the port as it should (status c000013a, its things not put away)", "spared:"],
     ["keys", "break"]),
    ("a tunnel, a Japanese keyboard, a deaf text window", {
        "build": ("test build 4", None),
        "settings": ["HKLM|%s|Value|Deny" % MICROPHONE] + OTHER_RULES, "PORT_PC_CHECK_NETWORK": "tunnel",
        "PORT_PC_CHECK_PC": "japanese pad-still deaf"},
     ["passed:This is test build 4.", "to know:The way out of this PC is a tunnel (a VPN)", "The microphone is switched off for programs",
      "to know:Windows's firewall has no rule for the game's program yet. It asks when you start the game for the first time",
      "to know:A keyboard layout of this PC writes in a window of its own", "1 of them did not take a speed for the motors",
      "Ctrl+C did not end a program of the port as it should (status 4c)", "spared:21"], ["keys", "break"]),
    ("an older build's program, and a last game that stopped at a fault", {
        "build": ("test build 4", "test build 5"), "log": LOG_START + LOG_CARD + LOG_FAULT, "folder": "names left",
        "settings": [FIREWALL % (4, "Allow", "TRUE", "In", "@IMAGE@"), FIREWALL_PUBLIC]},
     ["The game's program is not the one of test build 5, which play.cmd here belongs to: it is of test build 4. One of the two",
      "The last game ended before its window opened", "The last game stopped at a fault.",
      "2 files with a name that begins with port~ are left", "passed:The last game was drawn through the graphics driver.",
      "passed:Windows's firewall lets the game's program take part in network games on private networks."], ["left"]),
    ("a last game on a full disk, in a folder it may not write in, with its stick pulled out", {
        "window": "open: 640 x 480\n", "log": LOG_START + LOG_CARD + "".join("port runtime: drives: " + line + "\n" for line in (
            "the disk of D:\\@USER@\\n is full: the game could not write its copy of a map",
            "the game may not write in D:\\@USER@\\u, so it can keep no profile",
            "the folder of your copy of the game, E:\\@USER@, is no longer there: its drive was unplugged, or its network is down."))},
     ["The disk ran full in the last game.", "The last game could not write in the folder it keeps its saves",
      "In the last game a disk went away or failed"], []),
    ("a program with no build's name, and a last game with no window, card or sound", {
        "build": (None, "test build 5"),
        "window": "none: no display\n", "log": LOG_START + "graphics: Vulkan backend off, the headless device goes on: none\n" +
        "sound: windows output: no sound device now, silence until one opens\nsound: windows output: a sound device opened, playing "
        "on it\nsound: windows output: no sound device now, silence until one opens\n" +
        "port online: ERROR: cannot bind the game's port 1001 (the host's port 31001): taken\n" * 3 +
        "port online: another program on this PC has the ports 31000 to 31006; this copy takes 31100 to 31106\n"
        "port online: ERROR: the copy of the game at 192.0.2.7 was built from another state of the port: the two cannot play together. "
        "Everybody needs the same one.\n"
        "sound: music: the game's music is silent: no decoder\n"},
     ["The game's program is not the one of test build 5, which play.cmd here belongs to. One of the two",
      "The last game could open no window", "The processor drew the last game",
      "The last game had no sound device at its end (it was without one 2 times, and found one again 1 time).",
      "to know:The last game could not have all of its network ports (it was refused one 3 times)", "to know:The last game took other network ports",
      "to know:The last game met a copy of the game on your network that is of another build of the port",
      "The last game had no music"], []),
    ("a last game whose sound went and came back", {
        "window": "open: 640 x 480\n", "log": LOG_START + LOG_CARD + "sound: windows output: no sound device now, silence until one opens\n"
        "sound: windows output: a sound device opened, playing on it\n"},
     ["to know:The last game was without a sound device 1 time and found one again 1 time."], []),
    ("a last game with no way to the speakers, and a decoder that refused its music", {
        "window": "open: 640 x 480\n", "log": LOG_START + LOG_CARD + "sound: Windows wave output unavailable, using silence. Restart the PC\n"
        "sound: music: a decoder does not take the game's music, the music is silent. Let Windows Update bring it up to date\n"},
     ["The last game had no sound: no way to the speakers opened.", "The last game had no music"], []),
    ("a last game whose pictures had stopped", {
        "window": "open: 640 x 480\n", "log": LOG_START + LOG_CARD + STOPPED + GOES_ON + STOPPED},
     ["The last game showed no new picture for 10 seconds or more, and none came until it ended."], []),
    ("a last game whose pictures stopped for a while", {
        "window": "open: 640 x 480\n", "log": LOG_START + LOG_CARD + STOPPED + GOES_ON},
     ["passed:The last game opened its window."], []),
    ("a last game that the processor drew", {
        "window": "open: 640 x 480\n", "log": LOG_START + LOG_KEYS + LOG_KEYS_FILE +
        LOG_CARD.replace("a card of @USER@", "llvmpipe (LLVM 20.1.2, 256 bits)") +
        "".join("port window: %d00 frames shown (%s a second over the last 100), 2 events\n" % row for row in enumerate(
            ("29.97", "4.43", "26.86", "30.00", "26.10", "11.45"), 1))},
     ["passed:The last game opened its window.", "The processor drew the last game",
      "to know:The last game showed 26 pictures a second as a rule and 4 at the slowest (the menus",
      "to know:Your own keys, HALO2_PORT_WINDOW_MAP in settings.txt, have something that the last game could not use (1 part of the line).",
      "to know:The last game could use nothing of your file of keys"], []),
    ("something in the graphics memory's place as each program starts", {
        "sits": SITS_FILE, "window": "open: 640 x 480\n",
        "log": "port runtime: a fixed place of the program was taken as it started (the library @USER@.dll sits there), so it "
               "started again by itself and has it now (1 more start)\n" + LOG_START},
     ["to know:In 10 of the 10 something was in one of these places first (a file, %s), and the program started again by "
      "itself until it had them, 1 time at most." % SITS_FILE,
      "to know:The last game found one of its places in memory taken as it began", "passed:The last game opened its window."], []),
    ("something there that no new start gets rid of", {
        "sits": SITS_FILE + "*", "log": LOG_START + "port runtime: the graphics memory's fixed place (0xf3140000 to 0xf4000000) "
        "is taken: the library @USER@.dll sits there, after 20 more starts. The game cannot run without it.\n"},
     ["The graphics memory's fixed place could not be had in 21 starts, one after another: something sits there (a file, %s)." % SITS_FILE,
      "Only 0 of 10 starts got", "The last game could not have a place in memory it needs",
      "The last game ended before its window opened"], ["memory"]),
    ("something there from a library named after the user", {"sits": "@USER@ overlay.dll+"},
     ["to know:In 10 of the 10 something was in one of these places first (a library, (its name is left out))"], []),
    ("a window nobody sees, short waits taken away", {"PORT_PC_CHECK_PC": "covered", "desktop": True},
     ["They get long in a program whose window nobody sees"], []),
    ("a window nobody sees", {"desktop": True}, ["passed:They stay short in a program whose window nobody sees"], []),
    ("the game's program ends at a fault", {"PORT_PC_CHECK_PC": "game-fault"},
     ["The game's program ended at its start (status 3, start 1 of 3)", NO_LOOK], ["start"]),
    ("the game's program ends at a fault the second time", {"PORT_PC_CHECK_PC": "game-second"},
     ["The game's program ended at its start (status 3, start 2 of 3)", NO_LOOK], ["start"]),
    ("the game's program does not come back", {"PORT_PC_CHECK_PC": "game-stuck"},
     ["The game's program started and did not come back from its look at the game's files in 20 s.",
      NO_LOOK], ["start"]),
    ("the game's program is no whole program", {"folder": "half image"}, ["The game's program is not whole"], ["start"]),
    ("a folder Windows protects", {"folder": "read only", "temp": "own", "settings": [PROTECTED % 1]},
     ["Windows keeps programs from writing here", "not checked:Two copies on one folder were not tried"],
     ["drives", "replaced", "files", "room", "lock"]),
    ("a missing folder of the game's files", {"data": "gone", "log": "port link: game data: there is no folder\n"},
     ["The folder or the image given for the game's files is not there", "not checked:No game was played from this folder yet."],
     ["data", "executable", "films"]),
    ("a folder without a maps folder", {"data": "maps itself"},
     ["The folder given for the game's files holds no maps folder."], ["data", "executable", "films"]),
    ("a file given for the folder, and a lock that keeps nobody out", {
        "data": "a file", "PORT_PC_CHECK_PC": "no-lock", "aloud": ["is no image of an Xbox disc."]},
     ["What was given as the game's files is a file, and none that the game can play from.", "Two copies held the saves at once."],
     ["data", "executable", "films", "lock"]),
    ("the disc's image dropped on the check of a player's folder", {"layout": "player", "data": "an image"},
     ["passed:The image of your disc and the maps folder in it are there, and every file can be opened"], ["data", "left"]),
    ("an image of the disc that is cut short", {
        "layout": "player", "data": "an image", "PORT_PC_CHECK_PC": "game-refused", "aloud": [".iso cannot be used: it is cut short."]},
     ["passed:The image of your disc and the maps folder in it are there, and every file can be opened",
      "The game's program cannot play from what was given as the game's files. Look at the end of this window for what to do"], ["data", "left"]),
    ("default.xbe given for the folder it is in", {"data": "default.xbe"}, [], []),
    ("the folder around the right one, on a PC with much to do", {"data": "one further out", "PORT_PC_CHECK_PC": "busy"},
     ["holds no maps folder, but a folder in it does. Give that one.", "not checked:Whether two copies on one folder take turns was not seen"],
     ["data", "executable", "films", "lock"]),
    ("a maps folder with no map file", {"folder": "other files"}, ["holds files, but no map file."], ["data"]),
    ("a map file with nothing in it", {"folder": "empty map"}, ["1 of the map files are empty"], ["data"]),
    ("no fonts folder", {"folder": "no fonts"}, ["The fonts folder is missing from the maps folder"], []),
    ("no executable of the game beside the maps folder", {"folder": "no executable"},
     ["(default.xbe) is not beside the maps folder. The menus work without it"], ["executable"]),
    ("a copy with a map cut short", {"PORT_PC_CHECK_PC": "game-map", "aloud": ["the file @DATA@\\maps\\one.map is cut short: 5 of its 9"]},
     ["Something is wrong with your copy of the game's files. What it is stands at the end of this window"], []),
    ("a copy in order with two map packs, one of them not whole", {
        "PORT_PC_CHECK_PC": "game-packs", "aloud": ["Map packs: pack 2: the file of one of its maps is missing. Copy the pack again. "
                                                    "The folder: @DATA@\\content\\a pack"]},
     ["to know:Map packs: 2 found with 4 maps, 3 of them good.",
      "Map packs: pack 2: the file of one of its maps is missing. Copy the pack again."], []),
    ("a copy with another program's default.xbe", {"PORT_PC_CHECK_PC": "game-xbe"},
     ["(default.xbe) is not one that the game can use: it must be the console game's own"], ["executable"]),
    ("a copy with a default.xbe that may not be opened", {"PORT_PC_CHECK_PC": "game-shut"},
     ["(default.xbe) may not be opened by your account."], ["executable"]),
    ("a player's folder, the copy it used last cut short", {
        "layout": "player", "data": None, "last copy": "whole", "PORT_PC_CHECK_PC": "game-map game-xbe",
        "aloud": ["the file @DATA@\\maps\\one.map is cut short: 5 of its 9"]},
     ["Something is wrong with your copy of the game's files. What it is stands at the end of this window",
      "(default.xbe) is not one that the game can use"], ["executable"]),
    ("a copy without films", {"folder": "no films"}, ["to know:Your copy has no films"], ["films"]),
    ("no decoder of the music", {"HALO2_PORT_SOUND_MUSIC_LIBRARY": "port_no_such_library.dll"},
     ["The game's music will be silent: this Windows has no decoder for it"], ["music"]),
    ("a file of the music's decoder that makes none", {"HALO2_PORT_SOUND_MUSIC_LIBRARY": PAD_LIBRARY},
     ["The game's music will be silent: this Windows has no decoder for it"], ["music"]),
    ("no decoder of the films", {"decoder": ()}, ["to know:Your copy has the game's films, and the game's folder has no decoder"],
     ["films"]),
    ("half a decoder of the films", {"decoder": DECODER[:1]},
     ["One of the two files of the films' decoder is gone: the one whose name begins with avutil."], ["films"]),
    ("a decoder of the films cut short", {"decoder": DECODER, "folder": "cut decoder"},
     ["Windows does not load the films' decoder beside the game"], ["films"]),
    # the folder a player gets (port/link/player_folder.py): the saves are the
    # user's, and after a start the program has written down where the copy of the game is
    ("a player's folder before its first start", {"layout": "player", "data": None, "PORT_PC_CHECK_PC": "half-disk"},
     ["not checked:No folder with the game's files was given. The game asks for your copy at its first start",
      "to know:If you want the files of your disc's image copied, that takes about 5 GB more"],
     ["data", "executable", "films", "left"]),
    ("the same with the files of a disc's image beside the program", {
        "layout": "player", "data": None, "folder": "image copied", "PORT_PC_CHECK_PC": "half-disk"}, [], ["left"]),
    ("the same with a copy of them that was broken off", {
        "layout": "player", "data": None, "folder": "image half copied", "PORT_PC_CHECK_PC": "half-disk"},
     ["not checked:No folder with the game's files was given. The game asks for your copy at its first start",
      "to know:If you want the files of your disc's image copied, that takes about 5 GB more"],
     ["data", "executable", "films", "left"]),
    ("a player's folder after a good game", {
        "layout": "player", "data": None, "last copy": "whole", "log": LOG_START + LOG_CARD, "window": "open: 640 x 480\n",
        "PORT_PC_CHECK_PC": "small-disk", "copies": 6, "build": ("test build 5", "test build 5")},
     ["passed:This is test build 5: the program and play.cmd are of one build.", "passed:The last game opened its window.", "passed:The last game was drawn through the graphics driver.",
      "passed:900 MB are free there, beside the game's copies that are there already."], ["room"]),
    ("a player's folder, its copy of the game gone and its disk full", {
        "layout": "player", "data": None, "last copy": "gone", "PORT_PC_CHECK_PC": "small-disk", "copies": 1, "window": "open: 640 x 480\n",
        "log": LOG_START + LOG_CARD + "port runtime: drives: the disk of C:\\@USER@\\n is full: the game could not write\n"},
     ["The folder or the image with your copy of the game's files, which the last start used, is not there now.",
      "Only 900 MB are free there. The game keeps up to about 1,500 MB of copies.",
      "The disk ran full in the last game.", "passed:The last game opened its window.",
      "passed:The last game was drawn through the graphics driver."],
     ["data", "executable", "films", "room"]),
    ("a player's folder with a folder drives in it", {"data": None, "last copy": "whole"}, [], []),
    ("a player's folder that cannot be written to", {
        "layout": "player", "data": None, "last copy": "whole", "folder": "read only", "temp": "own",
        "log": LOG_START + LOG_CARD + "port window: 100 frames shown (26.86 a second over the last 100), 2 events\n"},
     ["Windows does not let a program write into the game's own folder (as under Program Files), and the game does not start",
      "passed:The last game opened its window.", "passed:The last game was drawn through the graphics driver."], []),
    ("a user whose programs' data cannot be written to", {"layout": "player", "data": None, "folder": "shut place"},
     ["The game cannot write in \"halo2-port\" in your programs' data", "not checked:Two copies on one folder were not tried",
      "not checked:No folder with the game's files was given."],
     ["data", "executable", "films", "drives", "replaced", "files", "room", "lock", "left"]),
    ("a file that may not be opened", {"folder": "shut file"},
     ["1 of the files in the maps folder may not be opened by this user"], ["data"]),
    ("the folder named in the settings file", {"data": None, "file": "\ufeffHALO2_PORT_DRIVE_D = \"@DATA@\"\r\n"}, [], []),
    ("the folder given goes before the settings file's, which has two lines nobody can use", {
        "file": "HALO2_PORT_DRIVE_D = C:\\none\r\nHALO2_PORT_LOG = yes\r\nHALO2_PORT_NONE = 1\r\n"},
     ["to know:The settings file, settings.txt, has lines that the game cannot use (2 of them)"], []),
    ("a settings file beside the program", {"file beside": "HALO2_PORT_LOG = 0\r\n"},
     ["to know:There is a settings.txt in this folder, beside the game's program, and the game does not read it. It reads the one in "
      "\"drives\" beside the game's program"], []),
    ("no folder given", {"data": None}, ["not checked:No folder with the game's files was given."],
     ["data", "executable", "films"]),
    ("a folder that cannot be written to", {"folder": "read only", "temp": "own"},
     ["Windows does not let a program write into the folder for saves and settings.",
      "not checked:Two copies on one folder were not tried"],
     ["drives", "replaced", "files", "room", "lock"]),
    ("a folder for the saves two folders deep, neither of them made yet", {"HALO2_PORT_ROOT": "@FOLDER@\\not there\\saves"}, [], ["left"]),
    ("the same with two separators in a row and one at the end", {"HALO2_PORT_ROOT": "@FOLDER@\\not there\\\\saves\\"}, [], ["left"]),
    ("no second thread for the other copy, and no folder for the saves yet", {
        "HALO2_PORT_ROOT": "@FOLDER@\\not there\\saves", "PORT_PC_CHECK_PC": "no-thread"},
     ["not checked:Two copies on one folder were not tried: a second thread"], ["lock", "left"]),
    ("a missing relative folder for the saves", {"layout": "player", "HALO2_PORT_ROOT": "abc"}, [], ["left"]),
    ("another copy that comes too late to be seen", {"PORT_PC_CHECK_PC": "slow-holder"},
     ["not checked:Whether two copies on one folder take turns was not seen"], ["lock"]),
    ("a folder for the saves that cannot be made", {"HALO2_PORT_ROOT": "@FOLDER@\\screen.txt\\saves"},
     ["The folder that HALO2_PORT_ROOT names for saves and settings is not there", "not checked:Two copies on one folder were not tried"],
     ["drives", "replaced", "files", "room", "lock", "left"]),
    ("opened inside a ZIP file", {"folder": "alone", "temp": "around", "data": None},
     ["This program runs from Windows's temporary folder", "not checked:No folder with the game's files was given."],
     ["program", "data", "executable", "films", "start", "left"]),
    ("in a synced folder", {"synced": "OneDrive"}, ["to know:This folder is in a synced one (OneDrive)."], []),
    ("a synced folder elsewhere", {"synced elsewhere": "OneDrive"}, [], []),
    ("the game's program taken away", {"folder": "no image"}, ["play.cmd is here and the game's program, halo2-port.exe, is not"],
     ["program", "start", "films"]),
    ("the game's program cut short", {"folder": "empty image"}, ["The game's program cannot be opened"],
     ["program", "start"]),
    ("no sound device", {"SOUND_STAND_IN_LOSE": SOUND_AWAY}, ["This PC has no sound device now."], ["sound"]),
    ("a sound device another program has", {"SOUND_STAND_IN_LOSE": "0:600000:taken"},
     ["Another program has the sound device to itself."], ["sound"]),
    ("a sound device that plays nothing", {"SOUND_STAND_IN_LOSE": "0:600000:stuck"},
     ["The sound device took half a second of silence and had not played it after 5 s."], ["sound"]),
    ("no network", {"PORT_PC_CHECK_NETWORK": "none"}, ["This PC is on no network now"], []),
    ("an address for system link that this PC does not have", {"file": "PORT_ONLINE_ADDRESS = 198.51.100.200\r\n"},
     ["This PC does not have the address that PORT_ONLINE_ADDRESS in settings.txt names"], []),
    ("one that it has, on two networks", {"file": "PORT_ONLINE_ADDRESS = @ADDRESS@\r\n", "PORT_PC_CHECK_NETWORK": "two"},
     ["passed:This PC has the address that PORT_ONLINE_ADDRESS in settings.txt names", "spared:16, 21, 22"], []),
    ("the address that every PC has for itself alone", {"file": "PORT_ONLINE_ADDRESS = 127.0.0.1\r\n"},
     ["This PC does not have the address that PORT_ONLINE_ADDRESS in settings.txt names"], []),
    ("the address that stands for none", {"PORT_ONLINE_ADDRESS": "0.0.0.0"},
     ["This PC does not have the address that PORT_ONLINE_ADDRESS in settings.txt names"], []),
    ("system link switched off in the settings file", {"file": "PORT_ONLINE_ADDRESS = off\r\n"},
     ["to know:System link is switched off"], []),
    ("no sockets", {"PORT_PC_CHECK_NETWORK": "refused"}, ["Windows gives the game no network"], ["ports", "packets", "free"]),
    ("one of the game's ports held by another program", {"hold port": 31003},
     [DEFAULT_PORT_HELD], ["free"]),
    ("one of the ports held that a setting names", {"hold port": 20003, "PORT_ONLINE_PORT_BASE": "19000"},
     ["1 of the 7 ports the game uses (20000 to 20006) are held by another program"], ["free"]),
    ("one of them held, and a setting that names none", {"hold port": 31003, "PORT_ONLINE_PORT_BASE": "64530"},
     [DEFAULT_PORT_HELD], ["free"]),
    ("no graphics loader", {"PORT_PC_CHECK_GRAPHICS": "port_no_such_library.dll"},
     ["This PC has no Vulkan loader for 32-bit programs"], ["card"]),
    ("the processor alone draws", {"PORT_PC_CHECK_CARD": "software"},
     ["No graphics card draws for a 32-bit program", "to know:Vulkan offers a software driver (the processor draws): software."],
     ["card"]),
    ("a graphics driver that crashes", {"PORT_PC_CHECK_CARD": "crash"}, ["This part ended at a fault (status 3)"], ["card"]),
    ("a graphics driver that does not come back", {"PORT_PC_CHECK_CARD": "hang", "PORT_PC_CHECK_SECONDS": "25"},
     ["This part did not come back in 25 s"], ["card"]),
    ("a card named after the user", {"PORT_PC_CHECK_CARD": "Card of @USER@"},
     [CARD_NAME_OMITTED], []),
    ("a card named after the computer", {"PORT_PC_CHECK_CARD": "@COMPUTER@ card"},
     [CARD_NAME_OMITTED], []),
    ("a card with an address in its name", {"PORT_PC_CHECK_CARD": "Card at 192.0.2.7"},
     [CARD_NAME_OMITTED], []),
    ("a card with a folder in its name", {"PORT_PC_CHECK_CARD": "Card C:\\Players\\somebody"},
     [CARD_NAME_OMITTED], []),
    ("no gamepad library", {"HALO2_PORT_GAMEPAD_LIBRARY": "port_no_such_library.dll"},
     ["Windows's gamepad library is not here"], ["pad"]),
    ("a file with the name of Windows's gamepad library beside the check", {"folder": "a pad library", "HALO2_PORT_GAMEPAD_LIBRARY": ""},
     ["not checked:No gamepad is plugged in or switched on."], ["pad"]),
    ("no gamepad", {"PORT_PC_CHECK_PC": "pad-none"}, ["not checked:No gamepad is plugged in or switched on."], ["pad"]),
    ("a gamepad nobody knows", {"PORT_PC_CHECK_PC": "pad-none pad-other"},
     ["(1234:5678) that neither Windows's gamepad library nor the game knows: the game cannot use it as it is. Play with the keyboard and the "
      "mouse or with an Xbox pad, or start a program that shows this pad to Windows as an Xbox pad, or give the game a line for it in "
      "settings.txt, HALO2_PORT_GAMEPAD_MAP: the one for Windows in SDL's list of game controllers with 341200007856 in its first word."],
     ["pad"]),
    ("the same beside one that Windows knows", {"PORT_PC_CHECK_PC": "pad-other"},
     ["to know:Windows also has 1 gamepad or joystick that neither its gamepad library nor the game knows (1234:5678)."], []),
    ("a gamepad the player has a list for", {"PORT_PC_CHECK_PC": "pad-none pad-mapped", "HALO2_PORT_GAMEPAD_MAP": PAD_MAP},
     ["passed:Windows has a gamepad that its gamepad library does not know (1234:5679), and the game has a list of its buttons"], ["pad"]),
    ("a gamepad the game has a list for", {"PORT_PC_CHECK_PC": "pad-none pad-listed"},
     ["passed:Windows has a gamepad that its gamepad library does not know (046d:c216), and the game has a list of its buttons"], ["pad"]),
    ("the same beside one that Windows knows, and one nobody does", {"PORT_PC_CHECK_PC": "pad-mapped pad-other", "HALO2_PORT_GAMEPAD_MAP": PAD_MAP},
     ["passed:Windows also has a gamepad that its gamepad library does not know (1234:5679)",
      "to know:Windows also has 1 gamepad or joystick that neither its gamepad library nor the game knows (1234:5678)."], []),
    ("a PlayStation gamepad", {"PORT_PC_CHECK_PC": "pad-none pad-playstation"},
     ["passed:PlayStation gamepads found: 1. The game reads them and drives their motors."], ["pad"]),
    ("a PlayStation gamepad beside an Xbox pad", {"PORT_PC_CHECK_PC": "pad-playstation"},
     ["to know:A PlayStation gamepad is plugged in too. It may be the same one as the Xbox pad"], []),
    ("a PlayStation gamepad and one the library does not know", {"PORT_PC_CHECK_PC": "pad-none pad-other pad-playstation"},
     ["passed:PlayStation gamepads found: 1.", "to know:Windows also has 1 gamepad or joystick"], ["pad"]),
    ("a PlayStation gamepad that the player has a list for", {
        "PORT_PC_CHECK_PC": "pad-none pad-playstation", "HALO2_PORT_GAMEPAD_MAP": PAD_MAP_PLAYSTATION},
     ["passed:Windows has a gamepad that its gamepad library does not know (054c:0ce6), and the game has a list of its buttons"], ["pad"]),
    ("half a gamepad that the player has a list for", {
        "PORT_PC_CHECK_PC": "pad-none pad-right-half", "HALO2_PORT_GAMEPAD_MAP": PAD_MAP_HALF},
     ["passed:Windows has a gamepad that its gamepad library does not know (057e:2007), and the game has a list of its buttons"], ["pad"]),
    ("a Switch Pro Controller", {"PORT_PC_CHECK_PC": "pad-none pad-switch"},
     ["passed:Switch Pro Controllers found: 1. The game reads them and drives their motors."], ["pad"]),
    ("a Switch Pro Controller and a PlayStation gamepad beside an Xbox pad", {"PORT_PC_CHECK_PC": "pad-switch pad-playstation"},
     ["to know:A PlayStation gamepad is plugged in too.", "to know:A Switch Pro Controller is plugged in too. It may be the same one as the Xbox pad"], []),
    ("a gamepad in two halves", {"PORT_PC_CHECK_PC": "pad-none pad-left-half pad-right-half"},
     ["passed:Gamepads in two halves found: 1. The game reads them and drives their motors."], ["pad"]),
    ("half a gamepad", {"PORT_PC_CHECK_PC": "pad-none pad-right-half"},
     ["to know:Halves of a gamepad without their other half: 1. The left and the right half play as one gamepad, so connect both."], ["pad"]),
    ("a gamepad in two halves and a charging grip beside an Xbox pad", {"PORT_PC_CHECK_PC": "pad-left-half pad-right-half pad-grip"},
     ["to know:A gamepad in two halves is plugged in too. It may be the same one as the Xbox pad",
      "to know:A charging grip for the two halves of a gamepad is plugged in."], []),
]
