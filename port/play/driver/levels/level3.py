"""Define the routes, fights and waits for the third campaign level, which has 52 trigger volumes.

Start with GOALS for the order of play and WAYS for the walking routes. Level3.goal3 handles the device,
the lift ride and the last fight. Level3.script_is_past and Level3.wait_is_over check when waits end.

A goal is the number of a trigger volume that a script waits for, or the name of a game state.
Coordinates measure distance forward, distance left and height above the starting position.
The unit's initial facing sets the forward direction."""
import math
import re

from driver import watches
from driver.geometry import box, box_at, center, flat, inside
from driver.look import floats

NAME = "third"
THOUSAND = 0                                # added to a volume to make its goal: here the two are the same
VOLUMES = 52
# The level's scripts determine the order of the goals. A number that begins a sentence below is a script's.
# A structure is a part of the level that the game loads together.
# 337 waits for volumes 27 and 28, the device, then 12, 13, 7 and 8. Entering 0 loads structure 2.
# 338 waits for 9 and 10 before powering device 417.
# 341 starts its waves in 15, a box 0.2 to 0.4 inside volume 0, then waits for 45.
# 344 waits for 16, 46 and the waves there.
#
# 387 waits for structure 0 at volume 2, then structure 3 at volume 4. Between those switches,
# 346 waits for 43 and 42 and unlocks devices 445 and 446.
# 349 waits for 17, 41, 40, 39 and 18. Script 366 waits for 24, 19 and 20.
# 369 shuts device 440 behind the player and opens 439 at volume 32, then waits for 34 and 35.
#
# In structure 3, script 373 checks a group's strength after volume 29 before opening door 424.
# Volume 48 below the route from 21 to 26 kills the player.
# 376 shuts 424, opens 425 and waits for 31, a player within 4 of 427, then 26 on the descending lift (410).
# 380 places the last group at volume 22 at the bottom of the lift. Defeating it ends the level.
GOALS = (27, 28, "device", 12, 13, 7, 8, 9, 10, 0, 15, 45, 16, 46, 2, 43, 42, 17, 41, 40, 39, 18, 24, 19, 20,
         32, 34, 35, 4, 29, 21, 31, 26, 22, "last", "end")
# Default number of ticks to stand in each volume.
# Level3.wait_is_over adds script conditions for volumes 13, 21 and 26.
# For volume 15 it replaces this timer with a script test and a 300-tick limit.
DWELL = {27: 120, 28: 30, 12: 90, 13: 12, 7: 30, 8: 30, 9: 5, 10: 5, 0: 300, 15: 5, 45: 5, 16: 5, 46: 5, 2: 5,
         43: 5, 42: 5, 17: 5, 41: 5, 40: 5, 39: 5, 18: 5, 24: 5, 19: 5, 20: 5, 32: 5, 34: 5, 35: 5, 4: 5, 29: 5,
         21: 60, 31: 5, 26: 300, 22: 5}
# Each waypoint gives x and y, optionally a height and "jump". Jump from the preceding waypoint.
# A height must match within 0.6. This lets the driver find the way back up after a fall.
LOW_ROOM = [(17.10, -7.90), (18.10, -9.00), (17.95, -10.15), (16.80, -10.50), (16.80, -12.06), (16.40, -13.30)]
UP_TO_17 = [(17.2, -49.3, -4.5), (15.9, -49.4, -4.0), (16.0, -47.7, -4.0), (16.7, -46.95, -4.0),
            (17.8, -46.6, -4.0), (18.9, -46.2, -4.0)]
PAST_41 = [(23.5, -45.4, -4.0), (23.5, -46.7, -4.0), (23.25, -47.9, -4.0), (23.25, -50.0, -4.0),
           (23.3, -51.3, -4.0)]
PAST_RAIL = [(31.0, -63.5, -2.04), (29.4, -63.5, -2.04), (28.7, -62.8, -2.3), (28.0, -62.0, -2.5)]
UNDER_LOCK = [(49.2, -78.7, -4.2), (47.1, -76.0, -4.4), (46.6, -70.7, -4.4), (45.1, -69.5, -4.1),
              (42.5, -69.85, -4.04), (40.4, -69.85, -4.04)]
