#!/usr/bin/env python3
"""The eighth to the fifteenth level for drive.py: what each level's scripts wait for, in order, and the way from one
to the next, planned while the game runs.

The levels before these have ways written down place by place (drive.py's HINTS). Here the driver has only the goals:
the way to each is planned from where the unit stands, over the floors of the player's own map file, by a process of
its own (Planner), so that neither the game nor link.py waits for it. A place that held the unit costs more in the
next plan. Nothing read from the map file is written down, but for the floor grids, which take up to a minute each to
lay out: they are kept in build/play/grids, and run.py --clean deletes them.

    python3 port/play/later.py --data FOLDER --volumes 107 --structure 0 -- -441.8,31.1,15.7 5

prints the way from a place to a trigger volume (or to another place), as the driver would walk it.
"""

import argparse
import fcntl
import heapq
import json
import math
import os
import pickle
import struct
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
GRIDS = os.path.join(os.path.dirname(os.path.dirname(HERE)), "build", "play", "grids")

# "friends": the teams that do not harm the player's own there. "goals": a number is a trigger volume, the level's own
# number and its thousand (5000 for the eighth level, 6000 for the ninth and so on). A name is a wait or a control, told
# in the level's "waits":
#   ("wait", condition...)            stand, or go to the enemies that are left, until one of the conditions holds
#   ("hold", condition...)            stand still for it: on a ship or a carrier that moves
#   ("use", (x, y, z), condition...)  go to a control and hold the action button before it until one holds
#                                     (or the numbers of its script objects: the nearest of them, where it is by then; and
#                                     before the conditions the side to use it from, (x, y) from its middle)
#   ("stand", (x, y, z), condition...)  go there and wait there, or go to the enemies near it
#   ("aboard", (n, r), condition...)  keep r from the middle of the object n, which moves, on the side away from the enemies
#   ("fall", (x, y, z), condition...)   go to the edge of the hole round it (3 wide, or a fourth number) and in
#   ("leap", (x, y, z), (x, y, z), condition...)  jump to the first place from the second
# and a condition is one of
#   ("global", n)  the level's global n is set          ("clear", n)  it is 0
#   ("device", n, least)  the device with script object n is at least so far; ("device", n, least, most) between the two
#   ("structure", n)  the level has gone over to it     ("runs", n)  script n has begun
#   ("ended", n)  it ran and is over                    ("ticks", n)  so many since this step began
#   ("below", z)  the unit is lower than that; ("below", z, (x, y, ..), r) and within r of that place, seen from above
#                                                       ("again", n)  the device is back at 0: from the first step again
#   ("above", z)  the unit stands higher than that      ("lost", z)  it stands lower: from the first step again
#   ("presses", n)  the button was held before the control so often: where nothing else tells that it has answered
#   ("inside", n)  the unit is in the level's volume n  ("near", (x, y, z), r)  it is so near a place
# "carried": from where to where a column carries whoever stands in it, by structure. "at once": volumes that count as soon as the
# unit is in them. "middle": the line a car goes along, by the goal that is a stand on it: which of x and y stays, and at what.
# "machines": what is not in a structure's floors and does not move while the unit is on it, by script object, where it was
# placed or so far from there. "switches": the volumes in which the level goes over from a structure to another. "both": those in
# which a script of it waits until every player is inside.
def plug(control, device, hole):
    """The tenth level's way down, over and over: one of the four controls on a piston lets it fall into its shaft, where
    it breaks the plug. The way on is after it, while it is down: it stays there as long as somebody is in the shaft, and
    fills the hole again when it has gone up."""
    down = ("below", hole[2] - 2.0, hole, 6.0)      # (elsewhere it has fallen beside the way)
    return (("use", tuple(range(control, control + 4)), ("device", device, 0.5), down),
            ("wait", ("device", device, 0.97), ("ticks", 200), down), ("fall", hole, down, ("again", device)))


