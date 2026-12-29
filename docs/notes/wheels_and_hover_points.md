# Wheels and hover points

`vehicle_compute_ground_forces` adds lift from hover points and support and friction from
contacts such as wheels. Each active hover point casts a ray downward to find the ground.
Banking changes how far the hover points reach on opposite sides.

When `wobble` is positive, noise varies the lift. Its rate depends on the integer quotient
`(i + 1) / point_count`, where `i` starts at 0 and `point_count` counts all hover points.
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

A compressed contact can produce an impact if its radius exceeds `k_real_epsilon` and
the vertical component of the ground normal exceeds `slope_none`. The impact uses the
slip direction and the amount by which slip speed exceeds the ordinary sliding speed,
even under braking. Each such contact can have its own impact. Contacts with the same
materials in the same order can share a sound. A braking or locked contact never counts as
rolling.

The cross product of the offset from the center of mass to the contact and the contact
force gives its torque. Only powered contacts touching the ground affect engine load
torque. Forward friction reduces it and backward friction increases it. A positive load
can push a body underneath along the opposite of the ground normal if the body is
neither fixed nor keyframed.

The function returns true if the parking brake can hold. The vehicle needs at least one
contact. More than half the intact contacts must grip, and none may be on a moving surface
of the level, such as a conveyor belt. A contact counts as gripping if it is compressed, has
a usable rolling direction and the speed used for friction does not exceed the selected
sliding speed. The vertical component of the vehicle's up axis must exceed `slope_none`.

[vehicle_ground_forces.cpp](../../src/vehicles/vehicle_ground_forces.cpp) · [vehicle_physics_setup.cpp](../../src/vehicles/vehicle_physics_setup.cpp)
