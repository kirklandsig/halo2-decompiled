"""Define the walking routes, vehicle route, fights and waits for the fourth campaign level.
The level has 132 trigger volumes.

Start with GOALS for the order of play. WAYS gives the walking routes. ROAD gives the vehicle route
and supplies the last walking routes through road_way. Level4.goal4 handles the yard and gate.

A numeric goal is THOUSAND plus the volume number. Levels 4 and 5 share START as their origin and use
the world's axes. The routes follow the collision mesh from ways.py."""
import math

from driver.geometry import flat

NAME = "fourth"
THOUSAND = 1000
VOLUMES = 132
START = (-592.15, -629.95, 1.57)
# At START the opening scene can end with a tick reset or give way to play without one.
RESET_DROP = 50              # the tick must fall by more than this
RESET_BEFORE = 5050          # exclusive upper bound on the tick before the reset
START_AFTER_SKIP, START_WITHOUT_SKIP = 400, 2400
START_BEFORE = 9000          # exclusive upper bound on the advancing tick
# The goals in the order of play: trigger volumes and three named ones.
# "waves4": the first waves in the yard are over (script 411) once script 377 sees the player in volume 67.
# "gate4": script 374 waits for the gate within 30 degrees of the view and has it broken open.
# From there on each section's script waits for the unit in one of its volumes and sets a global. TOLD gives that
# global by goal. Volumes 0 and 2 are the structure switches.
# Volume 84's script (180) wakes the last section's. Script 178 waits for 63, 69, 62 and 64 in turn, and script 412,
# the level's own, for 65: that is its end ("end4").
GOALS = tuple([1079, "waves4", "gate4"] + [THOUSAND + n for n in (
    16, 17, 18, 20, 19, 23, 27, 21, 29, 34, 31, 37, 41, 0, 43, 70, 77, 48, 49, 50, 51, 88, 89, 52, 53, 2,
    55, 56, 57, 96, 58, 97, 54, 61, 60, 98, 84, 63, 69, 62, 64, 65)] + ["end4"])
