"""The fifth level of the campaign, 117 trigger volumes: its goals, the ways to them, its road for a vehicle and the
waits for its doors. Its last fight, on a great platform that walks along the street, is in level5_platform.py.
Start with GOALS for the order of play. Level5.goal5 handles the two goals at the platform.

A numeric goal is THOUSAND plus the volume number. Coordinates use level 4's START as their origin.
The routes follow the level's mesh through volume 65 and recorded walks beyond it."""
from driver.geometry import flat
from driver.levels.level4 import START  # noqa: F401  (this level's too)

NAME = "fifth"
THOUSAND = 2000
VOLUMES = 117
GOALS = tuple(THOUSAND + n for n in (
    3, 4, 5, 6, 7, 8, 9, 11, 10, 12, 63, 16, 87, 14, 15, 78, 79, 80, 17, 113, 114, 73, 65, 67, 71, 68, 69,
    70, 72, 19, 18,
    74, 20, 108, 22, 23, 24, 25, 39, 40, 34, 38, 41, 29, 32, 30, 31, 36, 33, 61, 105, 76, 89, 66)) + (
    "platform5", "aboard5", "end5")
DWELL = dict((goal, 5) for goal in GOALS if isinstance(goal, int))
# where the play begins, and where the unit stands in the opening scene
PLAY_START, SCENE_PLACE = (167.35, 951.2), (166.1, 957.1)
# The walking routes to the goals, in the form of the third level's WAYS.
WAYS = {
    2003: [(167.4, 951.2, -5.43), (190.0, 950.6, -5.43), (212.0, 950.6, -5.43), (229.0, 950.4, -5.3)],
    2004: [(229.0, 950.4, -5.3), (253.0, 950.4, -4.5)],
    2005: [(253.0, 950.4, -4.5), (272.0, 949.6, -2.8)],
    2006: [(272.0, 949.6, -2.8), (291.0, 949.6, -0.6)],
    2007: [(291.0, 949.6, -0.6), (309.0, 949.6, 1.9)],
    2008: [(309.0, 949.6, 1.9), (316.0, 950.0, 2.9), (332.0, 951.0, 5.1)],
    2009: [(332.0, 951.0, 5.1), (358.0, 951.6, 8.6), (377.0, 951.0, 10.8)],
    # (by the north end of a wall across the road, y 944 to 949.5, round two crates, and by the north of a hole,
    # x 404 to 408)
    2011: [(377.0, 951.0, 10.8), (383.5, 951.6, 11.4), (388.5, 951.4, 11.9), (393.0, 949.6, 12.2),
           (397.2, 949.6, 12.5)],
    2010: [(397.2, 949.6, 12.5), (400.0, 951.6, 12.7), (402.0, 952.5, 12.8)],
    2012: [(402.0, 952.5, 12.8), (407.5, 952.7, 13.08), (412.0, 953.0, 13.2)],
    2063: [(412.0, 953.0, 13.2), (431.85, 953.05, 13.32), (455.45, 953.05, 12.63), (466.0, 951.6, 11.85),
           (479.05, 951.6, 10.66), (502.65, 951.4, 7.82), (522.0, 951.8, 5.12), (532.0, 951.8, 3.68),
           (549.85, 950.0, 1.15), (561.0, 947.6, -0.35), (571.0, 948.0, -1.6), (585.25, 946.45, -3.16),
           (597.0, 946.25, -4.2)],
    2016: [(597.0, 946.25, -4.2), (608.85, 946.25, -4.93)],
    2087: [(608.85, 946.25, -4.93), (620.65, 946.25, -5.33), (631.0, 949.0, -5.37)],
    2014: [(631.0, 949.0, -5.37), (640.4, 950.5, -5.43), (659.2, 950.6, -5.43), (675.0, 949.6, -5.43)],
    2015: [(675.0, 949.6, -5.43), (684.4, 948.4, -5.43), (697.0, 946.8, -5.43)],
    2078: [(697.0, 946.8, -5.43), (705.85, 947.05, -5.44), (720.0, 946.85, -7.5)],
    2079: [(720.0, 946.85, -7.5), (728.85, 946.85, -9.2), (736.5, 946.4, -10.6)],
    2080: [(736.5, 946.4, -10.6), (746.0, 947.0, -12.47), (756.0, 945.4, -14.4), (764.0, 944.2, -15.95),
           (769.8, 942.2, -17.0)],
    2017: [(769.8, 942.2, -17.0), (779.0, 941.4, -17.4)],
    2113: [(779.0, 941.4, -17.4), (782.7, 940.8, -17.4)],
    2114: [(782.7, 940.8, -17.4), (790.0, 937.4, -17.4), (795.2, 934.5, -17.4), (799.6, 929.4, -17.43),
           (805.5, 925.6, -17.43), (815.5, 919.1, -17.43), (818.0, 914.0, -17.43), (820.8, 906.4, -17.43),
           (828.3, 902.4, -17.43)],
    2073: [(828.3, 902.4, -17.43), (832.6, 898.0, -17.4), (833.3, 895.4, -17.4)],
    # (the ramp goes up from the west only)
    2065: [(833.3, 895.4, -17.4), (832.0, 894.7, -17.4), (832.3, 894.0, -17.38), (833.4, 893.2, -16.95),
           (834.8, 892.2, -16.27), (836.2, 891.4, -16.23), (837.9, 890.6, -16.23)],
    2067: [(837.9, 890.6, -16.23), (838.5, 890.2, -16.23)],
    2071: [(838.5, 890.2, -16.23), (839.2, 889.7, -16.32), (840.9, 888.6, -17.19), (842.3, 887.5, -17.43),
           (844.1, 886.3, -17.43), (846.4, 884.4, -17.43), (848.1, 882.6, -17.43)],
    2068: [(848.1, 882.6, -17.43), (847.8, 879.8, -17.43)],
    2069: [(847.8, 879.8, -17.43), (848.0, 878.2, -17.43), (847.8, 876.2, -17.43), (847.7, 874.1, -17.43)],
    2070: [(847.7, 874.1, -17.43), (846.9, 872.9, -17.21), (846.8, 871.5, -17.11), (846.9, 870.0, -17.17)],
    2072: [(846.9, 870.0, -17.17), (847.6, 868.0, -17.43), (847.6, 866.0, -17.43), (847.2, 864.2, -17.43),
           (846.7, 862.9, -17.43)],
    2019: [(846.7, 862.9, -17.43), (846.1, 862.0, -17.43), (845.4, 862.1, -17.05), (844.0, 862.0, -16.23, "jump"),
           (842.8, 861.4, -16.23), (842.4, 859.4, -16.23)],
    2018: [(842.4, 859.4, -16.23), (841.8, 858.6, -16.23)],
    2074: [(841.8, 858.6, -16.23), (840.4, 857.4, -16.23), (840.2, 856.3, -16.23), (839.2, 855.6, -16.17),
           (838.4, 855.8, -16.1), (837.0, 856.7, -15.75), (835.4, 857.5, -15.75), (833.9, 858.2, -15.75),
           (832.6, 858.4, -15.2), (831.4, 858.2, -14.55), (830.8, 857.2, -14.52)],
    2020: [(830.8, 857.2, -14.52), (830.5, 855.4, -14.52), (829.8, 854.7, -14.2), (828.7, 854.4, -13.95),
           (827.3, 853.2, -13.8), (826.7, 851.6, -13.5), (826.3, 849.0, -12.9)],
    2108: [(826.3, 849.0, -12.9), (826.95, 843.2, -12.05), (826.6, 841.0, -12.7), (826.05, 837.05, -14.33)],
    2022: [(826.05, 837.05, -14.33), (827.6, 834.5, -14.57), (827.2, 833.2, -14.65), (821.9, 833.05, -14.57)],
    2023: [(821.9, 833.05, -14.57), (820.85, 832.05, -14.52), (821.45, 831.45, -17.71), (826.05, 828.05, -17.92),
           (826.05, 816.25, -18.0), (824.65, 805.65, -17.92), (822.05, 800.05, -17.92), (826.5, 791.5, -19.0)],
    # (round what the level places there: scenery at (820.2, 785.0), posts in the passage's room, crates at the way in)
    2024: [(828.05, 790.05, -19.62), (816.25, 789.05, -19.29), (808.05, 788.05, -18.31), (807.45, 787.05, -18.72),
           (807.85, 786.25, -19.07), (811.65, 784.65, -20.0), (821.45, 783.25, -20.9), (833.25, 781.05, -21.46),
           (840.05, 778.05, -21.6), (851.85, 773.65, -21.73), (858.05, 771.05, -21.82), (862.05, 770.05, -21.82),
           (868.05, 769.25, -21.82), (872.05, 764.85, -21.82)],
    2025: [(872.05, 764.85, -21.82), (875.05, 764.65, -21.82), (879.65, 768.85, -21.82), (886.05, 770.05, -22.31),
           (897.85, 768.25, -22.31), (898.05, 756.25, -21.61)],
    2039: [(898.05, 756.25, -21.61), (898.05, 744.45, -20.44), (899.05, 734.5, -18.9), (903.4, 729.6, -18.4),
           (903.4, 720.0, -18.4)],
    2040: [(903.4, 720.0, -18.4), (911.85, 712.05, -18.53), (923.85, 706.65, -18.53)],
    2034: [(923.85, 706.65, -18.53), (930.05, 706.4, -18.53), (937.0, 706.9, -18.53)],
    2038: [(937.0, 706.9, -18.53), (950.0, 707.4, -18.5)],
    2041: [(950.0, 707.4, -18.5), (962.0, 707.4, -18.5), (971.85, 707.4, -18.53)],
    # (into a building and up its stair: script 299 waits for 29, 32 and 36 in turn, 291 for 31 and then 33)
    2029: [(971.85, 707.4, -18.53), (983.65, 711.85, -18.37), (988.05, 712.0, -18.37)],
    2032: [(988.05, 712.0, -18.37), (990.45, 711.45, -18.37), (993.45, 710.25, -17.87), (993.65, 707.65, -17.87),
           (994.25, 707.45, -17.75)],
    2030: [(994.25, 707.45, -17.75), (997.85, 707.45, -16.17), (998.25, 708.85, -15.95)],
    2031: [(998.25, 708.85, -15.95), (998.25, 711.65, -14.47), (997.25, 712.25, -14.29)],
    2036: [(997.25, 712.25, -14.29), (991.5, 712.2, -12.77), (985.85, 712.05, -12.77), (985.45, 710.65, -12.77),
           (985.65, 706.65, -11.32), (990.45, 703.45, -10.91)],
    2033: [(990.45, 703.45, -10.91), (988.05, 711.0, -11.07)],
    # (through the doors that script 298 unlocks once global 33 is set)
    2061: [(988.05, 711.0, -11.07), (999.85, 710.45, -11.07), (1004.05, 710.05, -11.07), (1010.05, 710.05, -10.85)],
    2105: [(1010.05, 710.05, -10.85), (1014.05, 709.65, -9.37), (1015.05, 708.45, -9.37), (1015.25, 702.25, -7.67),
           (1016.65, 701.85, -7.66), (1021.65, 701.25, -7.17), (1023.1, 700.4, -7.17)],
    # (crates stand along the passage's east side, x 1024, and at its west one at (1021.9, 663))
    2076: [(1023.1, 700.4, -7.17), (1022.9, 697.0, -7.17), (1022.9, 688.65, -7.17)],
    # (the west wall comes 0.4 nearer from y 675 on, and the east side is open)
    2089: [(1022.9, 688.65, -7.17), (1022.7, 683.5, -7.17), (1023.1, 680.5, -7.17), (1023.2, 677.5, -7.17),
           (1023.2, 674.5, -7.17), (1023.2, 671.0, -7.17), (1023.0, 667.0, -7.17)],
    # (the bridge is open on its south side, y 641.1)
    2066: [(1022.9, 667.0, -7.17), (1023.0, 663.0, -7.17), (1022.9, 657.0, -7.17), (1022.9, 652.5, -7.17),
           (1022.9, 648.5, -7.17), (1023.2, 644.5, -7.17), (1023.7, 642.6, -7.17), (1027.0, 642.3, -7.17),
           (1030.5, 642.2, -7.17), (1034.0, 642.3, -7.17), (1037.5, 642.3, -7.17), (1041.0, 642.4, -7.17),
           (1044.5, 642.5, -7.17), (1048.25, 642.6, -7.17)]}
