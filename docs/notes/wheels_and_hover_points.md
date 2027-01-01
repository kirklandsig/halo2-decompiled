# Wheels and hover points

`vehicle_compute_ground_forces` adds lift from hover points and support and friction from
friction points such as wheels. The code calls a friction point a contact.
Each active hover point casts a ray downward to find the ground if the physics
component is in the world and has a query volume.
Banking changes how far the hover points reach on opposite sides.

When `wobble` is positive, noise varies the lift. Its rate depends on the integer quotient
`(i + 1) / hover_point_count`, where `i` starts at 0 and `hover_point_count` counts all hover points.
Only the last point gets the higher rate because its quotient is 1. All earlier quotients
are 0.

For a wheel the projection of its forward axis onto the ground gives the rolling direction.
A powered wheel takes its rolling speed from the drive. A free wheel uses the component of
its velocity relative to the ground along the rolling direction. Subtracting the rolling
velocity from the velocity parallel to the ground gives slip.

Friction normally opposes slip. Engaging the handbrake on a wheel that uses it sets
`braking`. The wheel drive sets `locked` when it brakes. Either flag makes friction
oppose the full velocity parallel to the ground. Only `braking` selects the brake friction
and sliding speed settings.

An impact records contact between two materials for effects and sounds.
A compressed contact can produce an impact if its radius exceeds `k_real_epsilon` and
the vertical component of the ground normal exceeds `slope_none`. The impact uses the
slip direction and the amount by which slip speed exceeds the ordinary sliding speed,
even under braking. Each such contact can have its own impact. Contacts with the same
materials in the same order can share a sound. A braking or locked contact never counts as
rolling.

The cross product of the offset from the center of mass to the contact and the contact
force gives its torque. Only powered contacts touching the ground affect engine load
torque. Forward friction reduces it and backward friction increases it.

At any compressed contact, a positive support load can push a body underneath in
the direction opposite to the ground normal. The body must be neither fixed nor
keyframed (moved directly by the game).

The function returns true if the parking brake can hold. The vehicle needs at least one
contact. More than half the intact contacts must grip. None may report a surface
velocity (`has_surface_velocity`), even if that velocity is zero.

A contact grips if its compression exceeds 0.0001, its forward axis projected onto
the ground is at least 0.0001 long and the speed used for friction does not exceed
the selected sliding speed. The vertical component of the vehicle's up axis must
exceed `slope_none`.

[vehicle_ground_forces.cpp](../../src/vehicles/vehicle_ground_forces.cpp) · [vehicle_physics_setup.cpp](../../src/vehicles/vehicle_physics_setup.cpp)