DWELL = dict((goal, 5) for goal in GOALS if isinstance(goal, int))
TOLD = {1016: 37, 1018: 36, 1023: 32, 1029: 29, 1037: 28, 1041: 24, 1050: 20, 1051: 14, 1053: 13, 1084: 9, 1065: 3}
# scripts whose calls and termination the driver logs
WATCHED_SCRIPTS = (404, 405, 402, 399, 377, 374, 372, 362, 342, 330, 312, 297, 287, 266, 245, 230, 201, 196, 178)
YARD_REACHED, GATE_OPEN = 43, 44     # script globals
GATE = (21.08, 17.96, -0.79)
YARD = (10.45, 15.2, -1.57)                 # the stand between the waves: in volumes 67 and 79, not in 11 or 68
START_FLOOR_END = 8.0                       # y where the unit leaves the starting floor
YARD_HUNT_RANGE = 40.0
YARD_QUIET_TICKS = 400                       # wait this long before starting a hunt
# The ways to them, as the third level's.
TO_YARD = [(9.05, 4.05, -0.32), (9.85, 4.05, -0.33), (10.45, 4.65, -0.36), (10.45, 11.45, -1.57), YARD]
WAYS = {
    1079: TO_YARD,
    "yard": TO_YARD,
    1016: [(10.45, 16.65, -1.57), (19.45, 18.0, -1.6), (22.25, 17.65, -1.5), (27.0, 17.6, -1.5), (32.65, 17.45, -2.0)],
    1017: [(32.65, 17.45, -2.0), (33.45, 11.85, -1.57), (35.65, 11.25, -1.72), (40.05, 11.05, -2.57)],
    1018: [(40.05, 11.05, -2.57), (47.05, 11.05, -2.57), (52.85, 9.25, -1.57), (53.85, 7.65, -1.57)],
    1020: [(53.85, 7.65, -1.57), (56.45, 5.45, -1.97), (58.45, 5.45, -1.97)],
    1019: [(58.45, 5.45, -1.97), (61.05, 5.65, -1.86), (61.45, 6.05, -1.57)],
    1023: [(61.45, 6.05, -1.57), (64.65, 7.85, -1.57), (68.25, 8.05, -1.57), (68.65, 9.45, -1.6)],
    1027: [(68.65, 9.45, -1.6), (68.65, 12.25, -1.63), (68.45, 13.25, -1.61)],
    1021: [(68.45, 13.25, -1.61), (68.85, 13.85, -1.62), (69.45, 22.85, -1.57)],
    1029: [(69.45, 22.85, -1.57), (70.05, 24.85, -1.57), (75.85, 25.05, -1.59)],
    1034: [(75.85, 25.05, -1.59), (80.25, 31.85, -1.63), (81.45, 38.45, -1.57)],
    1031: [(81.45, 38.45, -1.57), (82.05, 41.45, -1.57), (82.05, 42.25, -1.57), (82.85, 43.25, -1.57)],
    1037: [(82.85, 43.25, -1.57), (83.65, 44.85, -1.47)],
    1041: [(83.65, 44.85, -1.47), (95.45, 45.05, -1.07), (106.05, 45.05, -1.07)],
    1000: [(95.45, 45.05, -1.07), (104.5, 45.0, -1.07)],
    1043: [(106.45, 45.05, -1.12), (109.85, 48.65, -1.57)],
    1070: [(109.85, 48.65, -1.57), (110.25, 52.65, -1.57), (110.85, 53.25, -3.06), (116.25, 65.05, -3.22),
           (117.85, 68.45, -3.98)],
    1077: [(117.85, 68.45, -3.98), (118.25, 73.25, -6.53), (120.65, 85.05, -6.87), (120.65, 96.85, -6.51),
           (116.85, 108.65, -6.97), (111.85, 120.45, -6.6), (111.65, 127.05, -6.9), (105.65, 133.25, -6.83)],
    1048: [(105.65, 133.25, -6.83), (93.85, 145.05, -6.21), (82.05, 156.45, -5.91), (79.65, 158.45, -5.84)],
    1049: [(79.65, 158.45, -5.84), (67.85, 158.45, -4.65), (67.45, 158.45, -4.73)],
    # (round loose containers at x 67.2 to 71, north of y 158.8, that the mesh does not have)
    1050: [(67.45, 157.4, -4.75), (65.9, 157.3, -4.84), (62.05, 157.45, -4.93), (62.05, 165.05, -4.54),
           (64.65, 172.65, -4.87), (64.65, 175.65, -4.87)],
    # (volume 51 is a slab 517 long that lies across the way: its middle is 100 to the side)
    1051: [(64.65, 175.65, -4.87), (72.85, 181.85, -5.61), (74.45, 184.45, -5.54), (74.45, 196.25, -6.55),
           (74.45, 208.05, -6.16), (74.45, 219.85, -7.0), (78.85, 231.65, -7.69), (83.05, 236.25, -7.78)],
    # (up the middle of a short stair askew to the way, 0.6 wide, with nothing on its north side)
    1088: [(83.05, 236.25, -7.78), (82.85, 237.05, -7.67), (75.65, 243.85, -8.11), (63.85, 243.85, -7.58),
           (60.4, 240.5, -6.62), (59.6, 240.75, -6.45), (59.05, 241.2, -5.98), (58.6, 241.6, -5.63),
           (58.2, 242.0, -5.27), (57.7, 242.25, -5.06), (57.1, 242.0, -5.02)],
    1089: [(57.1, 242.0, -5.02), (54.85, 243.85, -5.02), (54.25, 244.45, -7.09), (52.25, 246.45, -7.45),
           (42.25, 256.25, -8.21)],
    1052: [(42.25, 256.25, -8.21), (30.45, 260.65, -8.05), (20.25, 264.25, -8.25)],
    1053: [(20.25, 264.25, -8.25), (11.45, 268.25, -5.53), (6.05, 280.05, -5.44), (1.85, 291.85, -5.44),
           (-8.15, 301.45, -5.48), (-10.35, 299.85, -5.56)],
    1002: [(-10.35, 299.85, -5.56), (-19.55, 308.25, -5.44), (-24.35, 313.05, -5.44)],
    1055: [(-25.95, 318.05, -5.44), (-27.55, 329.85, -5.44), (-27.75, 341.65, -5.44), (-25.35, 348.25, -5.44)],
    1056: [(-25.35, 348.25, -5.44), (-22.75, 360.05, -5.44), (-20.95, 371.85, -5.36), (-19.35, 378.65, -5.33)],
    1057: [(-19.35, 378.65, -5.33), (-19.35, 390.45, -5.44), (-24.75, 402.25, -6.69), (-29.35, 412.45, -9.31)],
    1096: [(-29.35, 412.45, -9.31), (-29.35, 424.25, -9.44), (-30.35, 429.25, -9.49)],
    1058: [(-30.35, 429.25, -9.49), (-37.35, 437.05, -10.07), (-39.55, 442.05, -12.9), (-39.95, 453.85, -13.44),
           (-41.35, 462.25, -13.44), (-41.55, 465.25, -13.44)],
    1097: [(-41.55, 465.25, -13.44), (-40.35, 474.45, -13.44), (-36.75, 483.45, -13.44), (-30.95, 491.05, -13.44)],
    1054: [(-30.95, 491.05, -13.44), (-19.35, 502.85, -13.3), (-15.75, 506.85, -12.47)],
    1061: [(-15.75, 506.85, -12.47), (-8.35, 514.25, -9.6)],
    1060: [(-8.35, 514.25, -9.6), (3.45, 526.05, -9.44), (14.25, 537.85, -8.82), (15.25, 538.85, -9.34)],
    1098: [(15.25, 538.85, -9.34), (27.05, 550.65, -9.44), (32.45, 556.05, -9.44)],
}
# other ways onto a known way, as the third level's: out of the nook under the yard's west walkway, shut to the east at
# x 12.3, and down from that walkway
NOOK = [(10.65, 26.05, -1.57), (10.85, 24.45, -1.57)]
WEST_WALK = [(9.05, 27.05, -1.57), (7.45, 28.45, -1.36), (7.65, 31.05, -0.06), (9.25, 32.25, 0.13)]
LEADS = {1016: [([(12.05, 32.05, -1.57), (12.05, 29.05, -1.57)] + NOOK, 0),
               (WEST_WALK[::-1] + NOOK, 0)]}
