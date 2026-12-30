# Crates and equipment

`crate_create` follows the crate definition to the model and its physics model. Creation
requires `object_model_bind_transforms` to succeed. The physics model needs at least one rigid
body.

`crate_create` clears `crate_flags`. Mask 1 in the definition's `creation_flags` sets
mask 2 in `crate_flags`. The rigid body scan also sets mask 2 if every body's `level`
is 1 or 2. Collision queries that use `k_collision_damage_mask` skip crates with
mask 2 set in `crate_flags`.

Phantom forces act on bodies that overlap a phantom shape in the crate's physics model.
`crate_update` calls `physlib_component_apply_phantom_forces` with a scale of 1 when
`has_phantom_or_replacement_bodies` is set and the crate has a physics component. Independently, it
sets `last_active_time` to the current game tick whenever `is_at_rest` is clear. It returns true if
either condition holds.

Equipment uses the first `0x34` bytes of the [placement](object_positions.md#placement-in-a-map).
[`s_scenario_equipment_view`](../../src/weapons/equipment.cpp) adds four bytes of flags there.
`equipment_apply_scenario_placement` passes the scenario flag `created_at_rest` to
`object_set_physics_at_rest`. It exempts the item from garbage collection and disables
its shadow. It sets the item's `ignores_impulses` when `does_accelerate` is clear and
clears it when `does_accelerate` is set. Finally, it raises the item by 0.05 world
units unless `created_at_rest` is set.

`equipment_play_object_pickup_sound` looks up the equipment definition through the object.
`equipment_play_tag_pickup_sound` takes the definition's index directly. Both call
`sound_play_nonspatial` with a scale of 1 if `pickup_sound_index` is present. The sound
has no position in the world.

[crates.cpp](../../src/objects/crates.cpp) · [equipment.cpp](../../src/weapons/equipment.cpp)