# Script 257 moves the platform along the street after volume 61 and waits for the unit to reach 89.
# After volume 66, retrace the bridge route toward PASSAGE and wait there if needed.
# Stop retracing the route or waiting as soon as global 18 marks the platform's stop.
# Then cross the bridge to LEDGE. From its south rim the platform is 2.4 away and 1.4 below.
PASSAGE, LEDGE = (1022.9, 655.0, -7.17), (1077.3, 637.4, -7.17)
WAYS["platform5"] = WAYS[2066][:2:-1] + [PASSAGE]
WAYS["aboard5"] = [PASSAGE] + WAYS[2066][3:] + [(1052.0, 642.5, -7.17), (1056.0, 642.6, -7.17), (1060.0, 642.6, -7.17),
                                                (1064.0, 642.5, -7.17), (1067.5, 642.4, -7.17), (1071.0, 642.2, -7.17),
                                                (1073.5, 641.0, -7.17), (1076.0, 640.6, -7.17),
                                                (1077.3, 639.4, -7.17), LEDGE]
# The type 0 vehicle starts beside the unit. The road fits it up to the steps past volume 114.
# On foot this stretch is under fire with no checkpoint. RIDES and RIDE_SIZE use level 4's format.
RIDES = {0: (1.55, (-0.03, 0.0), (90, -90, 75, -75, 105, -105))}
RIDE_SIZE = {0: 2.2, 1: 1.1, 2: 5.6, 3: 0.8, 4: 1.7, 5: 1.4, 6: 5.2, 7: 0.8, 8: 0.4}
ROAD = (
    (169.0, 951.1, -5.4), (175.0, 950.4, -5.4), (181.0, 950.6, -5.4), (187.0, 951.3, -5.4), (193.0, 951.5, -5.4),
    (199.0, 951.5, -5.4), (205.0, 951.5, -5.4), (211.0, 951.5, -5.4), (217.0, 951.5, -5.4), (223.0, 951.5, -5.4),
    (228.4, 948.5, -5.4), (234.4, 948.2, -5.3), (240.4, 948.5, -5.1), (246.4, 948.9, -4.9), (252.2, 950.7, -4.5),
    (258.2, 950.7, -4.1), (264.2, 950.7, -3.6), (277.4, 949.7, -2.1), (283.4, 950.2, -1.6), (289.4, 950.2, -0.8),
    (295.4, 950.2, -0.0), (301.4, 950.2, 0.8), (309.0, 949.9, 1.9), (315.0, 949.1, 2.6), (321.0, 949.2, 3.6),
    (327.0, 949.2, 4.4), (332.0, 951.1, 5.1), (338.0, 951.1, 6.0), (344.0, 951.1, 6.8), (350.0, 951.1, 7.6),
    (356.0, 951.1, 8.4), (362.0, 951.1, 9.1), (368.0, 951.1, 9.9), (374.0, 951.1, 10.5), (377.0, 951.1, 10.9),
    (383.0, 951.1, 11.4), (389.0, 951.1, 11.9), (395.0, 949.7, 12.5), (400.6, 951.9, 12.7), (408.0, 952.5, 13.1),
    (414.0, 952.5, 13.2), (420.0, 952.5, 13.3), (426.0, 952.5, 13.3), (431.8, 953.1, 13.3), (437.8, 953.1, 13.3),
    (443.8, 953.1, 13.2), (449.8, 953.1, 12.9), (455.8, 953.1, 12.6), (461.8, 953.1, 12.2), (467.8, 953.1, 11.7),
    (473.8, 953.1, 11.2), (479.0, 951.7, 10.7), (485.0, 951.7, 10.0), (491.0, 951.7, 9.3), (497.0, 951.7, 8.6),
    (503.0, 951.7, 7.8), (509.0, 951.7, 7.0), (515.0, 951.7, 6.1), (521.0, 951.7, 5.3), (526.4, 948.9, 4.5),
    (531.9, 951.7, 3.7), (538.0, 951.9, 2.8), (544.0, 951.9, 2.0), (550.0, 951.9, 1.1), (556.0, 951.9, 0.3),
    (562.0, 951.9, -0.5), (568.0, 951.9, -1.2), (573.9, 950.1, -1.8), (579.9, 950.1, -2.5), (585.9, 950.1, -3.1),
    (591.4, 947.2, -3.7), (597.0, 946.2, -4.2), (603.0, 947.1, -4.6), (609.0, 947.1, -4.9), (615.0, 947.1, -5.2),
    (621.0, 947.1, -5.3), (627.0, 947.1, -5.4), (633.0, 947.1, -5.4), (639.0, 947.1, -5.4), (645.0, 947.1, -5.4),
    (651.0, 947.1, -5.4), (656.6, 949.7, -5.4), (659.0, 950.7, -5.4), (665.0, 950.2, -5.4), (671.0, 950.1, -5.4),
    (677.0, 950.1, -5.4), (683.0, 950.1, -5.4), (689.0, 949.1, -5.4), (694.9, 947.5, -5.4), (700.9, 947.5, -5.4),
    (706.9, 946.7, -5.4), (712.9, 946.7, -6.1), (718.9, 946.7, -7.3), (726.0, 945.2, -8.7), (732.0, 944.2, -9.8),
    (738.0, 944.2, -11.0), (744.0, 943.2, -12.1), (750.0, 943.2, -13.3), (756.0, 943.2, -14.4), (761.9, 944.9, -15.5),
    (767.6, 943.2, -16.7), (769.9, 942.2, -17.0), (774.0, 943.2, -17.4), (780.0, 942.2, -17.4), (786.0, 942.9, -17.4),
    (791.9, 941.2, -17.4), (796.2, 936.9, -17.4), (801.5, 933.7, -17.4), (805.9, 929.5, -17.4), (809.5, 924.5, -17.4),
    (813.9, 920.1, -17.4),)