# ways to where the yard's enemies stand off, above the unit or behind a wall: the side room by its east ramp, from the
# yard and from the nook under it; the west walkway; the start's own floor; and, by two ways, the yard's floor
# behind the wall in the north
SIDE_ROOM = [(20.45, 28.65, -1.57), (24.85, 28.65, -0.43), (25.25, 29.05, -0.43), (25.25, 30.45, -0.43)]
BEHIND_NORTH_WALL = [(20.05, 37.45, -1.57), (20.65, 38.05, -1.57), (23.45, 37.65, -1.57), (24.45, 37.85, -1.57)]
HUNTS = ([(12.85, 20.65, -1.57)] + SIDE_ROOM,
         [(22.05, 29.45, -1.47), (21.85, 30.25, -1.37), (21.45, 30.65, -1.37), (20.45, 30.65, -1.55),
          (19.85, 30.05, -1.57), (20.05, 29.05, -1.57)] + SIDE_ROOM,
         WEST_WALK + [(11.25, 31.05, 0.13), (12.45, 29.45, 0.13), (13.45, 29.05, 0.13), (14.25, 28.05, 0.13),
                    (10.25, 23.45, 0.13)],
         WEST_WALK[:3] + [(9.65, 32.45, 0.13), (10.25, 33.45, 0.13), (12.65, 33.25, 0.13), (15.65, 31.45, 0.13)],
         [(10.45, 11.45, -1.57), (10.25, 4.45, -0.36), (9.85, 4.05, -0.33), (6.65, 3.85, -0.33)],
         [(18.85, 27.05, -1.63), (19.25, 32.05, -1.63)] + BEHIND_NORTH_WALL,
         [(12.05, 30.05, -1.57), (10.65, 26.05, -1.57), (10.85, 24.65, -1.57), (12.25, 24.25, -1.57),
          (13.85, 24.65, -1.57), (17.25, 29.45, -1.63), (19.25, 33.85, -1.63)] + BEHIND_NORTH_WALL)
