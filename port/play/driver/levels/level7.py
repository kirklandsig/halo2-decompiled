"""Guide the unit through the seventh campaign level and its 130 trigger volumes.
The route continues through the sixth level's tower, climbs the core to the hanging machine,
then takes the unit on a flight and through the last building.

Start with GOALS for the order of play, WORLD_WAYS for walking routes and Level7.goal7 for special waits.
level7_top.py handles the work at the top of the core's lift. flying.py handles the flight.

A numeric goal is THOUSAND plus the volume number. WORLD_WAYS uses world heights, as in level 6."""
from driver.geometry import flat
from driver.levels.level6 import LOWER_HALL, LOWER_STAIR, UPPER_STAIR, START, lowered, weapon_way
from driver.look import LET_GO

NAME = "seventh"
THOUSAND = 4000
VOLUMES = 130
PLAY_START = (1.08, 136.01)
RIDES, RIDE_SIZE = {}, {}                   # no vehicle is driven here by the road's rules
FRIENDS = (3, 7)                            # the teams that are no enemies here
# The volume goals on the climb through the last building also allow longer pushes in Walk.push_on.
UP = (4057, 4065, 4064, 4063, 4068, 4067, 4076, 4077, 4073, 4074, 4075, 4091, 4083)
# A corridor with two walls across it, each open at one end; a room (volume 14) whose waves come until thirty have been
# there or 8,000 ticks are over, while its far door 370 is shut; a shaft with a lift, 385, that goes down in steps once
# the unit has been on it; round by the west side to a hall 24 long; the core, up its ramps to its own lift,
# and what hangs at that one's top; down again and under the core to the landing; the flight back to the building the
# unit flies from in the sixth level, and up through that
GOALS = (4013, 4014, "hall7", 4016, "mouth7", "lift7", 4018, 4019, 4020, 4021, "yard7", 4022, "door7",
         4024, 4026, 4029, 4030, 4031, 4032, "core7", 4035, "ride7", "cut7", "down7", "core8", 4049,
         "fall7", 4050, 4051, 4053, "scene7", "fly7", "land7", *UP, "boss7", "end7")
# Goals at which the unit may be in the flying vehicle. The scene after entry into volume 53 can seat the unit
# before the driver registers the entry.
IN_FLIGHT = (4053, "scene7", "fly7")
DWELL = dict((goal, 5) for goal in GOALS if isinstance(goal, int))
HALL_WAIT, LIFT = (0.3, 109.5, 52.0), (0.0, 83.0, 51.8)
# (YARD is the stand in the hall under the ledge, behind the wall at its north end, which few places of its floor see.
# DOOR is before the south door of the room between two doors. LIFT_MOUTH is the end of the passage before the shaft's
# lift)
YARD, DOOR, LIFT_MOUTH = (0.0, 67.0, 20.0), (2.0, 38.7, 20.0), (0.5, 91.2, 52.0)
# (before the core's south door, 388, which opens for whoever is near it; and inside its north door, in volume 33)
CORE_DOOR = (0.1, -12.5, 25.0)
CORE_INSIDE = (0.1, 7.5, 24.5)
SHAFT_BRINK = (0.1, 14.6, 25.0)
# (the lift in the core's middle, 372, comes down to the upper floor once the unit has been there: beside it, on
# it, and its control, 360)
CORE_LIFT_SIDE, CORE_LIFT, CORE_LIFT_CONTROL = (-1.9, -4.3, 32.1), (0.0, 0.5, 32.4), (0.0, 1.5, 33.0)
# (behind the corner at the foot of the last building's ramp before volume 67, and the squads that
# go up it as the unit comes)
RAMP_LEE, RAMP_SQUADS = (157.3, -7.9, 28.0), (109, 110)
# Areas where the unit hunts enemies while waiting at each goal.
# Each area gives minimum x, maximum x, minimum y and maximum y.
ROOMS = {"hall7": (-9.0, 9.0, 97.0, 112.4), "yard7": (-8.0, 8.0, 43.4, 68.9), "core7": (-10.6, 10.6, -16.6, 10.6),
          "boss7": (119.0, 152.0, -10.4, 10.4)}
# from the landing under the core to the last building's hall: low along the south, clear of the beams over the middle
FLIGHT = ((7.0, -26.0, 17.0), (14.0, -29.0, 19.0), (37.0, -27.0, 19.0), (61.0, -25.0, 19.0), (73.0, -17.0, 21.0),
          (85.0, -11.0, 27.0), (91.0, -8.0, 27.6), (98.0, -2.0, 28.2), (110.0, 0.0, 27.4))
# narrow floors, as the sixth level's: the lift's plate on its way, with nothing beside it over the bridge either; that
# bridge, from the lift's foot to the west side hall; the plate at its foot; and the gangway to it, with the shaft on both
# its sides, where no weapon is fetched. (the plate's sills, 0.3 lower: past x -4.95 and 4.95 between y 81.4 and 83.0,
# and south of y 78.65 between x -2.3 and 2.3; it ends at 5.3 there and at y 78.3, elsewhere at a curb, x 5.5 or less)
GANGWAY = (-6.0, 6.0, 86.5, 90.8, 51.0)
NARROW = (((-8.4, 5.8, 77.0, 87.8, 23.0), (-4.4, 4.4, 79.2, 85.6)),
          ((-8.4, -5.0, 79.0, 85.0, 21.0), (-8.4, -5.0, 81.5, 82.7)),
          ((-5.0, 5.8, 77.0, 87.8, 21.0), (-5.0, 4.4, 79.2, 85.6)), (GANGWAY, (-0.7, 0.3, 87.9, 92.0)))
