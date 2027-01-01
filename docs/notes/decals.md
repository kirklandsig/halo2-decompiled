# Decal placement

A decal is a picture laid over a surface. `decal_place_at_point` returns immediately if
placement is disabled. If the caller passes a null pointer or an object hit, the
function traces the full length of the supplied vector. It starts 0.01 units behind the
requested point. For a vector shorter than 0.0001 units, the starting offset is 0.01
times the vector's length.
It places decals on the level itself or on instances of its geometry.

Deterministic placement makes a permanent decal. It seeds the random choices from the
requested point and restores the seed afterwards.

`decal_prepare_projection` chooses the orientation, sprite and size. For projection,
a zero radius multiplier means one. A permanent decal skips the texture availability
check.

A decal's tag holds its settings and can name another decal to place on the same hit.
If the tag sets `k_decal_chain_shares_choices_flag`, the next decal in the chain reuses
the previous random choices.

When folding a decal over neighboring faces, the game picks one edge per group of faces
that lie in roughly the same plane. For each edge it measures both endpoints' distances
from the decal plane. A new edge replaces the current choice only if its nearer endpoint is no farther
from the plane than the current edge's nearer endpoint, and the same holds for the
farther endpoints.

`decal_place_chain` reports whether clipping produces any polygons in the chain.
It can return true even when creation fails.

After a level or instance hit, a temporary decal also tries nearby geometry instances
if twice the tag's `maximum_radius` exceeds 0.2 units. This test ignores the radius
multiplier. The search radius is one quarter of `maximum_radius` times the supplied
multiplier, even when it is zero. The search excludes the instance that was hit.
After an instance hit, up to six rays along the coordinate axes also look for the
level itself. They stop as soon as a level hit produces polygons.

A separate test limits how many decals of the same kind can lie close together.
It keeps up to 24 recent attempts. A zero `nearby_limit` skips both the test and
recording. Supplying four corner points in `quad_points` skips both on the initial
hit only. The points do not shape the decal. For an instance hit, supply four writable
points in the instance's local coordinates. If clipping produces polygons, the function
converts the points to world coordinates in place, even if creation fails.

The test counts live entries with the same tag and a positive radius. It multiplies
`maximum_radius` by `nearby_scale`, treating a zero scale as one. It adds the stored
radius and compares the square of the sum with squared distance in world space.
Touching counts. Reaching `nearby_limit` rejects the attempt.

An entry expires after `lifetime_upper` seconds of game time unless replaced sooner.
Zero means it never expires.
At the exact expiry time the entry stops counting, but its slot becomes available
for reuse as an expired slot only after that time.

The game fills the first empty or expired slot. If there is none, it selects the
lowest frame number, taking the last slot in a tie. There is one exception. If the
current choice has frame number zero, the next slot always replaces it.
The game records the attempt before
texture checks and clipping, so even a failed placement can count.

[decal_placement.cpp](../../src/effects/decal_placement.cpp) · [decal_quad_creation.cpp](../../src/effects/decal_quad_creation.cpp) · [decal_records.h](../../include/effects/decal_records.h)
