#!/usr/bin/env python3
"""port/online/system_link_game_test.py: a system link game started through
the game's own code (system_link_game_test.cpp), as far as two copies of
the port get into loading it.

Steps 1 to 3 are system_link_test.py's (build_program): port/link.py's
whole-game build with the native networking, the test compiled and renamed
as link.py's objects are, and the run image's link with the test in place
of the port's start-up. Then:

4. Three copies at once (--mode all, the default): one that only loads
   the main menu, as the game does first, and a host and a client on
   127.0.0.1 that load the main menu too (--way-in direct leaves it out)
   and start a system link game,
   each with a port base of its own and the other's in
   PORT_ONLINE_LINK_BASES, so broadcasts go to 127.255.255.255 and nothing
   leaves this machine. --mode menu runs the first, --mode game the pair.

5. Once the map is loaded, the host and the client run --map-seconds of
   frames in it (10 by default), in which the game time must advance. The
   host plugs a gamepad into its first port (the runtime's slot calls; no
   input device is searched) and walks its player with the left stick; it
   checks that the player walks on the ground and that the other players
   stand, and writes every frame's player positions to the shared folder
   (host-samples); the client checks its own against them: every player's
   unit where the host has it, the host's player walking on the ground as
   far as the host has it walk, and the other players standing. The
   client plugs a gamepad in too and walks its own player
   (--no-client-stick leaves that out); the host must see that player
   walk, as far as the client has it walk. With --actions 1 both gamepads
   then press their buttons and triggers in a cycle (a jump, shots with a
   short step forward and back, a grenade, a melee, a reload, the other
   weapon, a crouch), and the game must make objects while they do (the
   step wakes a player the physics put to sleep at the top of the jump,
   README.md's stop 9); --actions 2 walks both players one
   way without end instead (off the map, on most maps); --actions 3 is
   the varied cycle (forty seconds of game time): the gamepads strafe,
   crouch, turn and fire on foot, then the host puts each living player
   that has no seat beside a vehicle of its own, if the map has one (one
   nobody rides, near its first place and low), each gamepad takes a
   seat with its X button, drives and leaves again; a copy's own player
   that had a try which met those conditions must then have sat in a
   vehicle (give it --map-seconds 60 or more). In every cycle a copy
   presses X only while its own player is alive (a dead player's X asks
   for the game's betrayal boot: README.md); --actions 4
   is the vehicle fire (thirty seconds of game time a turn): the players
   take turns as the shooter, each put beside a vehicle with a weapon
   until its X button gives it a gunner's seat, the host puts the others
   8 from that vehicle on a clear line, and the shooter aims at the nearest and holds
   the right trigger; on a map with vehicles some shooter must hurt
   another player from its seat, and every client must see each hurt the
   host saw (give it --map-seconds 100 or more for three turns). With
   --kill-edge as well the host first moves the fire's first
   vehicle to the edge of a kill volume, and must refuse the places in it
   that the first cycle would otherwise give (a check of the place rules).

   With --voice every copy gets the scripted headset on its first port
   (PORT_ONLINE_HEADSET 0; it carries numbered frames, no sound): once
   every member is in the lobby all copies talk for four seconds and each
   must hear every other; in the map the gamepads rest after the walk
   and the players take turns of eight seconds to talk, while the host
   puts the others just inside and just outside the distance a talker's
   voice goes in a game; a copy must hear a talker inside it and nothing
   of one outside (give it --map-seconds 62 or more: a round as they
   stand, one inside, one outside).

   With --mute as well, the first client mutes the host's player in the
   lobby, takes that back, and turns its own voice output off and on again,
   with everybody talking each time; in the map it has the host muted. The
   game's mute list is an online account's, and its menu needs the service:
   the test fills the list, and the rest is the game's own code.

   With --speak FILE the copies get the sound headset instead
   (online_host.h): in the lobby the host speaks the sound file (16-bit
   samples, one channel, 8,000 a second), and each client's earpiece
   writes what it plays to heard.wav in the client's folder. The script
   compares the two: how loud each 20 ms is must follow the file's, later
   by the time the voice takes. A file of 20 seconds or more is judged in
   parts of ten seconds, each at its own place: the earpiece's queue may
   make a pause a little longer or shorter.

   With --map-seconds of 12 and the file's length and 2 more (and no
   --actions), the host speaks the file again in the map:
   after 10 s of the walk the gamepads rest, the host puts the others just
   inside its voice's reach where it finds level ground there, and talks
   from 12 s on. Each copy judges by where its player stood: inside the
   reach it must hear the talk, outside it nothing of it may reach the
   speakers. In such a run the host's walk keeps off drops:
   a walk that took the host's player off a ledge left it with no unit
   when the talk began, and then nobody was moved.

   With --speakers as well the last client has no headset at
   all, so its game plays the host's talk on the speakers (the engine's
   port 4): the copy checks that the game turned the talker on there (in
   the map with the bins the game gives from the talker's place), that
   the talk was fed to the sound device's voice source and that the voice
   source played it all (port/sound's mixer takes it). The copy's sound
   device writes its whole output, the game's sound and the voice, to
   speakers.wav, which the script compares with the file as it does an
   earpiece's (a lower mark: the game's own sound is in it too).
   The sound files are deleted after they are judged, unless
   --keep-drives.

   With --host-sound as well (--wave-devices
   is the same option) the game copies play through the host's own sound
   calls, as a player's copy would, with one library in their place for
   all of them: the sound headset test's stand-in
   (online_native_test_server.c), named in both the sound output's
   setting and the headset's. On Windows that is the wave calls
   (port_test_wave.dll, which build_test.py --windows builds), and the
   runtime's one loader of them (port/runtime/host_wave.h) gives the two
   users of each program the same table; on a POSIX host it is the sound
   server's simple client library, which the sound output (port/sound's
   pulse.c) and the headset each load by the same name. Each copy's sound
   device plays its whole output through it (HALO2_PORT_SOUND_OUTPUT
   windows, or pulse), and each copy with a headset has its earpiece on
   the library's device too; a client with a headset records from it as
   well (silence), while the host still speaks the file. The stand-in
   writes what each device takes to the copy's folder, and lists every
   device it opens in the process in one count (wave-devices.txt). The
   script judges what the earpiece and the speakers' sound device played
   as it judges heard.wav and speakers.wav, and checks the list: in each
   copy, the sound output's device and the headset's devices numbered by
   one count, so one copy of the library served them all.

   --host-sound system (Windows only) does the same with no library
   named in either setting, so the runtime's loader gives both users the
   system's own (Wine's): every Wine sound driver but the kernel sound
   library's is switched off for the copies, the sound server is out of
   reach, and that library's configuration (in the run's folder) has one
   device, its null device, which takes samples, plays nothing and
   records silence. Nothing can be heard, so no sound is judged. The
   sound output is asked for by auto, which names its choice: it must be
   windows. No copy may say that a device could not open or stopped, and
   Wine's trace of the libraries it loads (WINEDEBUG +loaddll, for these
   copies) must show the system's wave library and the kernel sound
   library's driver each loaded once in every copy.

   With --vanish client the last client's program just ends after its
   frames in the map, as when a console is switched off, and with --vanish
   host the host's does: the others must notice (the session's own
   timeouts), leave it out and play on; without the host the session makes
   one of them its host, which then ends the game as the host did. When
   only one player is left, the game ends itself.

   With --late the last client joins when the others' game is on: it must
   find the session, load the map, get a unit and walk, and have every
   player where the host has it (by this machine's clock, which the copies
   share, since a late client counts its ticks from 0).

   With --lag DELAY,JITTER,LOSS every copy gets the network's datagrams
   later than they came, some overtaking others, and loses some
   (PORT_ONLINE_LAG, online_host.h): the same game over a link worse than
   this machine's own. The way there and back takes twice the delay.

6. The host ends the game as its pause menu does; both copies run frames
   until the session's states have left the game and the main menu's map
   is loaded again (--no-end leaves this and step 7 out).

7. The host leaves the post-game state as its screen does, both wait for
   the lobby, and the host starts the countdown again: a second game on
   the same map, with steps 5 and 6 once more (--one-game leaves it out).

Every copy reports a fault with the functions on its stack (fault.txt).
An aligned SSE move whose address is not on a 16-byte boundary does not
fault: the copy makes the move unaligned and goes on, and reports each
place it did so once, with its callers (fixups.txt), and the count. That
is the port's answer to stop 10 (README.md): a stack buffer the console's
compiler happens to align and the port's compiler does not. With
--no-sse-fixup such a move faults, as it does in the port's own runtime.

Every copy reads the game's maps from the folder given by --drive-d (or
HALO2_PORT_DRIVE_D): the user's own copy, read only. A copy's writable
drives (its cache partitions, saves, preferences and fonts) are under its
own folder, and are deleted after the run; only each copy's output.txt is
kept.

A map's first tick needs the physics library's
start-up values (README.md, stop 6), which the port's loader reads in place from the player's
executable: name it in HALO2_PORT_XBE (a Windows copy gets it as Z: and
the path), or put default.xbe beside maps/ in the --drive-d folder. The
script notes a copy that had none.

With --windows every copy is a Windows program run under Wine: the test
is built and linked as system_link_test.py --windows builds its own
(build_windows_program: link.py's Windows image with the test in place of
the port's start-up), every path a copy is given is named as the Windows
program sees it (Z: and the path), and the start-up's time limit
(HALO2_PORT_WINDOWS_SECONDS, set to the run's seconds) ends a copy that
is still going: nothing here stops a Wine process. The fault report is
the test host's Windows part (an unhandled exception filter; the
addresses are named from the link's map), and the fix-up of aligned
moves is the runtime's own, whose lines name each place. With --mixed
host the host and the menu copy are Windows programs and every client a
POSIX one; --mixed client is the other way round.

Usage, from any directory:
    python3 port/online/system_link_game_test.py --drive-d DIR            # link, build, run
    HALO2_PORT_XBE=FILE python3 port/online/system_link_game_test.py --drive-d DIR   # the physics start-up values from FILE
    python3 port/online/system_link_game_test.py --drive-d DIR --windows  # every copy a Windows program, under Wine
    python3 port/online/system_link_game_test.py --drive-d DIR --windows --speak FILE --speakers --clients 2 --host-sound
    python3 port/online/system_link_game_test.py --drive-d DIR --speak FILE --speakers --clients 2 --host-sound
    python3 port/online/system_link_game_test.py --drive-d DIR --mixed host   # a Windows host, POSIX clients
    python3 port/online/system_link_game_test.py --drive-d DIR --reuse    # keep an earlier link
    python3 port/online/system_link_game_test.py --drive-d DIR --mode game     # the pair only
    python3 port/online/system_link_game_test.py --drive-d DIR --map-seconds 60   # a minute in the map
    python3 port/online/system_link_game_test.py --drive-d DIR --map NAME --variant 4 --actions 1

Output: build/port/TAG/system-link-game/ (the program, build.log, each
copy's output.txt). The exit status is 0 when every step builds and every
check of every copy passes; the copies print each step they reach.
"""