ARM_CROSSING = [(-16.7, -63.6), (-20.0, -61.7), (-23.5, -59.5), (-27.0, -57.5)]
WAYS = {
    12: [(12.9, 9.0), (15.8, 9.0), (15.8, 9.85), (19.2, 9.85)],
    13: [(22.4, 4.6), (23.35, 1.5), (23.2, 0.05), (23.86, 0.15), (24.97, 2.33), (26.2, 0.7), (27.25, 0.2)],
    # (the last places climb a stair: its first flight has an open edge at x 18.0, and its half-way landing is walked by
    # its west side)
    7: [(26.9, -2.6), (24.0, -2.9), (21.5, -3.4), (19.9, -2.9), (18.4, -2.6), (18.4, 0.1), (17.3, 0.5),
        (17.3, 2.2), (18.5, 3.4), (18.5, 1.4, -3.57), (18.5, -0.85, -3.0), (17.35, -0.82, -3.0),
        (17.2, 0.9, -2.4), (17.0, 2.1, -2.0)],
    # (the walk up there is 2.5 below the start and the room beside it 3.8; at (14.3, -2.7) a corner holds a unit)
    9: [(9.20, 0.04), (11.62, -1.28, -2.54), (12.60, -1.85, -2.54), (13.90, -2.72, -2.54),
        (14.80, -3.20, -2.50), (16.90, -4.36), (17.40, -6.20)],
    # (from the ramp's foot, for a wall at y -5.6 shuts the straight way south but for a gap at x 17.2)
    10: [(16.90, -4.36), (17.40, -6.20), *LOW_ROOM],
    # (round the south end, from the low room on, so that a unit driven back there finds the way up; nothing leads north
    # of (23.1, -16.2))
    0: [*LOW_ROOM,
        (16.0, -14.8), (15.97, -16.11), (16.94, -16.33), (17.76, -17.21), (19.28, -17.04), (20.49, -17.40),
        (22.35, -17.40), (23.05, -17.65), (25.00, -17.63), (25.00, -16.26), (25.00, -14.93), (25.00, -13.47)],
    # (up a ramp, a second one, and through the door 418, which opens for whoever stands beside it)
    45: [(23.83, -10.48, -4.0), (24.00, -11.28, -3.78), (24.27, -12.49, -3.16), (25.02, -12.53, -3.06),
         (25.38, -13.12, -3.0), (25.77, -11.73, -2.39), (25.58, -10.87, -2.0), (26.62, -9.96, -2.0),
         (28.35, -9.92), (30.51, -9.06), (33.01, -8.61), (34.45, -8.15), (35.70, -9.15), (37.20, -9.17)],
    # (round three walls, by a dip in the floor)
    16: [(38.4, -17.0), (38.0, -20.8), (35.2, -21.1), (34.5, -22.0), (34.3, -23.4), (33.2, -23.67),
         (31.7, -24.0), (30.0, -23.6), (28.4, -23.55), (28.5, -25.4), (29.3, -25.6), (29.2, -28.4),
         (30.6, -28.3), (32.1, -28.5), (33.6, -28.5), (34.6, -28.4)],
    # (round a wall into the room where script 344's waves come)
    46: [(33.6, -28.5), (34.6, -28.4), (35.45, -27.75), (37.25, -27.4), (38.1, -28.35), (38.9, -29.0),
         (39.85, -29.3), (40.3, -30.75), (40.8, -32.0), (41.15, -33.5), (41.25, -35.0), (41.65, -36.4),
         (43.0, -37.6), (43.85, -37.8), (44.15, -39.55), (44.5, -39.9), (44.8, -41.15), (45.05, -42.45)],
    # (by the sunken walk and the room's east side to the ramp's head, which only y -37.7 leads to; then down through
    # door 416, which script 344 unlocks after its last wave)
    2: [(36.9, -42.3), (38.75, -42.1), (41.1, -42.9), (43.4, -42.4), (44.7, -41.3), (44.5, -39.8),
        (43.9, -39.5), (43.8, -37.7), (38.52, -37.73, -4.3), (36.4, -38.0, -4.65),
        (35.2, -38.25, -5.25), (34.3, -38.5, -5.65), (33.06, -38.65, -6.3), (32.45, -38.88, -6.5),
        (30.51, -38.96, -6.5), (29.13, -39.27, -6.5), (27.81, -39.56, -6.5), (26.36, -39.88, -6.5),
        (24.97, -40.19, -6.5)],
    # (along the line on which the first enemy comes)
    43: [(22.9, -41.8, -6.5), (21.3, -41.9, -6.5)],
    # (up the landing's east edge, whose foot is at (20.9, -41.8))
    42: [(20.9, -41.8, -6.5), (19.6, -42.0, -6.0), (18.3, -42.6, -5.5)],
    # (to the landing's south end, round the foot of the stair and up it, and round the wall's corner at (16.5, -47.5))
    17: [(18.3, -42.6), (18.35, -43.6), (18.4, -44.6), (18.6, -45.9), (18.6, -47.3), (19.6, -48.0), (19.3, -48.8),
         *UP_TO_17, (19.8, -45.3, -4.0)],
    # (the same stair, through volume 17 and out by the east; the volume's own floor is 0.7 higher and has a ledge on
    # this side)
    41: [(18.4, -44.6, -5.4), (18.6, -45.9, -5.4), (18.6, -47.3, -5.5), (19.6, -48.0, -5.5), (19.3, -48.8, -5.5),
         *UP_TO_17, (19.8, -45.1, -4.0), (21.1, -44.52, -4.0), (21.9, -44.52, -4.0), *PAST_41,
         (24.2, -52.2, -4.0), (25.7, -54.2, -4.0),
         (26.4, -55.8, -4.0)],
    40: [(24.2, -52.3, -4.0), (25.7, -54.2, -4.0), (27.0, -57.1, -4.0), (28.6, -57.6, -4.0), (30.0, -58.1, -4.0),
         (31.0, -58.7, -4.0)],
    # (the platform is 1.5 over the floor before it. Its stair ends at a landing 1.0 up, whose west part something
    # blocks that the level's mesh does not have: hence the jump from 1.2 before the landing's middle, and round the
    # north of that place)
    39: [(29.8, -57.8, -4.0), (31.9, -58.5, -4.0), (31.9, -60.4, -3.05, "jump"), (31.5, -60.15, -3.0),
         (31.2, -60.8, -2.95), (31.2, -61.2, -2.75),
         (31.3, -61.9, -2.4), (31.4, -62.6, -2.07), *PAST_RAIL],
    # (west along y -63.5 first: a rail holds whoever goes straight)
    18: [*PAST_RAIL, (25.0, -61.9, -2.54),
         (25.3, -64.0, -2.06), (20.6, -66.9, -2.04)],
    # (round the wall south of volume 18 and over something 0.9 high)
    24: [(20.0, -67.1, -2.04), (19.6, -66.65, -2.04), (17.85, -66.95, -2.04), (17.85, -67.6, -2.04),
         (18.5, -68.5, -1.15, "jump"), (19.3, -68.75, -2.04)],
    19: [(19.3, -68.75, -2.04), (22.3, -68.75, -2.04), (27.0, -68.4, -2.04)],
    20: [(27.9, -68.7, -2.04), (29.5, -70.6, -2.04), (32.3, -66.8, -2.04)],
    # (past the end of a wall at (38.8, -66.6))
    32: [(34.7, -67.1, -2.04), (37.1, -65.3, -2.04), (39.2, -66.0, -2.04), (41.05, -65.75, -2.04),
         (41.2, -67.0, -2.04), (41.6, -68.4, -2.04), (40.9, -69.4, -2.04), (41.05, -70.7, -2.04)],
    34: [(41.05, -70.7, -2.04), (41.8, -71.5, -1.99), (43.05, -73.4, -1.99), (44.5, -74.45, -1.99),
         (46.25, -75.6, -1.99), (47.95, -76.7, -1.99), (48.8, -78.1, -2.04)],
    # (out of the lock by the middle of its outer door, off the edge there, and back north under the lock: its own
    # corridor, which the box covers too, leads nowhere)
    35: [(48.8, -78.1, -2.04), (49.9, -79.0, -2.04), (50.9, -79.8, -4.04), (50.1, -79.3, -4.1), *UNDER_LOCK],
    4: [(49.8, -80.5, -4.04), (49.45, -79.5, -4.1), *UNDER_LOCK,
        (38.6, -69.7, -4.04), (36.4, -69.4, -4.04),
        (33.7, -70.1, -4.04), (32.35, -70.4, -4.04), (30.8, -71.8, -4.04), (28.5, -72.9, -4.04), (24.5, -72.9, -4.04),
        (23.4, -75.4, -4.04), (23.3, -78.0, -4.04), (21.2, -77.3, -4.04), (19.7, -77.6, -4.04),
        (19.65, -79.4, -4.04), (20.6, -80.0, -4.04)],
    # (round the wall north of the door)
    29: [(20.6, -80.6, -4.04), (19.0, -81.6, -4.04), (18.2, -82.2, -4.04), (16.9, -81.65, -4.04),
         (15.6, -81.2, -4.04)],
    # (down through volume 23 to the floor 13.0 below the start)
    21: [(15.1, -82.1, -4.04), (13.4, -82.4, -4.04), (12.0, -81.1, -4.04), (11.1, -80.6, -4.04),
         (8.9, -77.8, -6.8), (5.6, -74.0, -11.6), (1.6, -70.0, -12.6), (-3.0, -67.2, -13.05),
         (-5.6, -67.6, -13.04), (-7.7, -67.1, -13.04)],
    # (out by the door 425 and over an arm of the hall's gun, device 412: planned with the arm's own shape)
    31: [(-7.7, -67.1, -13.04), (-8.7, -66.6, -13.04), (-9.65, -65.8, -13.04), (-10.6, -65.1, -13.4),
         (-12.7, -65.3, -13.44), (-13.8, -64.25, -13.44), (-15.5, -63.4, -13.44), *ARM_CROSSING],
    # (over the arm, down to the floor 12.0 below the start, and through the door 427, which opens once a unit has been
    # within 4 of it. The arm moves, so its places have no heights; x -35.5, under the platform's edge, is too near the
    # wall)
    26: [*ARM_CROSSING,
         (-30.8, -54.6), (-34.4, -52.05, -10.14), (-36.2, -52.25, -12.04), (-38.2, -53.0, -12.04),
         (-41.0, -53.8, -12.04), (-42.6, -56.2, -12.04)],
    # (out by the lift's lower door)
    "last": [(-42.6, -56.2, -27.04), (-41.0, -53.8, -27.04), (-38.0, -49.1, -27.04)],
}
# From the low floor east of the landing up volume 42's slope.
LOWER_APPROACH = [(22.2, -46.8, -6.5), (22.9, -46.1, -6.6), (22.5, -43.5, -7.0), (21.9, -42.2, -6.5)] + WAYS[42]
# The room at volume 17 has two rows of racks and one weapon at the west end.
# To leave, retrace the longest approach to each row and go back through the doorway.
DOOR_17 = ((21.9, -44.52, -4.0), (21.1, -44.52, -4.0), (19.7, -45.0, -4.0))
RACK_17 = ((18.05, -43.75, -4.0), (18.15, -42.85, -4.0), (18.58, -42.7, -4.0))
WEST_17 = ((18.05, -43.75, -4.0), (16.7, -41.45, -4.0), (15.6, -41.15, -4.0))
NORTH_ROW = RACK_17 + ((18.5, -41.5, -4.0), (18.3, -40.6, -4.0))
SOUTH_ROW = ((18.7, -46.4, -4.0), (19.2, -48.0, -4.0), (19.4, -48.65, -4.0), (19.5, -49.65, -4.0),
             (19.6, -50.6, -4.0))
