# Object positions and parents

`object_compute_world_transform` combines the position and axes with the parent node when
attached. Scale and mirroring enter in `object_build_root_matrix`. Parent scale changes the
local offset. The child keeps its own scale and mirroring.

- `object_get_root_location` copies the location of the topmost parent.
- `object_or_parent_hidden` tests whether the object or any ancestor is hidden or marked for deletion.
- `object_root_read_velocities` uses the selected rigid body. A stationary root with a valid
  body gives zero. Without a valid body even a resting root supplies its stored velocities.
  Either output can be null.
- `marker_record_get_position_and_angle` reads a position and an angle in radians from the start
  of a record. With both outputs null it reads neither. `marker_get_position_and_angle` takes a
  scenario index instead. Both copy position before angle.

## Searching the map

In `objects_search_by_radius`, bits 0 and 1 select the collidable and noncollidable partitions.
The other mask selects object types. Zero means all in either mask. A further hit beyond the
output capacity ends the search.

Movement does not always require a new cluster search. A shift of the bounds centre over 0.1
units or any change of radius renews membership. Objects outside the clusters update without
joining.

## Regions and appearance

`object_get_region_arrays` separates the current and saved permutations from the eight-byte
change records. A zero region name in `object_set_permutation_by_name` selects all regions. A
zero permutation name leaves nothing to show. A name missing from a region leaves that region alone.

For damage, `object_region_change_damage_state` uses `NONE` to select all regions. A lower
damage state needs force. Even a request with no matching variant choice updates effects and
physics.

[object_transforms.cpp](../../src/object_transforms.cpp) · [object_queries.cpp](../../src/object_queries.cpp) · [object_attachment.cpp](../../src/object_attachment.cpp) · [marker_accessors.cpp](../../src/marker_accessors.cpp) · [object_regions.cpp](../../src/object_regions.cpp)