# The road from the low ground beside volume 43, where friends come with a vehicle, to the level's last volume: 1.2 to
# 1.6 free on both sides, round the crates, the scenery and the machines that the meshes do not have.
ROAD = (
    (101.0, -12.5, -3.4), (102.0, -6.5, -3.4), (103.0, -0.5, -3.4), (104.6, 5.5, -3.4), (107.2, 11.0, -3.5),
    (110.0, 16.5, -3.6), (112.6, 22.1, -3.6), (114.8, 27.9, -3.6), (115.6, 33.9, -3.6), (115.6, 39.9, -3.6),
    (116.4, 45.9, -3.6), (116.4, 51.9, -3.6), (115.4, 57.9, -3.3), (115.8, 63.9, -3.0), (117.8, 68.5, -4.0),
    (117.4, 74.5, -6.8), (124.0, 91.6, -6.9), (117.8, 103.5, -6.0), (114.0, 115.1, -7.4), (113.6, 127.2, -7.2),
    (109.4, 131.7, -7.0), (105.6, 133.2, -6.8), (99.4, 135.6, -6.3), (95.0, 141.0, -6.1), (91.2, 144.9, -6.2),
    (80.0, 157.5, -5.9), (76.0, 159.5, -5.3), (72.5, 159.7, -4.9), (70.2, 159.2, -4.7), (68.9, 157.4, -4.7),
    (66.6, 156.6, -4.8), (64.0, 157.3, -4.9), (61.8, 160.5, -4.8), (60.9, 165.0, -4.6), (61.0, 171.5, -4.9),
    (61.4, 174.6, -4.9), (63.8, 177.0, -4.9), (67.4, 179.5, -5.4), (73.4, 180.2, -5.8), (75.8, 185.9, -5.9),
    (75.8, 191.9, -6.3), (74.4, 196.1, -6.5), (74.4, 219.9, -7.0), (78.6, 224.5, -7.4), (79.8, 230.5, -7.8),
    (84.0, 234.9, -7.7), (81.4, 240.5, -7.1), (77.0, 244.9, -8.4), (71.4, 242.2, -7.7), (56.2, 249.9, -7.7),
    (44.8, 254.1, -7.7), (37.6, 260.5, -8.3), (30.0, 266.6, -8.0), (26.6, 267.6, -7.7), (20.6, 267.3, -8.2),
    (16.8, 266.4, -7.2), (14.6, 266.1, -6.3), (11.2, 266.1, -5.5), (9.6, 268.6, -5.4), (7.0, 272.7, -5.4),
    (4.6, 285.1, -5.4), (-0.8, 295.9, -5.4), (-4.8, 300.5, -5.4), (-13.4, 302.1, -5.4), (-18.6, 305.2, -5.4),
    (-22.8, 309.7, -5.4), (-27.8, 318.2, -5.4), (-28.8, 324.3, -5.4), (-28.6, 341.1, -5.4), (-27.0, 346.9, -5.4),
    (-23.4, 351.7, -5.4), (-23.0, 363.7, -5.4), (-18.2, 377.5, -5.4), (-17.8, 383.5, -5.4), (-18.8, 389.5, -5.4),
    (-23.8, 403.7, -7.1), (-23.6, 409.7, -8.9), (-23.6, 412.5, -9.2), (-24.6, 415.0, -9.4), (-28.0, 419.0, -9.4),
    (-32.6, 432.1, -9.6), (-38.0, 438.2, -10.8), (-40.6, 443.9, -13.2), (-41.8, 455.0, -13.4),
    (-43.6, 461.2, -13.4), (-44.9, 463.8, -13.4), (-43.0, 467.0, -13.4), (-42.4, 469.5, -13.4),
    (-42.4, 474.1, -13.4), (-35.6, 489.1, -13.4), (-19.0, 507.1, -12.9), (-16.0, 508.1, -12.3),
    (-11.8, 512.7, -10.1), (-7.4, 517.1, -9.5), (6.4, 530.5, -9.4), (9.8, 535.7, -9.4), (22.5, 547.5, -9.4),
    (30.4, 553.3, -9.4), (33.6, 558.5, -9.4), (35.8, 567.2, -9.4), (39.9, 578.1, -9.4), (40.4, 585.5, -9.4),
    (40.4, 592.3, -9.4), (38.6, 595.2, -9.4),
    (32.0, 599.1, -9.4), (28.6, 604.2, -9.4), (26.8, 616.2, -9.4), (22.2, 621.7, -9.4), (19.6, 639.7, -9.4),
    (15.2, 650.9, -9.4), (13.6, 658.1, -9.4), (13.4, 664.1, -9.4), (16.8, 669.1, -9.6), (20.6, 678.1, -9.4),
    (20.0, 702.1, -9.4), (13.6, 717.4, -9.4), (9.8, 719.8, -9.4), (9.6, 724.0, -9.4), (9.2, 728.2, -9.4),
    (8.2, 734.2, -9.4), (1.6, 751.2, -9.4), (-2.4, 756.1, -9.4), (-4.6, 761.7, -9.4), (-12.8, 772.2, -9.4),
    (-17.6, 783.5, -9.4), (-20.8, 788.7, -9.4), (-35.0, 802.7, -8.9), (-43.6, 811.7, -12.8), (-50.0, 819.1, -13.4),
    (-64.2, 830.9, -13.4), (-69.6, 833.7, -13.4), (-81.4, 836.9, -13.4), (-99.4, 837.2, -13.4),
    (-104.0, 836.1, -13.4), (-140.0, 837.7, -13.4), (-176.0, 837.7, -13.4), (-180.0, 837.1, -13.4),
    (-184.4, 841.5, -13.4), (-195.0, 847.7, -13.4), (-199.2, 852.1, -13.4), (-202.2, 857.2, -13.4),
    (-204.4, 863.1, -13.4), (-205.2, 869.1, -13.4), (-208.2, 874.7, -13.4), (-208.6, 886.7, -13.6),
    (-208.4, 898.7, -16.9), (-207.8, 916.7, -17.4), (-202.2, 930.9, -17.4), (-199.2, 936.1, -17.4),
    (-195.0, 940.5, -17.4), (-190.0, 943.9, -17.4), (-184.4, 946.2, -17.4), (-178.4, 947.5, -17.4),
    (-154.4, 947.7, -17.4), (-144.0, 946.7, -17.4), (-138.4, 944.5, -17.4), (-128.8, 937.1, -17.4),
    (-123.2, 934.9, -17.4), (-108.6, 920.7, -17.4), (-91.0, 903.1, -17.4), (-86.4, 898.9, -17.4),
    (-73.2, 885.7, -17.4), (-64.8, 880.7, -17.4), (-58.8, 879.7, -17.4), (-28.8, 878.9, -17.4),
    (-16.8, 885.1, -17.4), (-11.8, 888.9, -17.4), (10.2, 910.7, -17.4), (22.0, 921.5, -17.4), (26.6, 931.0, -17.5),
    (24.4, 934.6, -17.4), (22.9, 937.0, -17.4), (23.4, 938.9, -17.3), (25.2, 940.8, -17.3), (27.6, 942.4, -17.4),
    (30.5, 944.0, -17.4), (38.0, 948.2, -17.4), (58.0, 956.5, -17.4), (70.0, 956.2, -16.4), (106.0, 956.2, -9.5),
    (112.0, 957.1, -8.3))