import argparse
import array
import bisect
import importlib.util
import os
import re
import shutil
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.append(os.path.join(ROOT, "port"))
import test_settings  # noqa: E402  (port/test_settings.py)
RUN_SECONDS = 150
MAP_SECONDS = 10
# A map's first tick needs the physics library's start-up values (README.md,
# "A system link game, as far as it goes": stop 6, which
# port/link/README.md numbers 9), which the port's loader reads from the player's executable
# (HALO2_PORT_XBE, or default.xbe beside maps/ on the --drive-d folder);
# the script only says when a copy had none.
STAND_INS = ()
STAND_IN_LINE = "port link: stand-in: "
NO_START_UP_VALUES = "Physics library start-up values were not found"


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def multiplayer_maps(folder):
    """The map files in folder, by name, that are neither one of the maps
    the game's source names itself (the main menu and the two shared maps)
    nor a campaign level (their names begin with a digit)."""
    own = ("mainmenu", "shared", "single_player_shared")
    names = (os.path.splitext(name) for name in sorted(os.listdir(folder)))
    return [stem for stem, extension in names if extension.lower() == ".map" and stem.lower() not in own and stem[:1].isalpha()]


def first_multiplayer_map(folder):
    """The first of them, or None."""
    return next(iter(multiplayer_maps(folder)), None)


SPEECH_RATE = 8000
SPEECH_BLOCK = 160
SPEECH_ALIKE = 0.85
SPEECH_BLOCKS_MOST = 15000              # five minutes of 20 ms blocks
SPEECH_PART = 500                       # a long file is judged in parts of ten seconds,
SPEECH_PART_SHIFT = 50                  # each up to a second from the whole's place


def speech_levels(path, header=44):
    """How loud each 20 ms of a sound file is (16-bit samples, one channel,
    after a 44-byte header), on a scale near the ear's: the cube root of
    the mean size."""
    with open(path, "rb") as f:
        data = f.read()[header:]
    count = len(data) // 2
    samples = struct.unpack("<%dh" % count, data[:2 * count])
    return [(sum(abs(v) for v in samples[i:i + SPEECH_BLOCK]) / SPEECH_BLOCK) ** (1 / 3)
            for i in range(0, count - SPEECH_BLOCK + 1, SPEECH_BLOCK)]


# the speakers' copy's whole sound output has the game's own sound in it
# too, so its mark is lower than an earpiece's
SPEAKERS_ALIKE = 0.6


def output_levels(path):
    """speech_levels for the sound device's output file (a 44-byte header
    that gives the rate; 16-bit stereo): each 20 ms, from the mean size of
    the two channels' mean, on the same scale."""
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < 44 or data[:4] != b"RIFF" or data[22:24] != b"\x02\x00":
        return []
    rate = struct.unpack("<I", data[24:28])[0]
    block = rate // 50
    count = (len(data) - 44) // 4
    if not block or count < block:
        return []
    samples = array.array("h", data[44:44 + 4 * count])
    if sys.byteorder != "little":
        samples.byteswap()
    levels = []
    for i in range(0, count - block + 1, block):
        part = samples[2 * i:2 * (i + block)]
        left, right = part[0::2], part[1::2]
        levels.append((sum(abs(a + b) for a, b in zip(left, right)) / (2 * block)) ** (1 / 3))
    return levels


def raw_output_levels(path, rate, channels):
    """output_levels for a file of 16-bit samples with no header, at the
    rate and with the channels the stand-in's log gives for it (each
    20 ms, from the mean size of the channels' mean)."""
    with open(path, "rb") as f:
        data = f.read()
    block = rate // 50
    count = len(data) // (2 * channels)
    if not block or count < block:
        return []
    samples = array.array("h", data[:2 * channels * count])
    if sys.byteorder != "little":
        samples.byteswap()
    levels = []
    for i in range(0, count - block + 1, block):
        part = samples[channels * i:channels * (i + block)]
        if channels == 1:
            levels.append((sum(abs(v) for v in part) / block) ** (1 / 3))
        else:
            levels.append((sum(abs(a + b) for a, b in zip(part[0::2], part[1::2])) / (2 * block)) ** (1 / 3))
    return levels


