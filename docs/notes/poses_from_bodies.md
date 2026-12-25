# From bodies to animation nodes

`havok_component_update_node_matrices` returns immediately for a single root body or an empty
body list. The caller supplies an `updated` bit set and a height offset.

A keyframed body supplies no transform here. For the others a set bit protects a node that
already has a transform. The function copies the body transform into an unmarked node, adds the
offset to its height and marks it.

The first linked node serves as the body's reference. A descendant of that node waits for the
hierarchy pass. For a different node outside that subtree, the body matrix also needs the child
frame. The game concatenates that frame after adding the vertical offset. It records the move in
a local set of eight words as well as the caller's set. Word `node >> 5` holds bit `node & 31`.

A second pass deals with the hierarchy. It restores unmarked ancestors below the root and
updates the relative poses. A body can therefore drive a descendant even when physics supplies
no new transform for its parent.

[havok_components.cpp](../../src/havok_components.cpp) · [object_memory_and_update.cpp](../../src/object_memory_and_update.cpp) · [object_transforms.cpp](../../src/object_transforms.cpp)