NORTH_WEST_ROWS_17 = (RACK_17, NORTH_ROW[:-1], NORTH_ROW, WEST_17)
SOUTH_ROWS_17 = (SOUTH_ROW[:2] + ((19.7, -48.6, -4.0),), SOUTH_ROW[:-1], SOUTH_ROW)
OUT_17 = [*reversed(DOOR_17), *PAST_41]
# Each alternative gives (approach waypoints, index where they join the main route).
# The driver first chooses the route with the nearest waypoint. It can change routes if the unit
# falls to the height of another route or the walk stalls or meets an obstacle.
LEADS = {2: [([(42.3, -28.5), (41.4, -28.9), (39.9, -29.3), (41.95, -32.9), (43.6, -35.8)], 7),
             ([(45.4, -47.2), (43.4, -44.7), (43.3, -42.3)], 4)],
         # (from the south end of volume 17's floor, a dead end, back north)
         41: [([(15.9, -52.4, -4.0), (17.5, -52.7, -4.0), (19.5, -51.8, -4.0), (20.0, -50.7, -4.0),
                (19.05, -48.85, -4.0), (18.95, -47.6, -4.0)], 10),
              (LOWER_APPROACH, 0)],
         # (from the room before volume 41)
         40: [(PAST_41, 0)],
         17: [(LOWER_APPROACH, 1)],
         # (off the deck of the machine beside the ramp)
         21: [([(4.2, -73.4, -4.0), (5.8, -73.9, -4.0), (7.6, -73.9, -4.0), (9.6, -73.6, -4.0), (10.6, -76.7, -4.0),
                (10.7, -78.7, -4.0)], 3)]}
