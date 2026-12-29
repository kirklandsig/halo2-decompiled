"""port/winplay/player/common.py: the numbers the parts of the player go by."""

GAME_TICKS_PER_SECOND = 30

# ---- the game's memory, by the port's own source

OBJECT_VITALITY = 0xe4          # four floats of an object: the most of its body and its shield, then both as they are
OBJECT_TEAM = 0x138             # a unit's team
OBJECT_PARENT = 0x14            # the parent object's handle (-1 means no parent, even for a stowed item)
OBJECT_MACHINE = 7              # an object header's type for a machine (a door, a lift)
DEVICE_TYPE = 8                 # an object header's type for a control
OBJECT_WEAPON_TYPES = (2,)      # and for a weapon
MACHINE_AT = {"definition": 0x0, "centre": 0x30, "radius": 0x3c, "forward": 0x70, "open": 0x140, "flags": 0x1cc}
# Three watch specs (memory.py explains their form). The first gives the handle of the player's unit.
# The offset for TEAMS_AT_PEACE is TEAMS_AT_PEACE_AT and 2 bytes more for each team before it.
PLAYER_UNIT_HANDLE = "g_player_records->0x44->0x2c:i32"
VOLUME_COUNT_SPEC = "g_scenario->0x108:i32"         # the level's trigger volumes; the count tells the levels apart
TEAMS_AT_PEACE = "g_game_allegiance_globals->0x%x:u16"  # the teams at peace with one, a bit each
TEAMS_AT_PEACE_AT, TEAMS = 0xc4, 16
TRIGGER_HELD = 0                # automatic fire while held. The harness uses separate pulls for other known behaviors.

# ---- the level's scripts, by the numbers of their functions

LEVEL_VOLUME_TESTS = (32, 33, 34)       # those that test one object, any or every object of a list in a trigger volume
LEVEL_SLEEP_UNTIL = 21                  # a thread waits on a condition while this one is among its frames
LEVEL_GO_ON = (510,)                    # the index of the level's current structure: no stand changes it, the player has to go on
LEVEL_LIVING = (326, 328)               # a count of a squad's living, and a group's vitality: the player has to fight

# ---- the pushes of the sticks

DEVICE_FLAG = 1                 # the first level's flag that its place test measures from
DEVICE_TURN_READS = 6           # the most reads of a turn, and of a tilt
DEVICE_PRESS_READS = 4          # reads a button is held
STICK_DEAD = 0.275              # where a stick's dead zone ends
PUSH_LOST = 20.0                # seconds before assuming a push has ended or using the latest view when no fresh one comes
BESIDE = 0.3                    # nearer than this (flat) a bearing means nothing: no turn or tilt
# the sides of the steps aside, one for each two blocked walks (1: right): farther each way in turn
ASIDE_SIDES = (1, 1, 1, -1, -1, -1, -1, -1, -1, 1, 1, 1, 1, 1, 1, 1, 1, 1)
ASIDE_READS = 6
LEVEL_SEARCH_READS = 12         # the usual limit on reads of a walk push in the later levels
# no push of the aim is shorter than so many seconds, nor than so many of the game's frames: the game holds the stick for the
# whole of a frame, so a push for less than that turns the view too far, and the next one back again
LOOK_LEAST, LOOK_LEAST_FRAMES = 0.1, 3
# In Fight.turn_at(), a turn of FAST degrees or more has the look stick right over. Until its speed is learned,
# its initial rate is taken to be GAIN times the usual rate. The estimate rises after FAST_FIRST reads.
LEVEL_TURN_FAST, LEVEL_TURN_GAIN = 40.0, 2.0

# ---- the volumes and the ways to them