# --host-sound system: Wine with only the kernel sound library's driver,
# no sound server, and that library's one device its null device (as
# port/sound/test.py runs Wine's own wave calls); the lines a copy prints
# when a device could not open or stopped; Wine's line for each library it
# loads (WINEDEBUG +loaddll), and the two counted
WINE_NULL_DEVICE = {"WINEDLLOVERRIDES": "winepulse.drv,wineoss.drv,winecoreaudio.drv=d",
                    "PULSE_SERVER": "unix:/nonexistent/port-online-test"}
NULL_DEVICE_CONFIG = "pcm.!default {\n    type null\n}\n"
SYSTEM_WAVE_FAILURES = ("unavailable", "using silence", "nothing to play on", "nothing to record from",
                        "output stopped", "cannot be written", "looking for one")
WINE_LOADED = re.compile(r"loaddll.*Loaded L?\"([^\"]+)\"", re.I)
SYSTEM_WAVE_LIBRARIES = ("winmm.dll", "winealsa.drv")

# --host-sound: the stand-in's list of the devices it opened in a copy
# (online_native_test_server.c's stand_in_log)
WAVE_DEVICE_LINE = re.compile(r"^device (\d+) (opened|closed): (recording|playing), (\d+) a second, "
                              r"(\d+) channels?, (\d+) bytes, (\d+) pauses$")


# --host-sound on a POSIX host: the stand-in's line for each stream at its
# first read or write, made on the thread that reads or writes it (its
# PORT_TEST_SERVER_STACKS): the stream's number in the same
# count as the list above, and the alternate signal stack its thread has
THREAD_STACK_LINE = re.compile(r"^stream (\d+) (recording|playing): alternate signal stack (\d+) bytes$")
THREAD_STACK_LEAST = 0x10000      # the runtime's port_host_fault_stack gives 64 KB at least


def thread_stacks(path):
    """The stand-in's lines: for each stream number, the bytes of the
    alternate signal stack its thread had (0: none); empty without the
    file."""
    stacks = {}
    if os.path.exists(path):
        with open(path, errors="replace") as f:
            for line in f:
                m = THREAD_STACK_LINE.match(line.strip())
                if m:
                    stacks[int(m.group(1))] = int(m.group(3))
    return stacks


def wave_devices(path):
    """The stand-in's list: for each device number, its kind (recording or
    playing), rate, channels, and at its close (when it was closed) the
    bytes it took and its pauses; with the lines it could not read."""
    devices, unread = {}, []
    if not os.path.exists(path):
        return devices, unread
    with open(path, errors="replace") as f:
        for line in f:
            m = WAVE_DEVICE_LINE.match(line.strip())
            if not m:
                unread.append(line.strip())
                continue
            number = int(m.group(1))
            entry = devices.setdefault(number, {"kind": m.group(3), "rate": int(m.group(4)),
                                                "channels": int(m.group(5)), "opened": 0, "closed": None})
            if m.group(2) == "opened":
                entry["opened"] += 1
            else:
                entry["closed"] = (int(m.group(6)), int(m.group(7)))
    return devices, unread


def speech_heard(spoken, heard):
    """Where the spoken levels are found in the heard ones: the best
    correlation (1 the same) over every place, and that place in
    milliseconds from the start of the heard file."""
    best, place = 0.0, 0
    n = len(spoken)
    mean_s = sum(spoken) / n
    own = sum((v - mean_s) ** 2 for v in spoken) or 1.0
    for at in range(0, len(heard) - n + 1):
        part = heard[at:at + n]
        mean_h = sum(part) / n
        other = sum((v - mean_h) ** 2 for v in part)
        if other <= 0:
            continue
        across = sum((a - mean_s) * (b - mean_h) for a, b in zip(spoken, part))
        if across / (own * other) ** 0.5 > best:
            best, place = across / (own * other) ** 0.5, at * 20
    return best, place


def speech_heard_in_parts(spoken, heard, place):
    """For a long file: each ten seconds of the spoken levels, found in
    the heard ones near the whole's place (milliseconds). The earpiece's
    queue may make a pause between words a little longer or shorter, which
    moves all that follows, so one place for a whole long file fits no part
    of it well. Returns, for each part with speech in it, its correlation
    and how far it sits from the whole's place, in milliseconds."""
    base = place // 20
    found = []
    for at in range(0, len(spoken) - SPEECH_PART + 1, SPEECH_PART):
        part = spoken[at:at + SPEECH_PART]
        if max(part) - min(part) < 2:
            continue
        low = max(0, base + at - SPEECH_PART_SHIFT)
        high = min(len(heard), base + at + SPEECH_PART_SHIFT + SPEECH_PART)
        alike, shift = speech_heard(part, heard[low:high])
        found.append((alike, (low - base - at) * 20 + shift))
    return found


# the address a Windows image asks to be loaded at (lld-link's map gives
# every name's address there)
WINDOWS_PREFERRED_BASE = 0x400000


def windows_symbols(exe):
    """[(address, name)] of a Windows program's code, from lld-link's map
    beside it (exe with .map): the public names of the first section, at
    the preferred load address, Microsoft's C++ names made readable by
    llvm-undname when it is there."""
    symbols = []
    try:
        with open(os.path.splitext(exe)[0] + ".map", errors="replace") as f:
            for line in f:
                parts = line.split()
                if len(parts) >= 4 and parts[0].startswith("0001:") and len(parts[0]) == 13:
                    try:
                        symbols.append((int(parts[2], 16), parts[1]))
                    except ValueError:
                        pass
    except OSError:
        return []
    mangled = sorted(set(n for a, n in symbols if n.startswith("?")))
    readable = {}
    tool = shutil.which("llvm-undname") or shutil.which("llvm-undname-18")
    if tool and mangled:
        p = subprocess.run([tool], input="\n".join(mangled) + "\n", capture_output=True, text=True,
                           env=dict(os.environ, LC_ALL="C"))
        lines = [l for l in p.stdout.splitlines() if l.strip()]
        # llvm-undname echoes each name, then gives its readable form
        for i in range(0, len(lines) - 1, 2):
            if lines[i] in readable or not lines[i].startswith("?"):
                continue
            readable[lines[i]] = lines[i + 1]
    symbols = [(a, readable.get(n, n)) for a, n in symbols]
    symbols.sort()
    return symbols


def namer(exe, base=None):
    """A function that names a code address of the program: the function it
    is in (by nm, or for a Windows program by its link map, with the
    address moved from base, where the copy had the image, to the map's
    preferred base) and the offset into it."""
    if exe.endswith(".exe"):
        symbols = windows_symbols(exe)
        shift = WINDOWS_PREFERRED_BASE - (base if base is not None else WINDOWS_PREFERRED_BASE)
    else:
        nm = subprocess.run(["nm", "-n", "-C", exe], capture_output=True, text=True,
                            env=dict(os.environ, LC_ALL="C")).stdout
        symbols = []
        for line in nm.splitlines():
            parts = line.split(" ", 2)
            if len(parts) == 3 and parts[0] and parts[1] in "tTwW":
                symbols.append((int(parts[0], 16), parts[2]))
        shift = 0
    starts = [s[0] for s in symbols]

    def name(a):
        i = bisect.bisect_right(starts, a + shift) - 1
        if i < 0:
            return "0x%08x ? +0x0" % a
        return "0x%08x %s +0x%x" % (a, symbols[i][1], a + shift - symbols[i][0])
    return name