RIDE_TO = 806.0                             # boarding requires x below this and a goal no later than 2073
# the level's weapons, as the third level's
ARMS = dict.fromkeys((2022, 2023), ((((825.45, 836.05, -14.54), (820.4, 835.55, -14.5)),
                                     (818.0, 829.0, 833.0, 838.0)),))
# (one under the ledge the way comes along: by the ledge's end)
ARMS[2024] = ((((807.85, 786.25, -19.07), (811.0, 785.2, -19.9)), (804.0, 809.5, 784.0, 792.0)),
              (((811.0, 785.2, -19.9),), (808.5, 822.0, 781.0, 785.8)))
# Its six rounds burst, and the two at the yard's entrance stand up to anything else. Seek it with up to 1,000 rounds.
ARMS_UNDER = {2024: 1000}
ARMS.update(dict.fromkeys((2105, 2076), ((((1023.8, 698.2, -7.17),), (1022.5, 1025.6, 688.0, 702.0)),)))
ARMS.update(dict.fromkeys((2089, 2066), ((((1021.8, 664.0, -7.17),), (1021.0, 1024.6, 656.0, 672.0)),)))
# RUSH_DRY, TURNED_BACK and RUSH are as in level 4: RUSH gives the horizontal distance from each volume's center at which
# the run can begin.
# Run through the yard after volume 23 with both weapons dry or after three retreats.
# In the hall before volume 29, run to the east wall's niche even with ammunition. The galleries are out of reach.
# The same on the way to volume 23, which marksmen and the walking platform look down on.
RUSH_DRY = (2024, 2025, 2039)
TURNED_BACK = RUSH_DRY
RUSH = {2023: 70.0, 2024: 60.0, 2025: 60.0, 2039: 60.0, 2041: 32.0, 2029: 45.0}
FIGHT_FOR = (2024,)                         # the run to volume 23 ends at the yard, which is fought for with rounds in hand
NO_BACK = (2041, 2029, 2032)                # where nobody turns back to rest: it would be through that hall
# Where the unit waits in cover: the niche's northwest corner, behind a low wall that hides only a crouched unit.
# The rest of the niche lies open to the vehicles that come through the hall, even 0.3 short of the corner. So the last
# place is in the wall. After the approach or twelve pushes, crouch within 0.8 of it.
SHELTER = {2032: ((985.7, 713.5, -18.37), (985.25, 715.7, -18.37))}
CROUCHED = (2032,)
# places out of the enemies' sight, as the third level's: by the wall of the passage into the yard before volume 24, for
# the group at the yard's far end hits the unit from 13 away and more; and the northwest corner of the street with the
# ramp, for the group at the street's south end and on the ledge over it sees all the rest
COVER_STREET = ((((847.45, 874.1, -17.43), (847.45, 882.7, -17.43), (845.6, 884.0, -17.43)),
                 (845.8, 850.0, 862.0, 875.0, -18.0, -16.4)),
                (((847.45, 882.7, -17.43), (845.6, 884.0, -17.43)), (844.8, 850.0, 875.0, 883.0, -18.0, -16.4)))
