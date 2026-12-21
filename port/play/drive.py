# port/play/drive.py: a driver that walks the player's unit through a level
# by pushes of the move stick, appended to a run's followed gamepad script
# (port/runtime's HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW), from what each of
# port/link.py's samples reads of the running game (its --watch places and
# its script threads). run.py --drive puts it beside a run through
# drive_link.py; test.py walks it through a made-up world with no game.
#
# It knows two levels by their trigger volume counts (port/play/README.md,
# rounds 393 to 402): the second campaign level (7 volumes), where it may
# step into the device test's box (volume 5) in place of the kept script's
# last legs to it and then hand the rest of the script back; and the next
# level (more than 40 volumes), where it counts the waits script 337 makes
# while the kept script's own steps run, then walks into the volumes it
# waits for in turn: a straight walk at a box's middle, the ways found
# before given as places, then a search over a grid of cells in which a
# step that does not arrive shuts that edge. Python 3, standard library
# only; it writes places, distances, ticks and counts to its log, nothing
# of the game's data.

import heapq
import math
import re
import struct

# The reads, as port/link.py --watch places (link.py's own form: NAME=
# names a value later places use, ->OFF follows a pointer, :floatN and :N
# read N floats or an N-byte integer).
UNIT = "g_4e0300->0x44->8+[unit&0xffff]*12->"       # the first player's unit (the objects' pool)
DEVICE = "g_4e0300->0x44->8+[d467&0xffff]*12->"    # the next level's device 467
PLACE, FACING, VITALITY = UNIT + "0x64:float3", UNIT + "0x18c:float3", UNIT + "0xe4:float4"
VOLUMES = "g_4e0350->0x108"                         # the scenario's trigger volume count
DEVICE_VALUE = DEVICE + "0x140:float2"
VOLUME_COUNT_WATCHED = 48
BOX_FIELDS = (0xc, 0x18, 0x24, 0x30)                # forward, up, corner, extent (0x44 bytes a volume)
# script globals (the pool's 8-byte entries from 0x20ec: 0x20ec + 8 N), by number
GLOBALS = {21: 0x2194, 24: 0x21ac, 19: 0x2184, 37: 0x2214, 33: 0x21f4, 35: 0x2204, 36: 0x220c}
STRUCTURE = "g_4686c4:2"                            # the structure's index (script function 510's)
FLAGS = {28: "g_4e0350->0x1e4->0x644:float3", 29: "g_4e0350->0x1e4->0x67c:float3"}   # cutscene flags
SWITCHES = "g_4e0350->0x130"                        # the structure switch records' count (0xe bytes each)
SWITCH_RECORDS = 12


# the campaign's difficulty (the game options' short at +0x132: 0 easy to 3 legendary)
DIFFICULTY = "g_4e6948->0x132:2"
# devices by their object name (the scenario's names, 4-byte object handles from g_4de2d0): the ones the
# next level's scripts power or move between volume 7 and the structure switch (script 338 powers 417 once
# the player has been in volumes 9 and 10; round 403), with their place, position and power (the device's
# +0x134 and +0x140, src/devices.cpp)
DEVICES_WATCHED = tuple(range(408, 419)) + (439, 440, 445, 446, 464, 465, 470, 471)


def device_specs(n):
    obj = "g_4e0300->0x44->8+[dv%d&0xffff]*12->" % n
    return ["dv%d=g_4de2d0->0x%x" % (n, 4 * n), obj + "0x64:float3", obj + "0x134:float", obj + "0x140:float"]


# the actors (the game's pool g_4f55f0, 0x888 bytes a record, include/squads.h): for each of the first
# ACTORS_WATCHED records its first word (nonzero while the record is in use), its unit (+0x18), its squad
# (+0x30), and that unit's place and team (+0x138, include/slot_handler.h); the player's own team beside them
ACTORS_WATCHED = 32
TEAM = UNIT + "0x138:2"


def actor_specs(i):
    obj = "g_4e0300->0x44->8+[ac%d&0xffff]*12->" % i
    return ["g_4f55f0->0x44->0x%x:2" % (0x888 * i), "ac%d=g_4f55f0->0x44->0x%x" % (i, 0x888 * i + 0x18),
            "g_4f55f0->0x44->0x%x" % (0x888 * i + 0x30), obj + "0x64:float3", obj + "0x138:2"]


def box_spec(n, field):
    return "g_4e0350->0x10c->0x%x:float3" % (0x44 * n + field)


def global_spec(n):
    return "g_4f9380->0x44->0x%x:2" % GLOBALS[n]


def switch_spec(i):
    return "g_4e0350->0x134->0x%x:6" % (0xe * i)


WATCHES = (["unit=g_4e8c24->0x44->0x2c", PLACE, FACING, UNIT + "0x30:float3", VOLUMES,
            "d467=g_4de2d0->0x74c", DEVICE_VALUE, DEVICE + "0x64:float3", "g_4e0328->0x44->0x718", "g_54e880"]
           + [box_spec(n, f) for n in range(VOLUME_COUNT_WATCHED) for f in BOX_FIELDS]
           + [VITALITY, STRUCTURE] + [global_spec(n) for n in sorted(GLOBALS)]
           + [FLAGS[k] for k in sorted(FLAGS)] + ["g_4e0350->0x1e0", SWITCHES]
           + [switch_spec(i) for i in range(SWITCH_RECORDS)] + [DIFFICULTY]
           + [w for n in DEVICES_WATCHED for w in device_specs(n)]
           + [TEAM] + [w for i in range(ACTORS_WATCHED) for w in actor_specs(i)])

SPEED = 0.066            # a free walk's distance a tick at full deflection
WATCHED_SCRIPTS = (334, 337, 338, 341, 344, 346, 349, 366, 369, 387)
# the next level's waits, in script 337's order (after volume 8 it waits for the structure's index to equal
# 2, which the game's players' update sets for a unit inside structure switch record 0's volume: volume 0),
# with script 338's between: after volume 8 (or 9) it waits for volume 9, then volume 10, and only then
# powers device 417 and waits for the structure (round 403); then after the switch (script 387 lets device
# 418, a machine on the east side of volume 0's north end, work, and wakes scripts 341 and 344) script
# 341's later wait, volume 45 east of that machine, script 344's first, volume 16, and script 387's own:
# the structure 0 again (structure switch record 1: volume 2 in structure 2) and then structure 3 (record
# 2: volume 4). Between those two (round 404) the scripts woken at structure 0 wait in turn: script 346
# for volume 43 (the floor past volume 2; it then sets global 24) and volume 42 (a landing 1.0 above that
# floor), speaks its lines and unlocks devices 445 and 446; script 349 for volume 17 (2.5 above the floor),
# volume 41, then a squad's strength or volume 40, volume 39, a group's count or volume 18, volume 18, and
# the structure 3; script 366 for volume 18, volume 24, a group's count or volume 19, that count at 0,
# volume 20 and volume 35; script 369 for volume 32 (it then shuts device 440 behind the player and opens
# device 439), volume 34 and a squad's strength or volume 35. By their places the way runs 18, 24, 19, 20,
# 32, 34, 35 and then volume 4 (no run has been past volume 43 yet)
# Volume 15 (round 404) is script 341's first wait: a box inside volume 0's, 0.2 to 0.4 smaller on each
# side. Three of round 404's runs stood in volume 0 outside it (0.2 to 0.7 south of its edge): script 341
# never began its waves, and its wait for one volume read as its later wait for volume 16. So the unit now
# walks on into volume 15 and stands there until script 341 has left that wait.
GOALS = (27, 28, "device", 12, 13, 7, 8, 9, 10, 0, 15, 45, 16, 46, 2, 43, 42, 17, 41, 40, 39, 18, 24, 19, 20,
         32, 34, 35, 4, "end")
DWELL = {27: 120, 28: 30, 12: 90, 13: 12, 7: 30, 8: 30, 9: 5, 10: 5, 0: 300, 15: 5, 45: 5, 16: 5, 46: 5, 2: 30,
         43: 5, 42: 5, 17: 5, 41: 5, 40: 5, 39: 5, 18: 5, 24: 5, 19: 5, 20: 5, 32: 5, 34: 5, 35: 5, 4: 30}
# The ways found before (round 401's runs b, d, i and j), as places of the next level's start frame (x
# forward, y left from the play's start) to push at in turn: a push that arrives within 0.45 takes the next,
# three pushes in a row that move under 0.3 give the way up for the search.
HINTS = {
    12: [(12.9, 9.0), (15.8, 9.0), (15.8, 9.85), (19.2, 9.85)],
    13: [(22.4, 4.6), (23.35, 1.5), (23.2, 0.05), (23.86, 0.15), (24.97, 2.33), (26.2, 0.7), (27.25, 0.2)],
    # (the last four places are on the stair, which climbs south along x 18.3 from the floor 4.0 below the
    # start and turns back north to the landing 2.0 below it: their heights, since round 404, send a unit
    # that walked them on the floor beside the stair back to the way's nearest floor place; round 404's
    # runs c, d and e walked the whole way at the floor's height and then searched under the box. The
    # place at (17.35, -0.82) is the west side of the stair's half-way landing: from the landing's east
    # side, 18.6 or more, a straight push at the next place went back down the first flight)
    7: [(26.9, -2.6), (24.0, -2.9), (21.5, -3.4), (19.9, -2.9), (18.4, -2.6), (18.4, 0.1), (17.3, 0.5),
        (17.3, 2.2), (18.3, 3.4), (18.3, 1.4, -3.57), (18.3, -0.85, -3.0), (17.35, -0.82, -3.0),
        (17.2, 0.9, -2.4), (17.0, 2.1, -2.0)],
    # from volume 8 down to the low room (lane 6's round 342 way 0, which runs into volume 9's box from
    # (16.9, -4.36): a straight walk at volume 9's middle meets a wall)
    9: [(9.20, 0.04), (11.62, -1.28), (12.60, -1.85), (14.30, -2.70), (16.90, -4.36), (17.40, -6.20)],
    # from the low room's north end (where a straight walk from volume 8 stops, (17.38, -6.20)) south along
    # its floor into volume 10 (round 402's run m and lane 6's round 342 way 0)
    10: [(17.10, -7.90), (18.10, -9.00), (17.95, -10.15), (16.80, -10.50), (16.80, -12.06), (16.40, -13.30)],
    # from volume 10 round the south end and east into the room that holds volume 0 (round 402's run m's
    # search), then east along its south side and north along x 25 into the box (round 403's run d, the
    # first in: north of (23.1, -16.2) a push moves nothing)
    # (since round 404 it begins with the low room's own places, volume 10's way, so that a unit put back
    # in the room's north end by a retreat takes the way up at a place it can walk to)
    0: [(17.10, -7.90), (18.10, -9.00), (17.95, -10.15), (16.80, -10.50), (16.80, -12.06), (16.40, -13.30),
        (16.0, -14.8), (15.97, -16.11), (16.94, -16.33), (17.76, -17.21), (19.28, -17.04), (20.49, -17.40),
        (22.35, -17.40), (23.05, -17.65), (25.00, -17.63), (25.00, -16.26), (25.00, -14.93), (25.00, -13.47)],
    # from volume 0 up a ramp south along x 24 (from the floor, 4.0 below the start, to a walk 3.0 below it
    # over the floor), east, up a second ramp north along x 25.7 to a landing 2.0 below the start beside
    # device 418, the door there (it opens while the unit stands beside it, in about 30 ticks), and east
    # through it and on east to volume 45's west end (round 403's run c, the first through; past the door
    # the floor falls to 4.2 below the start); a third number is the place's height, which the unit's must
    # be within 0.6 of (the landing and the walks are over the room's floor)
    45: [(23.83, -10.48, -4.0), (24.00, -11.28, -3.78), (24.27, -12.49, -3.16), (25.02, -12.53, -3.06),
         (25.38, -13.12, -3.0), (25.77, -11.73, -2.39), (25.58, -10.87, -2.0), (26.62, -9.96, -2.0),
         (28.35, -9.92), (30.51, -9.06), (33.01, -8.61), (34.45, -8.15), (35.70, -9.15), (37.20, -9.17)],
    # from volume 45's west end south along x 38, west through a dip in the floor, on west along y -23.6,
    # south at x 28.5 and back east along y -28.4 into the box (the searches of round 403's runs a, b and
    # c, which took 320 to 480 seconds each; a way since round 404)
    16: [(38.4, -17.0), (38.0, -20.8), (35.2, -21.1), (34.5, -22.0), (34.3, -23.4), (33.2, -23.67),
         (31.7, -24.0), (30.0, -23.6), (28.4, -23.55), (28.5, -25.4), (29.3, -25.6), (29.2, -28.4),
         (30.6, -28.3), (32.1, -28.5), (33.6, -28.5), (34.6, -28.4)],
    # from volume 46's room west, down to a floor 6.5 below the start, through device 416, the door at
    # (32.62, -39.02) that script 344 unlocks after its last wave and spoken lines, and west along y -39 into
    # volume 2 (round 403's run e's search, the first in: the structure's index 2 to 0). The ramp down
    # begins at (38.52, -37.73) and is reached from the east along y -37.7 only: round 404's run f came to
    # the sunken walk south of it, at (39.6, -41.1), and pushed at a wall there, so the way begins (since
    # round 404) with that walk's places and the room's east side, north to y -37.7; the ramp's and the
    # lower floor's places have their heights, for the room's floor goes on over the door
    2: [(36.9, -42.3), (38.75, -42.1), (41.1, -42.9), (43.4, -42.4), (44.7, -41.3), (44.5, -39.8),
        (43.9, -39.5), (43.8, -37.7), (38.52, -37.73, -4.3), (33.06, -38.65, -6.3), (32.45, -38.88, -6.5),
        (30.51, -38.96, -6.5), (29.13, -39.27, -6.5), (27.81, -39.56, -6.5), (26.36, -39.88, -6.5),
        (24.97, -40.19, -6.5)],
}
# The second level's way from the console to the lift (trigger volume 0), as places of its start frame:
# round 401's run t, which rode the lift: back off the console, left round its end, forward to the wall right
# of the doorway, left along it and through the doorway into volume 0.
HINTS2 = {0: [(0.32, -5.29), (0.26, -4.92), (0.63, -4.76), (0.68, -4.55), (0.90, -4.36), (1.42, -4.35),
              (2.17, -4.35), (2.89, -4.25), (2.88, -3.97), (2.87, -3.58), (2.99, -3.31), (3.56, -2.73),
              (4.47, -1.75)],
          # from the lift's top back onto the level above into volume 3 (x 0 to 1.74, y -1.03 to -4.48), along
          # the line the second character takes (y -2.6 to -2.9, round 398)
          3: [(4.4, -2.75), (2.5, -2.75), (0.9, -2.75)]}
