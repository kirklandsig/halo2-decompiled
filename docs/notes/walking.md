# Walking and jumping

`actor_update_biped_movement` separates reaching a point from facing the right way to walk.
Except on vertical climbs, the arrival test starts with horizontal distance. An order can fix
the movement axis. The actor compares the cosine between its forward axis and the desired facing
with a threshold before walking.

Weaving swings the direction from side to side and tests the route through the sectors. Near the
goal the actor brakes unless it intends to pass through. Half throttle takes precedence over
braking.

Entering the destination sector can satisfy a jump point. For an obstacle of type 1 the actor
looks ahead twice the distance to the centre projected along the path. A leap marker can supply
the destination. A pending jump waits for an uninterruptible animation to finish. Request `0x30`
prepares the jump when needed. Type 6 ends on a perch and records the ground normal and position
for four seconds.

[actor_biped_steering.cpp](../../src/actor_biped_steering.cpp)
