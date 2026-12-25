# Contact impacts

`havok_contact_try_record_impact` starts with the moving body's speed. Against a body whose
motion kind is not 7 it takes the smaller of that speed and the relative speed. Two bodies
travelling together can have a large absolute speed and almost no relative speed.

## The second object lookup

Property `0x2001` gives the component index. The code checks whether the opposing index exists,
then looks up the moving index again. Both lookups therefore reach the same object. For a biped
with the byte at `0x3dd` set, any opposing component can suppress the impact. Reading this as a
test for two bipeds changes the behaviour.

Other objects and ragdoll bipeds need speed strictly above the limit. For a biped with byte
`0x34b` clear, a face-on contact also needs enough approach speed. A glancing contact can pass
on speed alone. A successful test passes the speed less the reduction to the recorder. The
recorder multiplies it by the geometric mean of the two restitution values. It keeps the
larger speed when impacts come less than 0.35 seconds apart.

[havok_components.cpp](../../src/havok_components.cpp) · [havok_contact_impact.cpp](../../src/havok_contact_impact.cpp) · [havok_contact_speed_limiter.cpp](../../src/havok_contact_speed_limiter.cpp)
