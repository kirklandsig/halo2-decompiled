# Rigid bodies and joints

A physics component can combine several model bodies into one simulated rigid body.
`physlib_component_select_main_body` clears the main body and main node indices. It skips
rigid bodies with an empty list of model bodies. For each other body it reads the node
index of the first model body in the list.

The lowest node index wins, with the earlier body winning a tie. A node index of `NONE`
(-1) wins immediately. The component sets mask `0x200` if it has just one rigid body
and no main node. Otherwise it clears the mask. It then builds the constraints.

The component occupies `0xa0` bytes. Its flags start at `0x4`, its object index at `0x8`, its
rigid body array header at `0x70` and its contact array header at `0x88`. The rigid body records
take `0x60` bytes each.

`physlib_component_build_constraints` skips broken joints. The first node must exist and
map to a body with `m_fixed` clear. A keyframed body qualifies. If the second node exists,
it must map to a different body. That body may be fixed.

A world joint attaches the first body to the fixed body of the world. It requires both
the second node and `unlisted` to be `NONE`. `physlib_component_map_node_bodies`
sets `unlisted` to the index of the last simulated body that includes a model body
without a node. If it finds one, the joint without a second node is skipped.

The model gives angles in degrees. Constraint creation converts them to radians.

| Kind | Constraint | Treatment of limits |
| --- | --- | --- |
| 0 | Hinge | Free rotation about the hinge |
| 1 | Limited hinge | Reverse the angle signs and order the limits |
| 2 | Ragdoll | Order twist and plane limits. Store plane sines and the larger cone angle's cosine |
| 3 | Spring | Use the rest distance between anchors |
| 4 | Ball and socket | Join the anchors |
| 5 | Slider | Keep the given order of travel limits |

After building the constraints, the component clears mask `0x400`. It scans the list
until it finds a constraint whose second body is the fixed body of the world. It sets
the mask and stops. Only this first world constraint can clear both main indices,
and it does so if its first body is the main body.

## Which override wins

A strength override replaces a joint's friction. During creation,
`joint_constraint_create` searches only the group selected by the joint's
`override_index`. It takes the first entry with the same joint type and index.

For a biped in fallen physics mode whose component uses a physics model,
`biped_ragdoll_scale_joints` calls `physlib_component_scale_joint_limits` for each
constraint. The latter searches every group and takes the first match in each.
The last group with a match supplies the override.

Only limited hinges and ragdolls use strength overrides. In both searches, a zero
override or no match selects the joint's own strength. The scaling function multiplies
the selected strength and the model angles by the scale factor before computing the
new limits.

[physlib_component_model_bodies.cpp](../../src/physics/physlib_component_model_bodies.cpp) · [physlib_component_constraints.cpp](../../src/physics/physlib_component_constraints.cpp) · [physlib_components.cpp](../../src/physics/physlib_components.cpp) · [physlib_components.h](../../include/physics/physlib_components.h) · [physics_model_body_groups.cpp](../../src/physics/physics_model_body_groups.cpp) · [bipeds.cpp](../../src/characters/bipeds.cpp)
