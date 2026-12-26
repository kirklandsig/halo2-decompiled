# Rigid bodies and joints

`havok_component_select_main_body` clears both main indices. It skips bodies with no nodes and
reads the first listed model body for each other candidate. The lowest node index wins, with the
earlier body winning a tie. A node index of `NONE` wins immediately. A component with just one
body and no main node sets mask `0x200`.

The component occupies `0xa0` bytes. Its flags start at `0x4`, its object index at `0x8`, its
rigid body array header at `0x70` and its contacts at `0x88`. The rigid body records themselves
take `0x60` bytes each.

`havok_component_build_constraints` skips broken joints. The first node must map to a body
that is not fixed. A keyframed body qualifies. If present, the second body must differ. A
world joint requires both the second node and its body mapping to be absent.

| Kind | Constraint | Treatment of limits |
| --- | --- | --- |
| 0 | Hinge | Free rotation about the hinge |
| 1 | Limited hinge | Reverse the angle signs and order the limits |
| 2 | Ragdoll | Use sines for the plane limits and the cosine of the larger cone angle |
| 3 | Spring | Use the rest distance between anchors |
| 4 | Ball and socket | Join the anchors |
| 5 | Slider | Keep the given order of travel limits |

Only the first world constraint sets mask `0x400` and gets compared with the main body. If it
holds that body, the component clears both main indices.

## Which override wins

During creation, `joint_constraint_create` searches only the group selected by the joint's
`override_index`. It takes the first entry with the same joint type and index.

`havok_component_scale_joint_limits` searches every group. It takes the first match in each
group, so the last group with a match supplies the strength.

Only limited hinges and ragdolls use strength overrides. Zero selects the joint's own
strength.

[havok_component_model_bodies.cpp](../../src/havok_component_model_bodies.cpp) · [havok_component_constraints.cpp](../../src/havok_component_constraints.cpp) · [havok_components.cpp](../../src/havok_components.cpp) · [havok_components.h](../../include/havok_components.h)