LEADS[40] += [([*reversed(row), *OUT_17], 0) for row in (SOUTH_ROW, NORTH_ROW, WEST_17)]
# (from the floor under volume 39's platform back to the jump onto it, for the goals up there)
UP_39 = WAYS[39][:-len(PAST_RAIL)]  # WAYS[18] starts at the rail
LEAD_TO_24 = UP_39 + WAYS[18]
LEAD_TO_19 = LEAD_TO_24 + WAYS[24]
LEAD_TO_20 = LEAD_TO_19 + WAYS[19]
LEADS.update({18: [(UP_39, 0)], 24: [(LEAD_TO_24, 0)], 19: [(LEAD_TO_19, 0)], 20: [(LEAD_TO_20, 0)]})
# Ways to places out of the enemies' sight, preferred to the unit's own trail: each with the box (x0, x1, y0, y1
# and, for a slope, its heights) from which the walk to its first place is straight. Chosen by the level's mesh from
# where the enemies were seen to stand. (volume 17's floor: the corners behind the doorway and beside the south wall;
# round a loose thing before the doorway at (21.0, -45.4), which the mesh does not have)
COVER_17 = ((((19.7, -45.2, -4.0), (17.75, -43.2, -4.0)), (17.0, 21.2, -47.2, -44.3)),
            (DOOR_17 + ((17.75, -43.2, -4.0),), (21.2, 25.0, -47.4, -43.9)),
            (((22.3, -47.9, -4.0), (21.75, -48.7, -4.0)), (21.2, 25.0, -48.9, -47.4)),
            (((21.75, -48.7, -4.0),), (21.3, 24.5, -50.6, -48.9)),
            (((22.3, -50.7, -4.0), (21.75, -48.7, -4.0)), (20.0, 24.5, -53.0, -50.6)),
            # (from before the doorway back down the stair)
            (((15.9, -49.35, -4.0), (17.2, -49.3, -4.5), (19.3, -48.8, -5.5), (18.7, -47.1, -5.5)),
             (15.0, 17.0, -49.7, -46.4)),
            (((17.2, -49.3, -4.5), (19.3, -48.8, -5.5), (18.7, -47.1, -5.5)), (16.6, 19.6, -50.0, -48.6, -5.4, -4.2)))
# (volume 39's platform: down the stair it is come up by)
COVER_39 = ((((31.5, -63.3, -2.0), (31.45, -62.4, -2.2), (31.4, -61.0, -2.9)), (30.2, 32.7, -64.4, -62.9)),
            (((29.5, -63.6, -2.0), (31.5, -63.3, -2.0), (31.45, -62.4, -2.2), (31.4, -61.0, -2.9)),
             (28.3, 30.2, -64.4, -62.5)))
# (up the ramp and round the corner at its head)
COVER_21 = ((((11.1, -80.6, -4.0), (13.2, -81.9, -4.0)), (3.5, 12.6, -83.2, -70.5, -12.8, -3.4)),)
# (the south corner of volume 21's room, beside the door that opens with a blast)
COVER_31 = ((((-8.0, -67.6, -13.0), (-8.3, -68.3, -13.0)), (-9.2, -6.0, -69.0, -65.6)),
            (((-9.3, -66.2, -13.0), (-8.0, -67.4, -13.0), (-8.3, -68.3, -13.0)),
             (-15.6, -9.2, -66.6, -62.6, -13.9, -12.6)))
# (the pocket on the west side of the last hall's near end, 0.5 lower; a corner at (-40, -49.4)
# bars the straight way there)
COVER_LAST = ((((-39.4, -50.5, -27.0), (-40.4, -50.0, -27.0), (-41.7, -49.6, -27.5)), (-41.0, -34.0, -51.6, -43.0)),
              (((-41.5, -53.2, -27.0), (-43.0, -52.4, -27.5)), (-42.4, -38.4, -55.2, -51.6)))