COVER = {2024: ((((838.0, 780.5, -21.45), (836.5, 782.6, -21.3), (836.2, 784.6, -21.1)),
                 (834.0, 853.0, 771.0, 786.0)),),
         **dict.fromkeys((2070, 2072, 2019), COVER_STREET)}
# At the ledge and on the platform, check footing before each combat step.
# NEAR sets a minimum for the distance that can trigger a fight by proximity.
# AMBUSH bounds the area for firing at enemies that cannot see the unit.
NEAR = {"aboard5": 8.0}
EDGES = ("aboard5",)
AMBUSH = {"aboard5": (1072.0, 1077.7, 637.0, 642.0, -7.9, -6.4)}


def door_by_global(driver, number, maximum, message):
    """Return the door check for a script global. A set or unread global counts as an open door.
    Goals.hold checks the full elapsed time against maximum. It rounds only the logged wait
    down to a multiple of 600 ticks."""
    told = driver.script_global(number)
    return told is None or bool(told), maximum, message, 600


def door2061(driver):
    """Check whether the unit can proceed through the doors before volume 61.
    The first result is True if global 33 is set or unread. Goals.hold then ends the wait for this goal.
    Script 298 unlocks the doors when script 287 sets global 33, some time after script 291
    sees the unit in volumes 31 and 33."""
    return door_by_global(driver, 33, 6000, "global 33 not set, the doors shut (%d of at most %d ticks)")


