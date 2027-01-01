"""Define the goals and actions for campaign levels 8 through 15.
Start with LEVELS, keyed by the number of trigger volumes in each level. Follow "goals" in order.
Look up each named wait in "waits". LaterPlay.one_step runs its current step.
The planner in port/play/planner/floors.py finds routes while the game runs.

"friends": the teams the player does not fight there. "goals": a number is a trigger volume, the level's own
number and its thousand (5000 for the eighth level, 6000 for the ninth and so on). A name marks the level's end
or a wait told in its "waits":
  ("wait", condition...)            stand, or go to the enemies that are left, until one of the conditions holds
  ("hold", condition...)            hold position on a moving ship or carrier
                                    On a car with a middle line, step back toward it if more than 0.5 away.
  ("use", target, condition...)     at the control, press the action button for 30 ticks at a time
                                    Give (x, y, z) with a floating-point x for a fixed position.
                                    An integer first item makes the target a list of script object numbers.
                                    The driver uses the nearest control at its current position.
                                    An optional (x, y) before the conditions gives the offset from the
                                    control's center to the side from which to use it.
  ("stand", (x, y, z), condition...)  go there and wait there, or pursue enemies within 25 of the unit
  ("keep", (x, y, z), condition...)   the same without going to anybody: for a place that is safer than any other near
  ("aboard", (n, r), condition...)  keep r from the middle of the object n, which moves, away from the enemies
  ("fall", (x, y, z), condition...)   approach the target, then walk straight toward it even over an edge
                                      The approach radius is 3 unless a fourth number sets it.
                                      Use the planner while the horizontal distance exceeds that radius
                                      by more than 0.4 or the height difference exceeds 1.5.
  ("leap", (x, y, z), (x, y, z), condition...)  jump to the first place from the second
  ("spring", (x, y, z), (x, y, z), (x, y, z), condition...)  the same with a run-up from the second place, off the
                                    edge at the third
  ("board", (n, ...), condition...)   board a vehicle whose crew belongs to one of the listed enemy squads
  ("take", (n, ...), condition...)    approach the last readable vehicle in the list and accept an offered seat 0
  ("fly", ((x, y, z), ...), condition...)  in it along these places, and to and fro at their end
  ("land", ((x, y, z), ...), condition...)  along these, down at the last one and out of it

The first condition that holds ends the step. In "above", "lost" and "at", the unit stands once its height
has changed by less than 0.02 between successive samples for at least 10 ticks (Conditions.stands).

  ("global", n)  the level's global n is set          ("clear", n)  it is 0
  ("device", n, least)  the device with script object n is at least so far; ("device", n, least, most) between the two
  ("structure", n)  the level has gone over to it     ("runs", n)  script n is running
  ("ended", n)  this condition sees script n running on an earlier tick and sees it stopped now
  ("ticks", n)  so many since this step began
  ("checkpoint",)  the game has made one since this step began
  ("below", z)  the unit is lower than that; ("below", z, (x, y, ..), r) and within r of that place, seen from above
  ("again", n)  restart the wait if device n reads 0.02 or less and more than 30 ticks have passed since the step began
  ("above", z)  the unit stands higher than that      ("lost", z)  it stands at or below that height: start again
  ("presses", n)  the control record shows at least n presses and the last press is over 45 ticks ago
                  The record must have an update since this step began.
                  Use this when nothing else shows whether the control responds.
  ("inside", n)  the unit is in the level's volume n
  ("near", (x, y, z), r)  the horizontal distance is less than r and the height differs by less than 1.5
  ("at", z)      the unit stands at a height less than 0.5 from z
  ("seated",)    the unit is in seat 0
  ("afoot",)     the unit is out of the vehicle and more than 30 ticks have passed since the step began
  ("dropped",)   the same test as "afoot", but the wait starts again at its first step

"carried": from where to where a column carries whoever stands in it, by structure. "at once": volume goals with
no dwell outside a scene. "middle": the line a car goes along, by the goal that is a stand on it: which of x and y
stays, and at what; a fight steps only back toward it. "machines": by structure, the script objects that are floors too
though the structure's own do not have them. The planner uses fixed positions even for moving machines.
A number alone is one where it was placed, (number, (x, y, z)) one that far from there.
Each entry in "switches" gives the trigger volume, the structure the unit leaves and the structure it enters.
"both" lists the goals for volumes where a script waits for every player to be inside.
"cover": by goal, places out of sight for a unit with a low shield, each with the way there and the area it starts in, as
the third level's COVER.
"near" lists the trigger volumes that bound the planner's grid for each structure.
"open" lists machine indices for doors the planner treats as passable.
"jump" sets the maximum ledge height the planner allows for a crouched jump."""


