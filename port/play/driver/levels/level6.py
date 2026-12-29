"""Routes and waits for the sixth campaign level. The unit descends a tower from height 75 to 26.5, then flies.

Start with GOALS for the order of play, WORLD_WAYS for walking routes and Level6.goal6 for named waits.
The flight is in flying.py.

A numbered goal is the trigger volume's number plus THOUSAND. The routes in WORLD_WAYS use world coordinates.
The driver's origin has the same height as in level four, so lowered subtracts START[2] from each height."""
from driver.geometry import box_at, flat
from driver.levels import level4

NAME = "sixth"
THOUSAND = 3000
VOLUMES = 123
START = (0.0, 0.0, level4.START[2])
PLAY_START = (121.87, -1.94)                # two opening scenes come first, with the unit far from here
FRIENDS = (3,)                              # the teams that are no enemies here


def lowered(way):
    """Convert a route from world coordinates to the driver's frame, keeping any jump markers."""
    return [(p[0], p[1], round(p[2] - START[2], 2)) + tuple(p[3:]) for p in way]


def weapon_way(*way, box):
    """Return the route in the driver's frame and the box from which the unit may go for the weapon."""
    return tuple(lowered(way)), box


# Take the south ramp to volume 3. The dialogue ends and door 228 opens into the lock (volume 5).
# The lock closes, structure 3 loads and door 229 opens. Take the north stairs, descend the long ramp
# and double back under it to lift 222. The lift rises when the room is won. Its east control lowers it.
GOALS = (3003, "door6", 3005, "lock6", 3009, 3010, 3011, 3012, 3013, 3014, "lift6", "west6", 3016, "ride6",
         3025, "panel6", "arena6",
         3047, 3048, 3049, 3051, 3054, 3058, 3059, 3062, 3064, 3065,
         3066, 3067, 3069, 3071, "halls6", 3074, "board6", "fly6", "siege6", 3121, "end6")
DWELL = dict((goal, 5) for goal in GOALS if isinstance(goal, int))
# (the unit's stands: before the lock's first door; in the lock well past that door, which stays open for whoever is
# near it; and beside the lift, on it, and west of it)
DOOR, LOCK, LIFT_SIDE, LIFT = (96.6, 0.1, 70.0), (102.5, -0.4, 70.0), (126.3, 0.1, 64.5), (122.95, 0.0, 64.5)
LIFT_WEST = (121.2, 0.0, 64.5)
# (the lower room's later waves come once the great machine at its east end, 242, has left its place: a control on
# either side of it does that)
PANEL, CONTROL = (147.6, 6.0, 40.8), (148.3, 6.15, 41.25)
LIFT_CONTROL = (123.65, 0.0, 65.1)          # the lift's own, at the height of the unit's eye
# RIDES gives each vehicle type's standing distance from the seat, seat offset (forward, left)
# and approach angles in degrees relative to the vehicle's heading. RIDE_SIZE lists vehicle types
# and their radii. This level uses only the type numbers.
# The last room's vehicles fly (type 0: the seat is taken from behind). Friends take the middle one, and the scripts
# wait for the unit in one of the others, 3.0 to either side.
RIDES, RIDE_SIZE = {0: (0.9, (-0.34, 0.0), (180, 140, -140, 110, -110))}, {0: 1.4, 1: 5.2, 2: 0.3, 3: 0.65}
HALL = (116.8, 0.0, 26.5)
FRIENDS_LINE = 1.6                          # (so near the room's middle line, y 0, stands the one that friends take)
# FLIGHT goes from the last room round the east side of the lake to the landing on its north side, clear of the volumes
# that kill, 83 to 86. RIM is on the landing's sloped rim, out of the sight of those on it. Volume 121 there ends the
# level once global 27 is set.
FLIGHT = ((100.0, 0.0, 28.0), (80.0, 20.0, 36.0), (55.0, 60.0, 48.0), (40.0, 95.0, 58.0), (26.0, 125.0, 60.0),
          (20.0, 139.0, 58.0), (3.8, 138.4, 55.2))