# The ways to the goals, as the third level's.
LIFT_AISLE = [(0.4, 96.2, 52.0), (2.0, 95.4, 52.0), (2.0, 94.4, 52.0), (2.0, 93.4, 52.0), (2.0, 92.4, 52.0),
              (2.0, 91.6, 52.0)]
OVER_BRIDGE = [(-5.0, 82.1, 22.0), (-7.0, 82.1, 22.0), (-9.7, 82.1, 22.0), (-9.8, 77.0, 22.0)]
BRIDGE_19 = [*OVER_BRIDGE, (-9.8, 72.0, 22.0)]
WORLD_WAYS = {
    4013: [(1.1, 136.0, 53.9), (1.9, 135.7, 53.9), (1.95, 134.8, 53.9), (1.9, 133.8, 53.9), (1.6, 131.5, 53.9),
           (1.6, 128.0, 53.9), (0.0, 127.0, 53.9), (-1.7, 126.4, 53.9), (-1.95, 125.4, 53.9), (-1.95, 124.2, 53.9),
           (-0.8, 123.7, 53.9), (0.0, 122.7, 53.9), (0.3, 121.0, 53.9), (1.6, 119.4, 53.9), (1.6, 116.0, 53.9),
           (1.4, 114.6, 53.9)],
    4014: [(1.6, 116.0, 53.9), (1.4, 114.6, 53.9), (0.3, 112.3, 53.9), (0.3, 111.2, 53.9), HALL_WAIT],
    "hall7": [(0.3, 111.2, 53.9), HALL_WAIT],
    4016: [HALL_WAIT, (1.3, 104.7, 52.0), (0.7, 99.7, 52.0), (0.1, 98.5, 52.0), *LIFT_AISLE[:2]],
    # (three aisles: the middle one is closed half way, the others are 0.4 wide)
    "mouth7": [*LIFT_AISLE, LIFT_MOUTH],
    "lift7": [*LIFT_AISLE, (0.6, 91.3, 52.0), (0.1, 90.3, 52.0), (0.0, 87.0, 51.8), LIFT],
    # (round the control in the middle of the lift's plate)
    4018: [(2.2, 83.6, 22.0), (0.0, 84.4, 22.0), (-2.2, 83.4, 22.0), (-3.4, 82.3, 22.0), *OVER_BRIDGE],
    # (from the bridge on, onto which volume 18 reaches, through the door at its end)
    4019: BRIDGE_19,
    4020: [*BRIDGE_19, (-9.8, 66.0, 22.0), (-9.8, 62.1, 22.0)],
    # (through the hall's north-west door onto a ledge 2.0 over its floor)
    4021: [(-9.8, 66.0, 22.0), (-9.8, 62.1, 22.0), (-8.9, 60.9, 22.0), (-7.2, 60.9, 22.0), (-6.0, 61.3, 22.0),
           (-4.5, 61.4, 20.0, "jump")],
    "yard7": [(-2.7, 58.0, 20.0), (-3.1, 61.4, 20.0), (-3.3, 63.7, 20.0), (-1.5, 66.5, 20.0), YARD],
    4022: [YARD, (-1.5, 66.5, 20.0), (-3.3, 63.7, 20.0), (-3.1, 58.9, 20.0), (-2.7, 50.0, 20.0), (-2.9, 47.0, 20.0),
           (-2.8, 44.6, 20.0), (-0.5, 44.3, 20.0), (0.0, 43.2, 20.0), (0.2, 42.2, 20.0), (1.4, 41.2, 20.0)],
    # (the room between two doors, where another structure is loaded and script 208 frees the south one, 356; a passage;
    # and round the core by the west ramp to its south door)
    "door7": [(0.2, 42.2, 20.0), (1.4, 41.2, 20.0), (1.8, 39.6, 20.0), DOOR],
    4024: [DOOR, (0.9, 38.1, 20.0), (0.1, 37.1, 20.0), (0.1, 34.0, 20.0), (0.1, 30.0, 20.0)],
    4026: [(0.1, 30.0, 20.0), (0.1, 24.1, 20.0), (-3.0, 20.7, 20.0), (-6.1, 17.3, 20.0), (-6.7, 15.9, 20.0),
           (-8.5, 15.3, 20.0), (-9.1, 13.7, 20.0)],
    4029: [(-9.1, 13.7, 20.0), (-10.3, 12.5, 20.0), (-12.1, 11.7, 20.0), (-13.3, 7.5, 20.0), (-14.8, 6.1, 20.1),
           (-14.9, 2.0, 21.7)],
    4030: [(-14.8, 6.1, 20.1), (-14.9, 2.0, 21.7), (-14.9, -5.8, 24.8), (-12.7, -8.1, 25.0), (-12.3, -11.5, 25.0)],
    4031: [(-12.7, -8.1, 25.0), (-12.3, -11.5, 25.0), (-9.7, -12.9, 25.0), (-9.1, -14.1, 25.0), (-8.1, -15.7, 25.0),
           (-5.5, -16.2, 25.0)],
    4032: [(-8.1, -15.7, 25.0), (-5.5, -16.2, 25.0), (-4.1, -16.5, 25.0), (-2.3, -18.1, 25.0), (-1.1, -17.3, 25.0),
           (-0.7, -16.7, 25.0), (-1.1, -14.9, 25.0)],
    "core7": [(-1.1, -14.9, 25.0), (-1.9, -13.6, 25.0), (-1.3, -12.9, 25.0), CORE_DOOR],
    # (from where the core's scene puts the unit up two ramps to volume 35: round a curb at the first one's foot and a
    # post between them)
    4035: [(-0.1, 7.5, 24.5), (0.9, 6.3, 24.5), (0.9, 1.1, 24.5), (0.4, -4.3, 25.0), (0.95, -4.4, 25.0),
           (3.1, -3.7, 26.05), (4.3, -2.1, 27.0), (4.1, -1.1, 27.45), (3.5, -0.7, 27.5), (1.5, -1.3, 27.5),
           (-1.5, -1.3, 27.5), (-4.1, 0.9, 27.5), (-4.3, 1.1, 27.55), (-3.7, 3.1, 28.55),
           (-0.7, 6.3, 30.0), (-0.1, 8.5, 30.0)],
    "ride7": [(-0.1, 8.5, 30.0), (-0.7, 6.3, 30.0), (-1.5, 7.3, 30.0), (-3.5, 6.9, 30.0), (-6.1, 4.9, 30.0),
              (-7.3, 2.3, 30.0), (-7.1, 0.7, 30.0), (-2.7, -3.9, 31.65), CORE_LIFT_SIDE, (-1.1, -4.1, 32.45),
              (-0.7, -3.5, 32.5), CORE_LIFT],
    # (back down over the ramps' sides, and out by the core's north door to a shaft 10 deep)
    "core8": [CORE_LIFT, (-0.7, -3.5, 32.5), (-1.7, -4.3, 32.17), (-3.5, -3.3, 31.19), (-4.3, -1.5, 30.22),
              (-4.7, 0.3, 30.0), (-4.5, 1.5, 27.71), (-3.7, 1.9, 24.85), (-2.3, 3.3, 24.5), (-1.1, 4.7, 24.5),
              (-0.9, 6.5, 24.5), CORE_INSIDE],
    4049: [CORE_INSIDE, (0.1, 9.3, 25.0), (0.1, 11.1, 25.0), (0.1, 13.1, 25.0)],
    "fall7": [(0.1, 11.1, 25.0), (0.1, 13.1, 25.0), SHAFT_BRINK],
    # (round under the core by the east, between the pillars and the outer wall, to the door on its south side)
    4050: [(0.1, 15.5, 14.8), (0.1, 12.9, 15.0), (0.1, 10.3, 15.0), (1.3, 8.7, 15.0), (3.1, 8.1, 15.0),
           (5.3, 7.5, 14.78), (6.7, 6.1, 14.09), (8.5, 4.5, 13.5), (9.9, 3.1, 13.5), (9.9, 1.1, 13.5),
           (9.9, -0.7, 13.5)],
    4051: [(9.9, 1.1, 13.5), (9.9, -0.7, 13.5), (9.9, -2.7, 13.5), (8.5, -4.3, 13.5)],
    4053: [(9.9, -2.7, 13.5), (8.5, -4.3, 13.5), (7.3, -5.5, 13.2), (4.7, -7.5, 12.07), (3.1, -7.9, 12.0),
           (0.7, -7.7, 12.0), (0.1, -8.7, 12.0), (0.1, -10.7, 12.0), (0.1, -12.7, 12.0)],
    # (the sixth level's way through its last building, turned round)
    4057: [(114.7, -8.2, 26.5), (115.0, -8.7, 26.5), (116.1, -9.1, 26.5), (122.6, -8.5, 28.0), (122.5, -6.4, 28.0),
           (120.7, -4.8, 27.95), (120.5, -2.7, 26.85), (123.1, -0.1, 26.5), (127.1, 0.1, 26.5), (129.1, 0.1, 26.5)],
    4065: [(129.1, 0.1, 26.5), (129.7, -2.1, 26.5), (129.7, -4.5, 26.5), (130.1, -6.7, 26.5), (131.5, -8.5, 26.5),
           (131.7, -10.7, 26.5), (133.1, -12.7, 26.5), (135.3, -12.7, 26.5), (137.1, -11.9, 26.45)],
    4064: [(135.3, -12.7, 26.5), (137.1, -11.9, 26.45), (138.9, -10.5, 26.5), (140.5, -8.9, 26.5), (142.3, -7.3, 26.5),
           (143.1, -6.9, 26.5)],
    4063: [(142.3, -7.3, 26.5), (143.1, -6.9, 26.5), (144.7, -5.3, 26.4), (146.3, -3.7, 26.5), (146.7, -1.5, 26.5),
           (148.5, -0.1, 26.5), (150.7, 0.7, 26.5)],
    4068: [*reversed(LOWER_HALL), LOWER_STAIR[-2]],
    4067: list(reversed(LOWER_STAIR)),
    4076: [*reversed(UPPER_STAIR), (157.7, 0.9, 34.0), (155.1, 0.1, 34.5)],
    4077: [(155.1, 0.1, 34.5), (152.9, 0.1, 35.5), (149.1, 0.1, 35.5), (147.1, 0.1, 35.5), (144.1, 0.1, 35.5)],
    4073: [(147.1, 0.1, 35.5), (144.1, 0.1, 35.5), (141.7, -0.1, 35.5), (139.7, -1.1, 35.5), (137.9, -2.5, 35.45)],
    4074: [(139.7, -1.1, 35.5), (137.9, -2.5, 35.45), (135.7, -3.5, 35.4), (133.5, -3.5, 35.5), (131.1, -3.5, 35.5)],
    4075: [(133.5, -3.5, 35.5), (131.1, -3.5, 35.5), (129.3, -5.1, 35.5), (128.1, -6.9, 35.5)],
    4091: [(129.3, -5.1, 35.5), (128.1, -6.9, 35.5), (126.7, -8.9, 35.5), (124.5, -9.7, 35.5), (122.1, -9.7, 36.68),
           (119.9, -9.3, 37.0), (119.5, -7.1, 37.3), (119.5, -4.9, 38.4), (119.7, -2.7, 38.5), (120.3, -0.5, 38.5),
           (122.3, 0.3, 38.92)],
    4083: [(119.7, -2.7, 38.5), (120.3, -0.5, 38.5), (122.3, 0.3, 38.92), (124.7, 0.3, 40.0), (126.1, 0.1, 40.0)],
}
# (to the corner at the foot of that ramp, along the ways to the two volumes before it: a fight can end back there)
WORLD_WAYS["lee7"] = WORLD_WAYS[4063][2:] + WORLD_WAYS[4068][1:9] + [RAMP_LEE]
WAYS = {goal: lowered(way) for goal, way in WORLD_WAYS.items()}
# other ways onto a known way, as the third level's: from the core's lower floor east of the ramp; and to its north door
# from the floor 5.5 above it, down the ramp and off its inner side at its upper end
LEADS = {4035: [(lowered(((8.3, -0.5, 25.0), (7.1, -1.5, 25.0), (5.7, -2.5, 25.0), (1.3, -3.3, 24.65))), 3)],
         "core8": [(lowered(((-1.3, 6.9, 30.0), (-2.0, 6.05, 28.65), (-2.3, 5.45, 24.9), (-1.4, 5.8, 24.5))),
                    len(WAYS["core8"]) - 1)],
         # (out of the pocket beside the stair, with a wall between it and the corner)
         "lee7": [(lowered(((156.0, -5.2, 27.9), (156.7, -4.3, 27.43), (157.5, -4.3, 27.43), (158.5, -5.3, 27.93))),
                   len(WORLD_WAYS["lee7"]) - 2)]}
