# Wheels and hover points

`vehicle_compute_ground_forces` adds lift from hover points and support and friction from
contacts. Banking changes how far the hover points reach on opposite sides. The noise
rate depends on the integer quotient `(i + 1) / point_count`. Only the last hover point
gets the higher rate because its quotient is 1. All earlier quotients are 0.

For a wheel the projection of its forward axis onto the ground gives the rolling direction.
Subtracting the rolling velocity from the wheel's tangential velocity relative to the
ground gives slip. Braking or locking uses the full tangential velocity
for friction. Only braking selects the brake friction and sliding speed settings. The impact
effect still uses slip. Each contact has its own impact, but contacts with the same pair of
materials can share a sound.

The cross product of a contact's offset and force gives its torque. Only powered contacts
touching the ground affect engine load torque. Forward friction reduces it and backward
friction increases it. A loose body underneath can receive a push.

The function returns true if the parking brake can hold. The vehicle needs at least one
contact. More than half the intact contacts must grip, and none may be on a moving
surface. The vertical component of the vehicle's up axis must exceed `slope_none`.

[vehicle_ground_forces.cpp](../../src/vehicle_ground_forces.cpp) · [vehicle_physics_setup.cpp](../../src/vehicle_physics_setup.cpp)