# (back east through the passage before volume 43, so that those who come down on the unit come from one side)
COVER_43 = ((((25.3, -41.2, -6.5), (31.2, -39.4, -6.5)), (21.0, 29.5, -42.5, -38.8)),
            (((25.35, -42.7, -7.0), (25.3, -41.2, -6.5), (31.2, -39.4, -6.5)), (22.0, 27.0, -47.5, -42.5, -7.4, -6.3)))
COVER = {43: COVER_43, 17: COVER_17, 41: COVER_17, 39: COVER_39, 18: COVER_39, 21: COVER_21, 31: COVER_31,
         "last": COVER_LAST}
# Ways to where the level keeps weapons, each with the box from which its first place is straight, as COVER's
SOUTH_TO_17 = ((24.2, -52.3, -4.0), *reversed(OUT_17))
ARMS_17 = tuple((lead + row, box) for lead, box in (
    ((), (16.4, 20.3, -47.4, -40.0)),
    # (from beside the southern row)
    (tuple(reversed(SOUTH_ROW[:2])), (18.4, 20.4, -51.2, -47.4)),
    # (from the head of the stair round the wall's corner)
    (((15.9, -49.2, -4.0), (16.0, -47.7, -4.0), (16.7, -46.95, -4.0), (17.8, -46.3, -4.0)), (15.2, 17.6, -50.0, -47.4)),
    (((19.7, -45.2, -4.0),), (20.3, 21.2, -47.2, -43.9)),
    (DOOR_17, (21.2, 27.4, -47.2, -43.4)),
    (((22.3, -50.4, -4.0), (22.3, -47.9, -4.0)) + DOOR_17, (20.8, 23.0, -53.0, -47.2)),
    (SOUTH_TO_17, (23.0, 26.4, -54.8, -47.2)),
    (((27.0, -57.1, -4.0), (25.7, -54.2, -4.0)) + SOUTH_TO_17, (26.4, 30.4, -59.4, -54.0)),
) for row in NORTH_WEST_ROWS_17 + SOUTH_ROWS_17)
# (beside the known ways)
ARMS_4 = ((((20.22, -79.03, -4.0),), (19.0, 21.6, -81.4, -78.4)), (((18.89, -81.5, -4.0),), (17.3, 20.5, -82.6, -80.6)),
          (((16.74, -84.88, -4.0),), (14.8, 19.5, -83.2, -81.4)))
ARMS_31 = ((((-7.87, -67.3, -13.0),), (-9.2, -3.0, -69.0, -65.6)),
           (((-7.23, -66.29, -13.0),), (-9.2, -3.0, -69.0, -65.6)))
ARMS_LAST = ((((-41.0, -53.8, -27.0), (-41.95, -53.42, -27.0)), (-43.6, -40.0, -57.6, -52.6)),
             (((-37.39, -48.49, -27.0),), (-40.5, -35.5, -51.6, -47.0)),
             (((-40.25, -50.0, -27.0), (-42.1, -48.81, -27.5)), (-41.0, -37.0, -51.6, -48.4)))
ARMS_18 = ((((28.48, -62.72, -2.3),), (27.2, 30.2, -63.9, -61.4)),
           (((24.54, -65.18, -2.0),), (23.2, 26.2, -66.5, -63.2)),
           (((24.11, -65.86, -2.0),), (23.2, 26.2, -66.5, -63.2)))
ARMS_20 = ((((26.09, -67.59, -2.0),), (25.0, 28.5, -69.4, -66.8)),)
ARMS_32 = ((((41.56, -70.1, -2.0),), (40.2, 42.2, -71.2, -69.2)),)
# (on the lower floor inside volume 2's door)
LOW_2 = ((25.3, -41.2, -6.5), (25.7, -42.9, -7.0), (27.5, -44.5, -6.85), (27.85, -45.45, -6.5), (28.95, -45.7, -6.5))
ARMS_2 = ((((26.47, -40.57, -6.5),), (25.0, 27.8, -41.2, -39.0)),
          (((31.46, -40.18, -6.5), (31.95, -41.91, -7.0)), (30.6, 33.0, -40.6, -38.4)),
          (((31.46, -40.18, -6.5), (32.06, -42.5, -7.0)), (30.6, 33.0, -40.6, -38.4)),
          (LOW_2, (24.4, 27.8, -43.4, -39.0)))
# (back down there from before volume 17)
STAIR_43 = ((18.6, -47.3, -5.5), (18.6, -45.9, -5.5), (18.4, -44.6, -5.5), (18.3, -42.6, -5.5), (19.6, -42.0, -6.0),
            (20.9, -41.8, -6.5), (23.5, -41.3, -6.5))
ARMS_43 = tuple((STAIR_43 + way, (15.4, 27.8, -49.6, -39.0)) for way in (((26.47, -40.57, -6.5),), LOW_2))
ARMS_46 = ((((35.88, -28.5, -4.0),), (33.2, 36.4, -29.0, -27.4)),
           (((33.76, -27.85, -4.0),), (33.2, 36.4, -29.0, -27.4)))