def plug(control, device, hole):
    """Return the steps to release a piston, wait for it to descend and follow it down the shaft in level 10.
    control is the first of four consecutive control numbers. device tracks the piston and hole gives
    the point to walk toward. Any of the four controls releases the piston, which breaks the plug.
    It stays down while someone is in the shaft. When it rises, it fills the hole again."""
    down = ("below", hole[2] - 2.0, hole, 6.0)      # (elsewhere it has fallen beside the way)
    return (("use", tuple(range(control, control + 4)), ("device", device, 0.5), down),
            ("wait", ("device", device, 0.97), ("ticks", 200), down), ("fall", hole, down, ("again", device)))


def tube(entrance, exit_point, distance):
    """Return the steps to enter a tube at the middle of its mouth and walk straight toward the exit.
    A gap beside the entrance drops the unit outside the tube. distance is the approach radius of the last step. It is
    a little more than the tube's length, so that the unit walks straight on from the mouth without the planner."""
    return (("stand", entrance, ("near", entrance, 1.0)),
            ("fall", (*entrance, 3.0), ("near", entrance, 0.2), ("ticks", 300)),
            ("fall", (*exit_point, distance), ("near", exit_point, 2.5)))


def behind_pillars(lane, z, spots):
    """Cover behind the pillars on both sides of a lane that runs along x, for enemies that come from greater x.
    LANE is its middle, Z its height and SPOTS are (x, y) behind each pillar. The way goes along the lane."""
    return tuple((((x, lane, z), (x, y, z)), (x, x + 12.0, lane - 1.0, lane + 1.0, z - 0.6, z + 2.5)) for x, y in spots)


# the bridge of the twelfth level's last hall, with a pair of pillars at each x; and behind the last pair from the floor above
BRIDGE = behind_pillars(-172.0, -9.9, [(x, y) for x in (372.3, 377.3, 379.7, 384.9, 387.3) for y in (-173.5, -170.5)]) + tuple(
    (((387.3, -172.0, -9.9), (387.3, y, -9.9)), (391.5, 409.0, -174.4, -169.8, -9.2, -7.0)) for y in (-173.5, -170.5))

# the fourteenth level's platform behind its second carrier, and the bridge that leads on from there
ACROSS = ("inside", 25), ("near", (398.0, -172.0, 99.7), 5.0)