LANDING = (5.2, 138.6, 53.9)                # (where the unit comes down: a place behind it would turn it back under fire)
RIM = (13.8, 134.6, 52.1)
# (global 27 is set some 9,400 ticks after volume 80 at the latest, whoever is left: so the unit flies into volume 80,
# back into the last room, and to the landing once it is set)
LOOK_ROUND = FLIGHT[:5] + FLIGHT[:4][::-1] + ((114.6, 0.0, 27.4),)
# narrow floors with nothing beside them: the box they are in with its lowest height, and the part of it a fight's step
# may end on (the long ramp and the first of the corner at its foot, the rest of that corner, which has a hole beside it,
# the lane from there, and beside the hole's other side; and the far ends of the ramp hall's side passages, see COVER)
NARROW = (((118.6, 137.6, 4.6, 7.6, 66.0), (118.6, 137.6, 5.6, 6.4)),
          ((136.6, 139.7, 2.6, 5.3, 64.5), (136.6, 139.7, 4.4, 5.1)),
          ((138.9, 141.6, 2.0, 3.9, 63.5), (139.95, 140.6, 2.0, 3.9)),
          ((136.7, 139.6, -0.8, 2.6, 63.5), (136.7, 139.6, 0.85, 1.7)),
          ((134.0, 137.0, 8.0, 12.0, 34.0), (134.0, 137.0, 8.0, 9.0)),
          ((134.0, 137.0, -17.0, -12.0, 34.0), (134.0, 137.0, -14.0, -12.0)))
# Walking routes by goal. A fourth field of "jump" marks a landing to jump up to.
NORTH_STAIR = [(107.1, 4.55, 70.0), (108.5, 4.55, 70.0), (112.2, 4.55, 71.5)]
CURB_CROSSING = [(117.5, 6.1, 70.0), (118.3, 6.1, 70.0), (118.9, 6.1, 70.85, "jump"), (121.0, 6.0, 70.4),
                 (124.0, 6.0, 69.6)]
# from the ramp's landing over its edge, at its east end: farther west the lane under it is 1.1 wide, and a unit that
# comes down at a run goes over its other side
RAMP_LANE = [(140.1, 6.0, 66.7), (140.2, 5.6, 66.5), (140.3, 4.7, 65.0), (140.3, 2.9, 64.5), (140.2, 1.4, 64.0)]
LIFT_APPROACH = [(132.1, 0.1, 64.5), (130.3, 1.1, 64.5), LIFT_SIDE]
AROUND_RAIL = [(126.1, -2.1, 64.5), (124.5, -3.1, 64.5), (121.6, -3.1, 64.5), (121.0, -1.5, 64.5), LIFT_WEST]
PANEL_PATH = [(130.3, 0.3, 40.2), (142.1, 0.3, 40.8), (145.1, 0.1, 40.8), (147.5, 5.0, 40.8), PANEL]
# Level 7 climbs these stairs and crosses the lower floor in the opposite direction.
UPPER_STAIR = [(157.9, 5.9, 34.0), (158.9, 7.3, 34.0), (155.5, 8.1, 33.7), (152.1, 8.1, 32.5), (151.1, 5.9, 32.5)]
LOWER_STAIR = [UPPER_STAIR[-1], (151.1, 1.5, 31.0), (151.4, -0.1, 31.0), (151.1, -2.9, 30.78),
               (151.1, -5.9, 29.5), (152.1, -7.5, 29.5), (154.1, -7.9, 29.0)]
LOWER_HALL = [LOWER_STAIR[-1], (158.5, -7.5, 28.0), (159.1, -3.5, 27.03), (158.5, 0.1, 26.5),
              (156.5, 0.7, 26.5), (156.3, 1.5, 26.5), (155.5, 2.7, 26.5), (153.5, 2.5, 26.5),
              (152.9, 0.5, 26.5), (150.3, 0.7, 26.5)]