# in through the core's south door and round its middle, by the west and by the east, to an enemy there
HUNTS = [lowered([(x, y, 25.0) for x, y in [CORE_DOOR[:2], (0.1, -9.1)] + way]) for way in (
    [(-6.7, -1.5), (-7.9, -1.1), (-8.5, -0.5)], [(2.9, -7.9), (6.3, -5.3), (8.3, -0.5)])]
# places out of the enemies' sight, as the third level's: behind the wall at the hall's north end, from its west and its
# east side; and the corners on either side of the south door of the room between two doors
COVER_YARD = tuple(
    (tuple((side * x, y, 18.43) for x, y in way) + ((0.0, 67.0, 18.43),),
     (min(side * 0.6, side * 6.5), max(side * 0.6, side * 6.5), y0, y1))
    for side in (-1, 1) for way, y0, y1 in ((((3.1, 61.0), (3.3, 63.7), (1.6, 66.5)), 47.0, 62.5),
                                            (((3.0, 65.0), (1.6, 66.5)), 62.5, 67.6)))
COVER_DOOR = ((((2.0, 38.7, 18.43),), (-0.9, 2.9, 37.3, 39.6)), (((-2.0, 38.9, 18.43),), (-2.9, -0.9, 37.3, 42.0)),
               (((0.1, 37.0, 18.43), (0.9, 38.1, 18.43), (2.0, 38.7, 18.43)), (-2.9, 2.9, 29.0, 37.3)))
