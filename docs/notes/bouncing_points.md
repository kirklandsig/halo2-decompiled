# Points in air and water

`physics_move_point` moves a small point such as an antenna node. The time step is in seconds.
A zero step changes nothing and returns zero.

The function takes input flags separately from the flags in the mover settings. Input mask 1
selects a wind cell by index and lets mask 2 specify water. Without mask 1 the point's location
selects the wind and the point stays in air.

The mass is the sum of the point's and the medium's unit masses times the cube of the
radius. The drag coefficient is the air or water drag setting times the square of the radius. The
gravity factor is the density of the medium minus the density of the point, divided by their
sum. Equal densities cancel gravity. Mover flag `0x20` disables gravity and buoyancy.

The function applies any external force first, then gravity, then drag toward the wind
velocity. For nonzero mass the fraction of the difference in velocity made up in one step
is `dt * drag_coefficient / mass`, limited to the range 0 to 1. Zero mass skips the force.
In that case any nonzero drag coefficient makes the point take the wind velocity.

Mover flag 2 tests entry into solid level geometry and geometry instances, and crossings of
their two-sided surfaces. Mover flag 4 tests fog planes with a material from
either side. Motion normal to the plane must reach 0.0001 units. A level hit still ends
the cluster walk, so fog planes in clusters beyond it are not tested; only with flag 2
does it also limit the crossing distance for visited clusters. Input mask 4 skips both
tests. With neither test enabled, the point moves directly to the end of its displacement.

With collision tests enabled, the function traces the displacement. On a
hit it splits velocity into a normal part and a tangent. Restitution reverses and scales the
normal part. The tangent keeps `1 - tangential_loss` of its value. The point moves off the
plane by the smaller of its radius and 0.005 world units. The next trace uses the remaining time and
the new velocity. After the third bounce the function discards any time left in the step.

The result starts with 1 for air or 2 for water. A level hit sets mask 4 and a fog plane hit
sets mask 8. These bits accumulate across bounces. A geometry instance can cause a bounce
without setting either hit bit. The optional outputs `normal` and `material_type` describe
the last surface hit. Without a hit they stay untouched.

[physics_point_motion.cpp](../../src/physics/physics_point_motion.cpp) · [physics_point_motion.h](../../include/physics/physics_point_motion.h)