def door2032(driver):
    """Check whether the unit can proceed through the door behind volume 29.
    The first result is True if global 26 is set or unread. Goals.hold then ends the wait for this goal.
    Script 299 opens the door when script 301 sets global 26. That happens when both groups in the hall
    are dead or after about 7,000 ticks."""
    return door_by_global(driver, 26, 9000, "global 26 not set, the door shut (%d of at most %d ticks)")


DOORS = {2061: door2061, 2032: door2032}


class Level5:
    """What only the fifth level asks for; its last fight is in level5_platform.py."""

    def opening5(self, seconds, tick, count, pos, last):
        """Return a reason to start level 5, or None to keep waiting. last holds the previous volume count and tick.
        Play can begin after a tick reset, after tick 2400, or near PLAY_START after tick 60."""
        last_count, last_tick = last or (None, None)
        if count != VOLUMES or last_count != count or None in (pos, tick, last_tick):
            return None
        over = tick < last_tick - 50 or tick > 2400 or flat(self.frame(pos), PLAY_START) < 3.0 and tick > 60
        return "after the fourth (tick %d before)" % last_tick if over else None

    def goal5(self, seconds, tick, reads, pos, fw, goal):
        """Wait for the platform to stop, then board it and fight its crew.
        Return True for either platform goal, even while waiting. Return False for other goals."""
        if goal == "platform5":
            if self.script_global(18):
                self.passed(seconds, tick, pos, "global 18 set: the platform has come to its last place")
            else:
                self.stand_at(goal, PASSAGE, seconds, tick, pos, fw)
        elif goal == "aboard5":
            if self.script_global(3):
                self.passed(seconds, tick, pos, "global 3 set: nobody is left on the platform")
            elif not self.cross_and_fight(seconds, tick, pos, fw):
                self.stand_at(goal, LEDGE, seconds, tick, pos, fw)
        else:
            return False
        return True