LEVELS = {
    121: {
        "name": "eighth", "thousand": 5000, "friends": (2,),
        "machines": {0: (105,)},
        "goals": (5008, 5014, 5016, "land8", 5021, 5023, 5022, 5024, 5027, "bridge8", 5025, 5038, 5039, 5040, 5041, 5043,
                  5047, 5048, 5049, 5050, 5051, 5052, 5053, 5075, 5068, 5070, 5071, 5072, 5073, 5087, 5089, 5090, 5093,
                  5095, 5099, 5100, 5000, 5101, 5102, 5105, 5103, 5106, 5108, "guard8", 5110, "over8"),
        "waits": {
            "land8": (("wait", ("runs", 198), ("ticks", 14000)),),
            "bridge8": (("use", (106,), ("device", 105, -1.0, 0.9)),),
            "guard8": (("wait", ("ticks", 1500)),),
        },
        "switches": ((0, 0, 1), (2, 1, 0)),
    },
    112: {
        "name": "ninth", "thousand": 6000, "friends": (2,),
        # (each ship at both ends of its way, with the gangways there)
        "machines": {0: ((86, (-133.70, -133.70, 0.0)), 108, 86, 109), 2: (87, (87, (133.70, 133.70, 0.0)), 111, 112)},
        "goals": (6011, 6012, 6013, 6017, 6019, 6018, 6020, 6021, 6022, 6025, "ship9", 6027, "ride9", 6031, 6032,
                  "hall9", "lift9", "down9", 6037, 6038, 6043, 6044, 6045, 6046, 6057, 6058, 6059, 6060, 6062, "lift9b",
                  "up9", 6065, "out9", 6068, 6070, 6073, "ship9b", "ride9b", 6080, 6081, 6082, 6089, "board9", "over9"),
        "waits": {
            # (it goes on once the armoured pair is beaten. Beside the landing, for on it the ship kills; and not to those on
            # board before it lies still: the gap is deep)
            "ship9": (("stand", (-6.4, -185.9, 18.6), ("device", 86, 0.7), ("ticks", 20000)),
                      ("stand", (-6.4, -185.9, 18.6), ("near", (-6.4, -185.9, 18.6), 1.2)),
                      ("hold", ("device", 86, 0.999), ("ticks", 4000))),
            "ride9": (("use", (93,), ("device", 86, -1.0, 0.95)), ("aboard", (86, 1.9), ("device", 86, -1.0, 0.01), ("ticks", 9000))),
            # (the lift is away, its shaft open, and no enemy is worth a walk across it)
            "hall9": (("stand", (153.2, -26.5, 18.6), ("near", (153.2, -26.5, 18.6), 1.2)),
                      ("hold", ("device", 88, -1.0, 0.01), ("ticks", 9000))),
            # (the lift goes once the control has been used and the unit stands on its plate, in from the side away from it)
            "lift9": (("use", (90,), ("ended", 196), ("structure", 3), ("ticks", 900)),
                      ("use", (90,), ("ended", 196), ("structure", 3), ("ticks", 6000)),     # (from the hall's far side it takes longer)
                      ("fall", (146.8, -24.4, 19.4, 0.6), ("near", (146.8, -24.4, 19.4), 0.4)),
                      ("fall", (148.7, -24.4, 19.4, 3.0), ("structure", 3))),
            # (and out by the cabin's open end)
            "down9": (("hold", ("device", 88, 0.99)), ("fall", (29.6, -40.3, -52.5, 9.0), ("near", (29.6, -40.3, -52.5), 0.5))),
            # (its control rides on its plate, which has one open side)
            "lift9b": (("fall", (-71.0, -40.3, -52.5, 0.6), ("near", (-71.0, -40.3, -52.5), 0.4)),
                       ("fall", (-71.0, -40.3, -52.5, 0.6), ("near", (-71.0, -40.3, -52.5), 0.4)),
                       ("fall", (-72.6, -40.3, -52.5, 3.0), ("near", (-72.6, -40.3, -52.5), 0.45)),
                       ("use", (106,), (0.95, 0.0), ("device", 89, 0.02), ("structure", 4)),
                       ("use", (106,), (0.95, 0.0), ("device", 89, 0.02), ("structure", 4)),
                       ("fall", (-72.7, -40.3, -52.6, 3.0), ("structure", 4))),
            "up9": (("hold", ("device", 89, 0.99)),),
            # (the cabin is open in the middle of its east side only, 0.8 wide)
            "out9": (("fall", (-189.4, -56.2, 19.4, 3.0), ("near", (-189.4, -56.2, 19.4), 0.2), ("ticks", 400)),
                     ("fall", (-187.5, -56.2, 19.4, 4.0), ("near", (-187.5, -56.2, 19.4), 0.6), ("inside", 68))),
            "ship9b": (("use", (91,), ("device", 87, 0.02)),),
            "ride9b": (("aboard", (87, 1.9), ("device", 87, 0.999)),),
            # (the last one there floats on a car of its own: a script counts how often it has been boarded)
            "board9": (("board", (137,), ("global", 26)),),
        },
        "switches": ((2, 3, 1), (6, 4, 2)),
        "both": (6027, 6029, 6034, 6041, 6042, 6063, 6076, 6077),
    },
    107: {
        "name": "tenth", "thousand": 7000, "friends": (3, 7),
        "edges": ("ride10",),
        "goals": ("down10a", "down10b", 7002, 7020, "down10c", 7003, 7022, 7023, "down10d", 7004, 7024, "down10e", 7005,
                  "plug10", 7064, "ride10", 7033, "down10f", 7035, "down10g", 7007, 7036, 7037, 7038, 7039, 7040,
                  "down10h", 7008, 7041, 7043, 7044, 7045, "down10i", 7009, 7051, 7052, 7053, 7054, 7055, "down10j",
                  "down10k", 7010, "down10l", "down10m", 7012, 7058, 7059, 7013, "last10", "over10"),
        "waits": {
            "down10a": plug(445, 414, (-458.25, 31.07, 55.0)),
            "down10b": plug(449, 403, (-441.77, 31.07, 19.7)),
            "down10c": plug(453, 404, (-435.80, 62.54, 16.2)),
            "down10d": plug(457, 405, (-408.82, 113.55, 12.7)),
            "down10e": plug(461, 406, (-402.85, 145.02, 9.2)),
            "down10f": plug(465, 421, (-220.27, 130.57, 1.8)),
            "down10g": plug(469, 407, (-204.01, 145.02, -1.9)),
            "down10h": plug(473, 408, (-224.09, 106.33, -5.4)),
            "down10i": plug(477, 432, (-224.09, 76.53, -9.1)),
            "down10j": plug(481, 409, (-192.59, -9.67, -12.6)),
            "down10k": plug(485, 431, (-185.59, -9.66, -16.1)),
            # (78 down, through volume 57 on the way)
            "down10l": plug(489, 429, (-171.79, -9.66, -22.8)),
            "down10m": plug(493, 430, (-171.79, -9.66, -100.68)),
            # (the car's four locks, a control on each of its corners, and the switch that comes up when they are off)
            "plug10": (("use", (498,), ("device", 400, 0.5)), ("use", (499,), ("device", 401, 0.5)),
                       ("use", (500,), ("device", 402, 0.5)), ("use", (497,), ("device", 399, 0.5)),
                       ("wait", ("device", 391, 0.98), ("global", 72)), ("use", (391,), (-0.85, 0.0), ("global", 72)),
                       ("stand", (-386.6, 143.0, 1.2), ("global", 24))),
            # (at the far end the doorway's sill is 1.5 above the landing: up on the car's rim, from there onto what stands on the
            # landing, and from that in over the sill)
            "ride10": (("hold", ("device", 423, 0.9), ("device", 440, 0.98), ("ticks", 14000)),
                       # (across: its gate opens once those there are beaten, and some do not come by themselves)
                       ("wait", ("device", 423, 0.9), ("ticks", 9000)), ("wait", ("device", 440, 0.98), ("ticks", 1800)),
                       ("fall", (-221.6, 148.2, 2.0, 14.0), ("near", (-221.6, 148.2, 2.0), 0.4), ("inside", 33)),
                       ("leap", (-219.65, 149.4, 3.1), (-221.6, 148.2, 1.5), ("above", 2.6), ("inside", 33)),
                       ("leap", (-219.0, 153.4, 2.7), (-219.65, 149.5, 3.1), ("inside", 33), ("lost", 2.0))),
            "last10": (("wait", ("ticks", 6000)),),
        },
        "switches": ((0, 0, 1), (1, 1, 2)),
        "both": (7056, 7064),
        "machines": {0: (392,)},
    },
    79: {
        "name": "eleventh", "thousand": 8000, "friends": (3, 7),
        "at once": (8017,),                     # (its scene puts the unit on the car some 40 ticks after it has come in)
        "middle": {"car11": (1, -39.3)},
        "goals": (8000, 8005, 8030, 8031, 8032, 8033, 8006, 8029, 8066, 8067, 8034, 8035, 8036, 8072, 8016, 8078, 8071,
                  8007, 8012, 8037, 8038, 8039, 8040, 8013, 8075, 8042, 8045, "back11", "cover11", 8043, 8044, 8046, 8014, 8017, "car11",
                  "land11", 8015, "over11"),
        "waits": {
            # (guns far off fire at whoever stands in volume 42, and the game makes the checkpoint its script asks for there only
            # once nobody does: a unit that went on from there lost eight lives, each from volume 75 on)
            "back11": (("fall", (287.96, -36.15, -197.47, 14.0), ("near", (287.96, -36.15, -197.47), 1.0), ("ticks", 900)),),
            "cover11": (("stand", (287.96, -36.15, -197.47), ("ticks", 900)),),
            # (a scene of the game's own puts the unit on the car, which takes some five minutes over the gap)
            "car11": (("hold", ("global", 72)),),
            # (over its middle and down onto the landing)
            "land11": (("fall", (285.5, -38.0, 791.5, 14.0), ("near", (285.5, -38.0, 791.5), 1.0)),
                       ("fall", (297.0, -37.0, 790.6, 14.0), ("inside", 26), ("inside", 70))),
        },
        "switches": ((0, 0, 1), (1, 1, 0), (2, 1, 2), (3, 2, 1), (4, 2, 3)),
        # (its structures lie up to 1,700 apart: one grid over all of them would not fit into memory)
        "near": {0: (0, 5, 50, 51, 52, 53, 54, 55, 65), 3: (14, 17, 18, 19, 20, 21, 22, 23, 24, 25), 4: (15, 26, 27, 28, 70)},
    },
    143: {
        "name": "twelfth", "thousand": 9000, "friends": (2,),
        "edges": ("room12", 9105, 9111, 9115, "tube12b"),                   # (a shaft is beside it: a fight's steps only where the floor goes on)
        # (two columns that carry upwards, from each of the round room's floors to the next)
        "carried": {2: (((-185.1, -142.6, -88.85), (-184.2, -141.6, -85.85)), ((-186.0, -144.1, -85.85), (-185.2, -143.2, -82.85))),
                    5: (((350.5, -172.0, -9.4), (350.5, -170.5, -7.0)),)},
        "goals": ("first12", 9042, 9011, 9043, 9044, "hole12", 9012, "door12", 9081, 9089,
                  9085, "lift12", 9090, 9056, "room12", "up12", 9141, 9095,
                  9096, 9013, 9101, 9104, 9110, 9105, 9111, 9112, 9113, 9115, 9014, 9015, "tube12", 9116, 9117, "tube12b", 9016, 9108, 9109, 9017,
                  9077, 9078, 9076, 9073, 9074, 9075, 9018, 9047, "last12", 9055, "over12"),
        "waits": {
            # (the first door's scripts wait for the player beside one of two things that stand at its sides)
            "first12": (("stand", (-215.1, -128.2, 21.3), ("global", 35), ("ticks", 3600)),
                        # (a unit that can be hurt is longer about the waves before it)
                        ("stand", (-215.1, -128.2, 21.3), ("global", 35), ("device", 328, 0.8)), ("wait", ("device", 328, 0.8))),
            # (a comrade unlocks the lid of a hole once the room is won and the player stands beside; down through it)
            "hole12": (("stand", (-216.2, -77.1, 21.7), ("runs", 242), ("below", 12.0, (-216.2, -77.1), 9.0)),
                       ("fall", (-216.46, -75.8, 21.7, 1.6), ("below", 12.0))),
            "door12": (("stand", (-217.0, -99.8, 8.1), ("device", 373, 0.8)),),
            # (a lid that opens over a shaft, not a floor that goes down)
            "lift12": (("stand", (-179.7, -135.3, 6.2), ("device", 306, 0.98), ("ticks", 1500)),
                       ("fall", (-179.73, -135.27, 6.2, 2.0), ("inside", 90), ("below", 2.0))),
            # (the round room's two halves, in the order the script draws; each is over once its enemies are beaten and the player
            # has left its alcove)
            "room12": (("wait", ("runs", 353), ("runs", 354), ("global", 14), ("global", 15)),
                       ("fall", (-191.2, -136.4, -85.9, 3.0), ("inside", 57), ("global", 14), ("runs", 354), ("ticks", 9000)),
                       ("wait", ("global", 61), ("global", 14), ("runs", 354), ("ticks", 5000)),
                       ("stand", (-186.5, -135.5, -85.8), ("global", 14), ("runs", 354), ("ticks", 3000)),
                       ("stand", (-166.4, -139.9, -89.3), ("inside", 93), ("global", 15)),
                       ("wait", ("global", 62), ("global", 15), ("ticks", 5000)),
                       ("stand", (-171.5, -136.5, -88.8), ("global", 15), ("ticks", 3000)),
                       ("fall", (-191.2, -136.4, -85.9, 3.0), ("inside", 57), ("global", 14)),
                       ("wait", ("global", 61), ("global", 14), ("ticks", 5000)),
                       ("stand", (-186.5, -135.5, -85.8), ("global", 14)),
                       ("stand", (-179.3, -134.7, -82.3), ("global", 69)),
                       ("wait", ("clear", 25), ("ticks", 300))),
            # (the lift that carries upwards has no floor: into its middle, and up)
            "up12": (("fall", (-179.73, -135.27, -82.35, 2.5), ("inside", 90)), ("hold", ("ticks", 150))),
            # (two tubes without a floor that carry along them, each from one building to the next)
            "tube12": (("stand", (114.0, -172.0, -15.6), ("near", (114.0, -172.0, -15.6), 1.0)),
                       # (from the middle of its mouth: beside that is a gap down to the tube's outside)
                       ("fall", (114.0, -172.0, -15.6, 3.0), ("near", (114.0, -172.0, -15.6), 0.2), ("ticks", 300)),
                       ("fall", (158.0, -172.0, -15.6, 46.0), ("near", (158.0, -172.0, -15.6), 2.5))),
            "tube12b": (("stand", (206.5, -172.0, -15.6), ("near", (206.5, -172.0, -15.6), 1.0)),
                        ("fall", (206.5, -172.0, -15.6, 3.0), ("near", (206.5, -172.0, -15.6), 0.2), ("ticks", 300)),
                        ("fall", (250.0, -172.0, -15.65, 44.0), ("near", (250.0, -172.0, -15.65), 2.5))),
            "last12": (("wait", ("runs", 271)),),
        },
        "switches": ((1, 0, 1), (2, 1, 0), (3, 1, 2), (4, 2, 3), (5, 3, 4), (6, 4, 5), (7, 5, 4), (119, 3, 2), (123, 4, 3)),
    },
    75: {
        "name": "thirteenth", "thousand": 10000, "friends": (3,),
        "open": (7, 8, 11, 43, 44),     # (an actor went through 11; at each of the others stands one that opens by itself)
        "goals": (10005, 10006, 10007, 10000, 10051, 10012, 10013, 10066, 10016, 10020, 10022, 10003, 10025, 10026,
                  10027, 10033, 10034, 10048, 10045, 10046, 10068, 10035, "over13"),
        "waits": {},
        "switches": ((0, 0, 1), (1, 1, 0), (2, 1, 0), (3, 0, 1)),
    },
    74: {
        "name": "fourteenth", "thousand": 11000, "friends": (2,),
        "machines": {1: (144, 146, 147), 2: (158,)},   # (the lift, at the top of its way)
        "goals": (11004, 11005, 11006, 11007, 11008, 11010, 11019, 11014, "door14", "ring14a", "ring14b", 11027, 11028,
                  11029, 11036, 11001, 11037, 11038, 11041, 11043, 11046, "lift14", 11050, 11051, 11052, "shaft14",
                  11054, 11058, 11055, "over14"),
        "waits": {
            # (the door ahead shuts and is then drawn up with its wall: whoever stands under it is crushed)
            "door14": (("stand", (457.6, -172.1, 98.8), ("device", 163, 0.98)),),
            # (two carriers over the deep room, each let go once the unit stands on it; their shapes are not in the floors)
            "ring14a": (("fall", (452.4, -172.1, 99.8, 7.0), ("near", (452.4, -172.1, 99.8), 0.9)),
                        # (over the middle of the platform, a cross with narrow arms)
                        ("fall", (443.7, -172.0, 99.7, 11.0), ("near", (443.7, -172.0, 99.7), 0.5)),
                        ("fall", (443.7, -174.4, 99.7, 11.0), ("inside", 15)), ("hold", ("device", 148, 0.96), ("ticks", 1500))),
            "ring14b": (("fall", (421.8, -191.6, 99.7, 14.0), ("inside", 17)), ("hold", ("device", 150, 0.96), ("ticks", 1500)),
                        ("fall", (404.6, -172.0, 99.7, 14.0), ("inside", 25))),
            # (the control rides on the lift; the door before the shaft waits for the talk after volume 51)
            "lift14": (("use", (162,), (0.0, -0.75), ("device", 158, -1.0, 0.995)),
                       ("hold", ("device", 158, -1.0, 0.01), ("ticks", 1800))),
            "shaft14": (("stand", (409.0, -48.6, 112.7), ("device", 161, 0.9)),
                        ("fall", (416.0, -48.8, 112.2, 9.0), ("structure", 4))),
        },
        "switches": ((0, 0, 1), (1, 1, 2), (2, 2, 1), (3, 2, 4)),
        "both": (11048,),
    },
    81: {
        "name": "fifteenth", "thousand": 12000, "friends": (2, 3, 5),
        "jump": 1.1,                            # (the ledges of its last hall: elsewhere a way over such a step holds the unit)
        "goals": (12048, 12047, 12049, 12019, 12000, 12017, 12020, 12025, 12027, 12004, 12006, 12033, 12037, 12038, "car15", 12057,
                  12058, "board15", 12060, 12045, 12080, 12067, 12068, 12043, 12064, 12039, 12008, 12055, "last15",
                  "over15"),
        "waits": {
            # (the great car comes past outside, and a scene of the game's own puts the unit on it)
            "car15": (("wait", ("runs", 423), ("ticks", 9000)),),
            # (it goes on only once the three crews that hold it up are beaten)
            "board15": (("board", (60, 61, 62), ("runs", 397)),),
            # (on the round floor in the middle of the last hall: its one there falls only after his helpers and his shield)
            "last15": (("stand", (-26.0, 197.0, 25.5), ("global", 20)),),
        },
        "switches": ((0, 0, 1), (1, 1, 0), (2, 1, 0), (3, 0, 1), (4, 1, 0), (5, 0, 1), (6, 0, 1), (7, 1, 0), (8, 0, 2), (34, 2, 0),
                     (35, 0, 2)),
    },
}
ALL_GOALS = tuple(g for lv in LEVELS.values() for g in lv["goals"])