DEFAULTS = {
    "cell": 1.0,            # the search's cell
    "reach": 40,            # cells each way from the search's first
    "start_tick": 200,      # with no fixed next-level steps: the first tick the driver walks at
    "hints": 1,             # walk HINTS first
    "fire": 0,              # hold the trigger on the low platform before volume 13 (1; off since round 403: it
                            # changed nothing at the door, and the weapon's climb left the view 34 degrees up)
    "stand13": (18.8, 9.9),  # the stand on the ramp (inside volume 12) until the door is clear
    "hold13_max": 3000,     # ticks after global 21 the stand waits at most for global 37 to clear
    "avoid": ((20.7, -13.9, 2.5),),   # (x, y, radius) of the start frame the search keeps out of
    "shield_low": 0.45,     # under this the unit goes back along its trail to where its shield was full
    "retreat_min": 4.0,     # at least this far back along the trail
    "level2": 1,            # step into the second level's device box at the script's hand-over
    "ways": "",             # a way file in port/winplay's form (its ways/level-way.txt): its ways replace HINTS
    "hold2_max": 1500,      # ticks after goal 46 the walk at volume 2 waits at most for script 344's last lines
    "hold17_max": 400,      # ticks after goal 42 the walk at volume 17 waits at most for devices 445 and 446
    "restore_full": 600,    # ticks a restored state stands at most until its shield is full
    "restore_stand": 300,   # ticks it stands more for each earlier set back to the same save (at most five)
    "fight": 1,             # turn the view at the nearest enemy actor and hold the trigger (where actors are read)
    "friends": "2",         # teams beside the player's own that are no enemies (the next level's script allies
                            # team 2 with the player's team 1: its script function 309)
    "fight_range": 9.0,     # an enemy this near is fought once the shield has been hit,
    "fight_near": 4.0,      # an enemy this near begins a fight with no hit (2.5 until run f's end inside volume 2)
    "fight_max": 450,       # ticks a fight lasts at most; then fight_rest ticks of the walk before the next
    "fight_rest": 200,
    "pace_low": 2.5,        # under this many ticks a second over 20 seconds the view is turned away
}


def read_ways(path):
    """A way file in port/winplay's form (lane 6's round 342 ways/level-way.txt): its `way N` lines, places
    as x y z in threes in the same start frame as port/play's (x forward, y left from the play's start),
    joined in the file's order for each volume N, and its `avoid N x y radius` lines; its other lines (the
    level, the start, the stand and the hold) are left alone. Returns ({volume: [(x, y)...]}, [(x, y, r)])."""
    ways, avoid = {}, []
    with open(path) as f:
        for number, raw in enumerate(f, 1):
            w = raw.split("#")[0].split()
            if not w or w[0] not in ("way", "avoid"):
                continue
            try:
                nums = [float(x) for x in w[2:]]
                n = int(w[1])
            except (ValueError, IndexError):
                raise ValueError("%s line %d: not a way or an avoid line" % (path, number))
            if w[0] == "way":
                if not nums or len(nums) % 3:
                    raise ValueError("%s line %d: a way's places are x y z in threes" % (path, number))
                ways.setdefault(n, []).extend((nums[i], nums[i + 1]) for i in range(0, len(nums), 3))
            elif len(nums) == 3:
                avoid.append(tuple(nums))
            else:
                raise ValueError("%s line %d: an avoid line is: avoid N x y radius" % (path, number))
    return ways, avoid


def parse_opts(words):
    """--drive-opt NAME=VALUE words over DEFAULTS; a tuple option takes numbers split by commas (and pairs
    or triples split by slashes for avoid)."""
    opts = dict(DEFAULTS)
    for w in words or ():
        name, eq, value = w.partition("=")
        if not eq or name not in DEFAULTS:
            raise ValueError("not a driver option: %r (options: %s)" % (w, ", ".join(sorted(DEFAULTS))))
        old = DEFAULTS[name]
        if name == "friends":
            opts[name] = ",".join(str(int(x)) for x in value.split(",") if x.strip())
        elif isinstance(old, str):
            opts[name] = value
            if value:
                read_ways(value)            # (a file that cannot be read is refused before the run)
        elif name == "avoid":
            opts[name] = tuple(tuple(float(x) for x in part.split(",")) for part in value.split("/") if part)
            if any(len(a) != 3 for a in opts[name]):
                raise ValueError("avoid takes x,y,radius places split by /")
        elif isinstance(old, tuple):
            opts[name] = tuple(float(x) for x in value.split(","))
            if len(opts[name]) != len(old):
                raise ValueError("%s takes %d numbers" % (name, len(old)))
        elif isinstance(old, float):
            opts[name] = float(value)
        else:
            opts[name] = int(value)
    return opts


# ---- the game's reads as numbers

def f3(v):
    return struct.unpack("<3f", v) if isinstance(v, (bytes, bytearray)) and len(v) == 12 else None


def f4(v):
    return struct.unpack("<4f", v) if isinstance(v, (bytes, bytearray)) and len(v) == 16 else None


def box(reads, n):
    """Trigger volume n as (forward, left, up, corner, extent), or None when unread or not a box."""
    got = []
    for off in BOX_FIELDS:
        v = f3(reads.get(box_spec(n, off)))
        if v is None or any(math.isnan(x) or abs(x) > 1e6 for x in v):
            return None
        got.append(v)
    vf, vu, vp, ve = got
    if abs(math.sqrt(sum(x * x for x in vf)) - 1.0) > 0.05:
        return None
    vl = (vu[1] * vf[2] - vu[2] * vf[1], vu[2] * vf[0] - vu[0] * vf[2], vu[0] * vf[1] - vu[1] * vf[0])
    return vf, vl, vu, vp, ve


def local(p, b):
    vf, vl, vu, vp, ve = b
    d = [p[i] - vp[i] for i in range(3)]
    return [sum(d[i] * ax[i] for i in range(3)) for ax in (vf, vl, vu)]


def inside(p, b):
    loc = local(p, b)
    return all(0.0 <= loc[k] <= b[4][k] for k in range(3))


def centre(b):
    vf, vl, vu, vp, ve = b
    return tuple(vp[i] + vf[i] * ve[0] / 2 + vl[i] * ve[1] / 2 + vu[i] * ve[2] / 2 for i in range(3))