def road_way(first, last):
    """The road's places from the one nearest first to the one nearest last, as a known way."""
    i, j = (min(range(len(ROAD)), key=lambda k: math.dist(ROAD[k], end)) for end in (first, last))
    return list(ROAD[i:j + 1])


# Use stretches of ROAD as walking routes for the last six volume goals.
WAYS.update({1063: road_way((13.6, 658.1, -9.4), (20.6, 678.1, -9.4)),
             1084: road_way((27.2, 553.2, -9.4), (13.6, 658.1, -9.4)),
             1069: road_way((20.6, 678.1, -9.4), (-4.6, 761.7, -9.4)),
             1062: road_way((-4.6, 761.7, -9.4), (-154.4, 947.7, -17.4)),
             1064: road_way((-154.4, 947.7, -17.4), (-28.8, 878.9, -17.4)),
             1065: road_way((-28.8, 878.9, -17.4), (106.0, 956.2, -9.5))})
# past this y of the last tunnel the unit walks: a big vehicle, two crates and a pillar leave a free lane
# along the other wall only
LAST_GAP = 926.0
# Each (x, y, radius) marks an approach to a lip that can throw the vehicle into the air.
# Within that radius, limit the forward stick to SLOW_STICK.
SLOW = ((-3.5, 298.6, 4.5), (-36.2, 436.5, 6.0), (13.5, 661.5, 5.0), (-31.5, 799.3, 5.5), (-208.6, 886.0, 6.0))
SLOW_STICK = 0.5
# Vehicle type 0 has four wheels. Type 2 is small and carries a gun.
# Each entry gives (distance to stand from the seat, seat offset (forward, left), approach angles in degrees).
# Angles are relative to the vehicle's heading. The driver tries to face the seat marker from that side.
# After four pushes within 1.25 horizontally of the marker it can stop adjusting its position.
RIDES = {0: (0.85, (0.07, 0.26), (80, 45, 115, 25, 135)), 2: (0.7, (0.18, 0.0), (180, 125, -125, 95, -95, 150, -150))}
# Each vehicle kind's radius. The base clearance is 1.1 plus 0.55 times this radius.
# The driver can increase the steering offset by up to 40 percent.
RIDE_SIZE = {0: 1.1, 1: 5.6, 2: 0.8, 3: 2.4, 4: 5.2, 6: 4.6, 7: 0.9}
RIDE_FROM = 1043                            # with ride enabled, the first goal to seek a vehicle,
RIDE_BACK = 75.0                            # and this much of the road back for one
# ARMS maps each goal to weapon routes, as in level 3. Each entry gives the waypoints and the
# box (x0, x1, y0, y1) from which the unit can take that route.
ARMS_18 = ((((54.25, 6.85, -1.79),), (53.4, 56.0, 5.6, 8.4)), (((55.85, 7.45, -1.67),), (53.4, 56.0, 5.6, 8.4)))
ARMS_19 = ((((61.45, 6.45, -1.57),), (60.4, 64.4, 5.2, 7.2)), (((62.65, 6.85, -1.57),), (60.4, 64.4, 5.2, 7.2)))
ARMS_27 = ((((68.25, 16.25, -1.57),), (68.2, 70.0, 14.0, 19.4)),
            (((69.85, 16.65, -1.57),), (68.2, 70.0, 14.0, 17.8)))
