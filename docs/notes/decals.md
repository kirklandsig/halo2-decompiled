# Decal placement

`decal_place_at_point` traces along the supplied vector when the hit is missing or belongs to an
object. Deterministic placement makes a permanent decal. It seeds the random choices from the
position and restores the seed afterwards.

`decal_prepare_projection` chooses orientation, size and sprite. A zero radius multiplier means
one. A permanent decal skips the texture availability check. The nearby limit keeps up to 24
recent attempts. Supplying quad points bypasses it. A chain can reuse the previous random
choices.

For a neighbouring face the edge choice compares both endpoints against the decal plane. A
replacement must be no farther at either the nearer or the farther end. `decal_place_chain`
reports whether clipping produces polygons. It can return true even when creation fails.

Only temporary decals wider than 0.2 units at their maximum unscaled diameter try nearby
instances. After an instance hit, six axial rays also look for the level itself.

The nearby test compares only matching tags with a positive stored radius and a live
entry. It adds the old radius to the new scaled maximum radius and compares the square
of that sum with squared distance. Touching counts. Reaching `nearby_limit` rejects the
attempt. The first empty or expired slot can take the next placement.

[decal_placement.cpp](../../src/decal_placement.cpp)