COVER = {"yard7": COVER_YARD, 4022: COVER_YARD, "door7": COVER_DOOR, 4024: COVER_DOOR, 4026: COVER_DOOR}
# the level's weapons, as the third level's: in its first room, in the hall at the shaft's foot, on the floor
# of the hall under the ledge, and in the last room, whose floor is open between them
ARMS_ROOM = (weapon_way((1.3, 104.7, 52.0), (2.58, 103.11, 52.0), box=(-2.0, 8.0, 100.0, 111.0)),
               weapon_way((-2.0, 102.6, 52.0), (-3.64, 100.76, 52.0), box=(-7.0, 2.0, 97.0, 111.0)))
ARMS_SIDE = (weapon_way((-9.8, 72.0, 22.0), (-9.3, 70.63, 22.0), box=(-12.5, -8.5, 60.0, 83.5)),
               weapon_way((-9.8, 69.0, 22.0), (-9.05, 67.86, 22.0), box=(-12.5, -8.5, 60.0, 83.5)))
ARMS_YARD = tuple(weapon_way(q, q, box=(-7.5, 7.5, 43.0, 69.0)) for q in (
    (-2.45, 66.66, 20.0), (-2.08, 56.55, 20.0), (-2.83, 52.61, 20.0), (2.99, 53.59, 20.0)))
