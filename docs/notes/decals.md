# Decal placement

`decal_place_at_point` traces along the supplied vector when the hit is missing or belongs to an
object. Deterministic placement makes a permanent decal. It seeds the random choices from the
position and restores the seed afterwards.

`decal_prepare_projection` chooses orientation, size and sprite. A zero radius multiplier
means one. A permanent decal skips the texture availability check. The nearby limit keeps up
to 24 recent attempts. Quad points bypass it only on the initial hit. A chain can reuse the
previous random choices.

When folding a decal over neighbouring faces, the game picks one edge per group of faces
that lie in roughly the same plane. For each edge it measures both endpoints' distances
from the decal plane. A new edge replaces the current choice only if both its smaller
and its larger distance are at most the corresponding distances of the current edge.

`decal_place_chain`
reports whether clipping produces polygons. It can return true even when creation fails.

After a level or instance hit, a temporary decal also tries nearby geometry instances
if twice the tag's `maximum_radius` exceeds 0.2 units. This test ignores the radius
multiplier. The search radius is one quarter of `maximum_radius` times the supplied
multiplier. After an instance hit, up to six rays along the coordinate axes also look
for the level itself.

The nearby test counts live entries with the same tag and a positive radius. It scales the new
maximum radius by `nearby_scale`, treating zero as one. It adds the old radius and compares
the square of the sum with squared distance. Touching counts. Reaching `nearby_limit` rejects
the attempt. The game fills the first empty or expired slot or replaces the oldest entry. It
records the attempt before texture checks and clipping, so even a failed placement can count.

[decal_placement.cpp](../../src/decal_placement.cpp)