REVERT_BACK = 50                # the game time so many ticks below its highest: the level was set back
LEVEL_BACK_SAME = 200           # two set backs to game times this near went to the same checkpoint
VOLUME_PLAYER = 166             # the player's unit's object index
VOLUME_NONE = 0xffff            # "none", for a volume's object (it stands in the world), a structure or a volume
VOLUME_SETTLED = 5.0            # out of the box so long after the last push: the level carried the player
LEVEL_CELL = 1.0                # the width of the search's cells; 0: no search (--level-cell)
LEVEL_FINE_REACH = 4.5          # the finer grid has the cells this near the box's footprint (flat)
WAY_AT, WAY_HIGH = 0.35, 0.6    # usual horizontal reach and allowed height below a waypoint. WAY_OVER applies above.
WAY_JOIN = 4.0                  # and joined from this far
WAY_ELSE = 20.0                 # a wait whose box is no farther is gone for before one that has been left alone
WAY_JUMP = 2                    # reads the jump button is held
WAY_LEAP_RUN = 1.2              # a leap's run before its jump
WAY_HOPS = ("crouched", "leap")     # the legs that are a jump: tried again from the place before
# Count a push as stuck if the unit moves less than WAY_STILL or WAY_STILL_PART of a free walk.
# Only count pushes whose expected travel exceeds WAY_STILL. Beyond WAY_FAR, try a jump
# at WAY_STUCK consecutive blocked pushes and every other one after that. Near a marked
# edge, blind_jump() allows this only when the goal is high enough above the unit.
WAY_STUCK, WAY_STILL, WAY_STILL_PART, WAY_FAR = 2, 0.12, 0.15, 0.5
STUCK_DROP = 2.0                # a unit this far below its way has fallen off it
# On the stretches of an "edges" line, floor is known only within FOOTING of the unit's own track or of the way.
# Before the unit backs away in a fight, it checks for floor FOOTING_BACK behind it.
FOOTING, FOOTING_BACK = 0.7, 1.0
# A "dash" way can keep the stick over between pushes. DASH_HOLD counts seconds from judging the last dash push.
# Each dash push lasts at most DASH_READS reads.
DASH_READS, DASH_HOLD = 14, 1.0
THING_LEAST, THING_MOST, THING_ROUND, THINGS_KEPT = 0.2, 4.0, 0.2, 24   # loose things on a way: their size, the room kept round one
# A shut door resets the stuck timer (progress.py) if other units are there or a script waits on a living count
# or average vitality. The last sighting must be within DOOR_KEPT seconds and the first within DOOR_KEPT_MOST.
DOOR_KEPT, DOOR_KEPT_MOST = 45.0, 900.0
PLAN_WAIT = 90.0                # seconds a planner's answer is waited for (the first one reads the level's mesh)
PLAN_HUNTS = 2                  # the ways asked for to one enemy before waiting to try again

# ---- the player's unit and the others

LEVEL_VITALS_EVERY = 1.0        # seconds between two reads of the units
LEVEL_SHIELD_LOW, LEVEL_SHIELD_FULL = 0.45, 0.95
LEVEL_RETREAT_MOST = 40.0       # seconds a unit stands for its shield at most
LEVEL_TRACK_GAP = 6.0           # two places of the unit's track this far apart were not walked between
# Read units every MOVER_EVERY seconds when a vehicle within MOVER_FAR moves at least MOVER_FAST.
# Ignore vehicles more than MOVER_HIGH above or below the unit when deciding whether to dodge.
MOVER_EVERY, MOVER_FAR, MOVER_FAST, MOVER_HIGH = 0.25, 30.0, 3.0, 2.0
MOVER_WARY, WARY_READS = 16.0, 8    # on a run, a fast vehicle this near shortens pushes without jumps
                                    # the unit steps aside only between pushes
STAND_FAR, STAND_NOBODY, STAND_FARTHER = 60.0, 150.0, 3.0   # After STAND_FAR seconds without finding an enemy,
                                                            # multiply the search distance and route length limits by
                                                            # STAND_FARTHER. After STAND_NOBODY seconds, return to the checkpoint.

# ---- the fight

LEVEL_FIGHT_NEAR, LEVEL_FIGHT_RANGE = 4.0, 6.5  # an enemy this near begins a fight; one this near when the unit was hit
LEVEL_FIGHT_CLOSE = 3.0         # nearer than this an enemy in sight ends the hunt's walk toward it
LEVEL_FIGHT_AIM = 6.0           # degrees off: the view is on an enemy
LEVEL_FIGHT_LEAST = 0.005       # ignore weaker enemies unless marked for finishing at a door
LEVEL_FIGHT_SHIELD = 0.3        # an enemy with so much shield can kill with one stroke: it is kept away from
LEVEL_THROW_FAR = 7.5           # range limit for the grenade test and return fire. Fight targets must also be in range.
LEVEL_PULL_ROUNDS, LEVEL_PULL_TICKS, LEVEL_PULL_EVERY = 40, 4, 13   # With an unknown trigger, use separate pulls
                                                                    # if the largest load seen is 1 to ROUNDS.
                                                                    # Hold for TICKS. EVERY is the usual interval
                                                                    # between pulls in game ticks.
LEVEL_HUNT_AFTER = 20.0         # seconds of a stand for a squad's end before its enemies are walked to
LEVEL_HUNT_MOVED = 0.15         # a push that moved the unit less than this was blocked

# ---- weapons and switches

LEVEL_ARMS_AT, LEVEL_ARMS_HOLD = 0.4, 10    # a weapon that lies this near is taken, the button held so many reads
LEVEL_ARMS_PUSHES = 8           # pushes toward one weapon at most
LEVEL_ARMS_SWAP = 4.0           # seconds between two changes of the weapon in hand
USE_AT, USE_PITCH = 0.7, 12.0   # a switch is stepped up to until this near, and the view tilted to it this near
USE_HOLD, USE_WAIT = 10, 5.0    # the button held for so many reads, and what comes of it waited for so long
BLADE_MARK_RADIUS = 1.5         # Match weapons to marked places within this distance.
                                # A blade kind must match two places, or one if only one is marked.
