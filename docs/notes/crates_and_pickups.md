# Crates and equipment

`crate_create` follows the definition to the model and then to its physics model. Creation flag
1 can set mask 2 in `crate_flags` directly. The rigid body scan can also set it if it finds no
motion type other than 1 or 2. `crate_update` checks for both phantom forces and a Havok
component before applying them. While the crate is moving it refreshes `last_active_time`.

`equipment_apply_scenario_placement` passes `created_at_rest` to the physics code. It raises the
item by 0.05 units only if the item starts moving. The scenario flag `does_accelerate` and the
item's `does_not_accelerate` have opposite senses.

The pickup sound can start from an object or directly from its tag. Both paths check for a
missing `pickup_sound_index` before playing anything.

[crates.cpp](../../src/crates.cpp) · [equipment.cpp](../../src/equipment.cpp)