WORLD_WAYS = {
    3003: [(121.9, -1.9, 75.0), (114.1, -5.9, 75.0), (116.1, -7.9, 75.0), (112.1, -8.9, 74.7), (100.3, -8.9, 70.77),
           (98.1, -8.9, 70.03), (94.1, -6.9, 70.0), (94.3, -0.3, 70.0)],
    "door6": [(94.1, -6.9, 70.0), (94.3, -0.3, 70.0), DOOR],
    3005: [(94.3, -0.3, 70.0), (97.1, 0.1, 70.0), (98.7, 0.1, 70.0), (100.1, 0.7, 70.0)],
    "lock6": [(98.7, 0.1, 70.0), (99.3, -0.6, 70.0), (100.0, -1.4, 70.0), (101.4, -1.5, 70.0),
              (102.3, -0.7, 70.0), LOCK],
    # (straight onto the stair from its foot: it is 1.0 wide with a curb on its south side)
    3009: [LOCK, (104.5, 0.1, 70.0), (106.5, 0.1, 70.0), (107.1, 2.9, 70.0), *NORTH_STAIR],
    3010: [(112.7, -0.6, 70.0), (110.6, 3.2, 70.0), (107.1, 3.3, 70.0), *NORTH_STAIR,
           (113.0, 4.7, 71.5), (114.1, 5.9, 71.4), *CURB_CROSSING],
    # (from before the curb: a fight's steps lead back over it)
    3011: [*CURB_CROSSING, (128.1, 6.0, 68.68), (133.0, 6.0, 67.6)],
    # (off the end of the ramp's landing, where the floor under it is widest)
    3012: [(128.1, 6.0, 68.68), (138.2, 6.2, 66.7), *RAMP_LANE],
    # (round a hole in the middle of the way, x 137 to 139)
    3013: [*RAMP_LANE, (138.5, 1.3, 64.0), (136.3, 1.15, 64.0), (132.9, 0.5, 64.5), LIFT_APPROACH[0]],
    3014: [(136.3, 1.15, 64.0), (132.9, 0.5, 64.5), *LIFT_APPROACH],
    "lift6": LIFT_APPROACH,
    # (a rail closes the lift's east side)
    "west6": [*LIFT_APPROACH[1:], *AROUND_RAIL],
    3016: [LIFT_WEST, LIFT],
    # (over the south rail to the lower room's floor, and, once its waves are beaten, west through the door 238 under
    # the lift)
    3025: [(122.95, 0.0, 42.7), (123.7, -1.7, 42.3), (123.5, -2.5, 42.3), (125.3, -3.3, 42.3), (128.3, -2.1, 42.3),
           (129.3, -2.9, 42.35), (129.9, -2.9, 40.0), (131.9, -3.7, 40.0)],
    "panel6": [(131.9, -3.7, 40.0), (129.7, -1.9, 40.0), *PANEL_PATH],
    3047: [*reversed(PANEL_PATH), (126.9, 0.1, 40.0), (125.5, 0.1, 40.0)],
    3048: [(126.9, 0.1, 40.0), (125.5, 0.1, 40.0), (124.1, 0.1, 39.82), (123.1, 0.1, 39.32), (121.1, 0.1, 38.5)],
    3049: [(121.1, 0.1, 38.5), (118.5, -0.9, 38.5), (118.4, -3.2, 38.5), (119.1, -3.9, 38.5), (118.9, -4.9, 38.4),
           (119.1, -6.9, 37.4), (119.3, -9.1, 37.0), (119.5, -9.9, 37.0), (124.0, -9.9, 35.7)],
    3051: [(124.0, -9.9, 35.7), (126.5, -9.9, 35.5), (126.9, -8.3, 35.5), (127.3, -5.9, 35.5)],
    # (the hall of pillars, the ramp hall past door 240, two stairs down round the shaft, and the lowest floor's first
    # door, 241)
    3054: [(127.3, -5.9, 35.5), (128.9, -5.3, 35.5), (129.9, -3.9, 35.5), (133.7, -3.5, 35.5), (136.1, -3.3, 35.5),
           (137.5, -1.5, 35.5), (143.7, -0.1, 35.5), (147.1, 0.1, 35.5), (149.1, 0.1, 35.5)],
    3058: [(147.1, 0.1, 35.5), (149.1, 0.1, 35.5), (151.1, 0.5, 35.5), (157.9, 0.1, 34.0), *UPPER_STAIR[:3]],
    3059: [*UPPER_STAIR[1:], LOWER_STAIR[1]],
    3062: [*LOWER_STAIR, LOWER_HALL[1]],
    3064: [*LOWER_HALL, (149.9, 0.1, 26.5), (148.1, 0.1, 26.5)],
    3065: [(149.9, 0.1, 26.5), (148.1, 0.1, 26.5), (144.5, 0.1, 26.5), (143.8, -4.5, 26.5), (143.8, -6.3, 26.5)],
    3066: [(144.5, 0.1, 26.5), (143.8, -4.5, 26.5), (143.8, -6.3, 26.5), (141.3, -8.1, 26.5), (138.4, -10.9, 26.5),
           (137.1, -11.9, 26.5)],
    3067: [(141.3, -8.1, 26.5), (138.4, -10.9, 26.5), (137.1, -11.9, 26.5), (134.5, -12.9, 26.5), (131.5, -12.9, 26.5)],
    3069: [(134.5, -12.9, 26.5), (131.5, -12.9, 26.5), (131.5, -5.5, 26.5), (130.9, -4.9, 26.5)],
    3071: [(131.5, -5.5, 26.5), (130.9, -4.9, 26.5), (130.9, -3.7, 26.5), (131.5, -1.3, 26.5), (130.9, -0.1, 26.5),
           (127.1, -0.1, 26.5)],
    "halls6": [(130.9, -0.1, 26.5), (127.1, -0.1, 26.5), (123.1, 0.1, 26.5), (120.5, 2.7, 26.85), (120.7, 4.8, 27.95),
               (122.5, 6.4, 28.0), (122.6, 8.5, 28.0)],
    3074: [(122.5, 6.4, 28.0), (122.6, 8.5, 28.0), (116.1, 9.1, 26.5), (115.0, 8.6, 26.5), (115.0, 6.2, 26.5),
           (115.1, 0.0, 26.5)],
    "board6": [(115.0, 6.2, 26.5), (115.1, 0.0, 26.5), HALL],
    "siege6": [LANDING, (11.5, 137.5, 53.9), RIM],
    3121: [RIM, (11.5, 137.5, 53.9), LANDING, (3.6, 139.6, 53.9), (0.0, 138.4, 53.9)],
    "ride6": [*AROUND_RAIL, LIFT],
}
WAYS = {goal: lowered(way) for goal, way in WORLD_WAYS.items()}
# (from the south door, the same turned over; and out of the ramp hall's side passages, see COVER, whose doorways are
# less than 0.8 wide)
LEADS = {3074: [([(x, -y, z) for x, y, z in WAYS[3074][:-1]], len(WAYS[3074]) - 1)],
         3054: [(lowered([(x, side * y, 35.5) for x, y in ((135.5, 6.6), (135.5, 5.2), (135.5, 4.0), (136.1, 3.3))]), 5)
                for side in (-1, 1)]}