ARMS = {45: ((((25.13, -11.02, -2.0),), (24.6, 26.4, -11.9, -10.0)),), 2: ARMS_2, 43: ARMS_2,
        16: ((((36.51, -18.5, -4.0),), (36.2, 38.7, -21.2, -17.8)),), 46: ARMS_46,
        42: ARMS_43, 17: ARMS_17 + ARMS_43, 41: ARMS_17, 40: ARMS_17, 39: ARMS_18, 18: ARMS_18, 24: ARMS_18,
        19: ARMS_20, 20: ARMS_20,
        32: ARMS_32, 34: ARMS_32, 4: ARMS_4, 29: ARMS_4, 21: ARMS_4, 31: ARMS_31, "last": ARMS_LAST}
# Seek a weapon at or below these combined round counts. The default is weapons.py's ARMS_UNDER.
ARMS_UNDER = {46: 300, 31: 250, "last": 250}
RIDES, RIDE_SIZE = {}, {}   # no vehicle is driven here
FRIENDS = (2,)              # friendly team in levels 3, 4 and 5
# At these goals with successive waves, skip the "shield holds" test in Fight.fight_done.
WAVES = (45, 46)
# Where an enemy is placed in sight, these distances can raise the fight_near threshold for starting a fight without a
# hit.
NEAR = {43: 7.0, 42: 5.5, 17: 5.5, 45: 6.0, 46: 6.0}
# Goals with limits of their own for fights and retreats. Each gives (additional height limit for enemies above
# the unit, shield fraction below which to retreat). The lower height limit applies. The default shield
# fraction is retreat.py's SHIELD_LOW.
# The two enemies above the landing's edge are out of reach from below.
DASH = {43: (9.0, 0.7), 42: (1.5, 0.12), 17: (1.0, 0.6)}
# Goals run for from this far off horizontally from the box's middle. The unit skips fights during the run
# but can retreat to nearby cover when its shield is low.
RUSH = {4: 10.0, 29: 10.0, 31: 29.5, 26: 23.0}
# The platform before volume 21 goes down and up again with whoever is on it. The box and maximum height
# mark its lower end. The timer there counts all ticks before a run off it.
PLATFORM = {21: ((-4.5, 5.5, -76.0, -66.0), -12.8, 150)}
# Open edges before these goals. Check the trail near the end of an ordinary step, even for a longer dodge.
EDGES = (34, 35, 31, 26)
# (x, y, radius) of edges with nothing under them. The unit fetches no fallen weapon within that radius.
NO_FLOOR = ((50.4, -82.2, 2.0),)
# Vertical reach above or below the unit in a fight (default 3.0). The group before volume 21 flies.
HIGH = {21: 7.0}
# While devices 445 and 446 are shut these squads of script 346 cannot die (script function 293).
# At these goals ordinary fights target them only within step_away until either device reads at least 0.3.
UNDYING, UNDYING_SQUADS = (43, 42, 17), (61, 62)
# where the unit fires at enemies that do not see it: the goal and the box
AMBUSH = {41: (18.6, 22.0, -46.4, -43.9, -4.6, -3.4)}
# volumes in which the scripts wait for all players (365, 369, 372, 373, 376, 380)
FOR_BOTH = (21, 22, 23, 24, 26, 32)
# Scripts whose current calls and termination the driver logs (LevelState.threads).
WATCHED_SCRIPTS = (334, 337, 338, 341, 344, 346, 349, 366, 369, 373, 376, 387)
# the middles of two boxes far apart, by which a run from a kept save finds the start's frame
FRAME_BY = ((12, (24.060, 4.309, -2.100)), (4, (20.704, -80.274, -3.525)))


def level5_ticks(text):
    """Return how many ticks the gamepad script's own steps take in the third level.
    That is the sum of +Nt delays after the last command starting with `level5`, or None without one.
    The runtime counts the menus and opening scene separately, so campaign level 3's play is its fifth start."""
    total, on = 0, False
    for raw in text.split("\n"):
        command = raw.partition("#")[0].strip()
        if command.startswith("level5"):
            on, total = True, 0
            continue
        m = re.match(r"^\+(\d+)t\s", command)
        if on and m:
            total += int(m.group(1))
    return total if on else None


def start_frame(reads):
    """The start's frame (its place in the world, its facing) from the two boxes of FRAME_BY, or None while
    they are unread."""
    center_pairs = []
    for n, local in FRAME_BY:
        volume = box(reads, n)
        if volume is None:
            return None
        center_pairs.append((center(volume), local))
    (world1, local1), (world2, local2) = center_pairs
    facing = (math.atan2(world2[1] - world1[1], world2[0] - world1[0]) -
              math.atan2(local2[1] - local1[1], local2[0] - local1[0]))
    cos_facing, sin_facing = math.cos(facing), math.sin(facing)
    origin = (world1[0] - local1[0] * cos_facing + local1[1] * sin_facing,
              world1[1] - local1[0] * sin_facing - local1[1] * cos_facing,
              world1[2] - local1[2])
    return origin, math.atan2(sin_facing, cos_facing)


def door2(driver):
    """Check whether the unit can proceed through door 416 before volume 2.
    Return (open, maximum wait in ticks, log format, tick rounding interval), as every check in DOORS does.
    The first result is True if global 36 is set or the door is at least halfway open.
    It is None if neither reading is available, so Goals.hold can check again.
    Script 344 sets global 36 and unlocks the door after the last wave's dialogue, about 1,100 ticks later."""
    told, door = driver.script_global(36), driver.device(416)
    is_open = None if told is None and door is None else bool(told) or (door or 0.0) >= 0.5
    return is_open, 1500, "global 36 not set, device 416 shut (%d of at most %d ticks)", 1


