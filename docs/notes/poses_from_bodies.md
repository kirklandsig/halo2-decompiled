# From bodies to animation nodes

`havok_component_update_node_matrices` returns immediately for a single root body or an empty
body list. The caller supplies an `updated` bit set and a height offset.

A keyframed body supplies no transform here. For the others a set bit protects a node that
already has a transform. The function copies the body transform into an unmarked node, adds the
offset to its height and marks it.

The first linked node serves as the body's reference. The body skips descendants of that node.
For a node outside that subtree the game also applies the child frame.

A local set of eight words marks each moved node and its ancestors. Word `node >> 5` holds bit
`node & 31`. If any node moves, a second pass restores missing ancestors below the root from
the default pose. It saves relative poses when storage exists.

`object_nodes_build_from_pose` builds remaining descendants from their parents. The machine
branch of `object_update_after_physics` skips that step.

[havok_components.cpp](../../src/havok_components.cpp) · [object_memory_and_update.cpp](../../src/object_memory_and_update.cpp) · [object_transforms.cpp](../../src/object_transforms.cpp)