ARMS_31 = ((((81.45, 39.45, -1.57),), (81.2, 83.0, 37.6, 39.8)), (((79.65, 42.25, -1.57),), (79.4, 82.6, 41.2, 43.2)))
ARMS_88 = ((((57.9, 240.7, -5.02),), (54.6, 58.6, 239.6, 244.4)),
           (((55.85, 241.45, -5.02),), (54.6, 58.6, 239.6, 244.4)))
ARMS_52 = ((((23.45, 264.05, -7.87),), (20.0, 27.0, 261.0, 266.0)),)
# The yard has one weapon route on the floor and two up the west ramp.
YARD_RAMP = tuple(WEST_WALK[:3])
ARMS_YARD = ((((8.45, 23.85, -1.57), (6.85, 24.05, -1.57)), (10.0, 17.0, 12.9, 27.0)),
              (YARD_RAMP + ((9.45, 32.25, 0.13), (9.45, 32.85, 0.13), (7.85, 33.85, 0.13)), (8.5, 11.5, 14.5, 28.0)),
              (YARD_RAMP + ((8.25, 31.45, 0.13), (11.05, 31.25, 0.13), (12.45, 29.45, 0.13), (13.85, 28.85, 0.13),
                        (15.85, 24.45, 0.13)), (8.5, 11.5, 14.5, 28.0)))
ARMS = {"waves4": ARMS_YARD, "gate4": ARMS_YARD, 1016: ARMS_YARD,
        1089: ARMS_88, 1088: ARMS_88, 1052: ARMS_52, 1053: ARMS_52, 1020: ARMS_18, 1019: ARMS_18 + ARMS_19,
        1023: ARMS_19 + ((((63.85, 8.85, -1.57),), (62.6, 64.2, 7.2, 9.2)),),
        1021: ARMS_27, 1029: ARMS_27, 1034: ARMS_31, 1031: ARMS_31, 1037: ARMS_31}
