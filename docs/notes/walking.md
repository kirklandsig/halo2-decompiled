# Walking and jumping

For a character controlled by the game, `actor_update_biped_movement` makes two
decisions. Has the actor reached the next point on its path? Is it facing the right
way to walk?
When following a valid path, the actor initially counts a point as reached if its horizontal
distance is below the arrival radius. The radius has a minimum of 0.05 units and defaults
to 0.2 without movement settings. On a vertical climb, `actor_update_vertical_movement`
checks the distance to the point in three dimensions and whether the exit is within
reach of the climbing animation.

An order can fix the walking axis to forward, backward, right or left. Otherwise the actor
can use its aim to choose an axis. Before walking it checks that the dot product of its
forward direction and the desired facing exceeds the facing threshold.

A retreat sets `should_weave`. On the way to the next point the actor changes sides
every half period. This needs a positive period
and angle, a known sector (a patch of walkable ground) and more than 0.8 units to
the point. The angle narrows
below 1.6 units. The actor tests the new direction for 0.5 units through the path sectors.
An obstruction resets the weave timer and leaves the direction unchanged.

Inside the estimated stopping distance the actor cuts its throttle to zero unless it can
pass through the point. Only one that moves backward faster than 2.5 units per second slows
down by degrees. A half throttle order overrides braking. The actor then applies any
positive maximum throttle limit from its movement settings.

Entering the destination sector counts as reaching a jump or perch point. Otherwise a
moving actor must face the jump with a horizontal dot product above 0.95. A stationary
actor can launch from a perch.

On a jump to a perch (step type 6, `_pathfinding_link_perch_jump`), a grounded actor
probes the landing site once it
has planned a jump. If the probe finds ground, the actor saves the path point and the
ground normal for up to four seconds. Accepting the perch pose ends that interval early.

A moving actor can try an obstacle jump when its animation allows a new action. For
action 1 (`_obstacle_jump`), the object's center must be ahead and closer than the
object's bounding radius plus twice the actor's radius. The actor measures the distance
ahead along the travel direction. If its forward direction has a dot product above 0.99
with that direction, it aims to land twice that far ahead. Otherwise it stops to turn.

For action 4 (`_obstacle_leap`), the actor needs an allowed leap marker on the object.
Of the first 32 markers collected, it chooses the upright one whose origin is nearest
the actor. It projects the actor's position onto the span along the marker's up axis.
The same distance limit applies to the resulting target. Both actions require a nonzero
distance.

An actor in the air or in a vehicle clears `has_jump_velocity` and skips the pending jump
check. An uninterruptible animation blocks the jump for this update. If the pending jump
calls for preparation, the actor sends request `0x30` (`_unit_request_prepare_jump`).
On success the biped tries to take off when the animation ends. If preparation fails or
is unnecessary, the actor requests a jump immediately.

Either way, a jump with a direction sets `has_jump_velocity` and saves the direction
and both launch speeds. At takeoff, `actor_apply_jump_velocity` uses them to replace
the velocity on foot, then clears the flag.

[actor_path_maneuvers.cpp](../../src/ai/movement/actor_path_maneuvers.cpp) · [actor_biped_steering.cpp](../../src/ai/movement/actor_biped_steering.cpp)