ARMS_LAST = tuple(weapon_way(*way, box=(126.0, 144.0, -6.5, 6.5)) for way in (
    ((128.7, 1.3, 40.0), (130.3, 0.3, 40.2), (131.5, 0.1, 40.8), (133.3, 0.1, 40.8), (134.82, 1.07, 40.8)),
    ((131.5, 0.1, 40.8), (133.3, 0.1, 40.8), (137.9, 0.9, 40.8), (138.63, 1.36, 40.8)),
    ((130.7, 1.9, 40.4), (132.3, 2.9, 40.35), (135.3, 5.5, 40.0), (136.36, 5.81, 40.0)),
    ((128.7, 1.3, 40.0), (133.1, -4.1, 40.0), (135.3, -5.3, 40.0), (136.75, -5.66, 40.0))))
ARMS = {"hall7": ARMS_ROOM, 4016: ARMS_ROOM, 4018: ARMS_SIDE, 4019: ARMS_SIDE, 4020: ARMS_SIDE, "yard7": ARMS_YARD,
        4022: ARMS_YARD, "boss7": ARMS_LAST}
ARMS_UNDER = {"hall7": 60, 4016: 60, 4018: 60, 4019: 60, 4020: 60, "yard7": 8, 4022: 8, "boss7": 8}
# goals whose way leads to weapons: a unit with nothing left to fire goes on past everybody but one beside it, and to a
# weapon under fire too
RUN_DRY = ("lift7", 4018, 4019, 4020, "yard7", 4022, "boss7")
# Goals gone to past the enemies (see the third level's DASH). A height of -99.0 rules out ordinary fights.
# The unit can still stop to shoot enemies on the landing under the core.
# Up the core's ramps those that fly over them are out of
# reach; from there to the core's lift, down the shaft and round under the core a fight's step goes off the floor, and
# the level waits for none of them; up through the last building more come the longer a fight lasts, but at the foot of
# its ramp the unit waits, and is shot at from right there and from the first landing, 1.5 up
DASH = {4035: (1.2, 0.25), **dict.fromkeys(("ride7", "down7", "core8", 4049, "fall7", 4050, 4051) + UP, (-99.0, 0.0)),
        4068: (2.2, 0.0), 4067: (2.2, 0.0)}
# goals before which more enemies come as long as the unit is on its way
HURRY = (4035,) + UP
# goals on whose way nothing is fired in passing: the view would follow the target, the feet follow the view, and there
# is an edge beside the way
NO_PASSING_SHOTS = ("ride7", "cut7", "down7", 4050, 4051)
NEAR = {"boss7": 8.0}
HIGH = {"boss7": 5.0}
# goals whose script waits for these squads alone: ordinary fights and hunts pick only their members while any are there
# Shots in passing can target other enemies.
ONLY = {"boss7": (135,)}
# goals at which a long fight in a small place does not mean that the unit is shut in
NO_PEN = (4035, 4018)
# goals whose way round the core has a drop beside it, so near that a hop at what holds the unit ends over it
NO_HOP = (4030, 4031, 4032, "core7")
FOR_BOTH = (4014, 4017, 4021, 4022, 4119)


def under_core(x, y):
    """Whether the landing under the core has floor for 0.4 round a place on its eight straight walks between
    pillars. The north and south limits differ from |y| = 10 on. The shaft comes down at the north end."""
    a, b = abs(x), abs(y)
    if b < 3.3:
        return (8.0 if b < 0.5 else 9.2) <= a <= 9.9
    if b < 6.0 or a >= 3.0 and b < 9.6:
        return 11.4 <= a + b <= 14.4 and a <= 9.8
    if b < 10.0:
        return a <= (3.0 if 7.4 <= b <= 9.0 else 0.8)
    if y > 0.0:
        return a <= (0.4 if y < 11.4 else 2.4)
    return a <= (0.5 if y > -11.4 else 2.0)