LEVELS = {
    121: {
          "name": "eighth", "thousand": 5000, "friends": (2,),
          "machines": {0: (105,)},
          "goals": (5008, 5014, 5016, "land8", 5021, 5023, 5022, 5024, 5027, "bridge8", 5025, "span8", 5038, 5039, 5040,
                    5041, 5043, 5047, 5048, 5049, 5050, 5051, 5052, 5053, 5075, 5068, 5070, 5071, 5072, 5073, 5087,
                    5089, 5090, 5093, 5095, 5099, 5100, 5000, 5101, 5102, 5105, 5103, 5106, 5108, "guard8", 5110,
                    "over8"),
          "waits": {
            "land8": (("wait", ("runs", 198), ("ticks", 14000)),),
            "bridge8": (("use", (106,), ("device", 105, -1.0, 0.9)),),
            # (the bridge comes down for some 1,200 ticks, and until then there is a gap behind volume 25)
            "span8": (("stand", (-167.0, -265.5, 25.5), ("device", 105, -1.0, 0.01), ("ticks", 2000)),),
            "guard8": (("wait", ("ticks", 1500)),),
        },
          "switches": ((0, 0, 1), (2, 1, 0)),
    },
    112: {
          "name": "ninth", "thousand": 6000, "friends": (2,),
          # (each ship at both ends of its way, with the gangways there)
          "machines": {0: ((86, (-133.70, -133.70, 0.0)), 108, 86, 109),
                       2: (87, (87, (133.70, 133.70, 0.0)), 111, 112)},
          "goals": (6011, 6012, 6013, 6017, 6019, 6018, 6020, 6021, 6022, 6025, "ship9", 6027, "ride9", 6031, 6032,
                    "hall9", "lift9", "down9", 6037, 6038, 6043, 6044, 6045, 6046, 6057, 6058, 6059, 6060,
                    6062, "lift9b", "up9", 6065, "out9", 6068, 6070, 6073, "ship9b", "ride9b", 6080, 6081, 6082, 6089,
                    "board9", "over9"),
          "waits": {
            # (beside the landing, for on it the ship kills; it goes on once the armored pair is beaten)
            "ship9": (("stand", (-6.4, -185.9, 18.6), ("device", 86, 0.7), ("ticks", 20000)),
                      ("stand", (-6.4, -185.9, 18.6), ("near", (-6.4, -185.9, 18.6), 1.2)),
                      ("hold", ("device", 86, 0.999), ("ticks", 4000))),
            "ride9": (("use", (93,), ("device", 86, -1.0, 0.95)), ("aboard", (86, 1.9), ("device", 86, -1.0, 0.01),
                                                                   ("ticks", 9000))),
            # (the lift is away until the waves in its hall are beaten: the next one comes once the last has fallen, or
            # after some 3,400 ticks, so the unit goes after those that stay out of its sight)
            "hall9": (("stand", (153.2, -26.5, 18.6), ("device", 88, -1.0, 0.01), ("ticks", 12000)),),
            # (the lift goes once the control has been used, which takes longer from the hall's far side, and the unit
            # stands on its plate, in from the side away from it)
            "lift9": (("use", (90,), ("ended", 196), ("structure", 3), ("ticks", 900)),
                      ("use", (90,), ("ended", 196), ("structure", 3), ("ticks", 6000)),
                      ("fall", (146.8, -24.4, 19.4, 0.6), ("near", (146.8, -24.4, 19.4), 0.4)),
                      ("fall", (148.7, -24.4, 19.4, 3.0), ("structure", 3))),
            # (and out by the cabin's open end)
            "down9": (("hold", ("device", 88, 0.99)), ("fall", (29.6, -40.3, -52.5, 9.0),
                                                       ("near", (29.6, -40.3, -52.5), 0.5))),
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
          "goals": ("down10a", "down10b", 7002, 7020, "down10c", 7003, 7022, 7023, "down10d", 7004, 7024,
                    "down10e", 7005, "plug10", 7064, "ride10", 7033, "sill10", "down10f", 7035, "down10g", 7007, 7036,
                    7037, 7038, 7039, 7040, "down10h", 7008, 7041, 7043, 7044, 7045, "down10i", 7009, 7051, "safe10", 7052, 7053,
                    7054, 7055, "down10j", "down10k", 7010, "down10l", "down10m", 7012, 7058, 7059, 7013,
                    "last10", "over10"),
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
            # (at the far end the doorway's sill is 1.36 above the landing, a little more than a jump: from the rim
            # round the car, with a stride before it, onto the barrier that stands across, 0.7 wide and its top at 2.70,
            # along that, and from its other end in over the sill, past the doorway's east side)
            "ride10": (("hold", ("device", 423, 0.9), ("device", 440, 0.98), ("ticks", 14000)),
                       # (across: its gate opens once those there are beaten, and some do not come by themselves)
                       ("wait", ("device", 423, 0.9), ("ticks", 9000)),
                       ("wait", ("device", 440, 0.98), ("ticks", 1800)),
                       # (2.0: from the raised car, 3.2, and from the landing, 1.2, a height within a fall's 1.5)
                       ("fall", (-222.9, 149.3, 2.0, 18.0), ("near", (-222.9, 149.3, 1.46), 0.2), ("inside", 33)),
                       ("leap", (-221.9, 147.8, 2.7), (-222.9, 149.3, 1.46), ("ticks", 45)),
                       ("fall", (-221.2, 148.25, 2.7, 3.0), ("lost", 2.0), ("near", (-221.2, 148.25, 2.7), 0.15)),
                       ("fall", (-219.7, 149.35, 2.7, 3.0), ("lost", 2.0), ("near", (-219.7, 149.35, 2.7), 0.2)),
                       ("leap", (-219.9, 153.4, 2.7), (-219.7, 149.35, 2.7), ("inside", 33), ("lost", 2.0))),
            # (over a low plinth that goes from wall to wall, and not beside its pillar, which holds a unit)
            "sill10": (("fall", (-214.8, 149.3, 1.2, 1.5), ("near", (-214.8, 149.3, 1.2), 0.4)),
                       ("leap", (-214.8, 147.0, 1.2), (-214.8, 149.3, 1.2), ("near", (-214.8, 146.8, 1.2), 1.0))),
            # (volume 51 asks for a checkpoint for as long as it takes, and sends another squad into the hall behind it: back
            # to where nobody is left, until the game makes it or 3,600 ticks pass)
            "safe10": (("keep", (-211.2, 65.0, -12.6), ("checkpoint",), ("ticks", 3600)),),
            "last10": (("wait", ("ticks", 6000)),),
        },
          "switches": ((0, 0, 1), (1, 1, 2)),
          "both": (7056, 7064),
          "machines": {0: (392,)},
    },
    79: {
         "name": "eleventh", "thousand": 8000, "friends": (3, 7),
         # (volume 17's scene puts the unit on the car some 40 ticks after it came in; the other two lie under guns far
         # off, and the script that waits for them looks every 5 ticks)
         "at once": (8017, 8042, 8045),
         "middle": {"car11": (1, -39.3)},
         "goals": (8000, 8005, 8030, 8031, 8032, 8033, 8006, 8029, 8066, 8067, 8034, 8035, 8036, 8072, 8016, 8078, 8071,
                   8007, 8012, 8037, 8038, 8039, 8040, 8013, 8075, 8042, 8045, "back11", "cover11", 8043, 8044, 8046,
                   8014, 8017, "car11", "land11", 8015, "over11"),
         "waits": {
            # (guns far off fire at whoever stands in volume 42. After the unit enters volume 45, the script keeps asking
            # for a checkpoint. Any projectile blocks the ordinary safety check (checkpoint_can_save). So the
            # unit goes back into cover and waits there, for 3,600 ticks at most: it can take 2,100)
            "back11": (("fall", (287.96, -36.15, -197.47, 14.0), ("near", (287.96, -36.15, -197.47), 1.0),
                        ("ticks", 900)),),
            "cover11": (("keep", (287.96, -36.15, -197.47), ("checkpoint",), ("ticks", 3600)),),
            # (a scene of the game's own puts the unit on the car, which takes some five minutes over the gap)
            "car11": (("hold", ("global", 72)),),
            # (over its middle and down onto the landing)
            "land11": (("fall", (285.5, -38.0, 791.5, 14.0), ("near", (285.5, -38.0, 791.5), 1.0)),
                       ("fall", (297.0, -37.0, 790.6, 14.0), ("inside", 26), ("inside", 70))),
        },
         "switches": ((0, 0, 1), (1, 1, 0), (2, 1, 2), (3, 2, 1), (4, 2, 3)),
         # (its structures lie up to 1,700 apart: one grid over all of them would not fit into memory)
         "near": {0: (0, 5, 50, 51, 52, 53, 54, 55, 65), 3: (14, 17, 18, 19, 20, 21, 22, 23, 24, 25),
                  4: (15, 26, 27, 28, 70)},
    },
    143: {
          "name": "twelfth", "thousand": 9000, "friends": (2,),
          # (two columns up through the round room's floors in structure 2 and one ascent in structure 5)
          "carried": {2: (((-185.1, -142.6, -88.85), (-184.2, -141.6, -85.85)),
                          ((-186.0, -144.1, -85.85), (-185.2, -143.2, -82.85))),
                      5: (((350.5, -172.0, -9.4), (350.5, -170.5, -7.0)),)},
          "goals": ("first12", 9042, 9011, 9043, 9044, "hole12", 9012, "door12", 9081, 9089,
                    9085, "lift12", 9090, 9056, "room12", "up12", 9141, 9095,
                    9096, 9013, 9101, 9104, 9110, 9105, 9111, 9112, 9113, 9115, 9014, 9015, "tube12", 9116, 9117,
                    "tube12b", 9016, 9108, 9109, 9017, 9077, 9078, 9076, 9073, 9074, 9075, 9018, 9047, "last12",
                    9055, "over12"),
          "waits": {
            # (the first door's scripts wait for the player beside one of two things that stand at its sides)
            "first12": (("stand", (-215.1, -128.2, 21.3), ("global", 35), ("ticks", 3600)),
                        # (a unit that can be hurt is longer about the waves before it)
                        ("stand", (-215.1, -128.2, 21.3), ("device", 328, 0.8))),
            # (a comrade unlocks the lid of a hole once the room is won and the player stands beside; down through it)
            "hole12": (("stand", (-216.2, -77.1, 21.7), ("runs", 242), ("below", 12.0, (-216.2, -77.1), 9.0)),
                       ("fall", (-216.46, -75.8, 21.7, 1.6), ("below", 12.0))),
            "door12": (("stand", (-217.0, -99.8, 8.1), ("device", 373, 0.8)),),
            # (a lid that opens over a shaft, not a floor that goes down)
            "lift12": (("stand", (-179.7, -135.3, 6.2), ("device", 306, 0.98), ("ticks", 1500)),
                       ("fall", (-179.73, -135.27, 6.2, 2.0), ("inside", 90), ("below", 2.0))),
            # (the round room's two halves, in the order the script draws; each is over once its enemies are beaten and
            # the player has left its alcove)
            "room12": (("wait", ("runs", 353), ("runs", 354), ("global", 14), ("global", 15)),
                       ("fall", (-191.2, -136.4, -85.9, 3.0), ("inside", 57), ("global", 14), ("runs", 354),
                        ("ticks", 9000)),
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
            "tube12": tube((114.0, -172.0, -15.6), (158.0, -172.0, -15.6), 46.0),
            "tube12b": tube((206.5, -172.0, -15.6), (250.0, -172.0, -15.65), 44.0),
            # (its last fight is over once one of its two groups has fallen, and after ten minutes in any case (425). The
            # bridge before the room's only doorway lies lower than the sill: nobody inside sees the unit there, and who
            # comes out comes singly)
            "last12": (("keep", (384.5, -172.9, -9.9), ("runs", 271)),),
        },
          "cover": dict.fromkeys((9073, 9074, 9075, 9018, 9047, "last12"), BRIDGE),
          "at once": (9075,),       # (its script sends in the next enemies close by, and the bridge before it has the cover)
          "switches": ((1, 0, 1), (2, 1, 0), (3, 1, 2), (4, 2, 3), (5, 3, 4), (6, 4, 5), (7, 5, 4),
                       (119, 3, 2), (123, 4, 3)),
    },
    75: {
         "name": "thirteenth", "thousand": 10000, "friends": (3,),
         "open": (7, 8, 11, 43, 44),     # (beside each of the others stands one that opens by itself)
         "goals": (10005, 10006, 10007, 10000, 10051, 10012, 10013, 10066, 10016, 10020, 10022, 10003, 10025, 10026,
                   10027, 10033, 10034, 10048, 10045, 10046, 10068, 10035, "over13"),
         "waits": {},
         "switches": ((0, 0, 1), (1, 1, 0), (2, 1, 0), (3, 0, 1)),
    },
    74: {
         "name": "fourteenth", "thousand": 11000, "friends": (2,),
         "machines": {1: (144, 146, 147), 2: (158,)},   # (the lift, at the top of its way)
         "goals": (11004, 11005, 11006, 11010, 11019, 11014, "door14", "ring14a", "ring14b", 11027, 11028,
                   11029, 11036, 11001, 11037, 11038, 11041, 11043, 11046, "lift14", 11050, 11051, 11052, "shaft14",
                   11054, 11058, 11055, "over14"),
         "waits": {
            # (the door ahead shuts and is then drawn up with its wall: whoever stands under it is crushed)
            "door14": (("stand", (457.6, -172.1, 98.8), ("device", 163, 0.98)),),
            # (two carriers over the deep room, each let go once the unit stands on it; the floors do not have them)
            "ring14a": (("fall", (452.4, -172.1, 99.8, 7.0), ("near", (452.4, -172.1, 99.8), 0.9)),
                        # (over the middle of the platform, a cross with narrow arms)
                        ("fall", (443.7, -172.0, 99.7, 11.0), ("near", (443.7, -172.0, 99.7), 0.5)),
                        ("fall", (443.7, -174.4, 99.7, 11.0), ("inside", 15)),
                        ("hold", ("device", 148, 0.96), ("ticks", 1500))),
            # (a unit that fights as the second one sets off comes over with no look at it in between)
            "ring14b": (("fall", (421.8, -191.6, 99.7, 14.0), ("inside", 17), *ACROSS),
                        ("hold", ("device", 150, 0.96), *ACROSS, ("ticks", 1500)),
                        ("fall", (404.6, -172.0, 99.7, 14.0), *ACROSS)),
            # (the control rides on the lift: from farther off than its foot the game has it still at the top)
            # (or up there already: the game makes a checkpoint on the ride)
            "lift14": (("stand", (401.7, -92.6, 97.9), ("near", (401.7, -92.6, 97.9), 1.0), ("above", 110.0)),
                       ("use", (162,), (0.0, -0.75), ("device", 158, -1.0, 0.995)),
                       ("hold", ("device", 158, -1.0, 0.01), ("ticks", 1800))),
            # (its door waits for the talk after volume 51)
            "shaft14": (("stand", (409.0, -48.6, 112.7), ("device", 161, 0.9)),
                        ("fall", (416.0, -48.8, 112.2, 9.0), ("structure", 4))),
        },
         "switches": ((0, 0, 1), (1, 1, 2), (2, 2, 1), (3, 2, 4)),
         "both": (11048,),
    },
    81: {
         "name": "fifteenth", "thousand": 12000, "friends": (2, 3, 5),
         "jump": 1.1,       # (the ledges of its last hall: elsewhere a way over such a step holds the unit)
         "goals": (12048, 12047, 12049, 12019, 12000, 12017, 12020, 12025, 12027, 12004, 12006, 12033, 12037, 12038,
                   "car15", 12057, 12058, "board15", 12060, 12045, "fly15", 12064, 12039, 12008, "hall15",
                   12055, "last15", "over15"),
         "waits": {
            # (the great car comes past outside, and a scene of the game's own puts the unit on it)
            "car15": (("wait", ("runs", 423), ("ticks", 9000)),),
            # (it goes on only once the three crews that hold it up are beaten)
            "board15": (("board", (60, 61, 62), ("runs", 397)),),
            # (two flying vehicles stand on the platform; the one on a rock is offered only from up there. Volumes 80
            # and 67 lie on the flight, and with a player in 67 the great car goes on to the gate and shoots it open,
            # but not while one is in volume 64 before it: from the air it is waited for)
            "fly15": (("take", (100, 99), ("seated",)),
                      ("fly", ((134.0, -29.0, 16.0), (138.0, -29.0, 16.0), (162.0, -41.0, 20.0), (170.0, -33.0, 20.0),
                               (170.0, -25.0, 20.0), (154.0, 3.0, 20.0), (77.0, 82.0, 26.0), (60.0, 104.0, 30.0)),
                       ("dropped",), ("global", 32)),
                      ("land", ((60.0, 104.0, 30.0), (24.0, 142.0, 27.0), (20.0, 148.0, 23.1)), ("afoot",))),
            # (in volume 69, but on its upper floor: from the one under it the floors know no way up. The hall's far
            # door opens for good once both groups there are beaten, and its script is over then; before that it opens
            # for a comrade who walks by, and shuts again)
            "hall15": (("stand", (-1.2, 167.4, 23.6), ("ended", 350), ("ticks", 9000)),),
            # (the last hall's ledge ends 3.8 before the round floor in its middle, 1.7 lower: a jump with a run-up. The
            # one there falls only after his helpers and his shield, and is gone after)
            "last15": (("spring", (-21.0, 195.0, 21.0), (-11.5, 195.2, 22.7), (-14.5, 195.1, 22.8), ("at", 21.0),
                        ("global", 20)),
                       ("wait", ("global", 20))),
        },
         "switches": ((0, 0, 1), (1, 1, 0), (2, 1, 0), (3, 0, 1), (4, 1, 0), (5, 0, 1), (6, 0, 1), (7, 1, 0),
                      (8, 0, 2), (34, 2, 0), (35, 0, 2)),
    },
}
ALL_GOALS = tuple(g for lv in LEVELS.values() for g in lv["goals"])


def level_of(goal):
    """The level (its count of trigger volumes) that a goal belongs to, or None."""
    return next((n for n, lv in LEVELS.items() if goal in lv["goals"]), None)
