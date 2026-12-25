# Wheels and hover points

`vehicle_compute_ground_forces` adds lift from hover points and support and friction from
contacts. Banking changes how far the hover points reach on opposite sides. The noise
calculation uses integer division. Its quotient is zero except at the last point, where it is
one.

For a wheel the projection of its forward axis onto the ground gives the rolling direction.
Subtracting rolling motion gives slip. Braking or locking uses the full tangential velocity
for friction. Only braking selects the brake friction and sliding speed settings. The impact
effect still uses slip. Each contact has its own impact, but contacts with the same pair of
materials can share a sound.

The cross product of a contact's offset and force gives its torque. Only powered contacts
touching the ground affect engine load torque. Forward friction reduces it and backward
friction increases it. A loose body underneath can receive a push.

The return value tells whether the parking brake can hold. The vehicle needs contacts, more than
half the intact contacts must grip, none may be on a moving surface and the vertical component
of the up axis must exceed `slope_none`. Exactly half is insufficient.

[vehicle_ground_forces.cpp](../../src/vehicle_ground_forces.cpp) · [vehicle_physics_setup.cpp](../../src/vehicle_physics_setup.cpp)