# from the lower room's plateau up to the ring round it, 2.3 over its floor, by the ramps beside the two
# controls, to an enemy there
RING = [(144.5, 6.4, 42.0), (141.4, 6.2, 42.3), (140.1, 7.5, 42.3), (138.9, 8.3, 42.3), (133.5, 8.3, 42.3),
        (132.5, 7.5, 42.3), (131.5, 6.1, 42.3), (129.1, 7.0, 42.3), (124.5, 6.5, 42.3), (121.0, 6.3, 42.3),
        (120.7, 4.0, 42.3), (120.5, 0.2, 42.3)]
TO_RING = [(130.3, 0.3, 40.2), (136.0, 0.3, 40.8), (142.1, 0.3, 40.8), (147.5, 5.0, 40.8), PANEL]
HUNTS = [lowered((x, y * side, z) for x, y, z in TO_RING + RING) for side in (1, -1)]
# the level's weapons, as the third level's: beside the lift's top, in the room at its foot, and on the floors under it.
# A number in ARMS_UNDER replaces the default of weapons.py here, even a higher one, for weapons that hold a charge of 100.
ARMS_TOP = (weapon_way(LIFT_SIDE, (127.37, 2.2, 64.5), box=(120.0, 131.0, -4.5, 4.6)),)
ARMS_ROOM = (weapon_way((131.9, -3.7, 40.0), (143.16, -5.89, 40.0), box=(126.0, 146.0, -9.0, -3.4)),
             weapon_way((130.0, 0.1, 40.07), (132.0, 0.1, 40.8), (132.91, 0.93, 40.98),
                        box=(126.0, 150.0, -3.0, 3.0)))
