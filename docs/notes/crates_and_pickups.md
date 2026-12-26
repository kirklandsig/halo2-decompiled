# Crates and equipment

`crate_create` follows the crate definition to the model and its physics model. Creation
requires `object_model_bind_transforms` to succeed. The physics model needs at least one rigid
body.

Mask 1 in the definition's `creation_flags` sets mask 2 in `crate_flags`, excluding the
crate from damage collision queries. The rigid body scan also sets this mask if every
body's `level` is 1 or 2. `crate_update` applies phantom forces when `has_phantom_forces`
is set and the crate has a Havok component. It refreshes `last_active_time` whenever
`is_at_rest` is clear.

`equipment_apply_scenario_placement` passes `created_at_rest` to the physics code. It raises
the item by 0.05 units unless `created_at_rest` is set. The scenario flag `does_accelerate`
and the item's `does_not_accelerate` have opposite senses.

The pickup sound can start from an object or directly from its tag. Both paths check for a
missing `pickup_sound_index` before playing anything.

[crates.cpp](../../src/crates.cpp) · [equipment.cpp](../../src/equipment.cpp)