INSIDE = 45             # ticks inside a volume before its wait counts as passed: a script asks once in 30 at the most
ARRIVED = 0.3           # so near a place of the way counts as come to
JUMP = 0.95             # so high a ledge a crouched jump comes onto
DROP = 8.0              # so far down a way may go over an edge
MARGIN, UNDER, OVER = 25.0, 60.0, 60.0      # what a grid takes in round the level's volumes
MOST = 900000           # the places one plan looks at
STEEP = 1.0             # a floor that rises more than this for each step along it does not carry a unit up
HELD = 30.0             # what a place that held the unit costs more
AHEAD_FREE = 16         # GB of memory that must be free before floors are laid out ahead: the largest structure takes 7


def level_of(goal):
    """The level (its count of trigger volumes) that a goal belongs to, or None."""
    return next((n for n, lv in LEVELS.items() if goal in lv["goals"]), None)


# ---- the planner's own process

class Floors:
    """One level's floors, structure by structure, and the ways over them."""

    def __init__(self, folder, volumes, kept=None):
        sys.path.insert(0, HERE)
        import ways
        self.w, self.f = ways, ways.menu_fight
        self.f.STEP, self.f.JUMP, self.f.DROP = ways.STEP, LEVELS.get(volumes, {}).get("jump", JUMP), DROP
        self.memory, self.reads = ways.level(folder, volumes)
        self.volumes, self.kept, self.grids = volumes, kept, []
        self.boxes = dict((i, ways.drive.box(self.reads, i)) for i in range(volumes))
        self.doors = self.shut_doors()

    def shut_doors(self):
        """The doors that nothing in the level ever opens, as boxes: they do not open by themselves, and neither a script
        nor a device group has them. They are walls to the player."""
        m, got = self.memory, []
        n, a = m.list(m.scenario + self.w.MACHINES)
        for i in range(n):
            _, name, place, yaw, flags = m.machine(i)
            at = a + i * self.w.MACHINE_SIZE
            if i in LEVELS.get(self.volumes, {}).get("open", ()):
                continue                    # (an actor was seen to go through it)
            if not flags & 1 or name >= 0 or m.word(at + 0x38) & 1 or m.get(at + 0x34, "<hh") != (-1, -1):
                continue                    # (0x38: how it is placed, 1 is open; 0x34: its two groups)
            corners = [p for surface, _ in m.shape(i) for p in surface]
            if not corners:
                continue
            c, s = math.cos(yaw), math.sin(yaw)
            axes = ((c, s, 0.0), (-s, c, 0.0), (0.0, 0.0, 1.0))
            own = [[sum(axis[k] * (p[k] - place[k]) for k in range(3)) for p in corners] for axis in axes]
            low, size = [min(q) for q in own], [max(q) - min(q) for q in own]
            if size[2] > 1.0 and min(size[:2]) < 0.6 < max(size[:2]):
                got.append(axes + (tuple(place[k] + sum(low[j] * axes[j][k] for j in range(3)) for k in range(3)), tuple(size)))
        return got

    lifts = ()              # the feet of the columns that carry upwards
    no_jumps = False        # whether the question asked is for a way without one
    carried = {}            # place -> the places a column there carries to, for the question asked

    def region(self, st, extent=None):
        """What the level's volumes take up, or a structure's own where the level names them, with a margin; the few that
        lie far off do not count. With the structure's extent only the volumes inside that, where the box gets smaller by it: nobody
        comes to the others in it (one level's lie 1,700 apart and 1,100 one over the other, and its second structure took 4 GB
        and some minutes)."""
        free = [i for i, b in self.boxes.items() if b and self.memory.carrier(i) < 0]
        own = LEVELS.get(self.volumes, {}).get("near", {}).get(st)
        whole = self.box_round(free if own is None else [i for i in free if i in own])
        if own is None and extent:
            there = [i for i in free if all(extent[2 * k] <= v <= extent[2 * k + 1] for k, v in enumerate(self.w.drive.centre(self.boxes[i])))]
            if len(there) > 2:
                size = lambda r: (r[1] - r[0]) * (r[3] - r[2]) * (r[5] - r[4])
                return min(whole, self.box_round(there), key=size)
        return whole

    def box_round(self, volumes):
        """The box round those volumes, with the margin."""
        at = [[], [], []]
        for i in volumes:
            b = self.boxes[i]
            for n in range(8):
                for k in range(3):
                    at[k].append(b[3][k] + sum(b[j][k] * b[4][j] * (n >> j & 1) for j in range(3)))
        ends = [(q[len(q) // 200], q[-1 - len(q) // 200]) for q in map(sorted, at)]
        return (ends[0][0] - MARGIN, ends[0][1] + MARGIN, ends[1][0] - MARGIN, ends[1][1] + MARGIN,
                ends[2][0] - UNDER, ends[2][1] + OVER)

    def grid(self, st):
        """The ways over a structure's floors: the two used last are kept."""
        for g in self.grids:
            if g[0] == st:
                return g[1]
        path = os.path.join(self.kept, "%d.%d.pickle" % (self.volumes, st)) if self.kept else None
        mesh = self.f.Mesh()
        if path:
            self.keep(st, path)
            with open(path, "rb") as f:
                got = pickle.load(f)
        else:
            got = self.lay(st)
        mesh.floors, mesh.solid, mesh.low = got["floors"], got["solid"], got["low"]
        self.grids = [(st, self.f.Ways(mesh))] + self.grids[:1]
        return self.grids[0][1]

    def keep(self, st, path):
        """Lays a structure's floors out into its file, if they are not there yet. Two processes may want the same ones (the planner, and the
        one that lays them out ahead of it): the second waits for the first one's file."""
        os.makedirs(self.kept, exist_ok=True)
        with open(path + ".lock", "w") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            if not os.path.exists(path):
                part = "%s.%d" % (path, os.getpid())
                with open(part, "wb") as f:
                    pickle.dump(self.lay(st), f, 4)
                os.replace(part, path)

    def lay(self, st):
        """A structure's floors, laid out from the level's map file: {"floors", "solid", "low"}."""
        self.memory.structure(st)
        frame = self.w.Frame((0.0, 0.0, 0.0), 0.0)
        # (and the level's own machines that are floors as they are placed)
        also = LEVELS.get(self.volumes, {}).get("machines", {}).get(st, ())
        more = [([[p[k] + off[k] for k in range(3)] for p in corners], up) for n, off in [
                    a if isinstance(a, tuple) else (a, (0.0, 0.0, 0.0)) for a in also]
                for i in range(self.memory.list(self.memory.scenario + self.w.MACHINES)[0]) if self.memory.machine(i)[1] == n
                for corners, up in self.memory.shape(i)]
        laid = self.w.Part(self.memory, frame, lambda extent: self.region(st, extent), more)
        # (the layers begin at the region's own floor: far shorter numbers)
        cut = max(0, int((laid.region[4] - 5.0 - laid.low) / self.f.LAYER))
        return {"floors": laid.floors, "solid": dict((k, v >> cut) for k, v in laid.solid.items() if v >> cut), "low": laid.low + cut * self.f.LAYER}

    def machines(self, at, reach):
        """The machines placed within reach of a place: (how far, number, script object, place)."""
        got = []
        for i in range(self.memory.list(self.memory.scenario + self.w.MACHINES)[0]):
            _, name, place, _, _ = self.memory.machine(i)
            d = math.dist(place, at)
            if d <= reach:
                got.append((round(d, 2), i, name, [round(x, 2) for x in place]))
        return sorted(got)[:4]

    def answer(self, q):
        """The way asked for: {"way": [[x, y, z, how]], "end": "there", "switch" or "near", "to": volume}."""
        if "machines" in q:
            return {"machines": self.machines(q["machines"], q.get("reach", 4.0))}
        ways = self.grid(q["structure"])
        if "ground" in q:
            return {"ground": self.ground(ways, q["ground"])}
        start = ways.place(q["at"], 6)
        if start is None:
            return {"way": [], "end": "no floor"}
        ways.worse = {}
        for p in q.get("held", ()):
            c = ways.place(p, 3)
            for dx in range(-2, 3) if c else ():
                for dy in range(-2, 3):
                    for i, h in enumerate(ways.mesh.floors.get((c[0] + dx, c[1] + dy), ())):
                        if abs(h - p[2]) < 1.0:
                            ways.worse[(c[0] + dx, c[1] + dy, i)] = HELD
        self.no_jumps = bool(q.get("no_jumps"))
        self.carried, self.lifts = {}, []
        for a, b in LEVELS.get(self.volumes, {}).get("carried", {}).get(q["structure"], ()):
            low, high = ways.place(a, 2), ways.place(b, 2)
            self.lifts.append(a)                # (nobody falls into a column that carries upwards)
            for dx in range(-7, 8) if low else ():      # (nor walks through its foot: it takes whoever does)
                for dy in range(-7, 8):
                    for i, h in enumerate(ways.mesh.floors.get((low[0] + dx, low[1] + dy), ())):
                        if 0 < dx * dx + dy * dy < 50 and abs(h - ways.height(low)) < 0.6:
                            ways.worse[(low[0] + dx, low[1] + dy, i)] = max(ways.worse.get((low[0] + dx, low[1] + dy, i), 0.0), 2.0)
            for dx in (0,) if low and high else ():     # (its middle only: half a step beside it lifts nobody)
                for dy in (0,):
                    for i, h in enumerate(ways.mesh.floors.get((low[0] + dx, low[1] + dy), ())):
                        if abs(h - ways.height(low)) < 0.5:
                            self.carried.setdefault((low[0] + dx, low[1] + dy, i), []).append((high, 3.0, "carried"))
        shut = self.doors + [self.boxes[n] for n in q.get("kill", ()) if self.boxes.get(n)]
        goals = [(q["volume"], self.boxes[q["volume"]], "there")] if "volume" in q else [(None, None, "there")]
        goals += [(v, self.boxes[v], "switch") for v in q.get("switches", ())]
        near = None
        # (no floor near the goal's own volume: it lies in another structure, and the search for it would go over every floor of this
        # one, a minute on a large level. The switches first then; its search is made where they lead nowhere)
        away = len(goals) > 1 and goals[0][1] is not None and not self.floor_near(ways, goals[0][1])
        for volume, box, end in goals[1:] if away else ():
            found, whole, _ = self.way(ways, start, box, None, 0.5, shut)
            if whole:
                return {"way": self.smooth(ways, found), "end": end, "to": volume}
        for volume, box, end in goals[:1] if away else goals:
            found, whole, short = self.way(ways, start, box, q.get("point"), q.get("near", 0.5), shut)
            if whole:
                return {"way": self.smooth(ways, found), "end": end, "to": volume}
            if near is None and found:
                near = {"way": self.smooth(ways, found), "end": "near", "to": volume}
                if short < 4.0:
                    break                   # (a lift or a car stands there: no way round by another structure)
        return near or {"way": [], "end": "no way"}

    def ground(self, ways, at, reach=5.0):
        """What is round a place, a letter a column: "." a floor no more than 1.3 lower, "#" a wall or a gap too narrow to fall
        into (between the two edges of a curb), "o" neither: a fall."""
        size, z, mesh = self.f.CELL, at[2], ways.mesh
        x, y, n = int(at[0] // size), int(at[1] // size), int(reach / size)
        body = mesh.layers(z + 0.3, z + 1.2)
        letter = lambda c: "." if any(-1.5 <= h - z <= 1.3 for h in mesh.floors.get(c, ())) else "#" if mesh.solid.get(c, 0) & body else "o"
        rows = [[letter((x + dx, y + dy)) for dx in range(-n - 2, n + 3)] for dy in range(-n - 2, n + 3)]
        wide = set((i + a, j + b) for i in range(2 * n + 3) for j in range(2 * n + 3)
                   if all(rows[i + a][j + b] == "o" for a in range(3) for b in range(3)) for a in range(3) for b in range(3))
        return {"at": list(at), "corner": [(x - n) * size, (y - n) * size], "size": size,
                "rows": ["".join("#" if rows[i][j] == "o" and (i, j) not in wide else rows[i][j] for j in range(2, 2 * n + 3))
                         for i in range(2, 2 * n + 3)]}

    def off_box(self, box):
        """A function that tells of a place how far it is from standing in a volume, and whether it is in there."""
        local, size = self.w.drive.local, box[4]
        pad = [min(0.3, size[0] / 4.0), min(0.3, size[1] / 4.0)]

        def left(p):
            a = local(p, box)
            out = [max(pad[k] - a[k], a[k] - size[k] + pad[k], 0.0) for k in (0, 1)]
            up = max(-0.01 - a[2], a[2] - size[2] + 0.1, 0.0)
            return math.hypot(*out) + up, not out[0] and not out[1] and not up
        return left

    def floor_near(self, ways, box, reach=4.0):
        """Whether any floor of the structure is nearer to a volume than that."""
        left, size, cell = self.off_box(box), box[4], self.f.CELL
        ends = [[box[3][k] + box[0][k] * a * size[0] + box[1][k] * b * size[1] + box[2][k] * c * size[2] for a in (0, 1) for b in (0, 1) for c in (0, 1)]
                for k in (0, 1)]
        spans = [range(int((min(e) - reach) // cell), int((max(e) + reach) // cell) + 1) for e in ends]
        floors = ways.mesh.floors
        return any(left(((x + 0.5) * cell, (y + 0.5) * cell, h))[0] < reach for x in spans[0] for y in spans[1] for h in floors.get((x, y), ()))

    def way(self, ways, start, box, point, near, shut):
        """([(place, how)] to the first place found in the box, or near the point, whether it got there, how far it is from it)."""
        if box is not None:
            left = self.off_box(box)
        else:
            def left(p):
                d = math.hypot(p[0] - point[0], p[1] - point[1])
                up = abs(p[2] - point[2])
                return max(d - near, 0.0) + max(up - 1.0, 0.0), d <= near and up <= 1.0

        def barred(p):
            return self.within(p, shut, 0.4)
        came, cost, done = {start: (None, None)}, {start: 0.0}, set()
        first = left(ways.point(start))
        heap, best = [(first[0], start)], (first[0], start)
        end = start if first[1] else None
        while heap and end is None and len(done) < MOST:
            _, place = heapq.heappop(heap)
            if place in done:
                continue
            done.add(place)
            far, there = left(ways.point(place))
            if there:
                end = place
                break
            if far < best[0]:
                best = (far, place)
            # (a climb is measured over the last few columns: stairs rise by whole steps, a rock face goes on rising)
            back = place
            for _ in range(3):
                back = came[back][0] or back
            low, base = ways.height(back), ways.point(back)
            for other, length, how in ways.steps(place) + self.carried.get(place, []):
                if other in done or how == "jump" and self.no_jumps or how != "carried" and base[2] - ways.height(other) > 1.0 and any(
                        math.dist(ways.point(other)[:2], q[:2]) < 1.0 for q in self.lifts):
                    continue
                c = cost[place] + length * (1.0 + 0.15 * ways.edge(other) + 0.8 * self.deep(ways, other)) + (
                    ways.worse.get(other, 0.0) + (3.0 if how == "jump" else 0.0))
                rise = ways.height(other) - low
                if how == "walk" and rise > 0.5:
                    p = ways.point(other)
                    if rise > STEEP * math.hypot(p[0] - base[0], p[1] - base[1]):
                        c += 15.0
                if c < cost.get(other, 1e9):
                    p = ways.point(other)
                    if shut and barred(p):
                        done.add(other)
                        continue
                    cost[other], came[other] = c, (place, how)
                    heapq.heappush(heap, (c + left(p)[0], other))
        out, place = [], end if end is not None else best[1]
        while place is not None:
            before, how = came[place]
            out.append((place, how))
            place = before
        return out[::-1], end is not None, best[0] if end is None else 0.0

    def within(self, p, boxes, margin):
        """Whether a place lies in one of the boxes, or as near to one as the margin."""
        for b in boxes:
            a = self.w.drive.local(p, b)
            if all(-margin <= a[k] <= b[4][k] + margin for k in range(3)):
                return True
        return False

    @staticmethod
    def deep(ways, place):
        """How many of the eight ways out from a place go over a fall of more than three: one for a fall within two columns, less
        for one three or four away (the unit goes up to 0.8 beside the way it is given)."""
        known = ways.__dict__.setdefault("falls", {})
        got = known.get(place)
        if got is None:
            z, got, mesh = ways.height(place), 0, ways.mesh
            body = mesh.layers(z + 0.3, z + 1.2)
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
                for k in (1, 2, 3, 4):
                    column = (place[0] + dx * k, place[1] + dy * k)
                    if mesh.solid.get(column, 0) & body:
                        break                       # (a wall)
                    if not any(-1.3 <= z - h <= 3.0 for h in mesh.floors.get(column, ())):
                        got += 1.0 if k < 3 else 0.4
                        break
            known[place] = got
        return got

    def safe(self, ways, found, i, k):
        """Whether the straight line between two places of a way keeps as far from the falls as the way does."""
        a, b = ways.point(found[i][0]), ways.point(found[k][0])
        most = max(self.deep(ways, p[0]) for p in found[i:k + 1])
        n, z = int(math.dist(a[:2], b[:2]) / 0.2) + 1, a[2]
        for j in range(1, n):
            p = [a[m] + (b[m] - a[m]) * j / n for m in (0, 1)]
            c = ways.place((p[0], p[1], z + 0.1), 0)
            if c is None or self.deep(ways, c) > most:
                return False
            z = ways.height(c)
            if self.within((p[0], p[1], z), self.doors, 0.3):
                return False
        return True

    def smooth(self, ways, found):
        """The way without the places a straight walk passes."""
        out, i = [(found[0][0], "walk")], 0
        while i < len(found) - 1:
            j = i + 1
            if found[j][1] == "walk":
                for k in range(j + 1, min(len(found), i + 50)):
                    if found[k][1] != "walk":
                        break
                    if ways.straight(found[i][0], found[k][0]) and self.safe(ways, found, i, k):
                        j = k
            out.append(found[j])
            i = j
        return [[round(x, 2) for x in ways.point(p)] + [how] for p, how in out]


def serve(folder, volumes, kept):
    """The planner's process: a question a line, an answer a line, until its input ends."""
    floors = Floors(folder, volumes, kept)
    for line in sys.stdin:
        q = json.loads(line)
        try:
            got = floors.answer(q)
        except Exception as e:              # (told to the driver's log: a plan that fails must not end the run)
            got = {"way": [], "end": "failed", "why": repr(e)[:300]}
        got["id"] = q["id"]
        sys.stdout.write(json.dumps(got) + "\n")
        sys.stdout.flush()


def end_with_parent(parent, kept, every=1.0):
    """Ends this process, and clears away its unfinished file, once the one that began it is gone: an interrupted run closes nothing."""
    while os.getppid() == parent:
        time.sleep(every)
    for name in os.listdir(kept) if os.path.isdir(kept) else ():
        if name.endswith(".pickle.%d" % os.getpid()):
            os.remove(os.path.join(kept, name))
    os._exit(1)


def memory_free():
    """GB of memory that a new process can have, as the system says; 0 where it does not."""
    try:
        with open("/proc/meminfo") as f:
            return next(int(l.split()[1]) for l in f if l.startswith("MemAvailable:")) / 2.0 ** 20
    except (OSError, StopIteration, ValueError, IndexError):
        return 0.0


class Planner:
    """The driver's end of it: ask() gives a number at once, got() the answer once there is one."""

    def __init__(self, folder, volumes, kept=GRIDS):
        self.volumes, self.last, self.answers = volumes, 0, {}
        self.folder, self.kept, self.before, self.laying = folder, kept, set(), None
        self.process = subprocess.Popen(
            [sys.executable, os.path.join(HERE, "later.py"), "--planner", "--data", folder, "--volumes", str(volumes), "--grids", kept or ""],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        threading.Thread(target=self.listen, daemon=True).start()

    def listen(self):
        for line in self.process.stdout:
            got = json.loads(line)
            self.answers[got["id"]] = got

    def ask(self, **question):
        self.last += 1
        try:
            self.process.stdin.write(json.dumps(dict(question, id=self.last)) + "\n")
            self.process.stdin.flush()
        except (OSError, ValueError):
            self.answers[self.last] = {"way": [], "end": "failed", "why": "the planner has ended"}
        return self.last

    def got(self, number):
        return self.answers.pop(number, None)

    def ahead(self, structures):
        """Structures the unit may come to next, laid out before it is there, by a process that gives way to every other: a large one takes a
        minute, and the unit stands for as long as the planner does it. One such process at a time, and none where memory is short; what it
        cannot take now is asked again."""
        wanted = [st for st in structures if st not in self.before]
        if not self.kept or not wanted or self.laying is not None and self.laying.poll() is None or memory_free() < AHEAD_FREE:
            return
        self.before.update(wanted)
        self.laying = subprocess.Popen([sys.executable, os.path.join(HERE, "later.py"), "--lay", ",".join(map(str, wanted)), "--data", self.folder,
                                        "--volumes", str(self.volumes), "--grids", self.kept], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL)

    def close(self):
        if self.laying is not None and self.laying.poll() is None:
            self.laying.terminate()
        try:
            self.process.stdin.close()
        except OSError:
            pass


# ---- the driver's part

class Later:
    """drive.py's Driver has these: its fights, its shield, its set backs and its saves are the earlier levels'."""

    def later_level(self):
        return LEVELS.get(self.s.get("later"))

    def later_begin(self, seconds, tick, count, pos, goal=None):
        """The play of one of these levels from a goal on (its first, or the one the resume option names)."""
        s, lv = self.s, LEVELS[count]
        fight = dict((k, v) for k, v in (s.get("fight") or {}).items() if k in ("rate", "sign"))
        planner = s.get("planner")
        if planner is not None and planner.volumes != count:
            planner.close()
            planner = None
        for k in list(s):
            if k not in ("difficulty", "last_log", "prev_tick", "every", "lvl", "lvl_tick", "gone", "l2", "pace", "menus_done", "clock", "made", "apart"):
                del s[k]
        i = lv["goals"].index(goal) if goal in lv["goals"] else 0
        s.update({"fourth": True, "later": count, "fight": fight, "play": seconds, "max_tick": tick, "goal": i,
                  "passed": [(g, 0) for g in lv["goals"][:i]], "fixed": None, "fa_settled": True, "goals15": True,
                  "moved_once": True, "origin": (0.0, 0.0, 0.0), "fa": 0.0, "planner": planner})
        self.send(["+0 stick left 0 0", "+0 stick right 0 0"])
        self.log("%.1f s: the %s level's play begins (tick %d) at goal %s; the unit at %s" % (
            seconds, lv["name"], tick, lv["goals"][i], self.where(pos)))
        self.later_watch(lv)

    def later_watch(self, lv):
        """The globals and devices the level's waits ask for, and the volumes past those every run watches."""
        want = [self.box_place(g % 1000, f) for g in lv["goals"] if isinstance(g, int) and g % 1000 >= self.WATCHED for f in self.BOXES]
        for steps in lv["waits"].values():
            for step in steps:
                if step[0] == "use" and isinstance(step[1][0], int):
                    want += [x for n in step[1] for x in self.middle_place(n)]
                elif step[0] == "aboard":
                    want += self.middle_place(step[1][0])
                for c in step[1:]:
                    if c[0] in ("global", "clear"):
                        want.append(self.global_place(c[1]))
                    elif c[0] == "device":
                        want += self.device_places(c[1])
        self.s["watch_more"] = tuple(want)
        self.later_devices = sorted(set(c[1] for steps in lv["waits"].values() for step in steps for c in step[1:] if c[0] == "device"))

    @staticmethod
    def global_place(n):
        return "g_hs_global_values->0x44->0x%x:2" % (0x20ec + 8 * n)

    def middle_place(self, n):
        """Where a script object's middle is read (its own place is counted from what it hangs on)."""
        handle, place = self.device_places(n)[:2]
        return handle, place.replace("0x64:", "0x30:")

    def device_value(self, reads, n):
        """How far a device has come (0 to 1), or None."""
        v = reads.get(self.device_places(n)[3])
        if isinstance(v, (bytes, bytearray)) and len(v) == 4:
            v = struct.unpack("<f", v)[0]
        return v if isinstance(v, float) and math.isfinite(v) else None

    def later_sample(self, seconds, tick, reads, scripts, pos, fw):
        """One sample in one of these levels."""
        s, count = self.s, reads.get(self.VOLUMES)
        if s.get("later") != count:
            if pos is None or tick is None or fw is None:
                return
            self.later_begin(seconds, tick, count, pos, self.o["resume"] if level_of(self.o["resume"]) == count else None)
            return
        if tick is None:
            return
        if not self.__dict__.get("later_watched"):
            self.later_watched = True           # (this file may have been loaded again, with other waits and another planner)
            if s.get("planner"):
                s.pop("planner").close()
                for k in ("later_way", "later_left", "later_foe", "ground", "ground_asked"):
                    s.pop(k, None)
            self.later_watch(LEVELS[count])
        s["fw_seen"] = fw
        self.later_ground(tick, reads, pos)
        for n in self.later_devices:
            v = self.device_value(reads, n)
            if v is not None and (abs(v - s.setdefault("later_dev", {}).get(n, -9.0)) >= 0.25 or v in (0.0, 1.0) and s["later_dev"][n] != v):
                s["later_dev"][n] = v
                self.log("t%d: device %d at %.2f" % (tick, n, v))
        if scripts and scripts[1]:
            # (which of the level's scripts begin and end is how far the level has come)
            now, was = dict((th[2], len(th[5])) for th in scripts[1] if th[5]), s.get("later_threads") or {}
            new, gone = sorted(set(now) - set(was)), sorted(set(was) - set(now))
            if new or gone:
                self.log("t%d scripts%s%s" % (tick, " begun: %s" % ", ".join(map(str, new)) if new else "",
                                              " ended: %s" % ", ".join(map(str, gone)) if gone else ""))
            s["later_threads"] = now
        s.setdefault("later_threads", {})
        self.play(seconds, tick, reads, scripts, pos, fw)

    def holds(self, c, tick, reads, pos, since):
        """Whether a wait's condition holds now, in words, or None."""
        s = self.s
        if c[0] in ("global", "clear"):
            v = reads.get(self.global_place(c[1]))
            if isinstance(v, int) and bool(v & 0xff) == (c[0] == "global"):
                return "global %d %s" % (c[1], "set" if c[0] == "global" else "clear")
        elif c[0] == "device":
            v = self.device_value(reads, c[1])
            if v is not None and v >= c[2] and (len(c) < 4 or v <= c[3]):
                return "device %d at %.2f" % (c[1], v)
        elif c[0] == "structure":
            v = reads.get(self.STRUCTURE)
            if isinstance(v, int) and v & 0xffff == c[1]:
                return "structure %d" % c[1]
        elif c[0] == "runs":
            if s["later_threads"].get(c[1]):
                return "script %d runs" % c[1]
        elif c[0] == "ended":
            seen = s.setdefault("ran", {})
            if s["later_threads"].get(c[1]):
                seen[c[1]] = tick
            elif c[1] in seen and seen[c[1]] <= tick:
                return "script %d is over" % c[1]
        elif c[0] == "presses":
            u = s.get("later_use") or {}
            if u.get("t", -1) >= since and u.get("all", 0) >= c[1] and tick - s.get("used_at", tick) > 45:
                return "%d presses" % u["all"]
        elif c[0] == "ticks":
            if tick - since >= c[1]:
                return "%d ticks waited" % (tick - since)
        elif c[0] == "again":
            v = self.device_value(reads, c[1])
            if v is not None and v <= 0.02 and tick - since > 30:
                return "again: device %d is back" % c[1]
        elif c[0] == "inside":
            b = self.box_of(reads, c[1])
            if b is not None and self.inside_of(pos, b):
                return "inside volume %d" % c[1]
        elif c[0] == "near":
            if self.flat(pos, c[1]) < c[2] and abs(pos[2] - c[1][2]) < 1.5:
                return "at %s" % self.where(pos)
        elif c[0] in ("above", "lost"):
            if (pos[2] > c[1]) == (c[0] == "above") and abs(pos[2] - self.s.get("later_z", 1e9)) < 0.02:
                return "%s %.1f" % ("above" if c[0] == "above" else "again: it stands lower than", c[1])
        elif c[0] == "below":
            if pos[2] < c[1] and (len(c) < 4 or self.flat(pos, c[2]) < c[3]):
                return "below %.1f" % c[1]
        return None

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        """One sample's work toward a goal of these levels, once no fight and no low shield keeps the unit."""
        s, lv = self.s, self.later_level()
        if isinstance(goal, str) and goal.startswith("over"):
            if s.get("later_over") != goal:
                s["later_over"] = goal
                self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"])
                self.log("%.1f s t%d: the level's own last script has what it waits for: its scene is watched, nothing pressed" % (seconds, tick))
            return
        if goal == 6031 and (self.device_value(reads, 86) or 0.0) > 0.5:
            s["passed"].pop()
            s["goal"] -= 1
            s.setdefault("later_step", {}).pop("ride9", None)
            self.log("t%d the ship is still where it was boarded: its control again" % tick)
            return
        if isinstance(goal, int):
            last = goal == lv["goals"][-2]
            if self.scene_plays(reads):
                # (nothing is pressed in a scene: a jump at what seems to hold the unit there skips it. A level's last volume has
                # done its part with it: its script takes the unit away in the tick it comes in, before it is seen inside)
                if last:
                    self.passed(seconds, tick, pos, "its scene plays")
                elif s.get("later_way"):
                    self.later_stop()
                    s.pop("later_way", None)
                return
            b = self.box_of(reads, goal % 1000)
            if b is None:
                self.passed(seconds, tick, pos, "volume not read")
                return
            if self.inside_of(pos, b):
                since = s.get("inside_since")
                if since is None or since > tick:
                    s["inside_since"] = since = tick
                    self.log("%.1f s t%d: inside volume %s at %s" % (seconds, tick, goal, self.where(pos)))
                    self.later_stop()
                # (the level's last script looks at its last volume every tick, and a press in the scene it starts skips that)
                if tick - since >= INSIDE or last or goal in lv.get("at once", ()):
                    s.pop("later_way", None)
                    self.passed(seconds, tick, pos, "inside %d ticks" % (tick - since))
                return
            s["inside_since"] = None
            self.later_go(seconds, tick, reads, pos, fw, goal, {"volume": goal % 1000})
            return
        steps = lv["waits"][goal]
        at = s.setdefault("later_step", {})
        if s.get("step_tick", tick) > tick + 50:
            at.clear()                          # (set back since: what a step had done is undone)
            for k in ("stepped_back", "used_at", "leapt_at", "hopped"):
                s.pop(k, None)                  # (times of a clock that has gone back: the unit stood till it had caught up)
        s["step_tick"] = tick
        if at.get(goal, (0, tick + 1))[1] > tick:
            at[goal] = (0, tick)
        n, since = at[goal]
        what, *rest = steps[n]
        if what in ("use", "fall", "leap"):
            s["needs_room"] = tick          # (to one place exactly: a second player keeps off meanwhile, drive.py's sample)
        place = rest.pop(0) if what in ("use", "stand", "fall", "leap", "board", "aboard") else None
        front = rest.pop(0) if what in ("use", "leap") and rest and not isinstance(rest[0][0], str) else None
        z, s["later_z_now"] = s.get("later_z_now"), pos[2]
        s["later_z"] = 1e9 if z is None else z      # (where it was at the sample before: what stands does not rise or fall)
        for c in rest:
            why = self.holds(c, tick, reads, pos, since)
            if why:
                self.log("%.1f s t%d: %s, step %d: %s" % (seconds, tick, goal, n + 1, why))
                self.later_stop()
                s.pop("later_way", None)
                if c[0] in ("again", "lost"):
                    at[goal] = (0, tick)
                elif n + 1 < len(steps):
                    at[goal] = (n + 1, tick)
                else:
                    at.pop(goal, None)
                    self.passed(seconds, tick, pos, why)
                return
        if what == "board":
            self.later_board(seconds, tick, reads, pos, fw, place)
            return
        if what == "aboard":
            # (a ship's sunken ring round its tower: round it, not through the tower, to where that is between the unit and them)
            at = self.place_of(reads.get(self.middle_place(place[0])[1]))
            if at:
                here = math.atan2(pos[1] - at[1], pos[0] - at[0])
                foes = [a[3] for a in s.get("actors") or () if self.enemy(a[2]) and math.dist(a[3], pos) < 25.0]
                want = math.atan2(at[1] - sum(p[1] for p in foes) / len(foes), at[0] - sum(p[0] for p in foes) / len(foes)) if foes else here
                way = here + max(-0.7, min(0.7, (want - here + math.pi) % (2 * math.pi) - math.pi))
                to = (at[0] + place[1] * math.cos(way), at[1] + place[1] * math.sin(way), pos[2])
                if self.flat(pos, to) > 0.6:
                    self.push(pos, fw, to, 8, tick, "later")
                    s.pop("pending", None)
                    s["later_moves"] = True
                else:
                    self.later_stop()
            return
        if what == "use" and isinstance(place[0], int):
            at_now = [self.place_of(reads.get(self.middle_place(n)[1])) for n in place]
            at_now = [p for p in at_now if p]
            if not at_now:
                return
            place = min(at_now, key=lambda p: math.dist(p, pos))
            if math.dist(place, s.get("control_at", (0.0, 0.0, 0.0))) > 0.5:
                s["control_at"] = place
                s.pop("later_way", None)
                self.log("%.1f s t%d: %s, the nearest control at %s" % (seconds, tick, goal, self.where(place)))
        if what == "leap":
            # (from the first place, stood on, to the other: a jump crouched in the air, tried again after a fall short)
            if tick - s.get("leapt_at", -1000) > 70 or tick < s.get("leapt_at", 0):
                if self.flat(pos, front) > 0.45:
                    self.push(pos, fw, front, max(4, min(12, int(self.flat(pos, front) / 0.046))), tick, "later", pace=0.7)
                else:
                    s["leapt_at"] = tick
                    self.push(pos, fw, place, max(14, int(self.flat(pos, place) / 0.066) + 4), tick, "later", jump="crouched")
                s.pop("pending", None)
            s["later_moves"] = True
            return
        if what == "use" and front and n and steps[n - 1][0] in ("fall", "use"):
            s["on_plate"] = (goal, n)
        if what == "fall":
            # (the floor ends some way before the hole's middle: a slow walk from there, over the edge)
            wide = place[3] if len(place) > 3 else 3.0
            if self.flat(pos, place) > wide + 0.4 or abs(pos[2] - place[2]) > 1.5:
                self.later_go(seconds, tick, reads, pos, fw, goal, {"point": place[:3], "near": wide})
            elif self.for_other(tick, pos, (goal, n)):
                self.later_stop()
            else:
                d, h = self.flat(pos, place), s.get("later_fall")
                if not h or h[0] != (goal, n) or d < h[1] - 0.2 or h[2] > tick:
                    h = s["later_fall"] = [(goal, n), d, tick, 0]
                t, r = tick - h[2] - 60, 0
                while t >= 24 * (r // 2 + 1) + 40:
                    t, r = t - 24 * (r // 2 + 1) - 40, r + 1
                if 0 <= t < 24 * (r // 2 + 1):
                    # (held at a corner: aside and on, to the one side and then the other, each pair of times for longer)
                    ux, uy = (place[0] - pos[0]) / max(d, 0.01), (place[1] - pos[1]) / max(d, 0.01)
                    side = -2.0 if r % 2 else 2.0
                    place = (pos[0] - uy * side + ux, pos[1] + ux * side + uy, pos[2])
                if tick - h[2] > 300 and tick - s.get("hopped", -1000) > 90 or tick < s.get("hopped", 0):
                    # (held for long: over what lies there, a crate or a wreck that the floors do not have)
                    s["hopped"] = tick
                    self.push(pos, fw, place, 20, tick, "later", jump="crouched")
                    h[3] = tick + 30
                elif tick >= h[3]:
                    self.push(pos, fw, place, 12, tick, "later", pace=0.7)
                s.pop("pending", None)
                s["later_moves"] = True
            return
        # (a control answers from 0.95 away, not from 1.05, but for some that are larger, and most from their front only
        # (control_is_usable_from_direction): from another side after three presses for nothing, or once the way to this one is shut)
        reach, side = 1.35, None
        if what == "use":
            u = s.get("later_use")
            if not u or u["key"] != (goal, n) or u["t"] > tick + 2:
                u = s["later_use"] = {"key": (goal, n), "side": 0, "presses": 0, "all": 0,
                                         "blocks": s.get("later_blocks", {}).get(goal, 0)}
            u["t"] = tick
            if u["presses"] >= 3 or s.get("later_blocks", {}).get(goal, 0) > u["blocks"]:
                u.update(side=u["side"] + 1, presses=0, blocks=s.get("later_blocks", {}).get(goal, 0))
                s.pop("later_way", None)
            if front:
                far = (1.0, 0.8, 1.25)[u["side"] % 3]
                side = (place[0] + far * front[0], place[1] + far * front[1], pos[2])
            elif u["side"]:
                a, far = math.radians(45.0 * (u["side"] - 1)), 0.8 if u["side"] % 16 < 9 else 1.25
                side = (place[0] + far * math.cos(a), place[1] + far * math.sin(a), pos[2])
        if side is not None and s.get("on_plate") == (goal, n):
            side = (place[0] + 0.8 * front[0], place[1] + 0.8 * front[1], pos[2])       # (from 0.95 at the most it answers)
        if side is not None and front and 0.12 < self.flat(pos, side) < 1.6 and abs(pos[2] - place[2]) < 0.6 and self.s.get("on_plate") == (goal, n):
            # (on a lift's plate beside its control: the floors do not have the plate, so straight there)
            self.push(pos, fw, side, max(3, min(12, int(self.flat(pos, side) / 0.066))), tick, "later", pace=0.7)
            s.pop("pending", None)
            s["later_moves"] = True
            return
        if side is not None and self.flat(pos, side) > 0.15 + ARRIVED + 0.05 and self.flat(pos, place) > 0.3:
            self.later_go(seconds, tick, reads, pos, fw, goal, {"point": side, "near": 0.15})
            return
        off = place is not None and (math.dist(pos[:2], place[:2]) > (reach if what == "use" else 1.0) or abs(pos[2] - place[2]) > 2.0)
        if what == "stand":
            # (once there, after the enemies near, for some time without a look back at the place)
            out = s.get("later_out")
            if not off or out and out[0] == (goal, n) and 0 <= tick - out[1] < 900:
                if self.later_hunt(seconds, tick, reads, pos, fw, 25.0):
                    if not off:
                        s["later_out"] = ((goal, n), tick)
                    return
        if off:
            self.later_go(seconds, tick, reads, pos, fw, goal, {"point": place, "near": 0.75})
            return
        if what == "use":
            d = self.flat(pos, place)
            if d < 0.4 and not 0 <= tick - s.get("stepped_back", -1000) <= 40:
                # (nearly upon it the view passes over it: a step back)
                s["stepped_back"] = tick
                away = [(pos[k] - place[k]) / d if d > 0.05 else (-fw[k]) for k in (0, 1)]
                self.push(pos, fw, (pos[0] + away[0], pos[1] + away[1], pos[2]), 6, tick, "later")
                s.pop("pending", None)
                s["later_moves"] = True
                return
            if 0 <= tick - s.get("stepped_back", -1000) < 20:
                return
            if d > 0.95 and u.get("closer", 0) < 6:
                # (stopped short of it, by a wait for the second player say: a step up to it, or it does not answer)
                u["closer"], s["stepped_back"] = u.get("closer", 0) + 1, tick
                self.push(pos, fw, place, max(3, int((d - 0.75) / 0.05)), tick, "later", pace=0.7)
                s.pop("pending", None)
                s["later_moves"] = True
                return
            if self.look_to(place, pos, fw, tick, 5.0):
                return                          # (the view's own line has to go through the control: player_interaction_consider_control)
            if not 0 <= tick - s.get("used_at", -1000) < 60:
                s["used_at"] = tick
                u["presses"] += 1
                u["all"] += 1
                self.log("t%d %s: the action button before the control, from %s" % (tick, goal, self.where(pos)))
                self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0", "+0 press x-button 30t"])
            return
        middle = lv.get("middle", {}).get(goal) if what == "hold" else None
        if middle and abs(pos[middle[0]] - middle[1]) > 0.5:
            # (pushed aside by those who ride along: a step back toward the middle, or the next ones push it over the side)
            if tick - s.get("middle_at", -1000) >= 14 or tick < s.get("middle_at", 0):
                back = list(pos)
                back[middle[0]] = middle[1]
                s["middle_at"] = tick
                self.push(pos, fw, tuple(back), max(3, min(12, int(self.flat(pos, back) / 0.05))), tick, "later", pace=0.6)
                s.pop("pending", None)
                s["later_moves"] = True
            return
        if what == "hold" or not self.later_hunt(seconds, tick, reads, pos, fw):
            self.later_stop()

    def for_other(self, tick, pos, key):
        """In a campaign for two, whether the second player is still on its way to the edge of a hole: it is waited for, 300 ticks at the
        most, since what lets the first one down may shut again behind it (the tenth level's plugs do)."""
        other, w = getattr(self, "other", None), self.s.get("later_edge")
        if other is None or other.own is None or not self.o["menus"].startswith("shared") or not 3.0 < math.dist(other.own, pos) < 25.0 or \
                other.own[2] < pos[2] - 1.5:
            return False                # (it is there, too far off to be meant, or down already)
        if not w or w[0] != key or w[1] > tick:
            w = self.s["later_edge"] = (key, tick)
        return tick - w[1] < 300

    def later_boarding(self):
        """Whether the goal's present step is one that wants the unit on somebody else's car (or the level is at its end)."""
        s, lv = self.s, self.later_level()
        goal = self.goals[s["goal"]] if lv and "play" in s else None
        if isinstance(goal, str) and goal.startswith("over"):
            return True
        steps = lv["waits"].get(goal) if isinstance(goal, str) else None
        return bool(steps) and steps[s.get("later_step", {}).get(goal, (0, 0))[0]][0] == "board"

    def middle_of_actor(self, reads, a):
        """Where the middle of an actor's unit is: one that sits in something has its own place counted from there."""
        specs = self.actor_places(a[0])
        unit, pool = reads.get(specs[1]), reads.get(self.OBJECTS)
        raw = self.memory(pool + 12 * (unit & 0xffff), 12) if isinstance(unit, int) and isinstance(pool, int) else None
        raw = self.memory(struct.unpack("<HBBII", raw)[4] + 0x30, 12) if raw else None
        got = struct.unpack("<3f", raw) if raw else None
        return got if got and all(math.isfinite(x) and abs(x) < 1e5 for x in got) else a[3]

    def later_board(self, seconds, tick, reads, pos, fw, squads):
        """Onto the car of one of these squads with the action button, beside it, and blows from there until it is off again."""
        s, on = self.s, self.s.get("later_on")
        if on and on > tick:
            on = s["later_on"] = None
        if s.get("seat"):
            if not on:
                s["later_on"] = tick
                self.log("%.1f s t%d: on the car, seat %d, at %s" % (seconds, tick, s["seat"]["seat"], self.where(pos)))
            crew = [a for a in s.get("actors") or () if a[1] in squads and math.dist(self.middle_of_actor(reads, a), pos) < 7.0]
            if not crew and s.get("actors") and tick - (on or tick) > 60:
                # (nobody is left in it: off again, and on to the next)
                if not 0 <= tick - s.get("used_at", -1000) < 90:
                    s["used_at"] = tick
                    what = ("x-button", "a-button")[tick // 90 % 2]
                    self.log("t%d nobody of theirs is left in the car: off it by %s" % (tick, what))
                    self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0", "+0 press %s 30t" % what])
                return
            if not 0 <= tick - s.get("blow_at", -1000) < 40:
                # (a tank wants a grenade put into it)
                s["blow_at"] = tick
                what = "left-trigger" if on and tick - on > 100 and (tick - on) // 40 % 2 else "b-button"
                self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0", "+0 tap %s" % what])
            return
        if on:
            s["later_on"] = None
            s.pop("later_way", None)
            self.log("%.1f s t%d: off the car after %d ticks, at %s" % (seconds, tick, tick - on, self.where(pos)))
        got = [(a[0], a[1], a[2], self.middle_of_actor(reads, a)) for a in s.get("actors") or () if a[1] in squads]
        if not got:
            if not self.later_hunt(seconds, tick, reads, pos, fw):
                self.later_stop()
            return
        # (the one it is after already, as long as that is not much farther than another; a tank's middle is 3 from its side)
        a = min(got, key=lambda x: math.dist(x[3], pos) - (8.0 if x[0] == s.get("later_after") else 0.0))
        s["later_after"] = a[0]
        if self.flat(pos, a[3]) > 3.4 or abs(pos[2] - a[3][2]) > 2.5:
            w = s.get("later_way")
            if w and w["key"] == ("foe", a[0]) and w.get("aim") and math.dist(w["aim"], a[3]) > 2.5 and \
                    not 0 <= tick - w.get("asked_at", 0) < 90:
                s.pop("later_way")
            self.later_go(seconds, tick, reads, pos, fw, ("foe", a[0]), {"point": tuple(a[3]), "near": 1.2})
            return
        if self.look_at(a[3], pos, fw, tick, 20.0):
            return
        if not 0 <= tick - s.get("used_at", -1000) < 50:
            s["used_at"] = tick
            self.log("t%d the action button beside the car, %.1f away and %+.1f high, from %s" % (
                tick, self.flat(pos, a[3]), a[3][2] - pos[2], self.where(pos)))
            self.send(["+0 drop", "+0 stick left 0 0.6", "+0 stick right 0 0", "+0 press x-button 30t", "+32t stick left 0 0"])
            s["later_moves"] = True

    def later_stop(self):
        if self.s.pop("later_moves", None):
            self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"])

    def later_hunt(self, seconds, tick, reads, pos, fw, reach=60.0):
        """To the nearest enemy that is left, over a planned way; the fight takes over once it is near. False with none."""
        s = self.s
        left = s.setdefault("later_left", {})
        foes = [a for a in s.get("actors") or () if self.enemy(a[2]) and math.dist(a[3], pos) <= reach and
                not 0 <= tick - left.get(a[0], -10000) < 1500]
        if not foes:
            return False
        h = s.get("later_foe")
        a = next((a for a in foes if h and a[0] == h[0]), None)
        if a is None or not 0 <= tick - h[1] < 900 or math.dist(a[3], h[2]) > 6.0:
            if a is not None and tick - h[1] >= 900:
                left[a[0]] = tick
                h = s["later_foe"] = None       # (its time begins anew when it is gone for again)
                foes = [x for x in foes if x is not a]
                if not foes:
                    return False
            a = min(foes, key=lambda x: math.dist(x[3], pos) + 3.0 * abs(x[3][2] - pos[2]))
            h = s["later_foe"] = (a[0], tick if not h or a[0] != h[0] else h[1], a[3])
            s.pop("later_way", None)
        if math.dist(a[3], pos) <= 5.0 and self.look_at(a[3], pos, fw, tick, 12.0):
            return True                         # (beside it: the view to it, and the fight begins once it is seen)
        self.later_go(seconds, tick, reads, pos, fw, ("foe", a[0]), {"point": h[2], "near": 1.2})
        return True

    def later_planner(self, tick):
        """The planner's process, begun with its first question; None without the data's folder."""
        s, folder = self.s, os.environ.get("HALO2_PORT_DRIVE_D")
        if s.get("planner") is None and folder:
            s["planner"] = Planner(folder, s["later"])
        elif s.get("planner") is None and not s.get("no_planner"):
            s["no_planner"] = True
            self.log("t%d no way can be planned: HALO2_PORT_DRIVE_D is not set" % tick)
        return s.get("planner")

    def scene_plays(self, reads):
        """Whether a scene of the level's own plays."""
        v = reads.get(self.SCENE)
        return isinstance(v, int) and bool(v >> 8 & 0xff)

    def later_go(self, seconds, tick, reads, pos, fw, key, to):
        """The walk over the planned way to a volume or a place: asked for, then followed sample by sample."""
        s, lv = self.s, self.later_level()
        if not self.later_planner(tick):
            return
        st = reads.get(self.STRUCTURE)
        st = st & 0xffff if isinstance(st, int) else 0
        w = s.get("later_way")
        if w and (w["key"] != key or w["st"] != st or w["t"] > tick + 2):
            w = None
        if w is None:
            # (whoever stands near stands in the way as a rock does, but not in every third plan for a goal that held the unit: a comrade that
            # stood before a lift's control had shut the way to it for good, though there was room beside it)
            people = [] if s.get("later_blocks", {}).get(key, 0) % 3 == 2 else \
                [list(a[3]) for a in s.get("actors") or () if 0.8 < math.dist(a[3], pos) < 15.0 and key != ("foe", a[0])]
            q = dict(to, at=pos, structure=st, held=s.setdefault("later_held", {}).get((key, st), []) + people,
                     kill=[n for n, b in s.get("kill") or () if not self.inside_of(pos, b)],
                     switches=[])
            if s.get("later_blocks", {}).get(key, 0) % 3 == 2:
                q["no_jumps"] = True        # (a jump the floors allow can be one that something overhead does not)
            box = self.box_of(reads, to["volume"]) if "volume" in to else None
            aim = self.middle_of(box) if box else to.get("point")
            q["switches"] = self.later_switches(st, reads, pos, aim, key)
            s["later_way"] = {"aim": aim, "key": key, "st": st, "t": tick,
                              "ask": s["planner"].ask(**q), "asked": seconds, "asked_at": tick, "way": None}
            self.later_stop()
            return
        w["t"] = tick
        if w["way"] is None:
            got = s["planner"].got(w["ask"])
            if got is None:
                if seconds - w["asked"] > 240.0:
                    s.pop("later_way")
                return
            w.update(way=[tuple(p) for p in got["way"]], end=got["end"], i=1 if len(got["way"]) > 1 else 0, best=None, tried=0)
            if w["end"] == "no floor" and s.get("no_floor") == (key, st):
                return
            s["no_floor"] = (key, st) if w["end"] == "no floor" else None
            self.log("%.1f s t%d: the way to %s: %d places, %.0f long, %s%s, planned in %.1f s, from %s in structure %d%s" % (
                seconds, tick, "one at %s" % self.where(w["aim"]) if isinstance(key, tuple) and w.get("aim") else key, len(w["way"]), sum(math.dist(a[:3], b[:3]) for a, b in zip(w["way"], w["way"][1:])), w["end"],
                " to volume %s" % got["to"] if got.get("to") is not None and w["end"] != "there" else "", seconds - w["asked"], self.where(pos), st,
                " (%s)" % got["why"] if got.get("why") else ""))
            s["planner"].ahead([b for _, a, b in lv["switches"] if a == st])
        if w["end"] == "no floor":
            # (a scene holds the unit somewhere off the level's floors, or it is in the air: asked again later. Beside a ship or a
            # wreck it can lie where no floor is and no way leads out: back to the checkpoint by the pause screen)
            at = s.get("floorless")
            if not at or at[1] > tick or math.dist(at[0], pos) > 0.5 or tick - at[2] > 200 or self.scene_plays(reads):
                s["floorless"] = (pos, tick, tick)
            elif tick - at[1] > 900:
                s.pop("floorless")
                s["going_back"] = seconds
                self.log("%.1f s t%d: 900 ticks at %s, where there is no floor: back to the checkpoint by the pause screen" % (
                    seconds, tick, self.where(pos)))
                self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"] + list(type(self).menus.__globals__["BACK_LINES"]))
            else:
                s["floorless"] = at[:2] + (tick,)
            if tick - w.get("asked_at", 0) > 90:
                s["later_way"] = None
            return
        self.later_follow(seconds, tick, reads, pos, fw, key, w)

    def later_switches(self, st, reads, pos, aim, key):
        """The volumes in which the level goes over from a structure to another, the best first: near the unit and near what it
        is after, to a structure it has not seen, and not where it went over and back again for this same goal."""
        s = self.s
        was = s.get("later_st")
        if was is None or was[-1] != st:
            if was:
                s["later_turns"] = [t for t in s.get("later_turns", []) if t[0] == key] + [(key, pos)]
            s["later_st"] = was = [x for x in was or [] if x != st] + [st]
        got = []
        for v, a, b in self.later_level()["switches"]:
            if a == st:
                box = self.box_of(reads, v)
                at = self.middle_of(box) if box else pos
                got.append((math.dist(pos, at) + math.dist(at, aim or at) + (15.0 if b in was else 0.0)
                            + 40.0 * sum(1 for t in s.get("later_turns", ()) if t[0] == key and math.dist(t[1], at) < 12.0), v))
        return [v for _, v in sorted(got)]

    def later_follow(self, seconds, tick, reads, pos, fw, key, w):
        s, way = self.s, w["way"]
        if w.get("until") is not None and w["until"] - 80 < tick < w["until"]:
            return                          # (a jump is let end)
        while w["i"] < len(way) and abs(pos[2] - way[w["i"]][2]) < 1.0:
            p, q = way[w["i"]], way[w["i"] - 1] if w["i"] else pos
            along, far = [p[k] - q[k] for k in (0, 1)], self.flat(pos, p)
            if far >= ARRIVED and not (far < 0.6 and along[0] * (pos[0] - p[0]) + along[1] * (pos[1] - p[1]) > 0.0):
                break                           # (within reach of it, or just past it)
            w["i"] += 1
        if w["i"] >= len(way):
            # (come to its end: the volume is met, or this is as near as the floors go)
            # (never toward an enemy: one on a ship that comes in is over the water)
            aim = None if isinstance(key, tuple) and key[0] == "foe" else w.get("aim")
            if w["end"] == "near" and aim and 0.6 < self.flat(pos, aim) < 9.0 and abs(pos[2] - aim[2]) < 3.5 and \
                    tick - w.setdefault("straight", tick) < 300:
                # (a car, a lift or a bridge is not among the structure's floors: the last steps straight on)
                self.push(pos, fw, aim, 10, tick, "later")
                s.pop("pending", None)
                s["later_moves"] = True
                return
            if w["end"] == "near" or not way:
                self.later_blocked(seconds, tick, reads, pos, fw, key, w, "the floors go no nearer")
            elif (len(way) == 1 or len(way) == 2 and self.flat(way[0], way[1]) < 0.6) and not w.get("until"):
                # (it stands where the way ends and is not in the volume: a volume that begins above the floor)
                self.push(pos, fw, (pos[0] + fw[0], pos[1] + fw[1], pos[2]), 4, tick, "later", jump="crouched")
                s.pop("pending", None)
                w["until"], s["later_moves"] = tick + 100, True
            else:
                s["later_way"] = None
            return
        to = way[w["i"]]
        before = way[w["i"] - 1] if w["i"] else pos
        d = self.flat(pos, to)
        if w["best"] is None or w["best"][0] < w["i"] or d < w["best"][1] - 0.2:
            w["best"] = (w["i"], d, tick)
            w["tried"] = 0
        held = tick - w["best"][2]
        # off the way: a fight's steps, a fall, a push of somebody
        a, b = before, to
        long = max(self.flat(a, b), 1e-6)
        t = max(0.0, min(1.0, ((pos[0] - a[0]) * (b[0] - a[0]) + (pos[1] - a[1]) * (b[1] - a[1])) / long ** 2))
        off = math.hypot(a[0] + t * (b[0] - a[0]) - pos[0], a[1] + t * (b[1] - a[1]) - pos[1])
        if off > 2.5 or pos[2] < min(a[2], b[2]) - 1.6:
            s["later_way"] = None
            return
        if d < 0.8 and abs(pos[2] - to[2]) > 1.2 and to[3] in ("walk", "jump"):
            # (a floor above the place, carried up or fallen: it would go round over it for good. From where it is now)
            w["over"] = w.get("over", 0) + 1
            if w["over"] >= 12:
                self.log("t%d %.1f %s place %d of the way to %s: planned again from %s" % (
                    tick, abs(pos[2] - to[2]), "above" if pos[2] > to[2] else "below", w["i"] + 1, key, self.where(pos)))
                s["later_way"] = None
                return
        if held >= 200:
            self.later_blocked(seconds, tick, reads, pos, fw, key, w, "held before place %d of %d" % (w["i"] + 1, len(way)))
            return
        if to[3] == "carried":
            # (stood in until it has carried the unit up, and then out of it)
            aim = before if pos[2] < to[2] - 0.4 else to
            if self.flat(pos, aim) > 0.12:
                self.push(pos, fw, aim, 8, tick, "later", pace=0.7)
                s.pop("pending", None)
            s["later_moves"] = True
            return
        jump = to[3] == "jump" and d < 1.7 or held >= 35 and w["tried"] == 0 or held >= 75 and w["tried"] == 1
        if (jump or held >= 110 and w["tried"] in (2, 3)) and tick < s.get("later_look", 0) < tick + 60:
            self.later_stop()               # (the stick is taken from the view on: once that stands still)
            return
        if jump:
            w["tried"] += held >= 35
            # (over a rim that the way itself goes down behind there is a fall too, and the hop up on it is the way)
            down = next((q for q in way[w["i"]:w["i"] + 2] if q[3] == "drop" and self.flat(q, to) < 2.0), None)
            if to[3] != "jump" and not down and not self.later_safe(pos, to, 1.2):
                return
            # (for the place below then: a push of 0.4 to the rim itself ended on it, or before it)
            aim, more = (down, 10) if down and to[3] != "jump" else (to, 4)
            self.push(pos, fw, aim, max(14, int(self.flat(pos, aim) / 0.066) + more), tick, "later", jump="crouched")
            s.pop("pending", None)
            w["until"], s["later_moves"] = tick + 40, True
            return
        if held >= 110 and w["tried"] in (2, 3):
            # a step to the side, then to the other
            w["tried"] += 1
            ux, uy = (to[0] - pos[0]) / max(d, 0.01), (to[1] - pos[1]) / max(d, 0.01)
            side = 1.0 if w["tried"] == 3 else -2.0
            aside = (pos[0] - uy * side, pos[1] + ux * side, pos[2])
            if not self.later_safe(pos, aside, abs(side)):
                return
            self.push(pos, fw, aside, 14 if side > 0 else 26, tick, "later")
            s.pop("pending", None)
            w["until"], s["later_moves"] = tick + (16 if side > 0 else 28), True
            return
        # toward the place, the stick made again at every sample; the view goes the way the walk goes
        # (from beside the way back onto it first: a unit 0.8 beside it went into the shaft it leads round)
        ahead = to
        if off > 0.25 and w["i"] and to[3] == "walk":
            on = min(1.0, t + 1.2 / long)
            ahead = (a[0] + on * (b[0] - a[0]), a[1] + on * (b[1] - a[1]))
        dx, dy = ahead[0] - pos[0], ahead[1] - pos[1]
        n = max(math.hypot(dx, dy), 1e-6)
        fn = math.hypot(fw[0], fw[1]) or 1.0
        fx, fy = fw[0] / fn, fw[1] / fn
        sy, sx = (dx * fx + dy * fy) / n, (dx * fy - dy * fx) / n
        ticks = max(8, min(40, int(d / 0.066) + 2))
        lines = ["+0 drop", "+0 stick left %.3f %.3f" % (sx, sy)]
        yaw, pitch = s.get("view") or self.view(fw)
        far = way[min(w["i"] + 1, len(way) - 1)] if d < 1.5 else to
        far = ahead if ahead is not to else far
        err = (math.degrees(math.atan2(far[1] - pos[1], far[0] - pos[0])) - yaw + 180.0) % 360.0 - 180.0
        turn = 0
        if self.look is not None and (abs(err) > 12.0 or abs(pitch) > 12.0):
            line, turn = self.look_both(max(-60.0, min(60.0, err)), max(-30.0, min(30.0, -pitch)), tick, yaw, pitch)
            (s.get("fight") or {}).pop("push", None)
            turn = max(1, min(turn, ticks))
            lines += [line, "+%dt stick right 0 0" % turn]
            # (the stick is taken from the view on: a walk through a wide turn bends off the way, and beside a gap into it)
            s["later_turned"] = s.get("later_turned", 0) + 1 if abs(err) > 25.0 else 0
            s["later_look"] = tick + turn + 5
            if 1 <= s["later_turned"] <= 12:
                lines[1] = "+0 stick left 0 0"
                w["best"] = w["best"][:2] + (tick,)     # (nothing holds it: it waits)
        lines += ["+%dt stick left 0 0" % max(ticks - turn, 1)]
        self.send(lines)
        s["later_moves"] = True

    def later_ground(self, tick, reads, pos):
        """The floor round the unit, asked for again as it goes on."""
        s = self.s
        if pos is None or "goal" not in s or str(self.goals[s["goal"]]).startswith("over") or not self.later_planner(tick):
            return
        if s.get("ground_asked"):
            got = s["planner"].got(s["ground_asked"])
            if got is not None:
                s["ground"], s["ground_asked"] = got.get("ground"), None
        g, st = s.get("ground"), reads.get(self.STRUCTURE)
        if not s.get("ground_asked") and isinstance(st, int) and (g is None or self.flat(g["at"], pos) > 1.5 or abs(g["at"][2] - pos[2]) > 0.5):
            s["ground_asked"] = s["planner"].ask(ground=[round(v, 2) for v in pos], structure=st & 0xffff)

    def later_footing(self, pos, way, reach):
        """Whether a step along way ends well: no fall within 0.4 of its line up to 0.5 past its end, or a wall before it. Where the
        floor round the unit is not known (in the air, on a lift) any will do, but before a goal of "edges" only one toward where
        it has stood."""
        g = self.s.get("ground")
        if g is None or self.flat(g["at"], pos) > 3.0 or abs(g["at"][2] - pos[2]) > 0.7:
            if "goal" not in self.s or self.goals[self.s["goal"]] not in self.later_level().get("edges", ()):
                return True
            to = (pos[0] + 0.6 * math.cos(way), pos[1] + 0.6 * math.sin(way))
            return any(self.flat(to, p) <= 0.5 and abs(p[2] - pos[2]) <= 0.6 for p in self.s.get("trail") or ())
        rows, size = g["rows"], g["size"]

        def letter(along, aside):
            x = pos[0] + along * math.cos(way) - aside * math.sin(way) - g["corner"][0]
            y = pos[1] + along * math.sin(way) + aside * math.cos(way) - g["corner"][1]
            i, j = int(y // size), int(x // size)
            return rows[i][j] if 0 <= i < len(rows) and 0 <= j < len(rows[i]) else "o"
        k = 1
        while k * 0.2 <= reach + 0.5:
            if letter(k * 0.2, 0.0) == "#":
                return True
            if "o" in (letter(k * 0.2, 0.0), letter(k * 0.2, 0.4), letter(k * 0.2, -0.4)):
                return False
            k += 1
        return True

    def later_safe(self, pos, to, reach):
        """Whether a jump or a step aside may be tried from here."""
        return self.later_footing(pos, math.atan2(to[1] - pos[1], to[0] - pos[0]), reach)

    def later_blocked(self, seconds, tick, reads, pos, fw, key, w, why):
        """The way is shut: what stands there to the log, the enemies near, and then another plan round that place."""
        s, way = self.s, w["way"]
        to = way[min(w["i"], len(way) - 1)] if way else pos + ("walk",)
        if not w.get("shut"):
            w["shut"] = tick
            blocks = s.setdefault("later_blocks", {})
            blocks[key] = blocks.get(key, 0) + 1
            w["near"] = s["planner"].ask(machines=pos, reach=5.0)
            self.log("%.1f s t%d: to %s, %s, at %s toward %s (%d times on this goal)" % (
                seconds, tick, key, why, self.where(pos), self.where(to[:3]), blocks[key]))
            self.later_stop()
        if w.get("near"):
            got = s["planner"].got(w["near"])
            if got:
                w["near"] = None
                near = ["%d (object %d) %.1f away" % (m[1], m[2], m[0]) for m in got.get("machines") or ()]
                self.log("t%d machines near: %s" % (tick, "; ".join(near) or "none"))
        foe = key[0] == "foe" if isinstance(key, tuple) else False
        aim = w.get("aim")
        if w["end"] == "near" and not foe and aim and s["later_blocks"][key] > 1 and not w.get("hop") and tick - w["shut"] >= 20:
            # (on a rim or a wreck beside the floor that leads on: a hop toward the goal, but into no fall)
            w["hop"] = True
            # (from the fourth time on to the other sides in turn: in a crack beside the floor the goal's side is a wall)
            n = s["later_blocks"][key]
            side = math.atan2(aim[1] - pos[1], aim[0] - pos[0]) + (math.radians(90.0 * (n % 4)) if n > 3 else 0.0)
            to = (pos[0] + math.cos(side), pos[1] + math.sin(side), pos[2])
            if self.later_safe(pos, to, 1.2):
                self.push(pos, fw, to, 14, tick, "later", jump="crouched")
                s.pop("pending", None)
                s["later_moves"] = True
        # (ten times at one place that no way leads out of: a gap deeper than a jump. Back to the checkpoint by the pause screen, as
        # drive.py's shut_in does on the levels before these, twice for a goal at the most)
        pit, gone = s.get("later_pit"), s.setdefault("sent_back", {})
        if not foe and tick == w["shut"]:
            # (six times are enough where the planner sees a way and the unit does not get along it)
            pit = s["later_pit"] = [pos, 1] if not pit or math.dist(pit[0], pos) > 3.0 else [pit[0], pit[1] + 1]
            # (only those of the last 1,500 ticks: a unit was sent back so out of a long fight it had nearly won)
            late = s["later_late"] = [(k, t) for k, t in s.get("later_late", ()) if 0 <= tick - t < 1500] + [(key, tick)]
            many = sum(k == key for k, _ in late)
            if (pit[1] >= (10 if w["end"] == "near" else 6) and many >= 5 or w["end"] != "near" and many >= 8) and gone.get(key, 0) < 2:
                gone[key], s["going_back"] = gone.get(key, 0) + 1, seconds
                s.pop("later_pit")
                blocks[key] = 0
                self.log("%.1f s t%d: ten times without a way on from %s: back to the checkpoint by the pause screen (%d)" % (
                    seconds, tick, self.where(pos), gone[key]))
                self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"] + list(type(self).menus.__globals__["BACK_LINES"]))
                s["later_way"] = None
                return
        if foe or tick - w["shut"] > (60 if s["later_blocks"][key] % 3 else 300):
            held = s.setdefault("later_held", {}).setdefault((key, w["st"]), [])
            d = max(self.flat(pos, to), 0.01)
            step = min(0.6, d)
            if w["end"] != "near" or d > 1.0:
                held.append([pos[0] + step * (to[0] - pos[0]) / d, pos[1] + step * (to[1] - pos[1]) / d, pos[2]])
            if len(held) > 8:
                del held[:]
            if foe and s["later_blocks"][key] % 3 == 0:         # (twice round what held it, then another enemy first)
                s.setdefault("later_left", {})[key[1]] = tick
            s["later_way"] = None


def main(argv):
    ap = argparse.ArgumentParser(description="the way to a goal of the eighth to the fifteenth level")
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"), help="the folder that holds maps/")
    ap.add_argument("--volumes", type=int, required=True, help="the level: how many trigger volumes it has")
    ap.add_argument("--structure", type=int, default=0)
    ap.add_argument("--grids", default=GRIDS, help="where the floor grids are kept (empty: nowhere)")
    ap.add_argument("--planner", action="store_true", help="answer the driver's questions")
    ap.add_argument("--lay", metavar="N[,N...]", help="lay these structures' floors out into --grids and stop, behind every other process")
    ap.add_argument("places", nargs="*", help="x,y,z, or a trigger volume's number")
    a = ap.parse_args(argv)
    if not a.data:
        ap.error("--data, or HALO2_PORT_DRIVE_D")
    if a.planner:
        serve(a.data, a.volumes, a.grids or None)
        return 0
    if a.lay:
        if not a.grids:
            ap.error("--lay needs --grids")
        os.nice(10)
        threading.Thread(target=end_with_parent, args=(os.getppid(), a.grids), daemon=True).start()
        floors = Floors(a.data, a.volumes, a.grids)
        for st in map(int, a.lay.split(",")):
            floors.keep(st, os.path.join(a.grids, "%d.%d.pickle" % (a.volumes, st)))
        return 0
    floors, bad = Floors(a.data, a.volumes, a.grids or None), 0
    at = None
    for text in a.places:
        point = [float(x) for x in text.split(",")] if "," in text else None
        if at is not None:
            got = floors.answer(dict({"point": point} if point else {"volume": int(text)}, at=at, structure=a.structure))
            bad += got["end"] != "there"
            print("%s to %s: %s, %s" % (at, text, got["end"], " ".join("(%.2f, %.2f, %.2f)%s" % (
                tuple(p[:3]) + ("" if p[3] == "walk" else " " + p[3],)) for p in got["way"])))
        at = point or list(floors.w.drive.centre(floors.boxes[int(text)]))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
