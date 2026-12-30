# Object positions and parents

## Placement in a map

The [scenario](../../include/main/globals.h) lists placements by type. Scenery takes `0x5c` bytes
per entry and [a weapon](weapons.md#a-weapon-in-the-map) takes `0x54`.
Both use [`s_scenario_object_placement`](../../include/maps/scenario_object_placement.h)
for position at `0x08`, rotation at `0x14` and scale at `0x20`.

## Position in play

`object_compute_world_transform` builds a matrix from the object's position and axes.
For an attached object it combines that matrix with the matrix of the parent node.
It omits the object's own scale and mirroring.

`object_build_root_matrix` includes the object's scale and mirroring. Parent scale changes
the local offset. The child keeps its own scale and mirroring.

- `object_get_root_location` copies the root's [leaf, cluster and map section indices](../../include/objects/object_queries.h).
  The root is the topmost parent or the object itself if it has no parent.
- `object_or_parent_hidden` tests whether the object or any ancestor is hidden or marked for deletion.
- `object_root_read_velocities` reads linear and angular velocity from the root's main
  rigid body. If the body index is valid and the root is marked at rest, both are zero.
  Without a physics component or a valid body index, the root supplies its stored velocities.
  Either output can be null.
- `marker_record_get_position_and_angle` reads a position and an angle in radians from the start
  of a record. `marker_get_position_and_angle` takes an index into the scenario's marker
  array instead. Both copy position before angle and skip either output if it is null.

## Searching the map

`objects_search_by_radius` searches the map's spatial divisions, called clusters. Pass an
`s_location` as `location`. If its `cluster_index` is `NONE`, the function returns zero.
A positive radius extends the search to clusters the
sphere reaches from the starting cluster. Otherwise it searches only the starting cluster.

The search lists each object once if its recorded sphere touches or overlaps the search
sphere. Bits 0 and 1 of `partition_mask` select the collidable and noncollidable partitions
respectively. `type_mask` has one bit per object type. Zero means all in either mask.
The function writes up to `maximum_count` object indices and returns the number written.

`object_update_bounding_sphere` takes the bounds of a crate from physics when its physics
component is active and can supply them. Otherwise it transforms the definition's center
offset by the first node and multiplies the definition's radius by the object's scale.

The definition can select the dynamic light sphere for cluster tests. If its radius in
the definition is zero or negative, the light sphere copies the object bounds. Otherwise
the game adds the light offset to the object center and scales the light radius by the
object's scale.

The game renews cluster membership if the chosen center
moves more than 0.1 units from its last recorded position or the radius changes. Objects
outside the clusters update without joining.

## The mesh

Follow a weapon's `model_index` to [`s_model_tag_view`](../../include/objects/model_tag.h).
Its `render_model_index` selects the [render model](../../include/rendering/render_model_tag.h).
Each [`s_model_section_record`](../../include/maps/structure_geometry.h) locates a
[cache block](../../include/rendering/geometry_cache.h). [`fixup_group_apply`](../../src/rendering/geometry_fixups.cpp)
fills in the pointers in [`s_draw_geometry`](../../include/rendering/render_geometry.h),
the `0x40`-byte mesh header used for models and level sections.

## Regions and appearance

A model consists of regions. Each region can show one of several versions, called
permutations. [`object_get_region_arrays`](../../src/objects/object_regions.cpp) writes the
count through `region_count`, which is required. Each of the three array outputs can be null.
The arrays [move with the object](object_memory.md). The first two hold one byte per region for the current
permutation and the one saved at creation. The third holds an eight-byte variant choice
per region, including its damage state, flags and effect index.

`object_set_permutation_by_name` and `object_region_change_damage_state` do nothing
without a model. In the first function a zero region name selects all regions. A zero
permutation name hides each selected region. A missing nonzero permutation name leaves
that region alone. Setting or clearing a permutation also clears the region's variant
choice, damage state, flags and effect index.

In `object_region_change_damage_state`, `region_index` of `NONE` selects all regions.
A `state` of `NONE` keeps each region's current damage state. Lowering the state requires
`force`. The game looks for a match in the last chosen entry of the model variant.
If none was chosen, it considers all entries for that region. If no choice matches
the requested damage state and the region's present flags, the game tries the same state
with the flags clear.

Even if no choice matches, the function calls the effect and physics routines and wakes
the object and its parents. The [effect routine](../../src/effects/effect_instances.cpp) refreshes
locations only for a valid effect in the first effect slot. The
[physics routine](../../src/physics/physlib_world.cpp) rebuilds a component that uses a physics model
only if the region changes its physics permutation.

[object_transforms.cpp](../../src/objects/object_transforms.cpp) · [object_queries.cpp](../../src/objects/object_queries.cpp) · [object_attachment.cpp](../../src/objects/object_attachment.cpp) · [marker_accessors.cpp](../../src/maps/marker_accessors.cpp) · [object_search.cpp](../../src/objects/object_search.cpp)