# once the machine is gone from the middle of that room, to the second one also from the floor on both sides. (One of its
# kind at the middle's other end is not there any more then.) A life there is won or lost by the rounds
ARMS_ARENA = (*ARMS_ROOM,
              weapon_way((140.5, -6.3, 40.0), (139.3, -3.1, 40.25), (137.5, -1.1, 40.8), (132.91, 0.93, 40.98),
                         box=(130.0, 147.0, -9.0, -3.0)),
              weapon_way((140.5, 6.3, 40.0), (138.5, 5.1, 40.0), (138.3, 2.1, 40.75), (137.1, 0.9, 40.8),
                         (132.91, 0.93, 40.98), box=(130.0, 147.0, 3.0, 9.0)))
ARMS_HALL = (weapon_way((129.7, -1.1, 35.5), (130.5, 3.1, 35.5), (129.5, 5.3, 35.5), (128.54, 5.69, 35.5),
                        box=(127.0, 135.0, -5.0, 6.5)),
             weapon_way((143.7, -0.1, 35.5), (144.7, 2.9, 35.5), (145.35, 3.58, 35.5), box=(137.0, 147.6, -2.0, 4.0)),
             # (out of the side passages, COVER: only to the west one, for the enemies stand before the other)
             weapon_way((135.5, -4.6, 35.5), (135.5, -4.0, 35.5), (134.8, -1.0, 35.5), (133.7, 2.9, 35.5), (131.3, 3.5, 35.5),
                        (128.54, 5.69, 35.5), box=(135.0, 137.0, -11.0, -3.9)),
             weapon_way((135.5, 4.6, 35.5), (135.3, 3.7, 35.5), (131.3, 3.5, 35.5), (128.54, 5.69, 35.5),
                        box=(135.0, 137.0, 3.9, 11.0)))
ARMS = {"lift6": ARMS_TOP, "west6": ARMS_TOP, 3025: ARMS_ROOM, "panel6": ARMS_ROOM, "arena6": ARMS_ARENA,
        3054: ARMS_HALL,
        3058: (weapon_way((157.9, 0.1, 34.0), (158.1, 0.9, 34.0), (159.66, 2.31, 34.0),
                          box=(155.0, 160.0, -2.0, 8.0)),),
        3064: (weapon_way((155.5, 2.7, 26.5), (153.69, 2.17, 26.5), box=(149.0, 160.0, -3.0, 4.0)),),
        3067: (weapon_way((131.5, -12.9, 26.5), (128.38, -13.0, 26.5), box=(127.0, 138.0, -16.0, -11.0)),),
        3069: (weapon_way((131.5, -6.9, 26.5), (131.97, -5.34, 26.5), box=(128.0, 133.0, -9.0, 3.0)),)}
ARMS_UNDER = {3054: 110, 3058: 110, 3064: 110, 3067: 110, 3069: 110, "lift6": 110, "west6": 110, 3025: 40,
              "panel6": 40, "arena6": 40}
# (with nothing left to fire past everybody but one beside the unit, and to a weapon under fire too)
RUN_DRY = ("arena6", 3054)
# places out of the enemies' sight, as the third level's: the passage east of the lift's top, for those that come up by
# the lift; and the side passages before the ramp hall's west door, where the game may make its checkpoint in view of seven
COVER_LIFT = ((tuple(lowered([(130.3, 1.1, 64.5), (132.3, 0.2, 64.5)])), (125.0, 133.0, -2.6, 2.6)),)
COVER = {3014: COVER_LIFT, "lift6": COVER_LIFT,
         3054: tuple((tuple(lowered([(136.1, side * 3.3, 35.5), (135.5, side * 4.6, 35.5), (135.5, side * 6.6, 35.5)])),
                      (133.0, 140.0, min(0.0, side * 5.0), max(0.0, side * 5.0))) for side in (-1, 1))}
# the open middle of the lower room, where the unit goes to enemies that may not have seen it: one blow of a strong one
# ends a unit with a full shield, so those are fired at from afar
AMBUSH = {"arena6": (130.0, 149.0, -6.2, 6.2, 39.0, 39.6)}
# two in the last room whom nothing from the front harms: the way out goes by them
ARMOURED = dict.fromkeys(("halls6", 3074, "board6"), (100,))
FOR_BOTH = (3005, 3006)
# Run across the landing to volume 121 without fighting or retreating. The pair is as in the third level's DASH: the
# height is so low that no enemy is fought, and a shield of 0.0 rules out a retreat.
# The final flight starts once global 27 is set.
DASH = dict.fromkeys(("fly6", "siege6", 3121), (-99.0, 0.0))