class Level7:
    """The seventh level's waits, a method for each. The work at the top of the core's lift is in level7_top.py,
    the flight in flying.py."""

    def opening7(self, seconds, tick, count, pos, last):
        """Return a reason to start level 7, or None until the unit is behind the landing's door, where the
        opening scene puts it (the first of two players 1.4 beside where one alone stands)."""
        there = count == VOLUMES and pos is not None and tick is not None and tick >= 10 and flat(pos, PLAY_START) < 2.0
        return "after the sixth" if there else None

    def goal7(self, seconds, tick, reads, pos, fw, goal):
        """Handle special goals and return to an earlier goal when the unit loses progress.
        Return True when this method handles the sample. This includes a return to a volume
        that the driver starts walking toward on the next sample.
        Return False to let the ordinary walk continue."""
        if goal in ("cut7", "down7"):
            (self.cut7 if goal == "cut7" else self.down7)(seconds, tick, reads, pos, fw)
            return True
        now = self.back_to_wait(tick, pos, goal)
        if now != goal and isinstance(now, int):
            return True                     # (a volume again: the next sample walks there)
        goal = now
        if goal == 4067:
            return self.behind_ramp(seconds, tick, pos, fw)
        if goal in (4050, 4051):
            return self.clears_landing(tick, pos, fw)
        wait = {"hall7": self.in_first_room, "mouth7": self.before_shaft_lift, "lift7": self.on_shaft_lift,
                "yard7": self.in_yard,
                "door7": self.between_doors, "core7": self.before_core, "ride7": self.on_core_lift,
                "core8": self.through_core,
                "fall7": self.down_shaft, "scene7": self.in_scene, "land7": self.after_scene,
                "boss7": self.in_last_room}.get(goal)
        if wait:
            wait(seconds, tick, pos, fw)
        return wait is not None

    def back_to_wait(self, tick, pos, goal):
        """The goal to work at now: the one before it again where the unit went on too early, or was set back to
        where a door is shut again. Going back undoes the last goal and resets the walk."""
        s, scripts = self.s, self.s.get("threads") or {}
        why = None
        if goal == 4016 and scripts.get(171) and not scripts.get(168):
            why = "back to the first room: script 171 still runs"
        elif goal == 4022 and not self.yard_is_free(tick, pos, goal):
            why = "back to the hall's stand: its south door is not free yet"
        elif goal == "ride7" and self.frame(pos)[2] + START[2] < 28.0:
            why = "off the core's upper floor at %s: the way up to it again" % self.where(pos)
        if why is None or not s["passed"]:
            return goal
        self.log("t%d %s" % (tick, why))
        s["goal"] -= 1
        s["passed"].pop()
        self.reset_walk()
        return self.goal

    def yard_is_free(self, tick, pos, goal):
        """Whether the hall's south door is free. Script 224 frees it (367) after the waves and wakes 221.
        Before the recorded tick, check the scripts, door and unit's place again."""
        s, scripts = self.s, self.s.get("threads") or {}
        since = s.get("south7")
        if since is not None and tick >= since:
            return True
        if scripts.get(221) or scripts.get(208) or (self.device(367) or 0.0) >= 0.3 or goal == 4022 and \
                self.frame(pos)[1] < 43.6:
            s["south7"] = tick
            return True
        return False

    def in_first_room(self, seconds, tick, pos, fw):
        """Waits in the first room for the far door to clear, hunting when healed.
        The wait ends if script 171 disappears less than 3,000 ticks after it was seen, script 168 has
        calls or the door is at least half open."""
        s, scripts = self.s, self.s.get("threads") or {}
        if 171 in scripts:
            s["wait7"] = tick
        ended = 171 not in scripts and 0 <= tick - s.get("wait7", tick + 1) < 3000
        if ended or scripts.get(168) or (self.device(370) or 0.0) >= 0.5:
            self.passed(seconds, tick, pos, "script 171 has ended: the far door is free")
        elif not self.hunt_when_healed(seconds, tick, pos, fw, 16.0):
            self.stand_in_tower("hall7", HALL_WAIT, seconds, tick, pos, fw, 1.5)

    def before_shaft_lift(self, seconds, tick, pos, fw):
        """Hold the unit at the end of the passage to fight enemies on the lift before boarding.
        The lift starts once the unit steps onto it.
        Move on after 240 ticks near the passage mouth without a nearby enemy, or after more than
        3600 ticks since the previous goal. Also move on if the unit is already below y 86
        or below height 51."""
        s, here = self.s, self.frame(pos)
        if self.foes(pos, 13.0, 3.0) or flat(pos, LIFT_MOUTH) > 1.2 or not 0 <= tick - s.get("mouth7", tick + 1):
            s["mouth7"] = tick
        if here[2] + START[2] < 51.0 or here[1] < 86.0 or tick - s["mouth7"] >= 240 or tick - self.passed_at() > 3600:
            self.passed(seconds, tick, pos, "nobody left on the lift that is seen from the passage")
        else:
            self.stand_in_tower("mouth7", LIFT_MOUTH, seconds, tick, pos, fw, 0.8)

    def on_shaft_lift(self, seconds, tick, pos, fw):
        s, height = self.s, self.frame(pos)[2] + START[2]
        if height < 23.0:
            self.passed(seconds, tick, pos, "the lift is at the shaft's foot")
        elif height > 51.0 and flat(pos, LIFT) > 2.0:
            self.stand_in_tower("lift7", LIFT, seconds, tick, pos, fw, 1.0)
        elif flat(pos, LIFT) > 2.5 and not 0 <= tick - s.get("back7", -1000) < 40:
            s["back7"] = tick               # space out pushes back toward the middle
            self.push(pos, fw, tuple(self.unframe(LIFT[:2])) + (pos[2],), 12, tick, "away")
        else:
            self.rest(fw, tick)

    def off_the_lip(self, tick, pos, fw, goal):
        """Jump toward the middle of the shaft's lift when the unit is too close to an edge for a safe step.
        Return True when the unit makes the jump.

        Gaps in the curb around the plate have a sill 0.3 lower, with nothing beside it.
        A unit that fights or heals there eventually falls off. Walking slides the unit along the step,
        so the jump takes priority."""
        if goal != "lift7":
            return False
        if not self.in_shaft(pos) or not 23.0 < self.frame(pos)[2] + START[2] < 51.0 or self.tower_footing(pos):
            return False
        self.send(LET_GO)
        self.push(pos, fw, tuple(self.unframe(LIFT[:2])) + (pos[2],), 16, tick, "away", jump=True)
        self.s["pending"]["jump"] = True    # (allowed to end before anything else, as every jump that has begun)
        return True

    def in_yard(self, seconds, tick, pos, fw):
        """Wait through the hall's waves until the south door is free and the shield has recovered.
        The waves arrive on their own. Hunt when healed or hold the stand in the hall."""
        if self.yard_is_free(tick, pos, "yard7") and self.healed():
            self.passed(seconds, tick, pos, "the hall's south door is free (script 221, device 367)")
        elif not self.hunt_when_healed(seconds, tick, pos, fw, 26.0):
            self.stand_in_tower("yard7", YARD, seconds, tick, pos, fw, 2.0)

    def between_doors(self, seconds, tick, pos, fw):
        """Wait at the south door until the shield is nearly full and the squads have a head start.
        Script 208 wakes 233 as it frees the door. Give the squads 300 ticks to fight one
        another and the unit's friends. If the unit is already past the door at y below 36.6,
        complete the goal immediately."""
        s = self.s
        known = 0 <= tick - s.get("free7", tick + 1) < 3000
        if not (self.thread(233) or (self.device(356) or 0.0) >= 0.3 or known):
            s.pop("free7", None)
        elif not known:
            s["free7"] = tick
        if self.frame(pos)[1] < 36.6 or "free7" in s and tick - s["free7"] >= 300 and self.healed():
            self.passed(seconds, tick, pos, "the south door is free (script 233, device 356)")
        else:
            self.stand_in_tower("door7", DOOR, seconds, tick, pos, fw, 0.6)

    def before_core(self, seconds, tick, pos, fw):
        """Hunts the two squads in the core until a scene puts the unit inside.
        The unit goes to the stand before the door before pursuing an enemy inside, because the wall beside
        the door blocks the way from the end of the ramp."""
        s = self.s
        if self.foes(pos, 26.0) or not 0 <= tick - s.get("core7", tick + 1):
            s["core7"] = tick
        if flat(pos, CORE_DOOR) < 1.3:
            s["stood7"] = tick
        if self.thread(236) or self.thread(250):
            self.passed(seconds, tick, pos, "the core's two squads have fallen and the scene is over (script 236)")
            self.drop_trail()               # the old retreat trail may no longer lead back
            self.reset_walk()
        elif not (0 <= tick - s.get("stood7", tick + 1) < 6000 and self.healed() and
                  self.hunt(seconds, tick, pos, fw, 26.0)):
            self.forget_spent(tick)
            self.stand_in_tower("core7", CORE_DOOR, seconds, tick, pos, fw, 1.0)
            if tick - s["core7"] >= 300:
                self.press_scene(seconds, tick)

    def on_core_lift(self, seconds, tick, pos, fw):
        """Board the core's lift and use its control to go up.
        Wait beside it if its position is unknown or if it is still up and the unit is more than 2 away horizontally.
        The goal is complete once the unit rises above world height 36."""
        s, lift = self.s, self.device(372)
        since = tick - s.get("pressed7", -1000)
        if self.frame(pos)[2] + START[2] > 36.0:
            self.passed(seconds, tick, pos, "the core's lift goes up (device 372), through volume 46")
        elif lift is None or lift > 0.01 and flat(pos, CORE_LIFT) > 2.0:
            self.stand_in_tower("ride7", CORE_LIFT_SIDE, seconds, tick, pos, fw, 0.6)
        elif flat(pos, CORE_LIFT) > (1.0 if 0 <= since < 240 else 0.4):
            self.stand_in_tower("ride7", CORE_LIFT, seconds, tick, pos, fw, 0.4)
        elif lift <= 0.01 and not self.look_to(CORE_LIFT_CONTROL, pos, fw, tick, 8.0) and not 0 <= since < 120:
            s.pop("pending", None)
            self.press_core_control(tick, "the core's lift: the action button at its control%%s, from %s" %
                                    self.where(pos), 0 <= since < 240)

    def press_core_control(self, tick, words, again):
        """Press the action button to operate the core lift's control ahead of the unit.
        words is the text for the log. It must contain one %s, which is filled when the unit steps nearer first.
        The control responds from at most 0.95 away. Set again after a recent unsuccessful press
        to start a step toward the control before pressing again."""
        self.s["pressed7"] = tick
        self.log("t%d %s" % (tick, words % (", a step nearer" if again else "")))
        self.send((["+0 stick left 0 0.6", "+10t stick left 0 0"] if again else ["+0 stick left 0 0"]) +
                  ["+2t press x-button 30t"])

    def through_core(self, seconds, tick, pos, fw):
        """Take the unit from the lift to the core's north door. The goal also counts as passed just beyond the door.
        Wait for none of the enemies there, because volume 49 behind the door takes them away."""
        s, near = self.s, flat(pos, CORE_INSIDE) <= 1.2
        if (near or 7.5 < pos[1] < 15.5 and abs(pos[0]) < 3.0) and abs(pos[2] - CORE_INSIDE[2]) < 1.5:
            self.passed(seconds, tick, pos, "at the core's north door")
            return
        if near and pos[2] > CORE_INSIDE[2] + 1.5 and not 0 <= tick - s.get("above8", -10000) < 1200:
            s["above8"] = tick
            self.log("t%d a floor above the core's north door, at %s: down again by the ramp's side" % (
                tick, self.where(pos)))
            self.reset_walk()
        self.stand_in_tower("core8", CORE_INSIDE, seconds, tick, pos, fw, 1.0, 1.5)

    def down_shaft(self, seconds, tick, pos, fw):
        """Walk the unit to the brink of the shaft behind the core's north door and push it over."""
        here = self.frame(pos)
        if here[2] + START[2] < 17.0:
            self.passed(seconds, tick, pos, "down the shaft")
        elif flat(pos, SHAFT_BRINK) > 0.5 and here[1] < 14.4:
            self.stand_in_tower("fall7", SHAFT_BRINK, seconds, tick, pos, fw, 0.4)
        elif not 0 <= tick - (self.s.get("pending") or {}).get("t0", -1000) < 30:
            self.push(pos, fw, (0.1, 15.9, pos[2]), 24, tick, "drop", pace=0.5)

    def press_scene(self, seconds, tick):
        """The A button through one of the level's own scenes."""
        if self.o["skip"]:
            self.press_through(seconds, tick, None)

    def in_scene(self, seconds, tick, pos, fw):
        """Try to skip the scene before or after the flight when skipping is enabled.
        Wait at least 60 ticks after the previous goal. The first scene puts the unit in the
        flying vehicle. flying.py handles the flight."""
        if tick - self.passed_at(tick) >= 60:
            self.press_scene(seconds, tick)

    def after_scene(self, seconds, tick, pos, fw):
        """After the flight, wait more than 60 ticks and check for the unit on foot near the last building."""
        since = tick - self.passed_at(tick)
        if since > 60 and not self.s.get("seat") and flat(pos, (114.9, -8.7)) < 3.0:
            self.passed(seconds, tick, pos, "the scene after the flight is over")
        else:
            self.in_scene(seconds, tick, pos, fw)

    def behind_ramp(self, seconds, tick, pos, fw):
        """Return True while guiding the unit back to the ramp's corner or waiting there.
        The climb starts at that corner, where the game makes a checkpoint. A fight can take the unit away.
        The 1,200-tick wait includes the walk back but starts over at 3,000 ticks. Below height 28.8,
        the unit must be within 2.0 horizontally of the corner to leave.
        Two squads go up the ramp to fight others above. If both are gone and the shield has recovered,
        the unit can leave after 120 ticks. Return False immediately at height 28.8 or higher."""
        s = self.s
        if self.frame(pos)[2] + START[2] >= 28.8:
            return False
        if not 0 <= tick - s.get("lee7", tick + 1) < 3000:
            s["lee7"] = tick
        there, stood = [a for a in s.get("actors") or () if a.squad in RAMP_SQUADS], tick - s["lee7"]
        if flat(self.frame(pos), RAMP_LEE) <= 2.0 and (stood >= 1200 or stood >= 120 and not there and self.healed()):
            return False
        if s.get("walk_way"):
            self.reset_walk()               # (it was on its way up: that way's places are not the corner's)
        self.stand_in_tower("lee7", RAMP_LEE, seconds, tick, pos, fw, 0.6)
        return True

    def in_last_room(self, seconds, tick, pos, fw):
        """Handle the last fight. Try to skip the scenes after 300 ticks without this check finding an enemy
        within 40 units. The level's end is seen by the next one's volumes (drive.py)."""
        s = self.s
        if self.foes(pos, 40.0) or not 0 <= tick - s.get("boss7", tick + 1):
            s["boss7"] = tick
        if tick - s["boss7"] >= 300:
            self.press_scene(seconds, tick)
        if not self.hunt_when_healed(seconds, tick, pos, fw, 40.0):
            self.rest(fw, tick)

    # ---- where the floor ends

    def drop_trail(self):
        """Cancel the retreat and clear both the full trail and the trail of places visited while healed.
        The old route no longer leads back."""
        self.s.pop("retreat", None)
        self.s["trail"], self.s["trail_healed"] = [], []

    @staticmethod
    def plated(x, y):
        """Whether a place in the level's frame is over the plate of the shaft's lift, its lip included."""
        return abs(x) <= 5.6 and 77.0 <= y <= 86.9

    def plate(self, tick, pos):
        """Discard the retreat trail when the unit boards the shaft's lift or drops to the hall floor.
        The lift moves with or without the unit. The hall floor lies 2.0 below the ledge.
        In either case the old route no longer leads back.
        Record the lift and floor states in s["plate7"] and s["floor7"]."""
        s, at = self.s, self.frame(pos)
        on = self.goal == "lift7" and self.plated(*at[:2])
        if on and not s.get("plate7"):
            self.log("t%d on the lift at %s: the trail before it dropped" % (tick, self.where(pos)))
            self.drop_trail()
            self.reset_walk()
        s["plate7"] = on
        low = at[2] + START[2] < (21.7 if s.get("floor7") else 20.6) and abs(at[0]) <= 7.6 and 43.0 <= at[1] <= 69.0
        if low and not s.get("floor7"):
            self.log("t%d on the hall's floor at %s: the trail before it dropped" % (tick, self.where(pos)))
            self.drop_trail()
        s["floor7"] = low

    def in_shaft(self, pos):
        """Return True on a level 7 floor where a step can carry the unit over an edge.
        NARROW covers the shaft's lift, its gangway and the bridge at its foot.
        brink covers the floor at the top of the core's lift and the landing under the core."""
        x, y, z = self.frame(pos)
        return self.brink(pos) or self.level == 7 and any(
            x0 <= x <= x1 and y0 <= y <= y1 and z + START[2] >= low for (x0, x1, y0, y1, low), _ in NARROW)