def dxy(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def step_ticks(text):
    """The script lines' ticks after the last line timed in seconds from the input's start (an absolute
    time with no unit), as (that line's seconds, ticks after it, whether every later line is in ticks)."""
    secs, ticks, plain = None, 0, True
    for raw in text.split("\n"):
        l = raw.split("#")[0].strip()
        if not l:
            continue
        w = l.split()[0]
        if re.match(r"^\d+(\.\d+)?$", w):
            secs, ticks, plain = float(w), 0, True
        elif re.match(r"^\+\d+t$", w):
            ticks += int(w[1:-1])
        elif secs is not None:
            plain = False
    return secs, ticks, plain


def level5_ticks(text):
    """The ticks the script's own next-level steps take from its `level5 mark` line, or None without one."""
    total, on = 0, False
    for raw in text.split("\n"):
        l = raw.split("#")[0].strip()
        if l.startswith("level5"):
            on, total = True, 0
            continue
        m = re.match(r"^\+(\d+)t\s", l)
        if on and m:
            total += int(m.group(1))
    return total if on else None


class Driver:
    """One run's driver. send(lines) appends lines to the run's followed script; script() gives its text
    so far; log(text) writes a line to the driver's log; held is the kept script's lines after its hand-over
    (run.py's cut), appended once the driver has done its part in the second level, or at once when it
    cannot."""

    def __init__(self, send, script, log, held=None, opts=None):
        self.send_lines, self.script, self.write = send, script, log
        self.held = list(held or [])
        self.made_line = None     # the followed script's last line the runtime has made (drive_link.py)
        self.o = dict(DEFAULTS)
        self.o.update(opts or {})
        self.s = {}
        self.sent = 0
        self.hints = dict(HINTS)
        if self.o.get("ways"):
            ways, avoid = read_ways(self.o["ways"])
            self.hints.update(ways)
            self.o["avoid"] = tuple(self.o["avoid"]) + tuple(a for a in avoid if a not in self.o["avoid"])

    # ---- small helpers

    def log(self, text):
        self.write("drive: " + text + "\n")

    def send(self, lines):
        self.send_lines(lines)
        self.sent += len(lines)

    def frame(self, p):
        o, fa = self.s["origin"], self.s["fa"]
        dx, dy = p[0] - o[0], p[1] - o[1]
        return (dx * math.cos(-fa) - dy * math.sin(-fa), dx * math.sin(-fa) + dy * math.cos(-fa), p[2] - o[2])

    def unframe(self, q):
        o, fa = self.s["origin"], self.s["fa"]
        return (o[0] + q[0] * math.cos(fa) - q[1] * math.sin(fa), o[1] + q[0] * math.sin(fa) + q[1] * math.cos(fa))

    def nearest_point(self, wps, pos):
        """The index of the way's place nearest pos, a place's height (its third number, if any) counting 4
        times its distance from the unit's."""
        return min(range(len(wps)), key=lambda k: dxy(pos, self.unframe(wps[k])) + (
            4.0 * abs(self.frame(pos)[2] - wps[k][2]) if len(wps[k]) > 2 else 0.0))

    def where(self, p):
        return "(%+.2f %+.2f z%+.2f)" % self.frame(p) if "origin" in self.s else "(world %.2f %.2f %.2f)" % p

    def push(self, pos, fw, target, ticks, tick, why):
        """One push of the move stick from pos toward target (world), ticks long."""
        dx, dy = target[0] - pos[0], target[1] - pos[1]
        n = math.hypot(dx, dy)
        if n < 1e-6:
            return False
        dx, dy = dx / n, dy / n
        fn = math.hypot(fw[0], fw[1]) or 1.0
        fx, fy = fw[0] / fn, fw[1] / fn
        sy = dx * fx + dy * fy                 # forward part
        sx = -(dx * -fy + dy * fx)             # right part (left is the forward turned a quarter)
        self.send(["+0 stick left %.3f %.3f" % (sx, sy), "+%dt stick left 0 0" % ticks])
        self.s["pending"] = {"t0": tick, "n": ticks, "from": pos, "target": target, "why": why}
        return True

    # ---- the search

    def cell_of(self, search, p):
        a, c = search["anchor"], self.o["cell"]
        return (int(math.floor((p[0] - a[0]) / c + 0.5)), int(math.floor((p[1] - a[1]) / c + 0.5)))

    def cell_mid(self, search, cell):
        a, c = search["anchor"], self.o["cell"]
        return (a[0] + cell[0] * c, a[1] + cell[1] * c)

    @staticmethod
    def floor_of(search, p):
        return int(math.floor((p[2] - search["anchor"][2]) / 1.0 + 0.5))

    def new_search(self, pos):
        search = {"anchor": pos, "shut": {}, "fails": {}, "visited": {}, "notgoal": set(), "forgot": 0,
                  "steps": 0, "failed": 0, "tries": {}, "avoid": set()}
        if "origin" in self.s:
            r = self.o["reach"]
            for ax, ay, rad in self.o["avoid"]:
                w = self.unframe((ax, ay))
                for ix in range(-r, r + 1):
                    for iy in range(-r, r + 1):
                        if dxy(self.cell_mid(search, (ix, iy)), w) <= rad:
                            search["avoid"].add((ix, iy))
        return search

    def goal_cells(self, search, b, z):
        """The cells whose middle is inside the box's footprint (by 0.5, or a quarter of its extent if less)."""
        ve = b[4]
        mx, my = min(0.5, ve[0] / 4), min(0.5, ve[1] / 4)
        got = set()
        c0 = self.cell_of(search, centre(b))
        r = int((ve[0] + ve[1]) / self.o["cell"]) + 2
        for ix in range(c0[0] - r, c0[0] + r + 1):
            for iy in range(c0[1] - r, c0[1] + r + 1):
                if abs(ix) > self.o["reach"] or abs(iy) > self.o["reach"]:
                    continue
                m = self.cell_mid(search, (ix, iy))
                loc = local((m[0], m[1], z), b)
                if mx <= loc[0] <= ve[0] - mx and my <= loc[1] <= ve[1] - my:
                    got.add((ix, iy))
        return got

    @staticmethod
    def solid(search, fl, c):
        if (c, fl) in search["visited"]:
            return False
        return search["fails"].get((c, fl), 0) >= 3

    def plan(self, search, fl, start, goals, explore_to=None):
        """Dijkstra over the cells not found shut on this floor (nor in an avoided place): the first step
        toward the nearest goal cell, or (with explore_to) toward the cell not stood in yet that is cheapest
        to reach and nearest that point."""
        shut = search["shut"].setdefault(fl, set())
        dist, prev, heap, best = {start: 0.0}, {}, [(0.0, start)], None
        reach = self.o["reach"]
        while heap:
            d, c = heapq.heappop(heap)
            if d > dist.get(c, 1e18):
                continue
            if explore_to is None:
                if c in goals and c != start:
                    best = c
                    break
            elif c != start and (c, fl) not in search["visited"]:
                m = self.cell_mid(search, c)
                score = math.hypot(m[0] - explore_to[0], m[1] - explore_to[1]) / self.o["cell"] + 0.2 * d + \
                    1.0 * search["fails"].get((c, fl), 0)
                if best is None or score < best[0]:
                    best = (score, c)
                continue                      # not planned through a cell never stood in
            for ax in (-1, 0, 1):
                for ay in (-1, 0, 1):
                    if not ax and not ay:
                        continue
                    nb = (c[0] + ax, c[1] + ay)
                    if abs(nb[0]) > reach or abs(nb[1]) > reach or frozenset((c, nb)) in shut:
                        continue
                    if nb in search["avoid"] and nb not in goals:
                        continue
                    if explore_to is None and self.solid(search, fl, nb):
                        continue              # (a search for another floor tries a cell from every side)
                    nd = d + (1.41 if ax and ay else 1.0) + 2.0 * search["fails"].get((nb, fl), 0)
                    if nd < dist.get(nb, 1e18):
                        dist[nb] = nd
                        prev[nb] = c
                        heapq.heappush(heap, (nd, nb))
        if explore_to is not None:
            best = best[1] if best else None
        if best is None:
            return None
        c = best
        while prev.get(c) != start:
            c = prev[c]
        return c

    def settle(self, pend, pos, b, tick):
        """Judges the push that has ended."""
        s = self.s
        moved = dxy(pos, pend["from"])
        want = dxy(pend["target"], pend["from"])
        # a box on another floor: a push that brought the unit nearer the box's height (a stair or a ramp)
        # is made again, the way the unit went
        s.pop("climb", None)
        if pend["why"] not in ("nudge", "away", "hint", "stand", "detour", "centre") and moved >= 0.3:
            h = local(pos, b)[2]
            dz = pos[2] - pend["from"][2]
            if (h < -0.3 and dz >= 0.15) or (h > b[4][2] + 0.3 and dz <= -0.15):
                s["climb"] = ((pos[0] - pend["from"][0]) / moved, (pos[1] - pend["from"][1]) / moved)
                self.log("t%d the push went %.2f %s toward the box's height: the same way again" % (
                    tick, abs(dz), "up" if dz > 0 else "down"))
        if pend["why"] == "straight":
            gain = dxy(pend["from"], centre(b)) - dxy(pos, centre(b))
            if not s.get("moved_once") and dxy(pos, s["origin"]) > 1.0:
                s["moved_once"] = True    # (the script's own steps moved it)
            if not s.get("moved_once"):
                # the first walks: a push that moves nothing is the level not letting the player move yet
                if moved < 0.3:
                    self.log("t%d the unit did not move (%.2f): no walk counted yet" % (tick, moved))
                    return
                s["moved_once"] = True
            s["straight_fail"] = 0 if gain >= 0.1 and moved >= 0.3 * min(want, 6.0) else \
                s.get("straight_fail", 0) + 1
            self.log("t%d straight walk ended at %s: moved %.2f, %.2f nearer (%d poor in a row)" % (
                tick, self.where(pos), moved, gain, s["straight_fail"]))
            return
        if pend["why"] in ("nudge", "away", "climb", "hint", "stand", "detour") or "search" not in s or \
                "cell" not in pend:
            self.log("t%d %s ended at %s: moved %.2f" % (tick, pend["why"], self.where(pos), moved))
            return
        search = s["search"]
        fl = pend["floor"]
        fromc, tgt = pend["cell"], pend["to"]
        now = self.cell_of(search, pos)
        nfl = self.floor_of(search, pos)
        search["steps"] += 1
        search["visited"][(now, nfl)] = search["visited"].get((now, nfl), 0) + 1
        key = (fromc, tgt, fl)
        if now == tgt:
            search["tries"].pop(key, None)
            verdict = "worked"
        elif now == fromc and moved >= max(0.1, 0.3 * want) and search["tries"].get(key, 0) < 3:
            search["tries"][key] = search["tries"].get(key, 0) + 1
            verdict = "short (try %d)" % search["tries"][key]
        else:
            search["shut"].setdefault(fl, set()).add(frozenset((fromc, tgt)))
            search["fails"][(tgt, fl)] = search["fails"].get((tgt, fl), 0) + 1
            search["failed"] += 1
            verdict = "failed (%s)" % ("moved %.2f of %.2f" % (moved, want) if now == fromc else
                                       "came to cell %d,%d" % now)
        self.log("t%d step %d from cell %d,%d to %d,%d floor %d %s: now %s cell %d,%d floor %d" % (
            tick, search["steps"], fromc[0], fromc[1], tgt[0], tgt[1], fl, verdict, self.where(pos), now[0],
            now[1], nfl))

    def approach(self, goal, b, pos, fw, tick, seconds, hints=None):
        """One sample's work toward standing inside the box b (trigger volume goal): True when the unit is
        inside (s["inside_since"] has the tick it came in); else judges the push that ended and makes the
        next."""
        s = self.s
        pend = s.get("pending")
        if inside(pos, b):
            if s.get("inside_since") is None:
                s["inside_since"] = tick
                if pend:
                    self.send(["+0 stick left 0 0"])
                    s.pop("pending", None)
                sr = s.get("search")
                self.log("%.1f s t%d: inside volume %s at %s%s" % (
                    seconds, tick, goal, self.where(pos),
                    " after %d steps, %d failed" % (sr["steps"], sr["failed"]) if sr else ""))
            return True
        if s.get("inside_since") is not None:
            self.log("t%d: out of volume %s again at %s" % (tick, goal, self.where(pos)))
        s["inside_since"] = None
        last = None
        if pend:
            if tick < pend["t0"] + pend["n"] + 10:
                return False
            self.settle(pend, pos, b, tick)
            s.pop("pending", None)
            last = pend
        c = centre(b)
        if s.get("climb"):
            cx, cy = s["climb"]
            if self.push(pos, fw, (pos[0] + cx * 1.3, pos[1] + cy * 1.3), int(1.3 / SPEED) + 2, tick, "climb"):
                return False
        wps = (hints if hints is not None else self.hints).get(goal)
        if wps and self.o["hints"] and not s.get("hint_off") and "search" not in s:
            if "hint_i" not in s:
                s["hint_i"] = self.nearest_point(wps, pos)
                s["hint_fail"] = 0
                self.log("t%d the known way to volume %s, from its point %d of %d, at %s" % (
                    tick, goal, s["hint_i"] + 1, len(wps), self.where(pos)))
            if last and last["why"] == "hint":
                s["hint_fail"] = s["hint_fail"] + 1 if dxy(pos, last["from"]) < 0.3 else 0
            while s["hint_i"] < len(wps) and dxy(pos, self.unframe(wps[s["hint_i"]])) < 0.45 and (
                    len(wps[s["hint_i"]]) < 3 or abs(self.frame(pos)[2] - wps[s["hint_i"]][2]) < 0.6):
                s["hint_i"] += 1
                s["hint_fail"] = 0
            if s["hint_i"] < len(wps) and len(wps[s["hint_i"]]) > 2 and \
                    dxy(pos, self.unframe(wps[s["hint_i"]])) < 0.45:
                if s.get("hint_restarts", 0) < 4:
                    # under or over the next place (fallen off a walk): the way again from its nearest place
                    # at the unit's height
                    s["hint_restarts"] = s.get("hint_restarts", 0) + 1
                    s["hint_i"] = self.nearest_point(wps, pos)
                    s["hint_fail"] = 0
                    self.log("t%d under or over the known way's point at %s: the way again from its point %d" % (
                        tick, self.where(pos), s["hint_i"] + 1))
                else:
                    # (after four tries the way is given up for the search: round 404's runs c, d and e
                    # pushed at such a place from under it for 800 ticks)
                    s["hint_fail"], s["detours"] = 3, 2
            if goal == 13 and hints is None and wps is HINTS.get(13) and s["hint_i"] >= 2 and self.o["fire"] and \
                    not s.get("fired"):
                # on the low platform, in line with the breached door: the trigger held 150 ticks before the
                # step off the platform
                spot = self.unframe((23.57, 0.68))
                if s.get("fire_until") is None:
                    if dxy(pos, spot) > 0.3 and s.get("fire_walks", 0) < 2:
                        s["fire_walks"] = s.get("fire_walks", 0) + 1
                        self.push(pos, fw, spot, max(6, min(60, int(dxy(pos, spot) / SPEED) + 2)), tick, "hint")
                        return False
                    self.send(["+0 press right-trigger 150t"])
                    s["fire_until"] = tick + 175
                    self.log("t%d on the platform at %s, in line with the door: the trigger held 150 ticks" % (
                        tick, self.where(pos)))
                    return False
                if tick < s["fire_until"]:
                    return False
                s["fired"] = True
                self.log("t%d the trigger let go at %s" % (tick, self.where(pos)))
            if s["hint_i"] < len(wps) and s["hint_fail"] >= 3 and s.get("detours", 0) < 2:
                # blocked before a point (round 401's run j: something stood in the room beyond the door): a
                # side step 1.5 to the right of the way, then to its left, each followed by the way again
                s["detours"] = s.get("detours", 0) + 1
                s["hint_fail"] = 0
                w = self.unframe(wps[s["hint_i"]])
                d = dxy(pos, w) or 1.0
                ux, uy = (w[0] - pos[0]) / d, (w[1] - pos[1]) / d
                side = 1.5 if s["detours"] == 1 else -3.0
                t = (pos[0] + uy * side, pos[1] - ux * side)
                self.log("t%d the known way to volume %s blocked before its point %d at %s: a side step %s" % (
                    tick, goal, s["hint_i"] + 1, self.where(pos), "right" if side > 0 else "left"))
                self.push(pos, fw, t, max(6, int(abs(side) / SPEED) + 2), tick, "detour")
                return False
            if s["hint_i"] >= len(wps) or s["hint_fail"] >= 3:
                s["hint_off"] = True
                self.log("t%d the known way to volume %s %s at %s" % (
                    tick, goal, "is walked to its end" if s["hint_i"] >= len(wps) else
                    "is blocked before its point %d" % (s["hint_i"] + 1), self.where(pos)))
            else:
                w = self.unframe(wps[s["hint_i"]])
                d = dxy(pos, w)
                self.log("t%d known way to volume %s: point %d of %d, %.2f away, from %s" % (
                    tick, goal, s["hint_i"] + 1, len(wps), d, self.where(pos)))
                # (toward a place with a height, a stair or a walk over a floor, pushes of 14 ticks at most,
                # each aimed again: round 404's runs c and e drifted 0.4 to the side in a push of 30 ticks
                # down the stair's first flight and fell off it)
                most = 14 if len(wps[s["hint_i"]]) > 2 else 60
                if self.push(pos, fw, w, max(6, min(most, int(d / SPEED) + 2)), tick, "hint"):
                    return False
        if "search" not in s:
            d = dxy(pos, c)
            if d < 0.5:
                s["straight_fail"] = 2      # at the box's middle and not inside: above or below it
            if s.get("straight_fail", 0) < 2:
                ticks = max(6, min(90, int(min(d, 6.0) / SPEED) + 2))
                self.log("t%d straight walk from %s at volume %s's middle %s, %.2f away, %d ticks" % (
                    tick, self.where(pos), goal, self.where(c), d, ticks))
                self.push(pos, fw, c, ticks, tick, "straight")
                return False
            s["search"] = self.new_search(pos)
            s["search"]["goal"] = goal
            self.log("%.1f s t%d: search for volume %s begins at %s, %.2f from its middle%s" % (
                seconds, tick, goal, self.where(pos), dxy(pos, c),
                ", %d cells avoided" % len(s["search"]["avoid"]) if s["search"]["avoid"] else ""))
        search = s["search"]
        fl = self.floor_of(search, pos)
        here = self.cell_of(search, pos)
        search["visited"].setdefault((here, fl), 0)
        goals = set(g for g in self.goal_cells(search, b, pos[2]) if (g, fl) not in search["notgoal"])
        if here in goals:
            # in the footprint by the cell's middle, not inside by the game's test: a nudge at the middle, once
            loc = local(pos, b)
            if not (0.0 <= loc[2] <= b[4][2]):
                for g in goals:
                    search["notgoal"].add((g, fl))
                self.log("t%d under or over volume %s on floor %d (height %.2f of %.2f): its cells here are no "
                         "place to get to" % (tick, goal, fl, loc[2], b[4][2]))
                goals = set()
            elif search.get("nudged") != (here, fl):
                search["nudged"] = (here, fl)
                self.push(pos, fw, c, max(6, int(min(dxy(pos, c), 1.5) / SPEED) + 2), tick, "nudge")
                return False
            else:
                search["notgoal"].add((here, fl))
                goals.discard(here)
        step = self.plan(search, fl, here, goals) if goals else None
        how = "plan"
        if step is None:
            step = self.plan(search, fl, here, set(), explore_to=c)
            how = "explore"
        if step is None:
            if search["forgot"] < 2:
                search["forgot"] += 1
                search["shut"], search["fails"], search["tries"] = {}, {}, {}
                self.log("t%d no way left: what was found shut is forgotten (%d)" % (tick, search["forgot"]))
            elif not s.get("stood"):
                s["stood"] = True
                self.log("%.1f s t%d: no way to volume %s; standing at %s" % (seconds, tick, goal, self.where(pos)))
            return False
        m = self.cell_mid(search, step)
        d = dxy(pos, m)
        if self.push(pos, fw, m, max(6, min(60, int(d / SPEED) + 2)), tick, how):
            s["pending"].update({"cell": here, "to": step, "floor": fl})
        return False

    # ---- the second level: the device test's box

    def level2(self, seconds, tick, reads, pos, fw):
        """The kept script's steps run up to its hand-over (run.py's cut); once they are made (their ticks
        after the walk test's step, which is seen as the unit's first move from its start) and the unit is
        still, walks at volume 5's middle until the unit is inside within 0.25 of it, then the held lines."""
        s = self.s
        l2 = s.get("l2")
        if l2 is None:
            secs, ticks, plain = step_ticks(self.script())
            l2 = s["l2"] = {"phase": "wait", "rest": pos, "secs": secs, "ticks": ticks, "plain": plain,
                            "walks": 0}
            s["origin"], s["fa"] = pos, math.atan2(fw[1], fw[0])
            self.log("%.1f s t%d: the second level (7 volumes); its start frame taken at world %.2f %.2f %.2f; "
                     "the held lines (%d) wait for the script's steps: %s ticks after its step at %s s%s" % (
                         seconds, tick, pos[0], pos[1], pos[2], len(self.held), ticks, secs,
                         "" if plain else " (and later steps not in ticks)"))
            if not self.held:
                l2["phase"] = "done"
            elif not self.o["level2"] or secs is None:
                self.give_back(tick, "the driver's part is off" if not self.o["level2"] else "no step in seconds")
            return
        if l2["phase"] == "done":
            return
        if l2["phase"] in ("wait0", "walk0"):
            self.level2_lift(seconds, tick, reads, pos, fw)
            return
        if l2["phase"] in ("wait3", "walk3"):
            self.level2_above(seconds, tick, reads, pos, fw)
            return
        if l2["phase"] == "wait":
            last = l2.get("last")
            l2["last"] = pos
            if "moved_at" not in l2:
                if seconds < l2["secs"] - 30:
                    # the frame and the rest from the last sample before the step (the facing read at the level's
                    # first sample may not have settled yet)
                    l2["rest"] = pos
                    s["origin"], s["fa"] = pos, math.atan2(fw[1], fw[0])
                elif dxy(pos, l2["rest"]) >= 0.3:
                    l2["moved_at"] = tick
                    self.log("%.1f s t%d: the unit's first move from its rest (%.2f): the script's step at %s s" % (
                        seconds, tick, dxy(pos, l2["rest"]), l2["secs"]))
                return
            due = l2["moved_at"] + l2["ticks"] + 20
            if tick < due or last is None or dxy(pos, last) > 0.05:
                return
            b = box(reads, 5)
            if b is None:
                self.give_back(tick, "volume 5 unread")
                return
            l2["phase"] = "walk"
            self.log("%.1f s t%d: the script's steps are made; volume 5 is %.2f from the unit at %s (inside: %s)" % (
                seconds, tick, dxy(pos, centre(b)), self.where(pos), inside(pos, b)))
        b = box(reads, 5)
        if b is None:
            self.give_back(tick, "volume 5 unread")
            return
        pend = s.get("pending")
        if pend and tick < pend["t0"] + pend["n"] + 8:
            return
        if pend:
            s.pop("pending", None)
            self.log("t%d %s ended at %s: moved %.2f" % (tick, pend["why"], self.where(pos), dxy(pos, pend["from"])))
        if l2["phase"] == "walk":
            # at the box's middle (flat): volume 5 lies across the console's face, which runs through its
            # middle, so a walk at the middle ends against the console inside the box (round 396); no push
            # forward after it (along the face the stick's forward part slides the unit out of the box)
            c = centre(b)
            d = dxy(pos, c)
            if inside(pos, b) and d <= 0.25:
                self.give_back(tick, "inside volume 5 at %s, %.2f from its middle, after %d walks" % (
                    self.where(pos), d, l2["walks"]))
            elif l2["walks"] >= 12:
                self.give_back(tick, "%s volume 5 after %d walks (at %s, %.2f from its middle)" % (
                    "inside" if inside(pos, b) else "not inside", l2["walks"], self.where(pos), d))
            else:
                l2["walks"] += 1
                self.push(pos, fw, c, max(2, min(40, int(d / SPEED * 0.8 + 0.5))), tick, "volume 5")

    def level2_lift(self, seconds, tick, reads, pos, fw):
        """After the lines given back at volume 5 are made (the runtime's own count of the lines it has made;
        without it, the unit still for five samples once the level's start-up thread is in script 72): the
        way into volume 0 (HINTS2, then the walk and search), a stand of 30 ticks inside, then the next held
        lines (the wait for the lift and the level above)."""
        s = self.s
        l2 = s["l2"]
        if l2["phase"] == "wait0":
            last = l2.get("last0")
            l2["last0"] = pos
            l2["still"] = l2["still"] + 1 if last is not None and dxy(pos, last) <= 0.05 else 0
            if self.made_line is not None:
                if self.made_line < l2["until_line"]:
                    return
                why = "the runtime made line %d of %d" % (self.made_line, l2["until_line"])
            elif s.get("l2_script") == 72 and l2["still"] >= 5:
                why = "script 72 and the unit still for five samples"
            else:
                return
            if l2["still"] < 1:
                return
            l2["phase"] = "walk0"
            for k in ("pending", "search", "inside_since", "straight_fail", "stood", "climb", "hint_i",
                      "hint_fail", "hint_off", "detours"):
                s.pop(k, None)
            s["moved_once"] = True
            b = box(reads, 0)
            self.log("%.1f s t%d: the lines given back are made (%s); volume 0 is %s from the unit at %s" % (
                seconds, tick, why, "%.2f" % dxy(pos, centre(b)) if b else "unread", self.where(pos)))
            if b is None:
                self.give_back(tick, "volume 0 unread")
            return
        b = box(reads, 0)
        if b is None:
            self.give_back(tick, "volume 0 unread")
            return
        if self.approach(0, b, pos, fw, tick, seconds, HINTS2):
            # on to the box's middle (round 402's h, i and j stood at its near edge, and the lift's top then
            # left them 0.2 short of volume 3), then 30 ticks still
            pend = s.get("pending")
            if pend and tick < pend["t0"] + pend["n"] + 8:
                return
            s.pop("pending", None)
            c = centre(b)
            if dxy(pos, c) > 0.35 and l2.get("centre0", 0) < 3:
                l2["centre0"] = l2.get("centre0", 0) + 1
                self.push(pos, fw, c, max(2, min(30, int(dxy(pos, c) / SPEED * 0.8 + 0.5))), tick, "centre")
                s["inside_since"] = tick
                return
            if tick - s["inside_since"] >= 30:
                for k in ("pending", "search", "inside_since", "straight_fail", "stood", "climb", "hint_i",
                          "hint_fail", "hint_off", "detours"):
                    s.pop(k, None)
                l2["z0"] = pos[2]
                self.give_back(tick, "inside volume 0 at %s, %.2f from its middle" % (self.where(pos), dxy(pos, c)))
        elif l2.get("walk0_from") is None:
            l2["walk0_from"] = tick
        elif tick - l2["walk0_from"] > 6000:
            self.give_back(tick, "not inside volume 0 after 6,000 ticks (at %s)" % self.where(pos))

    def level2_above(self, seconds, tick, reads, pos, fw):
        """Once the lift is up (the unit 3.5 or more above where it stood in volume 0, and still): the way
        back off its top into volume 3 (HINTS2), 40 ticks still inside, then the rest of the held lines."""
        s = self.s
        l2 = s["l2"]
        if l2["phase"] == "wait3":
            last = l2.get("last0")
            l2["last0"] = pos
            l2["still"] = l2["still"] + 1 if last is not None and dxy(pos, last) <= 0.05 and \
                abs(pos[2] - last[2]) <= 0.02 else 0
            z0 = l2.get("z0", pos[2])
            if pos[2] < z0 + 3.5 or l2["still"] < 2:
                if l2.get("wait3_from") is None:
                    l2["wait3_from"] = tick
                elif tick - l2["wait3_from"] > 6000:
                    self.give_back(tick, "no lift 6,000 ticks after volume 0 (at %s)" % self.where(pos))
                return
            l2["phase"] = "walk3"
            for k in ("pending", "search", "inside_since", "straight_fail", "stood", "climb", "hint_i",
                      "hint_fail", "hint_off", "detours"):
                s.pop(k, None)
            b = box(reads, 3)
            self.log("%.1f s t%d: the lift is up (%.2f above volume 0's stand); volume 3 is %s from the unit at %s" % (
                seconds, tick, pos[2] - z0, "%.2f" % dxy(pos, centre(b)) if b else "unread", self.where(pos)))
            if b is None:
                self.give_back(tick, "volume 3 unread")
            return
        b = box(reads, 3)
        if b is None:
            self.give_back(tick, "volume 3 unread")
            return
        # round 402's m, n and o were inside for a few ticks only (the box's floor is about where the unit
        # stands), yet the game counted it and the car went; the unit carried 5 or more from the box's
        # middle on the level above means the ride has begun
        if l2.get("seen3") and pos[2] >= l2.get("z0", pos[2]) + 3.5 and dxy(pos, centre(b)) >= 5.0:
            for k in ("pending", "search", "inside_since", "straight_fail", "stood", "climb", "hint_i",
                      "hint_fail", "hint_off", "detours"):
                s.pop(k, None)
            self.give_back(tick, "carried %.1f from volume 3: the ride has begun (at %s)" % (
                dxy(pos, centre(b)), self.where(pos)))
            return
        if inside(pos, b):
            l2["seen3"] = True
        if self.approach(3, b, pos, fw, tick, seconds, HINTS2):
            if tick - s["inside_since"] >= 40:
                for k in ("pending", "search", "inside_since", "straight_fail", "stood", "climb", "hint_i",
                          "hint_fail", "hint_off", "detours"):
                    s.pop(k, None)
                self.give_back(tick, "inside volume 3 at %s" % self.where(pos))
        elif l2.get("walk3_from") is None:
            l2["walk3_from"] = tick
        elif tick - l2["walk3_from"] > 6000:
            self.give_back(tick, "not inside volume 3 after 6,000 ticks (at %s)" % self.where(pos))

    def level2_trace(self, seconds, tick, scripts, pos):
        """After the hand-back: the script the level's start-up thread (script 76) is in (70 the device test,
        72 the wait for the lift, 73 the level above) when it changes, and the unit's place every 100 ticks."""
        s = self.s
        if s.get("l2", {}).get("phase") in (None, "wait", "walk") or "origin" not in s:
            return
        try:
            for th in (scripts[1] if scripts else None) or ():
                if th[2] == 76:
                    inner = [fr[1] for fr in th[5] if fr and fr[0] == "script"]
                    now = inner[0] if inner else None
                    if s.get("l2_script", "?") != now:
                        s["l2_script"] = now
                        self.log("%.1f s t%d: the start-up thread in script %s at %s" % (
                            seconds, tick, now, self.where(pos)))
        except (TypeError, IndexError):
            pass
        if tick - s.get("l2_traced", -1000) >= 100:
            s["l2_traced"] = tick
            self.log("t%d at %s" % (tick, self.where(pos)))

    def next_part(self):
        """(the lines of the held part to give back now, the hand-over that follows them or None)."""
        lines, after = [], None
        for i, l in enumerate(self.held):
            if l.strip().startswith("# drive: hand over"):
                after = l.strip()
                self.held = self.held[i + 1:]
                return lines, after
            lines.append(l)
        self.held = []
        return lines, None

    def give_back(self, tick, why):
        lines, after = self.next_part()
        if lines:
            self.send(lines)
        l2 = self.s.setdefault("l2", {})
        m = re.search(r"hand over volume (\d+)", after or "")
        self.log("t%d the held lines (%d) given back to the script: %s%s" % (
            tick, len(lines), why, "; the next hand-over: volume %s" % m.group(1) if m else ""))
        if m and m.group(1) in ("0", "3") and self.o["level2"]:
            l2["phase"] = "wait" + m.group(1)
            l2["until_line"] = self.script().count("\n")
            l2["still"], l2["last0"] = 0, None
        elif after:
            self.give_back(tick, "a hand-over the driver does not know (%s)" % after)
        else:
            l2["phase"] = "done"

    # ---- each sample

    def sample(self, seconds, game_time, reads, scripts=None):
        """One sample: seconds of the run, the game's tick (or None), {watch place: value} and link.py's
        script threads ((game time, threads) or None)."""
        s = self.s
        pos, fw = f3(reads.get(PLACE)), f3(reads.get(FACING))
        count = reads.get(VOLUMES)
        if seconds - s.get("last_log", -1e9) >= 30:
            s["last_log"] = seconds
            self.log("%.1f s tick %s volumes %s pos %s goal %s; the runtime's last line made %s of %d" % (
                seconds, game_time, count, "(%.2f %.2f %.2f)" % pos if pos else "-",
                GOALS[s["goal"]] if "goal" in s else "-", self.made_line, self.script().count("\n")))
        d = reads.get(DIFFICULTY)
        if isinstance(d, int) and game_time is not None and s.get("difficulty") != d & 0xffff:
            s["difficulty"] = d & 0xffff
            self.log("%.1f s tick %s: the game's difficulty reads %d (0 easy, 1 normal, 2 heroic, 3 legendary)" % (
                seconds, game_time, d & 0xffff))
        if count == 7 and pos is not None and fw is not None and game_time is not None:
            self.level2(seconds, game_time, reads, pos, fw)
            self.level2_trace(seconds, game_time, scripts, pos)
        elif s.get("l2") and s["l2"].get("phase") != "done" and isinstance(count, int) and count > 7:
            # every part still held goes back at once
            o, self.o = self.o, dict(self.o, level2=0)
            self.give_back(game_time or 0, "the second level is over")
            self.o = o
        # the next level is the one with more than 40 trigger volumes; its play begins when its game time
        # goes back (the opening scene's end)
        prev_tick = s.get("prev_tick")
        s["prev_tick"] = game_time
        if not isinstance(count, int) or count <= 40:
            s["gone"] = s.get("gone", 0) + 1
            if s.get("lvl") is not None and s["gone"] >= 3 and isinstance(count, int):
                self.log("%.1f s: the level is gone (volumes %s)" % (seconds, count))
                s["lvl"] = None
                s.pop("play", None)
            return
        s["gone"] = 0
        if s.get("lvl") is None:
            s["lvl"] = seconds
            self.log("%.1f s: the next level is loaded (tick %s)" % (seconds, game_time))
            return
        if game_time is None:
            return
        if "play" not in s:
            if prev_tick is not None and game_time < prev_tick - 50 and seconds > s["lvl"] + 1:
                s["play"] = seconds
                s["max_tick"] = game_time
                s["goal"] = 0
                s["passed"] = []
                s["fixed"] = level5_ticks(self.script())
                for k in ("pending", "search", "inside_since", "straight_fail", "stood", "origin", "moved_once",
                          "trail", "trail_full"):
                    s.pop(k, None)
                self.log("%.1f s: the play begins (tick %d, was %d); the script's own steps take %s ticks" % (
                    seconds, game_time, prev_tick, s["fixed"]))
            return
        self.play(seconds, game_time, reads, scripts, pos, fw)

    def play(self, seconds, tick, reads, scripts, pos, fw):
        s = self.s
        if pos is None or fw is None:
            return
        if "origin" not in s:
            if seconds < s["play"] + 1.5:
                return
            s["origin"], s["fa"] = pos, math.atan2(fw[1], fw[0])
            self.log("%.1f s tick %d: the start's frame taken (world %.2f %.2f %.2f, facing %.1f degrees)" % (
                seconds, tick, pos[0], pos[1], pos[2], math.degrees(s["fa"])))
        if not s.get("fa_settled") and tick >= 15:
            # the unit's facing settles some ticks into the play (round 401 read -57.5 degrees from tick 17;
            # round 402 read 0 at ticks 2 and 3): its first reading from tick 15 on turns the frame (nothing
            # turns the view in the next level, so it is still the start's facing then)
            s["fa_settled"] = True
            a = math.atan2(fw[1], fw[0])
            if abs(a - s["fa"]) > 0.02:
                self.log("t%d the start's facing settled at %.1f degrees (taken at %.1f): the frame turned" % (
                    tick, math.degrees(a), math.degrees(s["fa"])))
                s["fa"] = a
        self.threads(tick, scripts, pos)
        self.extras(seconds, tick, reads, pos)
        self.pace(seconds, tick)
        # a level set back: the game time 50 ticks or more below the highest seen
        if tick < s["max_tick"] - 50:
            before = len(s["passed"])
            s["passed"] = [g for g in s["passed"] if g[1] <= tick]
            s["goal"] = len(s["passed"])
            self.log("%.1f s: set back, game time %d to %d; %d waits passed before, %d now; goal %s; at %s" % (
                seconds, s["max_tick"], tick, before, len(s["passed"]), GOALS[s["goal"]], self.where(pos)))
            s["lost"] = s.get("lost", 0) + s["max_tick"] - tick
            s["max_tick"] = tick
            self.reset_walk()
            for k in ("retreat", "trail", "trail_full", "retreat_back", "return", "return_last", "return_stuck",
                      "return_from", "hit_at", "actors_at"):
                s.pop(k, None)
            # (a fight's ticks are the old game time's: only what its pushes taught is kept. Round 404's run f,
            # set back 4,646 ticks in a fight, waited for a look push that would end at the old time and stood
            # 2,600 ticks without a line)
            if s.get("fight"):
                s["fight"] = dict((k, s["fight"][k]) for k in ("rate", "sign") if k in s["fight"])
            self.send(["+0 stick left 0 0", "+0 stick right 0 0"])
            # the set backs to this save so far (a save's restores begin within a few ticks of each other)
            saves = s.setdefault("saves", {})
            key = min(saves, key=lambda k: abs(k - tick)) if saves else None
            if key is None or abs(key - tick) > 60:
                key = tick
            saves[key] = saves.get(key, 0) + 1
            s["restored"] = {"tick": tick, "n": saves[key]}
            return
        s["max_tick"] = max(s["max_tick"], tick)
        # a script with its own next-level steps: the driver only counts the waits passed while they run, and
        # takes over 30 ticks after their end
        if s.get("fixed") is not None:
            passive = tick + s.get("lost", 0) < s["fixed"] + 30
        else:
            passive = False
            if tick < self.o["start_tick"]:
                return
        if passive != s.get("was_passive"):
            s["was_passive"] = passive
            self.log("%.1f s t%d: the driver %s at %s" % (
                seconds, tick, "only counts the waits (the script's own steps run)" if passive else "walks from here",
                self.where(pos)))
        if passive and tick - s.get("traced", -1000) >= 50:
            s["traced"] = tick
            self.log("t%d at %s" % (tick, self.where(pos)))
        if not s.get("goals15"):
            # (a game that was going when volume 15 came into GOALS, round 404: a goal 45 counted passed
            # within 60 ticks of goal 0 was script 341's wait for volume 15, and is taken back with what
            # followed it; otherwise volume 15 counts as passed with volume 0)
            s["goals15"] = True
            names = [g for g, _ in s["passed"]]
            if 0 in names and 15 not in names:
                i = names.index(0)
                if len(names) > i + 1 and s["passed"][i + 1][1] - s["passed"][i][1] <= 60:
                    del s["passed"][i + 1:]
                else:
                    s["passed"].insert(i + 1, (15, s["passed"][i][1]))
                s["goal"] = len(s["passed"])
                self.reset_walk()
                self.log("%.1f s t%d: volume 15 is a goal of its own now: %d waits passed, goal %s" % (
                    seconds, tick, len(s["passed"]), GOALS[s["goal"]]))
        goal = GOALS[s["goal"]]
        gb = box(reads, goal) if isinstance(goal, int) else None
        self.actors(seconds, tick, reads, pos, fw)
        # (the goals a script's state passes are counted before the shield's and the fight's rules: round
        # 404's run f fought through the samples in which script 344 stood at its last wave's count)
        if goal == 45 and not passive and s.get("threads", {}).get(341) == "f33,f21,f0":
            # script 341 past its last wave (global 24 set and cleared), the breach made, at its wait for
            # volume 16 (round 403's run b): volume 45 is no longer the way
            self.passed(seconds, tick, pos, "script 341 waits for volume 16: its waves are over")
            return
        if goal == 46 and not passive and s.get("threads", {}).get(344) == "f13,f21,f0":
            # script 344 (the same waves after volume 16, held at volume 46) at a top-level wait on an
            # equality: its last wave's count (global 24 just set; round 403's run a) or, after its spoken
            # lines and devices 415 and 416 unlocked, the structure's index 0 (volume 2)
            self.passed(seconds, tick, pos, "script 344 waits for the structure: its waves are over")
            return
        if goal == 43 and not passive and s.get("g24") and tick - s["passed"][-1][1] >= 30:
            # script 346 sets global 24 three ticks after the player is in volume 43 (scripts 341 and 344,
            # which set it before, have ended by the structure 0)
            self.passed(seconds, tick, pos, "global 24 set: script 346 is past volume 43")
            return
        if goal == 40 and not passive and tick - s["passed"][-1][1] >= 30 and \
                s.get("threads", {}).get(349) == "f33,f21,f0":
            # script 349's wait for volume 40 is a wait for a squad's strength as well: once it stands at a
            # wait for one volume again (volume 39's), volume 40 is no longer the way
            self.passed(seconds, tick, pos, "script 349 waits for one volume: volume 40's wait is over")
            return
        # within 2.5 of the box's middle the unit goes on in whatever its shield (round 402's g and l were
        # shot at volume 13's door, one 0.35 from the box, turning back or held there; k went on in, hit)
        near = gb is not None and dxy(pos, centre(gb)) < 2.5
        if not passive and not near and self.shield(seconds, tick, pos, fw):
            # standing at the retreat's end and still hit there, an enemy in range: the fight from there
            # (round 404's run f, the door shut behind it inside volume 2, went back one place and stood
            # 800 ticks with an enemy 2.7 away, its shield and then its body falling to nothing)
            if s.get("retreat_stood") == tick and tick - s.get("hit_at", -10000) <= 100 and \
                    self.fight(seconds, tick, pos, fw, True):
                return
            self.fight_end(tick, "the shield is low")
            return
        if not passive and self.fight(seconds, tick, pos, fw):
            return
        if not passive and self.returning(tick, pos, fw):
            return
        if not passive and self.restored(seconds, tick, pos):
            return
        if goal == "end":
            return
        if goal == "device":
            since = tick - s["passed"][-1][1]
            v = reads.get(DEVICE_VALUE)
            value = struct.unpack("<2f", v)[0] if isinstance(v, (bytes, bytearray)) and len(v) == 8 else None
            if value is not None and s.get("device_seen") != round(value, 2):
                s["device_seen"] = round(value, 2)
                self.log("t%d device value %.2f" % (tick, value))
            if (value is not None and value <= 0.1 and since >= 300) or since >= 900:
                self.passed(seconds, tick, pos, "stood %d ticks, device value %s" % (
                    since, "%.2f" % value if value is not None else "unread"))
            return
        if not passive:
            why = self.hold(goal, tick)
            if why != s.get("hold_said"):
                s["hold_said"] = why
                self.log("%.1f s t%d: %s at %s" % (seconds, tick, "standing before volume %s: %s" % (goal, why)
                                                  if why else "the wait before volume %s is over" % goal,
                                                  self.where(pos)))
                if why:
                    self.send(["+0 stick left 0 0"])
                    s.pop("pending", None)
            if why:
                return
        if not passive and "search" in s and s["search"].get("goal") != goal:
            # (a search made for another goal, as when GOALS changes in a running game: walk afresh)
            self.reset_walk()
            self.log("t%d the goal is now volume %s: the walk begins again at %s" % (tick, goal, self.where(pos)))
        way = (goal, tuple(self.hints.get(goal) or ()))
        if not passive and s.get("walk_way") != way:
            if s.get("walk_way") is not None or "search" in s or "hint_i" in s:
                # (the known way changed in a running game, as when HINTS changes: walk it afresh)
                self.reset_walk()
                self.log("t%d the known way to volume %s is new: the walk begins again at %s" % (
                    tick, goal, self.where(pos)))
            s["walk_way"] = way
        if goal == 13 and not passive and self.stand13(seconds, tick, pos, fw):
            return
        b = box(reads, goal)
        if b is None:
            return
        if passive:
            if inside(pos, b):
                if s.get("inside_since") is None:
                    s["inside_since"] = tick
                    self.log("%.1f s t%d: inside volume %s at %s (the script's own steps)" % (
                        seconds, tick, goal, self.where(pos)))
                ins = True
            else:
                if s.get("inside_since") is not None:
                    self.log("t%d: out of volume %s again at %s" % (tick, goal, self.where(pos)))
                s["inside_since"] = None
                ins = False
        else:
            ins = self.approach(goal, b, pos, fw, tick, seconds)
        if ins:
            ok = tick - s["inside_since"] >= DWELL.get(goal, 100)
            if goal == 15:
                # until script 341 is seen past its wait for this volume (it is woken some ticks after the
                # structure's switch), or 300 ticks inside
                ok = s.get("threads", {}).get(341) not in (None, "", "f33,f21,f0") or \
                    tick - s["inside_since"] >= 300
            if goal == 13:
                # volume 13's wait is a wait for script global 21 as well (script 335 sets it)
                if s.get("g21") is not None:
                    ok = ok and s["g21"] != 0
                else:
                    t12 = [g[1] for g in s["passed"] if g[0] == 12]
                    ok = ok and (not t12 or tick - t12[-1] >= 1500)
            if ok:
                self.passed(seconds, tick, pos, "inside %d ticks" % (tick - s["inside_since"]))

    def reset_walk(self):
        for k in ("pending", "search", "inside_since", "straight_fail", "stood", "climb", "hint_i", "hint_fail",
                  "hint_off", "fired", "fire_until", "fire_walks", "stand_walks", "stand_said", "detours",
                  "walk_way", "hint_restarts", "hold_said", "hold_open"):
            self.s.pop(k, None)

    def passed(self, seconds, tick, pos, note):
        s = self.s
        goal = GOALS[s["goal"]]
        s["passed"].append((goal, tick))
        s["goal"] += 1
        self.reset_walk()
        if goal in (2, 32):
            # a door shuts behind the player here (devices 415 and 416 at the structure's switch, device 440
            # in the lock): no retreat back along the trail to it (round 403's run e died at the shut door)
            s.pop("trail", None)
            s.pop("trail_full", None)
        self.log("%.1f s t%d: goal %s done (%s) at %s; next %s" % (
            seconds, tick, goal, note, self.where(pos), GOALS[s["goal"]]))

    def hold(self, goal, tick):
        """A wait before the walk at a volume behind a door a script unlocks late: what is waited for, or
        None to walk. Volume 2: script 344 sets global 36 and unlocks device 416 only after its last wave's
        spoken lines, about 1,100 ticks after the count that passes goal 46 (round 403's run e pushed at the
        shut door for that long). Volume 17: script 346 unlocks devices 445 and 446 after its lines in volume
        42; they open when a unit comes near. With none of these read there is no wait."""
        s = self.s
        since = tick - s["passed"][-1][1] if s.get("passed") else 0
        dev = s.get("dev", {})
        if s.get("hold_open") == goal:
            return None
        if goal == 2:
            g36, d416 = s.get("g36"), dev.get(416)
            if g36 is None and d416 is None:
                return None
            if g36 or (d416 is not None and d416 >= 0.5) or since >= self.o["hold2_max"]:
                s["hold_open"] = goal
                return None
            return "global 36 not set, device 416 shut (%d of at most %d ticks)" % (since, self.o["hold2_max"])
        if goal == 17:
            doors = [dev.get(n) for n in (445, 446)]
            if all(v is None for v in doors):
                return None
            if any(v is not None and v >= 0.1 for v in doors) or since >= self.o["hold17_max"]:
                s["hold_open"] = goal
                return None
            return "devices 445 and 446 shut (%d of at most %d ticks)" % (since, self.o["hold17_max"])
        return None

    def restored(self, seconds, tick, pos):
        """After a saved state is restored (a set back): the unit stands until its shield is full (at most
        restore_full ticks), and restore_stand ticks more for each earlier set back to the same save (round
        403's run d was killed seven times soon after two saves, walking on at once each time), unless its
        shield falls under 0.7 while it stands. True while it stands."""
        s = self.s
        r = s.get("restored")
        if not r:
            return False
        vit = s.get("vit_now")
        since = tick - r["tick"]
        stand = self.o["restore_stand"] * min(5, r["n"] - 1)
        shield = vit[3] if vit else 1.0
        low = r.get("stood") and shield < 0.7
        if not low and (since < stand or (shield < 0.99 and since < max(stand, self.o["restore_full"]))):
            if not r.get("stood"):
                r["stood"] = True
                self.log("%.1f s t%d: set back %d of this save: standing %d ticks, and until the shield (%.2f) "
                         "is full, at %s" % (seconds, tick, r["n"], stand, shield, self.where(pos)))
            return True
        if r.get("stood"):
            self.log("%.1f s t%d: stood %d ticks after the set back, shield %.2f%s: the walk goes on" % (
                seconds, tick, since, shield, " and falling" if low else ""))
        s.pop("restored", None)
        return False

    def actors(self, seconds, tick, reads, pos, fw):
        """The game's actors, where they are read (ACTORS_WATCHED records): those in use with a unit, as
        (record, squad, team, place). Kept in s["actors"] with the player's team; to the log, every 150
        ticks and whenever the shield has fallen since the last sample, the count by team and the nearest
        six within 30: squad, team, distance, bearing from the unit's facing (left is positive) and height
        over the unit."""
        s = self.s
        own = reads.get(TEAM)
        got = []
        for i in range(ACTORS_WATCHED):
            sp = actor_specs(i)
            if not reads.get(sp[0]):
                continue
            place, team, squad = f3(reads.get(sp[3])), reads.get(sp[4]), reads.get(sp[2])
            if place is None or not isinstance(team, int) or any(math.isnan(x) or abs(x) > 1e5 for x in place):
                continue
            got.append((i, squad & 0xffff if isinstance(squad, int) else None, team & 0xffff, place))
        s["actors"] = got
        s["team"] = own & 0xffff if isinstance(own, int) else None
        vit = s.get("vit_now")
        fell = vit is not None and s.get("actors_shield") is not None and vit[3] < s["actors_shield"] - 0.02
        if vit is not None:
            s["actors_shield"] = vit[3]
        if fell:
            s["hit_at"] = tick
        if not got or not (fell or tick - s.get("actors_at", -1000) >= 150):
            return got
        s["actors_at"] = tick
        teams = {}
        for a in got:
            teams[a[2]] = teams.get(a[2], 0) + 1
        fa = math.atan2(fw[1], fw[0])
        near = sorted((math.dist(a[3], pos), a) for a in got)
        words = []
        for d, a in near[:6]:
            if d > 30:
                break
            bearing = math.degrees(math.atan2(a[3][1] - pos[1], a[3][0] - pos[0]) - fa)
            bearing = (bearing + 180.0) % 360.0 - 180.0
            words.append("squad %s team %d %.1f away at %+.0f degrees, %+.1f high" % (
                a[1], a[2], d, bearing, a[3][2] - pos[2]))
        self.log("t%d actors%s: %d read (own team %s; by team %s)%s" % (
            tick, " as the shield falls" if fell else "", len(got), s["team"],
            ", ".join("%d: %d" % (t, n) for t, n in sorted(teams.items())),
            "; nearest: " + "; ".join(words) if words else ""))
        return got

    def pace(self, seconds, tick):
        """A view that costs the graphics device seconds a frame is turned away: when the game's ticks over
        the last 20 seconds of the run fall under pace_low a second (and no fight is on), a look push of 12
        ticks to the right at three quarters, at most one every 30 seconds. (Round 404's run e, its view left
        by a fight on the trees in the middle of the room past volume 8, seen from the landing: 10 to 24
        frames in 30 seconds and under a tick a second for 180 seconds, against 159 frames once the view was
        turned away by hand.)"""
        s = self.s
        h = s.setdefault("pace", [])
        h.append((seconds, tick))
        while h and h[0][0] < seconds - 20.0:
            h.pop(0)
        if len(h) < 5 or seconds - h[0][0] < 15.0 or (s.get("fight") or {}).get("on"):
            return False
        rate = (tick - h[0][1]) / (seconds - h[0][0])
        if not 0.0 <= rate < self.o["pace_low"] or seconds - s.get("pace_turned", -1e9) < 30.0:
            return False
        s["pace_turned"] = seconds
        self.send(["+0 stick right 0.75 0", "+12t stick right 0 0"])
        self.log("%.1f s t%d: the game's pace is %.1f ticks a second: the view turned away to the right" % (
            seconds, tick, rate))
        return True

    # ---- the fight: the view turned at the nearest enemy, the trigger held

    def enemy(self, team):
        friends = [int(x) for x in self.o["friends"].split(",") if x]
        return self.s.get("team") is not None and team != self.s["team"] and team not in friends

    def fight_end(self, tick, why):
        f = self.s.get("fight")
        if f and f.get("on"):
            f["on"] = False
            f["rest_until"], f["ended"] = tick + self.o["fight_rest"], tick
            f.pop("push", None)
            self.send(["+0 stick right 0 0"])
            now = [a for a in self.s.get("actors") or () if self.enemy(a[2])]
            self.log("t%d the fight ends (%s): %d ticks, %d bursts, %d look pushes; enemies read %d at its start, "
                     "%d now, its last target's record %s; a look push turns (degrees a tick) %s" % (
                         tick, why, tick - f["since"], f["bursts"], f["pushes"], f.get("foes0", 0), len(now),
                         "in use" if any(a[0] == f.get("target") for a in now) else "gone",
                         ", ".join("%s %.1f" % (k, v) for k, v in sorted(f["rate"].items()))))

    def fight(self, seconds, tick, pos, fw, stand=False):
        """With actors read and an enemy within fight_range (and the shield hit in the last 150 ticks) or
        within fight_near: the walk stops (the steps not made yet dropped), and each sample makes one push
        of the look stick at the nearest enemy, sideways first, then up or down, its ticks from what the
        pushes before turned the view (the rate kept for each deflection: three quarters for more than 50
        degrees, half otherwise; the stick's sign turned over if two pushes at half deflection went the other
        way); with the view within 6 degrees of it (more for a near one) and no friend nearer in that line,
        the trigger is held 15 ticks. It ends with no enemy in range for three samples, with the shield not
        hit for 250 ticks (an enemy behind a wall), or after fight_max ticks; then fight_rest ticks of the
        walk, cut short by a hit with an enemy within fight_near (and not kept at all with stand set: the
        fight from a retreat's end, where the unit is still hit). True while it fights."""
        s = self.s
        if not self.o["fight"] or s.get("team") is None:
            return False
        f = s.setdefault("fight", {})
        if f.get("since", 0) > tick or (f.get("push") or {}).get("t0", 0) > tick:
            # (ticks of a later game time, the level set back since: only what the pushes taught is kept)
            f = s["fight"] = dict((k, f[k]) for k in ("rate", "sign") if k in f)
            for k in ("hit_at", "actors_at"):
                if s.get(k, 0) > tick:
                    s.pop(k)
            self.send(["+0 stick right 0 0"])
        # (round 404's first fights: half deflection turned the view 1.2 to 2.3 degrees a tick, full
        # deflection 10 to 21 after its first ticks, too fast for a push a sample: three quarters at most)
        rate = f.setdefault("rate", {})
        for k, v in (("x0.75", 3.5), ("x0.5", 1.5), ("y0.5", 0.6)):
            rate.setdefault(k, v)
        f.setdefault("sign", {"x": -1.0, "y": 1.0})
        n = math.hypot(fw[0], fw[1]) or 1.0
        yaw, pitch = math.degrees(math.atan2(fw[1], fw[0])), math.degrees(math.atan2(fw[2], n))
        lp = f.get("push")
        if lp:
            if tick < lp["t0"] + lp["n"] + 2:
                return bool(f.get("on"))
            # what the push that has ended turned the view: the rate for its deflection, and the stick's sign
            turned = ((yaw - lp["yaw"] + 180.0) % 360.0 - 180.0) if lp["axis"] == "x" else pitch - lp["pitch"]
            key = lp["axis"] + str(lp["defl"])
            if abs(turned) >= 0.5 and abs(turned) <= 150.0 and key in f["rate"]:
                if (turned > 0) != (lp["want"] > 0):
                    # (judged at half deflection only: a faster push that turns past the back reads as a
                    # turn the other way)
                    f["wrong"] = f.get("wrong", 0) + (1 if lp["defl"] <= 0.5 else 0)
                    if f["wrong"] >= 2:
                        f["sign"][lp["axis"]] = -f["sign"][lp["axis"]]
                        f["wrong"] = 0
                        self.log("t%d two look pushes went the other way: the %s sign is now %+.0f" % (
                            tick, "side" if lp["axis"] == "x" else "up", f["sign"][lp["axis"]]))
                else:
                    f["wrong"] = 0
                    f["rate"][key] = min(15.0, max(0.2, 0.5 * f["rate"][key] + 0.5 * abs(turned) / lp["n"]))
            self.log("t%d look push %s %+.2f for %d ticks turned %+.1f degrees (wanted %+.1f)" % (
                tick, lp["axis"], lp["sent"], lp["n"], turned, lp["want"]))
            f.pop("push")
        foes = sorted((math.dist(a[3], pos), a) for a in s.get("actors") or () if self.enemy(a[2]))
        foes = [(d, a) for d, a in foes if d <= self.o["fight_range"] and abs(a[3][2] - pos[2]) <= 3.0]
        if not f.get("on"):
            hit = tick - s.get("hit_at", -10000) <= 150
            # (the rest after a fight is cut short by a hit since its end with an enemy within fight_near:
            # round 404's run f walked on through its rest with three of them 0.7 to 1.3 away)
            rest = tick < f.get("rest_until", 0) and not stand and not (
                foes and foes[0][0] <= self.o["fight_near"] and s.get("hit_at", -10000) > f.get("ended", 0))
            if not foes or rest or not (hit or foes[0][0] <= self.o["fight_near"]):
                return False
            f.update({"on": True, "since": tick, "bursts": 0, "pushes": 0, "none": 0,
                      "foes0": len([a for a in s.get("actors") or () if self.enemy(a[2])])})
            self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"])
            s.pop("pending", None)
            s.pop("climb", None)
            self.log("%.1f s t%d: a fight begins at %s: %d enemies within %.1f, the nearest %.1f away%s" % (
                seconds, tick, self.where(pos), len(foes), self.o["fight_range"], foes[0][0],
                ", the shield hit" if hit else ""))
        if tick - f["since"] > self.o["fight_max"]:
            self.fight_end(tick, "its most ticks")
            return False
        if tick - f["since"] >= 100 and tick - s.get("hit_at", -10000) > 250 and \
                (not foes or foes[0][0] > self.o["fight_near"]):
            self.fight_end(tick, "the shield not hit for 250 ticks")
            return False
        if not foes:
            f["none"] += 1
            if f["none"] >= 3:
                self.fight_end(tick, "no enemy near")
                return False
            return True
        f["none"] = 0
        d, a = foes[0]
        # the last target is kept unless another is much nearer (round 404's run f, just inside volume 2,
        # kept its target of the fight before, 7.2 away, with one coming up behind it 2.4 away, and the game
        # put it back to its save a few ticks later with its shield at 0.94)
        for dd, aa in foes:
            if aa[0] == f.get("target") and dd <= max(1.5 * foes[0][0], self.o["fight_near"]):
                d, a = dd, aa
        f["target"] = a[0]
        flat = dxy(a[3], pos)
        want_yaw = math.degrees(math.atan2(a[3][1] - pos[1], a[3][0] - pos[0]))
        ey = (want_yaw - yaw + 180.0) % 360.0 - 180.0
        ep = math.degrees(math.atan2(a[3][2] - pos[2] - 0.25, max(flat, 0.3))) - pitch
        lines = []
        # (a near enemy is wide: within 6 degrees, or the angle 0.45 to its side is at its distance)
        if abs(ey) <= max(6.0, math.degrees(math.atan2(0.45, max(flat, 0.1)))) and abs(ep) <= 8.0:
            # no friend nearer in the line of fire
            clear = True
            for b in s.get("actors") or ():
                if self.enemy(b[2]) or math.dist(b[3], pos) >= d:
                    continue
                by = math.degrees(math.atan2(b[3][1] - pos[1], b[3][0] - pos[0]))
                if abs((by - yaw + 180.0) % 360.0 - 180.0) <= 10.0:
                    clear = False
            if clear:
                lines.append("+0 press right-trigger 15t")
                f["bursts"] += 1
        axis, err = ("x", ey) if abs(ey) > 3.0 else ("y", ep) if abs(ep) > 3.0 else (None, 0.0)
        if axis:
            defl = 0.75 if axis == "x" and abs(err) > 50.0 else 0.5
            key = axis + str(defl)
            ticks = max(1, min(8, int(abs(err) / f["rate"][key] + 0.5)))
            sent = f["sign"][axis] * defl * (1.0 if err > 0 else -1.0)
            lines += ["+0 stick right %.2f 0" % sent if axis == "x" else "+0 stick right 0 %.2f" % sent,
                      "+%dt stick right 0 0" % ticks]
            f["push"] = {"t0": tick, "n": ticks, "axis": axis, "defl": defl, "sent": sent, "want": err,
                         "yaw": yaw, "pitch": pitch}
            f["pushes"] += 1
        if lines:
            self.send(lines)
        if tick - f.get("said", -1000) >= 50:
            f["said"] = tick
            self.log("t%d fighting actor %d (squad %s team %d) %.1f away: the view %+.0f degrees off to the side, "
                     "%+.0f up; %d bursts so far" % (tick, a[0], a[1], a[2], d, ey, ep, f["bursts"]))
        return True

    def stand13(self, seconds, tick, pos, fw):
        """Before volume 13: until script global 21 is set and global 37 reads 0 (the door clear; at most
        hold13_max ticks after global 21), stand on the ramp inside volume 12. True while standing."""
        s = self.s
        g21, g37, g19 = s.get("g21"), s.get("g37"), s.get("g19")
        if g21 is None and g37 is None:
            return False                    # (the globals unread: walk on as the waits allow)
        late = g21 and tick >= s.get("g21_at", tick) + self.o["hold13_max"]
        # global 19 is script 335's own end: set once the last of its waves at the door is down (squad 4's
        # count 0, or its other count 2 or less; round 403); global 37 only says script 327's reminders are
        # over (its fifth clears it)
        if g21 and (g19 or g37 == 0 or late):
            if s.get("stand_said") != "go":
                s["stand_said"] = "go"
                self.log("%.1f s t%d: global 21 set %d ticks ago, global 19 %s, global 37 %s: to the door from %s" % (
                    seconds, tick, tick - s.get("g21_at", tick), g19, g37, self.where(pos)))
            return False
        if s.get("stand_said") != "stand":
            s["stand_said"] = "stand"
            self.log("%.1f s t%d: global 21 %s, global 37 %s: standing on the ramp" % (seconds, tick, g21, g37))
        pend = s.get("pending")
        if pend and tick < pend["t0"] + pend["n"] + 8:
            return True
        if pend:
            s.pop("pending", None)
        spot = self.unframe(self.o["stand13"])
        d = dxy(pos, spot)
        if d > 0.4 and s.get("stand_walks", 0) < 8:
            s["stand_walks"] = s.get("stand_walks", 0) + 1
            self.push(pos, fw, spot, max(4, min(60, int(d / SPEED) + 2)), tick, "stand")
        return True

    def shield(self, seconds, tick, pos, fw):
        """Under shield_low the unit goes back along its own trail (the places it walked with a full shield,
        in the order it walked them, so round walls) to the latest that is retreat_min or more from where it
        is, and stands there until the shield is full again (round 402's run m went back to where its shield
        was last full, 1.07 away and still under fire, and died standing there; round 403). While it stands,
        a body that drops by 0.2 more sends it on to older places of the trail. True while it does."""
        s = self.s
        vit = s.get("vit_now")
        if not vit:
            return False
        trail = s.setdefault("trail", [])
        full = s.setdefault("trail_full", [])
        if len(full) != len(trail):
            # (a trail kept before the list was: its places were all walked with a full shield)
            full[:] = [True] * len(trail)
        if not s.get("retreat") and (not trail or dxy(pos, trail[-1]) >= 0.5):
            # every place walked (so the way back goes round what the walk went round), and whether the
            # shield was full there
            trail.append(pos)
            full.append(vit[3] >= 0.99)
            del trail[:-120], full[:-120]
        if vit[3] >= 0.99 and not s.get("retreat"):
            s["safe"] = pos
            if full:
                full[-1] = True
        if vit[3] < self.o["shield_low"] and not s.get("retreat") and trail:
            far = [i for i, p in enumerate(trail) if dxy(pos, p) >= self.o["retreat_min"]]
            safe = [i for i in far if full[i]]
            ti = safe[-1] if safe else far[-1] if far else 0
            if dxy(pos, trail[ti]) <= 0.5:
                return False
            s["retreat"] = tick
            s["retreat_body"] = vit[2]
            s["retreat_i"] = ti
            s.pop("retreat_last", None)
            s.pop("retreat_stood", None)
            s["retreat_path"] = [p for p in trail[ti:][::-1] if dxy(p, pos) > 0.5 or p is trail[ti]]
            s["retreat_back"] = list(trail[ti:]) + [pos]
            for k in ("return", "return_last", "return_stuck", "return_from"):
                s.pop(k, None)
            sr = s.get("search")
            if sr:
                k = (self.cell_of(sr, pos), self.floor_of(sr, pos))
                sr["fails"][k] = sr["fails"].get(k, 0) + 2
            self.send(["+0 stick left 0 0"])
            for k in ("pending", "climb"):
                s.pop(k, None)
            self.log("%.1f s t%d: shield %.2f at %s: back along the trail to %s, %.2f away, by %d places" % (
                seconds, tick, vit[3], self.where(pos), self.where(trail[ti]), dxy(pos, trail[ti]),
                len(s["retreat_path"])))
            self.retreat_step(tick, pos, fw)
            return True
        if s.get("retreat"):
            pend = s.get("pending")
            if pend and tick < pend["t0"] + pend["n"] + 5:
                return True
            s.pop("pending", None)
            if tick - s["retreat"] <= 900 and self.retreat_step(tick, pos, fw):
                return True
            if vit[3] >= 0.95 or tick - s["retreat"] > 900:
                back = s.pop("retreat_back", None) or []
                if back:
                    k = min(range(len(back)), key=lambda i: dxy(pos, back[i]))
                    s["return"], s["return_from"] = back[k + 1:], tick
                self.log("t%d shield %.2f at %s: forward again by %d places of the trail" % (
                    tick, vit[3], self.where(pos), len(s.get("return") or ())))
                s.pop("retreat", None)
                s.pop("retreat_stood", None)
                return False
            if vit[2] < s.get("retreat_body", 1.0) - 0.2:
                s["retreat_body"] = vit[2]
                ti = s.get("retreat_i", 0)
                older = [i for i in range(ti) if dxy(trail[i], trail[ti]) >= 1.0 and full[i]] \
                    if ti < len(trail) else []
                if older:
                    s["retreat_i"] = older[-1]
                    s["retreat_path"] = trail[older[-1]:ti][::-1]
                    self.log("%.1f s t%d: body %.2f still falling at %s: further back to %s by %d places" % (
                        seconds, tick, vit[2], self.where(pos), self.where(trail[older[-1]]),
                        len(s["retreat_path"])))
                    self.retreat_step(tick, pos, fw)
                    return True
            s["retreat_stood"] = tick       # (standing at the retreat's end: play() may fight from here)
            return True
        return False

    def returning(self, tick, pos, fw):
        """After a retreat: forward again along the places it went back by, to where the shield fell, and
        only then the walk, its known way taken up at the nearest place (round 404's run c went 14 back
        round two corners, then pushed at its way's next place through the walls and gave the way up). A
        place not reached after two pushes is skipped; at most 900 ticks. True while places are left."""
        s = self.s
        path = s.get("return")
        if path is None:
            return False
        pend = s.get("pending")
        if pend and tick < pend["t0"] + pend["n"] + 5:
            return True
        s.pop("pending", None)
        last = s.get("return_last")
        s["return_stuck"] = s.get("return_stuck", 0) + 1 if last is not None and dxy(pos, last) < 0.2 else 0
        s["return_last"] = pos
        if path and s["return_stuck"] >= 2:
            path.pop(0)
            s["return_stuck"] = 0
        while path and dxy(pos, path[0]) < 0.45:
            path.pop(0)
        if not path or tick - s.get("return_from", tick) > 900:
            for k in ("return", "return_last", "return_stuck", "return_from", "hint_i"):
                s.pop(k, None)
            self.log("t%d forward again to %s: the walk goes on" % (tick, self.where(pos)))
            return False
        d = dxy(pos, path[0])
        self.push(pos, fw, path[0], max(4, min(60, int(d / SPEED) + 3)), tick, "away")
        return True

    def retreat_step(self, tick, pos, fw):
        """The next push of a retreat along its path of trail places: True while places are left."""
        s = self.s
        path = s.get("retreat_path") or []
        last = s.get("retreat_last")
        s["retreat_stuck"] = s.get("retreat_stuck", 0) + 1 if last is not None and dxy(pos, last) < 0.2 else 0
        s["retreat_last"] = pos
        if path and s["retreat_stuck"] >= 2:
            # (two pushes that moved nothing: that place is not reached from here; the next one)
            self.log("t%d the retreat's place %s not reached from %s: skipped" % (
                tick, self.where(path[0]), self.where(pos)))
            path.pop(0)
            s["retreat_stuck"] = 0
        while path and dxy(pos, path[0]) < 0.45:
            path.pop(0)
        if not path:
            s.pop("retreat_last", None)
            return False
        d = dxy(pos, path[0])
        self.push(pos, fw, path[0], max(4, min(60, int(d / SPEED) + 3)), tick, "away")
        return True

    def threads(self, tick, scripts, pos):
        """The script threads watched: what each evaluates, when it changes."""
        s = self.s
        try:
            ths = scripts[1] if scripts else None
            if not ths:
                return
            seen = s.setdefault("threads", {})
            for th in ths:
                if th[2] in WATCHED_SCRIPTS:
                    what = ",".join("%s%s" % (fr[0][0], fr[1] if len(fr) > 1 else "") for fr in th[5][:4])
                    if seen.get(th[2]) != what:
                        seen[th[2]] = what
                        self.log("t%d script %d now in %s at %s" % (tick, th[2], what, self.where(pos)))
            alive = set(th[2] for th in ths)
            for n in list(seen):
                if n not in alive:
                    del seen[n]
                    self.log("t%d script %d has ended" % (tick, n))
        except (TypeError, IndexError, KeyError):
            pass

    def extras(self, seconds, tick, reads, pos):
        """The unit's vitality, the script globals, the structure, the cutscene flags and the switch
        records: what changed since the last sample, to the log; the globals and the shield kept."""
        s = self.s
        seen = s.setdefault("ex", {})
        vit = f4(reads.get(VITALITY))
        s["vit_now"] = vit
        if vit and (seen.get("vit") is None or abs(vit[2] - seen["vit"][2]) > 0.005 or
                    abs(vit[3] - seen["vit"][3]) > 0.02):
            self.log("%.1f s t%d: body %.2f of %.2f, shield %.2f of %.2f at %s" % (
                seconds, tick, vit[2], vit[0], vit[3], vit[1], self.where(pos)))
            seen["vit"] = vit
        now = {"structure": reads.get(STRUCTURE), "flags": reads.get("g_4e0350->0x1e0")}
        for n in GLOBALS:
            v = reads.get(global_spec(n))
            now["g%d" % n] = v & 0xff if isinstance(v, int) else None     # a boolean: its low byte
        for k in sorted(now):
            if now[k] != seen.get(k):
                self.log("%.1f s t%d: %s reads %s (was %s) at %s" % (seconds, tick, k, now[k], seen.get(k),
                                                                    self.where(pos)))
                seen[k] = now[k]
        for n in sorted(FLAGS):
            v = f3(reads.get(FLAGS[n]))
            if v and seen.get("flag%d" % n) != v:
                seen["flag%d" % n] = v
                self.log("t%d: cutscene flag %d at %s, %.2f from the unit" % (tick, n, self.where(v), math.dist(v, pos)))
        for n in DEVICES_WATCHED:
            sp = device_specs(n)
            place = f3(reads.get(sp[1]))
            vals = [reads.get(sp[2]), reads.get(sp[3])]
            vals = [struct.unpack("<f", v)[0] if isinstance(v, (bytes, bytearray)) and len(v) == 4 else
                    v if isinstance(v, float) else None for v in vals]
            if place and (seen.get("dp%d" % n) is None or math.dist(place, seen["dp%d" % n]) > 0.3):
                seen["dp%d" % n] = place
                self.log("t%d: device %d at %s, %.2f from the unit" % (tick, n, self.where(place),
                                                                     math.dist(place, pos)))
            s.setdefault("dev", {})[n] = vals[1] if place else None
            key = tuple(None if v is None else round(v, 1) for v in vals)
            if place and seen.get("dv%d" % n) != key:
                seen["dv%d" % n] = key
                self.log("t%d: device %d position %s power %s" % (tick, n, *("-" if v is None else "%.2f" % v
                                                                               for v in vals)))
        n = reads.get(SWITCHES)
        if isinstance(n, int) and 0 < n < 64 and seen.get("switches") != n:
            seen["switches"] = n
            for i in range(min(n, SWITCH_RECORDS)):
                r = reads.get(switch_spec(i))
                if isinstance(r, int):
                    vol, src, dst = r & 0xffff, (r >> 16) & 0xffff, (r >> 32) & 0xffff
                    self.log("structure switch record %d of %d: trigger volume %d, in structure %d, to structure %d"
                             % (i, n, vol, src, dst))
        was21 = s.get("g21")
        s["g21"], s["g37"], s["g19"] = now["g21"], now["g37"], now["g19"]
        s["g24"], s["g36"] = now["g24"], now["g36"]
        if s["g21"] and not was21:
            s["g21_at"] = tick
        elif not s["g21"]:
            s.pop("g21_at", None)