# Run toward these volumes when both weapons are dry. The last volume goal, 1065, allows a run with rounds left too.
# RUSH gives the horizontal distance from each volume's center at which the run can begin.
RUSH_DRY = GOALS[GOALS.index(1052):GOALS.index("end4")]
RUSH = dict.fromkeys(RUSH_DRY[1:], 60.0)
# (from 1019 to 1029 marksmen stand round a crossing and in the passage behind it: a unit that stops there to fight loses
# its shield to one shot)
RUSH.update({1052: 24.0, 1065: 110.0, 1019: 5.0, 1023: 9.0, 1027: 7.0, 1021: 18.0, 1029: 13.0})
# and those run for with rounds left too, once turned back three times
TURNED_BACK = RUSH_DRY[RUSH_DRY.index(1098):]
# (when the goal is 1065, getting out of the vehicle past this y starts a run toward volume 65)
LAST_RUN = 905.0
# goals whose way is fought for: a run ends when one of them comes next. The five of squad 66 hold this doorway
FIGHT_FOR = (1041,)
# No script waits for the two strong ones out of the yard's gate. Ordinary fights leave them alone beyond
# step_away. The driver can run past them when neither blocks the way.
ARMORED = {1016: (31,), 1017: (31,), 1018: (31,)}
# In volume 87 the driver waits up to 1,800 ticks for all players, including the third and fourth in a shared campaign.
# It skips the wait if any follower is seated.
FOR_BOTH = (1087,)


class Level4:
    """What only the fourth level asks for."""

    def opening4(self, seconds, tick, count, pos, last):
        """Return a reason to start level 4, or None to keep waiting. last holds the previous volume count and tick.
        Near START, a tick that falls by more than 50, from below 5,050, marks the end of the opening scene.
        If the ticks keep increasing instead, start once the previous tick is at least 2,400, or at least 400
        when the driver tries to skip the previous closing scene, but not from tick 9,000 on."""
        last_count, last_tick = last or (None, None)
        if count != VOLUMES or last_count != count or None in (pos, tick, last_tick) or flat(pos, START) >= 3.0:
            return None
        if last_tick < RESET_BEFORE and tick < last_tick - RESET_DROP:
            return "the opening scene is over (tick %d)" % last_tick
        least = START_AFTER_SKIP if self.s.get("skipped") else START_WITHOUT_SKIP
        if least <= last_tick < tick < START_BEFORE:
            return "no opening scene, tick %d" % tick
        return None

    def goal4(self, seconds, tick, reads, pos, fw, goal):
        """Handle the first waves in the yard and the opening of the gate.
        Return True for either goal, including while the unit waits. Return False for other goals."""
        s = self.s
        if goal == "waves4":
            if self.script_global(YARD_REACHED):
                self.passed(seconds, tick, pos, "global 43 set: script 377 has seen the unit in the yard")
            else:
                self.waves4(seconds, tick, pos, fw)
        elif goal == "gate4":
            if self.script_global(GATE_OPEN) or (self.device(101) or 0.0) >= 0.9:
                self.passed(seconds, tick, pos, "the gate is open (device 101)")
            elif not self.look_at(self.unframe(GATE), pos, fw, tick) and s.get("gate_said") != self.passed_at():
                s["gate_said"] = self.passed_at()
                self.log("t%d the view on the gate from %s" % (tick, self.where(pos)))
        else:
            return False
        return True

    def waves4(self, seconds, tick, pos, fw):
        """Takes the unit to the yard for the first waves and holds it there between fights. After a quiet spell
        with the shield nearly full, it hunts nearby enemies. It leaves the starting floor first unless a nearby
        enemy is on it too. An ongoing hunt can resume as soon as the shield recovers."""
        s = self.s
        quiet = tick - max(s.get("hit_at", 0), (s.get("fight") or {}).get("ended", 0), self.passed_at())
        leave_start_first = not s.get("hunted") and self.frame(pos)[1] < START_FLOOR_END and not any(
            self.frame(a.place)[1] < START_FLOOR_END for a in self.foes(pos, YARD_HUNT_RANGE))
        if (s.get("hunted") or quiet >= YARD_QUIET_TICKS and not leave_start_first) and \
                self.healed() and self.hunt(seconds, tick, pos, fw, YARD_HUNT_RANGE):
            return
        self.stand_at("yard", YARD, seconds, tick, pos, fw)