def door17(driver):
    """Check whether either door before volume 17 has started to open.
    The first result is True if device 445 or 446 reads at least 0.1. It is None if neither can be read.
    Script 346 unlocks both doors after its dialogue in volume 42. They open when a unit comes near."""
    doors = [d for d in (driver.device(445), driver.device(446)) if d is not None]
    return max(doors) >= 0.1 if doors else None, 120, "devices 445 and 446 shut (%d of at most %d ticks)", 1


def door21(driver):
    """Check whether the unit can proceed through door 424 before volume 21.
    The first result is True if the door is at least halfway open or cannot be read.
    Goals.hold remembers either result as open. The door opens when a group in script 373
    falls to 0.35 of its strength."""
    door = driver.device(424)
    return door is None or door >= 0.5, None, "device 424 shut (%d ticks)", 1


# Goals.hold reads each result as (open or unknown, maximum wait in ticks, log format, tick rounding interval).
DOORS = {2: door2, 17: door17, 21: door21}
# The control after volume 28. The timeout applies even without a reading.
DEVICE_LOW = 0.1
DEVICE_MIN_TICKS, DEVICE_TIMEOUT = 300, 900
# the stand on the ramp before volume 13, and its ticks at most after global 21
STAND13, STAND13_MOST = (18.8, 9.9), 3000
# Ticks at the head of the stair before volume 17, measured from the start of the stand.
STAIR_STAND_LIMIT = 2500
STAIR_STAND_AGAIN = 4000     # a later sample can start another stand
STAIR_QUIET_TICKS = 300      # leave sooner after this long without a fight
DOOR_SHUTS = (2, 32)        # goals past which a door shuts behind the player: no retreat back along the trail to it