class Level6:
    """The sixth level's waits, a method for each; its flight is in flying.py."""

    def opening6(self, seconds, tick, count, pos, last):
        """Return a reason to start level 6, or None while its two opening scenes last.
        Play begins once the unit is near PLAY_START and the tick is at least 10. Until the unit is there, press
        the A button through the scenes if skipping is enabled."""
        if count != VOLUMES or pos is None or tick is None:
            return None
        if flat(pos, PLAY_START) < 1.5:
            return "after the fifth" if tick >= 10 else None
        if self.o["skip"] and tick >= 60:
            self.press_through(seconds, tick, "sixth level's opening scenes")
        return None

    def goal6(self, seconds, tick, reads, pos, fw, goal):
        """Handle a named wait. Return True if this method handles the goal, even while the wait continues."""
        wait = {"door6": self.before_lock, "lock6": self.in_lock, "lift6": self.before_lift, "west6": self.west_of_lift,
                "ride6": self.on_lift,
                "panel6": self.at_machine, "arena6": self.in_arena, "halls6": self.at_gallery,
                "board6": self.at_vehicles,
                "fly6": self.after_flight, "siege6": self.on_landing}.get(goal)
        if wait:
            wait(seconds, tick, pos, fw)
        return wait is not None

    def stand_in_tower(self, goal, place, seconds, tick, pos, fw, near=1.0, floor=None):
        """stand_at for a place with the world's heights."""
        self.stand_at(goal, lowered((place,))[0], seconds, tick, pos, fw, near, floor)

    def press_control(self, tick, pos, what, again):
        """Stop the unit and press the action button at a control.
        Allow at least again ticks between presses unless the game clock moves back."""
        s = self.s
        if 0 <= tick - s.get("pressed6", -1000) < again:
            return
        s["pressed6"] = tick
        s.pop("pending", None)
        self.log("t%d %s: the action button, from %s" % (tick, what, self.where(pos)))
        self.send(["+0 stick left 0 0", "+0 press x-button 30t"])

    def before_lock(self, seconds, tick, pos, fw):
        if (self.device(228) or 0.0) >= 0.9 or self.s.get("vitality") and self.frame(pos)[0] > 98.4:
            self.passed(seconds, tick, pos, "the lock's door is open (device 228)")
        else:
            self.stand_in_tower("door6", DOOR, seconds, tick, pos, fw)

    def in_lock(self, seconds, tick, pos, fw):
        structure = (self.s.get("told") or {}).get("structure")
        if structure == 3 and ((self.device(229) or 0.0) >= 0.9 or self.frame(pos)[0] > 103.6):
            self.passed(seconds, tick, pos, "the door beyond the lock is open (device 229), structure 3")
        else:
            self.stand_in_tower("lock6", LOCK, seconds, tick, pos, fw)

    def before_lift(self, seconds, tick, pos, fw):
        """Wait until the lift is up and at least 200 ticks pass since the previous goal.
        Wait 60 ticks from the first check. Restart that wait whenever the lift reads low or cannot be read.
        Device 222 reads 0 at the top and 1 at the bottom."""
        s, lift = self.s, self.device(222)
        if lift is None or lift > 0.02 or (s.get("lift_low") or tick + 1) > tick:
            s["lift_low"] = tick
        if tick - s["lift_low"] >= 60 and tick - self.passed_at() >= 200:
            self.passed(seconds, tick, pos, "the lift is up (device 222)")
        else:
            self.stand_in_tower("lift6", LIFT_SIDE, seconds, tick, pos, fw)

    def west_of_lift(self, seconds, tick, pos, fw):
        """Guide the unit to the west side of the lift before it boards.
        This needs a separate goal because the lift's center is the nearest waypoint from the other sides,
        where a rail and a gap block the approach."""
        if flat(pos, LIFT_WEST) <= 0.7:
            self.passed(seconds, tick, pos, "west of the lift")
        else:
            self.stand_in_tower("west6", LIFT_WEST, seconds, tick, pos, fw, 0.7)

    def on_lift(self, seconds, tick, pos, fw):
        """Guide the unit onto the lift and use its control to descend.
        The unit must face the control to use it. The ride ends below world height 44."""
        if self.frame(pos)[2] + START[2] < 44.0:
            self.passed(seconds, tick, pos, "the lift is down")
        elif flat(pos, LIFT) > 0.45:
            self.stand_in_tower("ride6", LIFT, seconds, tick, pos, fw, 0.4)
        elif not self.look_to(LIFT_CONTROL, pos, fw, tick, 15.0) and ((self.device(222) or 0.0) <= 0.02 or
                                                                      self.s.get("pressed6", 0) > tick):
            self.press_control(tick, pos, "the lift's control", 90)

    def at_machine(self, seconds, tick, pos, fw):
        """Use the control that moves the great machine. The later waves do not come without it."""
        if (self.device(242) or 0.0) > 0.02:
            self.passed(seconds, tick, pos, "the great machine has left its place (device 242)")
        elif flat(pos, PANEL) > 0.4:
            self.stand_in_tower("panel6", PANEL, seconds, tick, pos, fw, 0.4)
        elif not self.look_to(CONTROL, pos, fw, tick, 8.0):
            self.press_control(tick, pos, "the great machine's control", 120)

    def in_arena(self, seconds, tick, pos, fw):
        """Hunt when healed until script 313 opens the door at the west end of the lower room.
        Use the control if the great machine is still in place. Once it moves, the remaining waves
        come on their own. Some take minutes to arrive."""
        if (self.device(238) or 0.0) >= 0.9:
            self.passed(seconds, tick, pos, "the door under the lift is open (device 238): the room is won")
        elif self.device(242) is not None and self.device(242) <= 0.02:
            self.at_machine(seconds, tick, pos, fw)
        elif not self.hunt_when_healed(seconds, tick, pos, fw, 30.0):
            self.rest(fw, tick)

    def at_gallery(self, seconds, tick, pos, fw):
        """Tries the north and south gallery doors in turn until it finds the one the script opens.
        Once a door reads open, the unit keeps heading through it."""
        s, here = self.s, self.frame(pos)
        side = s.get("hall6") or (1 if (tick - self.passed_at()) // 1200 % 2 == 0 else -1)
        if abs(here[1]) > 7.8 and here[2] + START[2] > 27.0:
            self.passed(seconds, tick, pos, "through the %s door of the gallery" % (
                "north" if here[1] > 0 else "south"))
            return
        if s.get("hall6") is None and (self.device(221 if side > 0 else 215) or 0.0) >= 0.9:
            s["hall6"] = side
        if "search" in s:
            self.reset_walk()               # (somebody stood in the way: nothing leads up there but that)
        way = [(x, y * side, z) for x, y, z in WAYS["halls6"]]
        x, y, z = way[-1] if s.get("hall6") else way[-2]
        if flat(pos, (x, y)) <= 0.5:
            self.rest(fw, tick)
        elif self.approach("halls6", box_at((x, y, z + START[2]), 0.4), pos, fw, tick, seconds, {"halls6": way}):
            self.reset_walk()

    def at_vehicles(self, seconds, tick, pos, fw):
        """The middle of the last room; the vehicles take it from there (boarding.py)."""
        self.stand_in_tower("board6", HALL, seconds, tick, pos, fw)

    def after_flight(self, seconds, tick, pos, fw):
        """Check where the unit is on foot while the flight is still the goal.
        Complete the goal on the landing. Back in the last room, return to the boarding
        goal so the unit can take another vehicle."""
        here = self.frame(pos)
        if abs(here[0]) <= 15.0 and 129.0 <= here[1] <= 143.0:
            self.passed(seconds, tick, pos, "on the landing")
        elif here[0] > 110.0:
            self.log("t%d on foot in the last room again: to a vehicle" % tick)
            self.s["goal"] = self.goals.index("board6")
            self.reset_walk()

    def on_landing(self, seconds, tick, pos, fw):
        """Wait in cover at the rim until global 27 is set. The enemies can stay alive."""
        if self.script_global(27):
            self.passed(seconds, tick, pos, "global 27: the landing is won")
        else:
            self.stand_in_tower("siege6", RIM, seconds, tick, pos, fw, 0.8)