def image_base(text):
    """Where a Windows copy had its image, from its fault report or the
    start-up's crash report; None when neither says."""
    for line in text.splitlines():
        if line.startswith("fault: image base "):
            return int(line.split()[3], 16)
        if "(image base 0x" in line:
            return int(line.split("(image base ")[1].split(")")[0], 16)
    return None


def symbolize(exe, text):
    """The code addresses of a copy's fault report (system_link_test_host.c),
    each with the function it is in (by nm, or the Windows link's map),
    innermost first."""
    addresses = []
    for line in text.splitlines():
        if line.startswith("fault: stack ") or line.startswith("fault: signal ") or \
                line.startswith("fault: exception "):
            word = line.split()[3 if line.startswith("fault: stack ") else 4].rstrip(",")
            addresses.append(int(word, 16))
    if not addresses:
        return ""
    name = namer(exe, image_base(text))
    return "\n".join(name(a) for a in addresses) + "\n"


def symbolize_fixups(exe, text):
    """The places where a copy's fix-up of aligned SSE moves made a move
    unaligned (system_link_test_host.c's on a POSIX host, the runtime's,
    port/runtime/sse_fixup.c, in a Windows program; README.md's stop 10),
    each with its callers, named by nm or the Windows link's map, and the
    copy's count; "" when there were none."""
    out = []
    name = None
    runtime = "port runtime: sse fix-up: 0x"
    for line in text.splitlines():
        if line.startswith("sse fix-up: place ") or line.startswith("sse fix-up: caller "):
            name = name or namer(exe, image_base(text))
            word = line.split()[3].rstrip(",")
            if line.startswith("sse fix-up: place "):
                out.append("place %s (%s)" % (name(int(word, 16)), line.split(", ", 1)[1]))
            else:
                out.append("    called from %s" % name(int(word, 16)))
        elif line.startswith(runtime) and "; callers" in line:
            name = name or namer(exe, image_base(text))
            head, callers = line[len("port runtime: sse fix-up: "):].split("; callers", 1)
            at, what = head.split(" ", 1)
            out.append("place %s (%s)" % (name(int(at, 16)), what))
            out += ["    called from %s" % name(int(c, 16)) for c in callers.split() if c.startswith("0x")]
        elif line.startswith("sse fix-up: ") and " aligned moves made unaligned" in line:
            out.append(line[len("sse fix-up: "):])
    return "\n".join(out) + "\n" if out else ""


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", default="online-system-link",
                    help="link.py's output folder under build/port (default: online-system-link)")
    ap.add_argument("--jobs", default="8", help="link.py's --jobs (default: 8)")
    ap.add_argument("--reuse", action="store_true",
                    help="use an earlier link.py build of the same tag when it has a run image")
    ap.add_argument("--mode", choices=("all", "game", "menu"), default="all",
                    help="all (the default): the main menu copy and the game pair at once; "
                    "menu: the main menu copy; game: the host and the client")
    ap.add_argument("--way-in", choices=("menu", "direct"), default="menu",
                    help="menu (the default): the host and the client load the main menu first, as the "
                    "game does; direct: they leave it out")
    ap.add_argument("--map-id", type=int, default=0,
                    help="the id of the multiplayer map the host chooses, in the level tables (default: 0)")
    ap.add_argument("--map", default=None,
                    help="the name of the map the host chooses (its file DIR/maps/NAME.map), or 'tables' "
                    "to look its path up as the lobby does (default: the first multiplayer map in DIR/maps)")
    ap.add_argument("--drive-d", default=os.environ.get("HALO2_PORT_DRIVE_D"),
                    help="the folder with the game's own files (maps/...): the user's copy, read only")
    ap.add_argument("--map-seconds", type=int, default=MAP_SECONDS,
                    help="how long the host and the client run in the map (default: %d)" % MAP_SECONDS)
    ap.add_argument("--variant", type=int, default=0,
                    help="the type of the default game variant the host chooses: 0 slayer (the default), "
                    "1 oddball, 2 juggernaut, 3 king of the hill, 4 capture the flag, 5 assault, 6 territories")
    ap.add_argument("--actions", type=int, choices=(0, 1, 2, 3, 4), default=0,
                    help="after ten seconds in the map: 1, both gamepads press their buttons and triggers "
                    "in a cycle; 2, both players walk one way without end; 3, the gamepads strafe, crouch, "
                    "turn and fire, then each player is put beside a vehicle (if the map has one), takes a "
                    "seat with its X button, drives and leaves again, in a cycle of forty seconds; 4, the "
                    "players take turns to fire from a vehicle's gunner seat at the others, put in front "
                    "of it, in a cycle of thirty seconds (default: 0, the walk alone)")
    ap.add_argument("--clients", type=int, choices=(1, 2, 3), default=1,
                    help="how many clients join the host (default: 1); every one walks its own player")
    ap.add_argument("--voice", action="store_true",
                    help="every copy gets the scripted headset on its first port: the copies talk at once in "
                    "the lobby, and in the map the players take turns of eight seconds to talk; each copy "
                    "counts the frames it hears through the game's own voice code (give it --map-seconds 62 "
                    "or more with two copies, 85 with three, 110 with four)")
    ap.add_argument("--radio", action="store_true",
                    help="with --voice and a game of teams (--variant 4, 5 or 6): who talks out of the others' reach "
                    "holds the white button, so its team must hear it and nobody else")
    ap.add_argument("--mute", action="store_true",
                    help="with --voice: in the lobby the first client mutes the host's player, takes that back, turns its "
                    "own voice output off and on again, and in the map it has the host muted: neither of the two may "
                    "hear the other, and everybody else must (the mute list stands in for the online service's)")
    ap.add_argument("--speak", default=None, metavar="FILE",
                    help="the sound headset: the host speaks this sound file (16-bit samples, one channel, "
                    "8,000 a second, at most five minutes) in the lobby, and every client must hear it; with "
                    "--map-seconds of 12 and the file's length and 2 more (no --actions), again in the map")
    ap.add_argument("--speakers", action="store_true",
                    help="with --speak: the last client has no headset, so its game plays the host's talk on the "
                    "speakers (in the lobby, and in the map when it talks there); the sound device's voice source "
                    "must play it, and the copy's whole sound output (speakers.wav) must follow the file")
    ap.add_argument("--host-sound", "--wave-devices", dest="host_sound", nargs="?", const="stand-in",
                    choices=("stand-in", "system"), default=None,
                    help="with --speak: every game copy plays its whole sound output, and its headset plays and "
                    "records, through the host's own sound calls (the wave calls on Windows, the sound server's "
                    "simple client library on a POSIX host), all of them from one library: the headset test's "
                    "stand-in (stand-in, the default; named in both settings), whose files judge the earpiece's "
                    "and the speakers' sound, or, with --windows, the system's own (system: Wine's, on the "
                    "kernel sound library's null device; nothing judged but the devices' lines)")
    ap.add_argument("--kill-edge", action="store_true",
                    help="with --actions 4: the host moves the fire's first vehicle to the edge of the kill volume "
                    "nearest to it, its left towards it, before the first cycle, so that the place rules must "
                    "refuse places in the volume (a check of those rules, not of play)")
    ap.add_argument("--late", action="store_true",
                    help="the last client joins when the others are in the game already (needs --clients 2 or 3)")
    ap.add_argument("--vanish", choices=("client", "host"), default=None,
                    help="after the frames in the map this machine (the last client, or the host) ends without "
                    "a word, and the others must play on without it")
    ap.add_argument("--lag", default=None, metavar="DELAY,JITTER,LOSS",
                    help="a worse link between the copies: every datagram is kept DELAY milliseconds and a "
                    "random part of JITTER more, and LOSS in a thousand are dropped, on every copy "
                    "(default: the host's own link)")
    ap.add_argument("--no-client-stick", action="store_true",
                    help="the client plugs no gamepad in")
    ap.add_argument("--no-end", action="store_true",
                    help="stop after the frames in the map: the host does not end the game")
    ap.add_argument("--one-game", action="store_true",
                    help="stop after the first game's end: no return to the lobby, no second game")
    ap.add_argument("--seconds", type=int, default=None,
                    help="how long the copies may run (default: %d, plus the map seconds past %d, "
                    "twice with the second game)" % (RUN_SECONDS, MAP_SECONDS))
    ap.add_argument("--no-sse-fixup", action="store_true",
                    help="leave out the fix-up of aligned SSE moves at addresses not on a 16-byte "
                    "boundary (README.md, stop 10): such a move then faults, as in the port's own runtime")
    ap.add_argument("--keep-drives", action="store_true",
                    help="keep each copy's writable drives (deleted by default)")
    ap.add_argument("--windows", action="store_true",
                    help="every copy a Windows program, linked from link.py's Windows build (--windows) and "
                         "run under Wine (system_link_test.py's build_windows_program)")
    ap.add_argument("--mixed", choices=("host", "client"), default=None,
                    help="Windows and POSIX copies in one game: 'host' runs the host and the menu copy as "
                         "Windows programs under Wine and every client as a POSIX one, 'client' the other "
                         "way round (both from one link.py build with --windows)")
    ap.add_argument("--windows-library", default="msvcrt", metavar="NAME",
                    help="with --windows: the C library DLL the program is linked against "
                         "(msvcrt, the default, or ucrtbase)")
    ap.add_argument("--link-arg", action="append", default=[], metavar="ARG",
                    help="an argument passed on to port/link.py (repeatable; write --link-arg=--flag=...)")
    ap.add_argument("--no-stand-in", action="store_true",
                    help="kept so that older command lines run: the test asks port/link.py for no stand-in "
                    "(the game source fills g_484b38 itself)")
    args = ap.parse_args()
    test_settings.own(os.path.join(ROOT, "build", "port", "online-root"), keep=("HALO2_PORT_XBE",))
    link_args = ([] if args.no_stand_in else [a for n in STAND_INS for a in ("--stand-in", n)]) + args.link_arg
    if args.map_seconds < 1:
        sys.exit("--map-seconds must be 1 or more")
    spoken = None
    if args.speak:
        if args.voice:
            sys.exit("--speak and --voice use different headsets; give one of them")
        spoken = speech_levels(args.speak)
        if not 10 <= len(spoken) <= SPEECH_BLOCKS_MOST:
            sys.exit("--speak needs a sound file of 0.2 to %d seconds at 8,000 samples a second"
                     % (SPEECH_BLOCKS_MOST // 50))
    if args.radio and (not args.voice or args.variant < 4 or args.actions):
        sys.exit("--radio needs --voice, a game of teams (--variant 4, 5 or 6) and no --actions")
    if args.radio:
        args.map = args.map or "tables"
    if args.mute and not args.voice:
        sys.exit("--mute needs --voice")
    if args.speakers and not args.speak:
        sys.exit("--speakers needs --speak FILE")
    if args.host_sound and (not args.speak or args.mixed):
        sys.exit("--host-sound needs --speak FILE, and every copy on one host (not --mixed)")
    if args.host_sound == "system" and not args.windows:
        sys.exit("--host-sound system needs --windows (Wine's wave calls on a null device; this machine's sound "
                 "server is never used)")
    if args.kill_edge and args.actions != 4:
        sys.exit("--kill-edge needs --actions 4")
    if args.late:
        if args.clients < 2 or args.voice or args.speak or args.no_end:
            sys.exit("--late needs --clients 2 or 3, and neither --voice, --speak nor --no-end")
    if args.vanish:
        # one game: its end is the end of the test
        args.one_game = True
    if args.seconds is None:
        games = 1 if args.no_end or args.one_game else 2
        args.seconds = RUN_SECONDS + games * max(0, args.map_seconds - MAP_SECONDS) + (games - 1) * 60
        if args.vanish:
            args.seconds += 120
        if args.late:
            args.seconds += 180
        if spoken:
            # the lobby lasts as long as the file
            args.seconds += len(spoken) // 50
        if args.mute:
            args.seconds += 30
    if not args.drive_d or not os.path.isdir(os.path.join(args.drive_d, "maps")):
        sys.exit("--drive-d (or HALO2_PORT_DRIVE_D) must name a folder with the game's maps/")
    if args.map is None:
        args.map = first_multiplayer_map(os.path.join(args.drive_d, "maps"))
        if args.map is None:
            sys.exit("no multiplayer map in %s/maps; name one with --map" % args.drive_d)
    link_test = load("online_system_link_test", os.path.join(HERE, "system_link_test.py"))
    env = dict(os.environ, LC_ALL="C", LANG="C")
    out = os.path.join(ROOT, "build", "port", args.tag)
    work = os.path.join(out, "system-link-game-mixed" if args.mixed else "system-link-game-windows" if args.windows
                        else "system-link-game")
    log = []

    def step(name, cmd, **kw):
        p = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, errors="replace", **kw)
        log.append("$ " + " ".join(cmd) + "\n" + p.stdout + p.stderr)
        print("%s: exit %d" % (name, p.returncode))
        return p

    def finish(status):
        os.makedirs(work, exist_ok=True)
        with open(os.path.join(work, "build.log"), "w") as f:
            f.write("\n".join(log))
        print("system link game test: %s" % ("pass" if status == 0 else "FAIL"))
        return status

    # with --mixed: the Windows program first (its link.py build is the
    # POSIX one too), then the POSIX program from the same build
    exe = posix_exe = None
    if args.mixed and os.path.exists(work):
        shutil.rmtree(work)
    if args.windows or args.mixed:
        exe = link_test.build_windows_program(args.tag, args.jobs, args.reuse, "system_link_game_test.cpp",
                                              os.path.join(work, "windows-build") if args.mixed else work, step,
                                              args.windows_library, link_args)
    if exe is not None and args.mixed:
        posix_exe = link_test.build_program(args.tag, args.jobs, True, "system_link_game_test.cpp",
                                            os.path.join(work, "posix-build"), step, link_args)
        if posix_exe is None:
            exe = None
    elif not args.windows and not args.mixed:
        exe = link_test.build_program(args.tag, args.jobs, args.reuse, "system_link_game_test.cpp", work, step,
                                      link_args)
    if exe is None:
        return finish(1)
    # --host-sound: the headset test's stand-in for the host's sound calls:
    # on Windows the wave calls' DLL, built by build_test.py for the same C
    # library as the program; on a POSIX host the sound server's simple
    # client library, built with the command build_test.py builds it with
    wave_library = None
    system_wave = args.host_sound == "system"
    if args.host_sound == "stand-in" and args.windows:
        p = step("build the wave stand-in (build_test.py --windows)",
                 [sys.executable, os.path.join(HERE, "build_test.py"), "--windows", "--windows-library",
                  args.windows_library, "--tag", args.tag + "-wave"])
        wave_library = os.path.join(ROOT, "build", "port", args.tag + "-wave", "windows", "port_test_wave.dll")
        if p.returncode or not os.path.exists(wave_library):
            print(p.stdout[-2000:] + p.stderr[-2000:])
            return finish(1)
    elif args.host_sound == "stand-in":
        build_test = load("online_build_test", os.path.join(HERE, "build_test.py"))
        folder = os.path.join(ROOT, "build", "port", args.tag + "-sound")
        os.makedirs(folder, exist_ok=True)
        wave_library = os.path.join(folder, "port_test_sound.so")
        p = step("build the sound server stand-in", build_test.RUNTIME_CC + [
            build_test.NATIVE_FLAG, "-fPIC", "-shared", os.path.join(HERE, build_test.SERVER_SOURCE),
            "-o", wave_library])
        if p.returncode or not os.path.exists(wave_library):
            print(p.stdout[-2000:] + p.stderr[-2000:])
            return finish(1)
    wine = no_randomisation = None
    if args.windows or args.mixed:
        wine, no_randomisation, why_not = link_test.wine_command()
        if not wine:
            print("built, not run under Wine: %s" % why_not)
            return finish(1)
    exchange = os.path.join(work, "exchange")
    os.makedirs(exchange)
    # one port base for the menu copy, then the host's, then each client's
    bases = []
    for _ in range(2 + args.clients):
        bases.append(link_test.free_base(bases))
    game_bases = bases[1:]
    roles = []
    if args.mode in ("all", "menu"):
        roles.append(("menu", ["menu", exchange], bases[0], None))
    if args.mode in ("all", "game"):
        direct = ["direct"] if args.way_in == "direct" else []

        def others(own):
            return ",".join(str(b) for b in game_bases if b != own)

        roles.append(("host", ["host", exchange, str(args.map_id), args.map] + direct,
                      game_bases[0], others(game_bases[0])))
        for k in range(args.clients):
            name = "client" if k == 0 else "client%d" % (k + 1)
            roles.append((name, ["client", exchange] + direct, game_bases[1 + k], others(game_bases[1 + k])))
    # --speakers: the last client has no headset
    speakers_copy = "client" if args.clients == 1 else "client%d" % args.clients
    procs = []
    for name, argv, base, others in roles:
        folder = os.path.join(work, name)
        os.makedirs(folder)
        run_env = dict(env, PORT_ONLINE_ADDRESS="127.0.0.1", PORT_ONLINE_PORT_BASE=str(base),
                       HALO2_PORT_ROOT=os.path.join(folder, "root"),
                       HALO2_PORT_DRIVE_D=os.path.abspath(args.drive_d))
        run_env.pop("PORT_ONLINE_BROADCAST", None)
        run_env.pop("PORT_ONLINE_LINK_BASES", None)
        # the host's gamepad is the test's own (plugged in once its map is
        # loaded): the runtime searches no input device and runs no script
        run_env["HALO2_PORT_GAMEPADS"] = "0"
        run_env.pop("HALO2_PORT_GAMEPAD_SCRIPT", None)
        run_env["PORT_TEST_MAP_SECONDS"] = str(args.map_seconds)
        run_env["PORT_TEST_VARIANT"] = str(args.variant)
        run_env["PORT_TEST_ACTIONS"] = str(args.actions)
        run_env["PORT_TEST_CLIENT_STICK"] = "0" if args.no_client_stick else "1"
        run_env["PORT_TEST_END_GAME"] = "0" if args.no_end else "1"
        run_env["PORT_TEST_SECOND_GAME"] = "0" if args.no_end or args.one_game else "1"
        run_env["PORT_TEST_SSE_FIXUP"] = "0" if args.no_sse_fixup else "1"
        run_env["PORT_TEST_VOICE"] = "1" if args.voice else "0"
        run_env["PORT_TEST_RADIO"] = "1" if args.radio else "0"
        run_env["PORT_TEST_MUTE"] = "1" if args.mute else "0"
        run_env.pop("PORT_ONLINE_HEADSET", None)
        run_env.pop("PORT_ONLINE_HEADSET_TALK", None)
        run_env.pop("PORT_ONLINE_LAG", None)
        if args.lag:
            run_env["PORT_ONLINE_LAG"] = args.lag
        if args.voice and name != "menu":
            run_env["PORT_ONLINE_HEADSET"] = "0"
        run_env.pop("PORT_ONLINE_HEADSET_MICROPHONE", None)
        run_env.pop("PORT_ONLINE_HEADSET_EARPIECE", None)
        run_env.pop("HALO2_PORT_SOUND_WAV", None)
        run_env.pop("PORT_TEST_SPEAKERS", None)
        for key in ("HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_SOUND_WINDOWS_LIBRARY", "HALO2_PORT_SOUND_PULSE_LIBRARY",
                    "PORT_ONLINE_HEADSET_LIBRARY",
                    "PORT_TEST_SERVER_SPOKEN", "PORT_TEST_SERVER_HEARD", "PORT_TEST_SERVER_PLAYED",
                    "PORT_TEST_SERVER_LOG", "ALSA_CONFIG_PATH", "WINEDLLOVERRIDES", "PULSE_SERVER"):
            run_env.pop(key, None)
        run_env["PORT_TEST_VANISH"] = {None: "0", "client": "1", "host": "2"}[args.vanish]
        run_env["PORT_TEST_LATE"] = "1" if args.late else "0"
        run_env["PORT_TEST_KILL_EDGE"] = "1" if args.kill_edge else "0"
        run_env["PORT_TEST_SPEAK"] = "0"
        if args.speak and name != "menu":
            run_env["PORT_TEST_SPEAK"] = str(20 * len(spoken) + 100)
            if name == "host":
                run_env["PORT_ONLINE_HEADSET_MICROPHONE"] = os.path.abspath(args.speak)
            elif args.speakers and name == speakers_copy:
                # no headset: the speakers, and the sound device's output
                run_env["PORT_TEST_SPEAKERS"] = "1"
                run_env["HALO2_PORT_SOUND_WAV"] = os.path.join(folder, "speakers.wav")
            else:
                run_env["PORT_ONLINE_HEADSET_EARPIECE"] = os.path.join(folder, "heard.wav")
        if system_wave and name != "menu":
            # the system's wave calls (Wine's) for both, on the kernel sound
            # library's null device: no other driver, no sound server, one
            # device that plays nothing; the library is named in neither
            # setting
            null_config = os.path.join(work, "null-device.conf")
            if not os.path.exists(null_config):
                with open(null_config, "w") as f:
                    f.write(NULL_DEVICE_CONFIG)
            run_env.update(HALO2_PORT_SOUND_OUTPUT="auto", ALSA_CONFIG_PATH=null_config, **WINE_NULL_DEVICE)
            run_env.pop("HALO2_PORT_SOUND_WAV", None)
            if name == "host" or not (args.speakers and name == speakers_copy):
                run_env["PORT_ONLINE_HEADSET_EARPIECE"] = "host"
            if name != "host" and not (args.speakers and name == speakers_copy):
                run_env["PORT_ONLINE_HEADSET_MICROPHONE"] = "host"
        if wave_library and name != "menu":
            # one library for the sound output and the headset (the same
            # name in both settings): the output plays to played.raw; an
            # earpiece to heard.raw; a client's microphone records an empty
            # file (silence); the host keeps the spoken file
            run_env.update(HALO2_PORT_SOUND_OUTPUT="windows" if args.windows else "pulse",
                           PORT_ONLINE_HEADSET_LIBRARY=wave_library,
                           PORT_TEST_SERVER_PLAYED=os.path.join(folder, "played.raw"),
                           PORT_TEST_SERVER_LOG=os.path.join(folder, "wave-devices.txt"),
                           PORT_TEST_SERVER_STACKS=os.path.join(folder, "thread-stacks.txt"))
            run_env["HALO2_PORT_SOUND_WINDOWS_LIBRARY" if args.windows else
                    "HALO2_PORT_SOUND_PULSE_LIBRARY"] = wave_library
            run_env.pop("HALO2_PORT_SOUND_WAV", None)
            if name == "host" or not (args.speakers and name == speakers_copy):
                run_env["PORT_ONLINE_HEADSET_EARPIECE"] = "host"
                run_env["PORT_TEST_SERVER_HEARD"] = os.path.join(folder, "heard.raw")
            if name != "host" and not (args.speakers and name == speakers_copy):
                open(os.path.join(folder, "quiet.raw"), "wb").close()
                run_env["PORT_ONLINE_HEADSET_MICROPHONE"] = "host"
                run_env["PORT_TEST_SERVER_SPOKEN"] = os.path.join(folder, "quiet.raw")
        run_env["PORT_TEST_MEMBERS"] = str(1 + args.clients)
        run_env["PORT_TEST_CLIENT"] = name[6:] or "1" if name.startswith("client") else "0"
        if others:
            run_env["PORT_ONLINE_LINK_BASES"] = others
        command = [exe] + argv
        extra = {}
        # --mixed: the named side on Windows (the menu copy with the host)
        on_windows = args.windows or (args.mixed is not None and
                                      (name.startswith("client") == (args.mixed == "client")))
        if args.mixed and not on_windows:
            command = [posix_exe] + argv
        if on_windows:
            # every path as the Windows program names it; the start-up's time
            # limit ends the copy (nothing here stops a Wine process)
            command = [wine, exe, argv[0], link_test.windows_path(argv[1])] + argv[2:]
            for key in ("HALO2_PORT_ROOT", "HALO2_PORT_DRIVE_D", "PORT_ONLINE_HEADSET_MICROPHONE",
                        "PORT_ONLINE_HEADSET_EARPIECE", "HALO2_PORT_SOUND_WAV", "HALO2_PORT_SOUND_WINDOWS_LIBRARY",
                        "PORT_ONLINE_HEADSET_LIBRARY", "PORT_TEST_SERVER_SPOKEN", "PORT_TEST_SERVER_HEARD",
                        "PORT_TEST_SERVER_PLAYED", "PORT_TEST_SERVER_LOG"):
                if key in run_env and run_env[key] != "host":
                    run_env[key] = link_test.windows_path(run_env[key])
            # the player's executable, when named as this machine names it
            if run_env.get("HALO2_PORT_XBE", "").startswith("/"):
                run_env["HALO2_PORT_XBE"] = link_test.windows_path(run_env["HALO2_PORT_XBE"])
            run_env.update(WINEDEBUG="-all", HALO2_PORT_WINDOWS_SECONDS=str(args.seconds))
            if system_wave and name != "menu":
                # Wine's line for each library it loads
                run_env["WINEDEBUG"] = "-all,+loaddll"
            extra["preexec_fn"] = no_randomisation
        output = open(os.path.join(folder, "output.txt"), "w")
        procs.append((name, base, output, folder, on_windows, subprocess.Popen(
            command, cwd=folder, env=run_env, stdout=output, stderr=subprocess.STDOUT,
            stdin=subprocess.DEVNULL, **extra)))
        log.append("run %s%s: base %d, link bases %s" % (name, " (Windows, under Wine)" if on_windows else "", base,
                                                         others or "none"))
    status = 0
    deadline = time.time() + args.seconds
    # the copies that had no physics start-up values, and those whose
    # image set link.py's stand-in (each copy prints a line for each)
    no_values, stood_in = [], []
    for name, base, output, folder, on_windows, proc in procs:
        if on_windows:
            code = link_test.wait_windows(proc, deadline + link_test.WINDOWS_GRACE_SECONDS - time.time())
        else:
            try:
                code = proc.wait(timeout=max(1, deadline - time.time()))
            except subprocess.TimeoutExpired:
                proc.terminate()
                try:
                    code = proc.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    code = proc.wait()
                code = "time limit (%s)" % code
        output.close()
        with open(os.path.join(folder, "output.txt"), errors="replace") as f:
            text = f.read().replace("\r", "")
        print("run %s (base %d%s): exit %s" % (name, base, ", Windows" if on_windows and args.mixed else "",
                                               link_test.describe_windows_status(code) if on_windows else code))
        print(text.strip()[-4000:])
        if NO_START_UP_VALUES in text:
            no_values.append(name)
        if STAND_IN_LINE in text:
            stood_in.append(name)
        own_exe = exe if on_windows or not args.mixed else posix_exe
        faults = symbolize(own_exe, text)
        if faults:
            with open(os.path.join(folder, "fault.txt"), "w") as f:
                f.write(faults)
            print(faults.strip()[:4000])
        fixups = symbolize_fixups(own_exe, text)
        if fixups:
            with open(os.path.join(folder, "fixups.txt"), "w") as f:
                f.write(fixups)
            places = [l for l in fixups.splitlines() if l.startswith("place ")]
            print("%s: aligned SSE moves made unaligned at %d places (fixups.txt)%s" % (
                name, len(places), "".join("\n  " + l[:160] for l in places[:8])))
        if code != 0:
            status = 1
        heard = os.path.join(folder, "heard.raw" if wave_library else "heard.wav")
        played = os.path.join(folder, "played.raw")
        output_rate = output_channels = None
        if wave_library and name != "menu":
            # the stand-in's list: the sound output's device and the
            # headset's, numbered in the process by the one copy's count
            devices, unread = wave_devices(os.path.join(folder, "wave-devices.txt"))
            numbers = sorted(devices)
            outputs = [n for n in numbers if devices[n]["kind"] == "playing" and devices[n]["channels"] == 2]
            earpieces = [n for n in numbers if devices[n]["kind"] == "playing" and devices[n]["rate"] == 8000 and
                         devices[n]["channels"] == 1]
            microphones = [n for n in numbers if devices[n]["kind"] == "recording"]
            headset = not (args.speakers and name == speakers_copy)
            problems = []
            if unread:
                problems.append("unread lines: " + " | ".join(unread[:3]))
            if numbers != list(range(1, len(numbers) + 1)) or any(devices[n]["opened"] != 1 for n in numbers):
                problems.append("the devices are not numbered once each from 1 in one count: %s" % numbers)
            if not outputs:
                problems.append("no sound output device")
            if headset and not earpieces:
                problems.append("no earpiece device")
            if headset and name != "host" and not microphones:
                problems.append("no microphone device")
            if not headset and (earpieces or microphones):
                problems.append("a headset device in the copy with no headset")
            if outputs:
                output_rate, output_channels = devices[outputs[0]]["rate"], devices[outputs[0]]["channels"]

            def told(n):
                d = devices[n]
                closed = ("closed, %.1f s taken, %d pauses" % (d["closed"][0] / (2.0 * d["channels"] * d["rate"]),
                                                               d["closed"][1])) if d["closed"] else "open at the end"
                return "%d %s %d/%d (%s)" % (n, d["kind"], d["rate"], d["channels"], closed)
            played_seconds = (os.path.getsize(played) / (4.0 * output_rate)) if output_rate and \
                os.path.exists(played) else 0.0
            print("%s: the host's sound devices from one library: %s; the sound output's file %.1f s%s" % (
                name, ", ".join(told(n) for n in numbers) or "none", played_seconds,
                (": FAIL (" + "; ".join(problems) + ")") if problems else ""))
            if problems:
                status = 1
            if not on_windows:
                # the threads behind those devices: the headset's
                # two are this folder's (voice_sound.c), and each must have the
                # runtime's alternate signal stack, so that a stack overflow on
                # it is reported. The sound output's is the sound device's own:
                # it was only told while it had none, and is
                # judged as well since the link gives every thread the port's
                # code starts that stack and the sound device's files ask for
                # it themselves (65,536 bytes in every copy)
                # (a device closed before its thread's first block has no line)
                stacks = thread_stacks(os.path.join(folder, "thread-stacks.txt"))
                ours = sorted(earpieces + microphones)
                bare = [n for n in ours if n in stacks and stacks[n] < THREAD_STACK_LEAST]
                unseen = bool(ours) and not any(n in stacks for n in ours)
                output_bare = [n for n in outputs if n in stacks and stacks[n] < THREAD_STACK_LEAST]

                def stack_told(n):
                    return "%d bytes" % stacks[n] if n in stacks else "no block"
                print("%s: the headset's threads' alternate signal stacks: %s%s%s" % (
                    name, ", ".join("%d %s %s" % (n, devices[n]["kind"], stack_told(n)) for n in ours) or
                    "no headset device",
                    "; the sound output's thread: %s" % ", ".join(stack_told(n) for n in outputs) if outputs else "",
                    ": FAIL (a headset thread with none)" if bare else
                    ": FAIL (no headset thread's line)" if unseen else
                    ": FAIL (the sound output's thread with none)" if output_bare else ""))
                if bare or unseen or output_bare:
                    status = 1
        if system_wave and name != "menu":
            # nothing to hear: the copy's own lines on its devices, and
            # Wine's line for each library it loaded
            lines = [l.strip() for l in text.splitlines() if l.startswith(("sound:", "voice:"))]
            bad = [l for l in lines if any(w in l for w in SYSTEM_WAVE_FAILURES)]
            dropped = [l for l in lines if re.match(r"sound: windows output: \d+ underruns, \d+ frames dropped$", l)
                       and not l.endswith(" 0 frames dropped")]
            chose = "sound: auto output: windows" in lines
            loads = dict((n, 0) for n in SYSTEM_WAVE_LIBRARIES)
            for line in text.splitlines():
                m = WINE_LOADED.search(line)
                # the path as Wine writes it, its backslashes doubled
                library = m.group(1).replace("\\", "/").split("/")[-1].lower() if m else None
                if library in loads:
                    loads[library] += 1
            problems = (["a device that could not open or stopped"] if bad else []) + \
                (["frames dropped"] if dropped else []) + \
                ([] if chose else ["auto did not choose windows"]) + \
                ["%s loaded %d times" % (n, c) for n, c in sorted(loads.items()) if c != 1]
            print("%s: the system's wave calls: %s; loaded once each: %s%s" % (
                name, " | ".join(lines) or "no line from the sound output or the headset",
                ", ".join("%s %d" % (n, loads[n]) for n in SYSTEM_WAVE_LIBRARIES),
                (": FAIL (" + "; ".join(problems) + ")") if problems else ""))
            if problems:
                status = 1
        if system_wave and args.speak and name.startswith("client"):
            print("%s: the earpiece and the speakers play on the null device: not judged" % name)
        elif args.speak and args.speakers and name == speakers_copy:
            output_wav = played if wave_library else os.path.join(folder, "speakers.wav")
            if wave_library:
                levels = raw_output_levels(output_wav, output_rate, output_channels) if output_rate and \
                    os.path.exists(output_wav) else []
            else:
                levels = output_levels(output_wav) if os.path.exists(output_wav) else []
            alike, place = speech_heard(spoken, levels) if levels else (0.0, 0)
            parts = speech_heard_in_parts(spoken, levels, place) if levels and len(spoken) >= 2 * SPEECH_PART else []
            if parts:
                # a long file: judged in its parts, as an earpiece's is
                whole, alike = alike, sum(p[0] for p in parts) / len(parts)
                print("%s: %s (the copy's whole sound output, %.1f s) follows the spoken file at %.2f of 1 in "
                      "its %d parts of ten seconds (the worst at %.2f; they sit %+d to %+d ms from the whole's place), "
                      "and at %.2f as a whole, from %d ms on%s"
                      % (name, os.path.basename(output_wav), len(levels) / 50.0, alike, len(parts), min(p[0] for p in parts),
                         min(p[1] for p in parts), max(p[1] for p in parts), whole, place,
                         "" if alike >= SPEAKERS_ALIKE else ": FAIL"))
            else:
                print("%s: %s (the copy's whole sound output, %.1f s) follows the spoken file at %.2f of 1, "
                      "from %d ms on%s" % (name, os.path.basename(output_wav), len(levels) / 50.0, alike, place,
                                           "" if alike >= SPEAKERS_ALIKE else ": FAIL"))
            if alike < SPEAKERS_ALIKE:
                status = 1
            if not args.keep_drives and os.path.exists(output_wav):
                os.remove(output_wav)
        elif args.speak and name.startswith("client"):
            levels = speech_levels(heard, 0 if wave_library else 44) if os.path.exists(heard) else []
            alike, place = speech_heard(spoken, levels) if levels else (0.0, 0)
            parts = speech_heard_in_parts(spoken, levels, place) if len(spoken) >= 2 * SPEECH_PART else []
            if parts:
                # a long file: the parts decide, and the whole is printed beside them
                whole, alike = alike, sum(p[0] for p in parts) / len(parts)
                print("%s: %s follows the spoken file at %.2f of 1 in its %d parts of ten seconds (the worst "
                      "at %.2f; they sit %+d to %+d ms from the whole's place), and at %.2f as a whole, from %d ms on%s"
                      % (name, os.path.basename(heard), alike, len(parts), min(p[0] for p in parts), min(p[1] for p in parts),
                         max(p[1] for p in parts), whole, place, "" if alike >= SPEECH_ALIKE else ": FAIL"))
            else:
                print("%s: %s follows the spoken file at %.2f of 1, from %d ms on%s" % (
                    name, os.path.basename(heard), alike, place, "" if alike >= SPEECH_ALIKE else ": FAIL"))
            if alike < SPEECH_ALIKE:
                status = 1
            if not args.keep_drives and os.path.exists(heard):
                os.remove(heard)
        # the stand-in's sound files and its empty microphone file
        if wave_library and not args.keep_drives:
            for leftover in ("played.raw", "heard.raw", "quiet.raw"):
                if os.path.exists(os.path.join(folder, leftover)):
                    os.remove(os.path.join(folder, leftover))
        # the copy's caches, saves, preferences and fonts: not kept
        if not args.keep_drives:
            shutil.rmtree(os.path.join(folder, "root"), ignore_errors=True)
    # why a copy may have stopped on the map's first tick
    if no_values:
        print("note: %s had no physics start-up values: name the player's executable in HALO2_PORT_XBE (read in "
              "place); without them the game source as it is stops on the map's first tick (stop 6)"
              % ", ".join(no_values))
    if STAND_INS and not args.no_stand_in and len(stood_in) < len(procs):
        print("note: %s set no stand-in for %s: the image was linked without it (an earlier link, with --reuse?), "
              "and the game source as it is stops on the map's first tick (stop 5): link again" % (
                  ", ".join(n for n, *_ in procs if n not in stood_in), ", ".join(STAND_INS)))
    return finish(status)


if __name__ == "__main__":
    sys.exit(main())
