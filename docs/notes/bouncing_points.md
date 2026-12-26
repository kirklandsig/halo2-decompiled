# Points in air and water

`physics_move_point` moves a small point such as an antenna node. A zero time step returns zero.
Input mask 1 selects a wind cell and lets mask 2 specify water. The location sampler otherwise
leaves the point in air.

Mass scales with the cube of the radius. The drag coefficient scales with its square. The
gravity factor is the density of the medium minus the density of the point, divided by their
sum. Equal densities cancel gravity. Mover flag `0x20` disables gravity and buoyancy. Drag
pulls the velocity toward the wind.

Mover flags 2 and 4 enable tests against solid geometry and fog planes respectively. Input
mask 4 skips both. With collision tests enabled, the function traces the displacement. On a
hit it splits velocity into a normal part and a tangent. Restitution reverses and scales the
normal part. The tangent keeps `1 - tangential_loss` of its value. The point moves off the
plane by the smaller of its radius and 0.005. The next trace uses the remaining time and
the new velocity. After the third bounce the function discards any time left in the step.

The result starts with 1 for air or 2 for water. A level hit adds mask 4 and a fog plane adds
mask 8. A geometry instance can cause a bounce without either hit bit. Optional outputs describe
the last surface hit.

[physics_point_motion.cpp](../../src/physics_point_motion.cpp) · [physics_point_motion.h](../../include/physics_point_motion.h)