class Level3:
    """What only the third level asks for."""

    def script_is_past(self, goal, since):
        """Return a reason the script has passed this goal's wait, or None if there is no evidence yet.
        since is the number of ticks since the previous goal, or None before the first goal.
        A thread lists its innermost calls first. An f marks a function number and an s marks a script number.
        Match the sequence of calls to identify the wait. For example, f6,f21,f0 in script 349 means
        it now waits for volume 40. Function 21 is the wait function.
        Function 33 tests for a player in a volume. Functions 5 and 34 together test for every player.
        Functions 18 and 16 compare with <= and < respectively. Function 13 tests equality."""
        at = lambda n: self.thread(n) or ""
        if goal == 45 and at(341) == "f33,f21,f0":
            return "script 341 waits for volume 16: its waves are over"
        if goal == 46 and at(344) == "f13,f21,f0":
            return "script 344 waits for the structure: its waves are over"
        if since is None or since < 30:
            return None
        if goal == 43 and self.script_global(24):
            return "global 24 set: script 346 is past volume 43"
        if goal == 17 and self.script_global(24) == 0:
            return "global 24 clear again: script 349 is past volume 17"
        if goal == 41 and at(349) == "f6,f21,f0":
            return "script 349 waits for volume 40: volume 41's wait is over"
        if goal == 40 and at(349) == "f33,f21,f0":
            return "script 349 waits for one volume: volume 40's wait is over"
        if goal == 34 and at(369) == "f6,f21,f0":
            return "script 369 waits for volume 35: volume 34's wait is over"
        if goal == 35 and at(369) in ("f0,s368,f0", "f13,f21,f0"):
            return "script 369 is past volume 35"
        if goal == 29 and at(373).startswith("f18,"):
            return "script 373 waits for a group's strength: volume 29's wait is over"
        if goal == 26 and (self.device(410) or 0.0) >= 0.05:
            return "device 410, the lift, goes down"
        if goal == 21 and at(376) in ("f13,f21,f0", "f585,f21,f0", "f33,f21,f0"):
            return "script 376 is past volume 21"
        if goal == 31 and (at(376) == "f16,f21,f0" or "f5" in at(376).split(",")):
            return "script 376 is past volume 31"
        if goal == "last" and at(387).split(",")[0] == "f0" and "s380" not in at(387).split(","):
            return "script 387 is past script 380, the level's last group: the closing scene"
        return None

    def wait_is_over(self, goal, tick, since):
        """Return whether the wait at a volume is over, or None where DWELL alone decides.
        since is how many ticks the unit has stood in the volume. At volumes 13, 15, 21 and 26 the state of the
        scripts counts too."""
        dwelt = since >= DWELL.get(goal, 100)
        # (until script 341, which is woken some ticks after the structure's switch, is past it)
        if goal == 15:
            return self.thread(341) not in (None, "", "f33,f21,f0") or since >= 300
        if goal in (21, 26):                # (wait up to 900 ticks while script 376 shows the wait for every player)
            return dwelt and ("f5" not in (self.thread(376) or "").split(",") or since >= 900)
        if goal == 13:                      # wait for script 335's global 21, with a fallback if unread
            told, before = self.script_global(21), [at for g, at in self.s["passed"] if g == 12]
            return dwelt and (told != 0 if told is not None else not before or tick - before[-1] >= 1500)
        return None

    def goal3(self, seconds, tick, reads, pos, fw, goal):
        """Handle the device, the last fight and the wait on the lift to volume 22.
        Wait on the lift until the unit enters volume 22 or 1,500 ticks pass. Then the ordinary walk goes on.
        Skip the lift check for any sample where the volume is unreadable.
        Return True when this method handles the current sample, even if the goal is still pending.
        Return False to let the driver continue with its ordinary walk."""
        s = self.s
        if goal == "device":
            self.device_goal(seconds, tick, reads, pos)
        elif goal == "last":
            self.last_group(seconds, tick, pos, fw)
        elif goal == 22 and tick - self.passed_at() < 1500 and not self.inside_volume(reads, 22, pos):
            if s.get("ride_said") != self.passed_at():
                s["ride_said"] = self.passed_at()
                self.log("%.1f s t%d: on the lift to volume 22 at %s" % (seconds, tick, self.where(pos)))
        else:
            return False
        return True

    @staticmethod
    def inside_volume(reads, n, pos):
        """Return True if pos is inside volume n. An unread volume also counts as inside."""
        b = box(reads, n)
        return b is None or inside(pos, b)

    def device_goal(self, seconds, tick, reads, pos):
        """Counts the control after volume 28 as passed once the unit has waited long enough and the control's
        value is low, or when the wait runs out even if the value is unread."""
        s, since = self.s, tick - self.passed_at()
        value, _ = floats(reads.get(watches.DEVICE_VALUE), 2) or (None, None)
        if value is not None and s.get("device_seen") != round(value, 2):
            s["device_seen"] = round(value, 2)
            self.log("t%d device value %.2f" % (tick, value))
        if (value is not None and value <= DEVICE_LOW and since >= DEVICE_MIN_TICKS) or since >= DEVICE_TIMEOUT:
            self.passed(seconds, tick, pos, "stood %d ticks, device value %s" % (
                since, "%.2f" % value if value is not None else "unread"))

    def last_group(self, seconds, tick, pos, fw):
        """Lead the unit off the lift and hunt the last group of enemies.
        Allow up to 900 ticks for the walk off the lift. Defeating the group ends the level in script 380."""
        s, way = self.s, self.ways["last"]
        since = self.passed_at(tick)
        if s.get("off_lift") != since and tick - since < 900:
            if self.approach("last", box_at(self.world(way[-1]), 1.0), pos, fw, tick, seconds):
                s["off_lift"] = since
                self.reset_walk()
        elif not self.hunt(seconds, tick, pos, fw, 60.0):
            self.forget_spent(tick)
            self.rest(fw, tick)

    def stand13(self, seconds, tick, pos, fw):
        """Hold the ramp in volume 12 while script 335's waves attack.
        Once global 21 is set, leave when global 19 is set, global 37 is clear or STAND13_MOST ticks pass.
        Return True while moving to the stand or holding it."""
        from driver.walk import push_ticks  # walk imports the level tables

        s = self.s
        g21, g37, g19 = (self.script_global(n) for n in (21, 37, 19))
        if g21 is None and g37 is None:
            return False
        late = g21 and tick >= s.get("g21_at", tick) + STAND13_MOST
        if g21 and (g19 or g37 == 0 or late):
            if s.get("stand_said") != "go":
                s["stand_said"] = "go"
                self.log("%.1f s t%d: global 21 set %d ticks ago, global 19 %s, global 37 %s: to the door from %s" % (
                    seconds, tick, tick - s.get("g21_at", tick), g19, g37, self.where(pos)))
            return False
        if s.get("stand_said") != "stand":
            s["stand_said"] = "stand"
            self.log("%.1f s t%d: global 21 %s, global 37 %s: standing on the ramp" % (seconds, tick, g21, g37))
        if self.wait_for_push(tick):
            return True
        spot = self.unframe(STAND13)
        away = flat(pos, spot)
        if away > 0.4 and s.get("stand_walks", 0) < 8:
            s["stand_walks"] = s.get("stand_walks", 0) + 1
            self.push(pos, fw, spot, push_ticks(away, least=4), tick, "stand")
        else:
            self.rest(fw, tick)
        return True

    def head_of_stair(self, tick, pos, fw, goal):
        """Hold the stair before volume 17 and face the nearest enemy from the two undying squads.
        Return True while holding the stair. Entering the volume brings eleven or twelve more enemies
        to the doorway. Stop when more than 300 ticks pass without a fight or the stand lasts more
        than 2,500 ticks. A new stand can begin more than 4,000 ticks after the previous one starts."""
        s, at = self.s, self.frame(pos)
        if goal != 17 or not (15.0 <= at[0] <= 17.0 and -48.4 <= at[1] <= -46.4 and at[2] >= -4.4):
            return False
        foes = [a for a in self.foes(pos, 9.0, 1.0) if a.squad in UNDYING_SQUADS]
        if not foes:
            return False
        since, last = s.get("head17") or (None, None)
        if since is None or not 0 <= tick - since <= STAIR_STAND_AGAIN:
            since, last = s["head17"] = (tick, tick)
            self.log("t%d %d of script 346's by the doorway: the stand at the stair's head from %s" % (
                tick, len(foes), self.where(pos)))
        ended = (s.get("fight") or {}).get("ended", 0)
        if tick - since > STAIR_STAND_LIMIT or tick - max(last, ended if ended <= tick else 0) > STAIR_QUIET_TICKS:
            return False
        s.pop("pending", None)
        if not self.look_at(min(foes, key=lambda a: math.dist(a.place, pos)).place, pos, fw, tick):
            self.send(["+0 stick left 0 0"])
        return True
