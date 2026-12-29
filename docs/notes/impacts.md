# Contact impacts

The contact speed limiter tests each swept shape if the world's pair filter allows
the pair. It tests the first shape before the second. Both tests use the same closing speed,
but the second sees any change to the first body's velocity.

`physlib_contact_try_record_impact` starts with the moving body's speed. Against a body whose
motion kind is not 7 (fixed), it takes the smaller of that speed and the relative speed. Two bodies
traveling together can have a large absolute speed and almost no relative speed.

## The second object lookup

Property `0x2001` gives the physics component index. If the opposing index differs from
`NONE` (-1), the code looks up the moving component again. Both lookups therefore reach
the same object. A missing property returns zero, which also passes this test.

While the moving biped's `lunge_countdown` at `0x3dd` is nonzero, this second lookup
suppresses the impact. The opposing object need not be a biped.

The speed must exceed the limit. For a biped with `ragdoll_mode` at `0x34b` clear, a face-on
contact also requires the closing speed to exceed the limit. A glancing contact can pass
on speed alone. `physlib_contact_is_face_on` treats a pair without a surface as face-on.
Otherwise it compares the contact normal with the normal it computes from the first
surface. An absolute dot product below 0.577 means a glancing contact. The function moves the
computed normal into the world as if it were a point. For a surface with a transform of its
own, such as one in scenery, this adds the position to the normal and spoils the comparison.

A successful test passes `speed - target_speed` to `physlib_component_record_impact_speed`.
The target speed is the shape's `speed_limit` minus its `speed_margin`. The limiter then
sets the body's speed to that target and clears the contact's restitution.

The recorder multiplies the excess speed by the geometric mean of the two sides'
restitution values. A shape without a material on a biped or creature uses the value of the
body itself. The game makes its bodies with 0, so such an impact is recorded without speed.

The recorder rounds 0.35 seconds to game ticks. If fewer ticks have passed since the last
impact, it keeps the larger speed. Otherwise it stores the new speed. Either way it updates
the time of the last impact.

[physlib_components.cpp](../../src/physics/physlib_components.cpp) · [physlib_contact_impact.cpp](../../src/physics/physlib_contact_impact.cpp) · [physlib_contact_speed_limiter.cpp](../../src/physics/physlib_contact_speed_limiter.cpp) · [physlib_collision_listeners.cpp](../../src/physics/physlib_collision_listeners.cpp)
