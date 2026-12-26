# Walking and jumping

`actor_update_biped_movement` separates reaching a point from facing the right way to walk.
Except on vertical climbs, the arrival test starts with horizontal distance. An order can fix
the movement axis. The actor compares the cosine between its forward axis and the desired facing
with a threshold before walking.

Weaving swings the direction from side to side and tests the route through the sectors. Near the
goal the actor brakes unless it intends to pass through. Half throttle takes precedence over
braking.

Entering the destination sector can satisfy a jump point. For obstacle action 1
(`_obstacle_jump`), the actor measures how far ahead the nearby object's centre lies
along the path. It aims to land twice that far ahead. For action 4 (`_obstacle_leap`),
a leap marker can supply the destination.

On path step 6 (`_path_step_perch`), a grounded actor probes the landing site once it
has planned a jump. If the probe finds ground, the actor saves the perch position and
normal for up to four seconds.

An actor in the air or in a vehicle clears `has_jump_velocity` and skips the pending jump
check. A pending jump waits for an uninterruptible animation to finish. Request `0x30`
prepares the jump when needed.

[actor_path_maneuvers.cpp](../../src/actor_path_maneuvers.cpp) · [actor_biped_steering.cpp](../../src/actor_biped_steering.cpp)
