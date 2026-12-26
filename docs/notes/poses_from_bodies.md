# From bodies to animation nodes

`havok_component_update_node_matrices` returns immediately for a single root body or an empty
body list. The caller supplies an `updated` bit set and a height offset.

A keyframed body supplies no transform here. For the others a set bit protects a node that
already has a transform. The function copies the body transform into an unmarked node, adds the
offset to its height and marks it.

The first linked node serves as the body's reference. The body skips descendants of that node.
For a node outside that subtree the game also applies the child frame.

A separate mask, `restore_mask`, contains eight 32-bit words. It marks each updated node
and its ancestors at bit `node & 31` of word `node >> 5`. If the first pass writes any
transform, a second pass restores missing ancestors below the root from the default pose.
It saves each node's pose relative to its parent when storage exists.

`object_nodes_build_from_pose` builds remaining descendants from their parents. The machine
branch of `object_update_after_physics` skips that step.

[havok_components.cpp](../../src/havok_components.cpp) · [object_memory_and_update.cpp](../../src/object_memory_and_update.cpp) · [object_transforms.cpp](../../src/object_transforms.cpp)
