# From bodies to animation nodes

`physlib_component_update_node_matrices` copies the poses of rigid bodies to the nodes
of a model, its moving parts. The caller supplies a mask `updated`, with one bit per node,
and a height offset. The function returns immediately for a single root body or an empty
body list.

One rigid body can stand for several bodies in the physics model. Each entry in its
`model_body_indices` links it to one of them. The function skips links with no node
and rigid bodies whose motion follows keyframes. A set bit
in `updated` protects a node that already has a transform. For each eligible unmarked node,
the function copies the body's world transform, adds the offset to its height and marks it.

The node of the body's first link serves as its reference. The body skips descendants of
that node. For a node outside that subtree the game also applies the transform of the
corresponding child shape relative to the body.

A separate mask, `restore_mask`, contains eight 32-bit words. It marks each node the first
pass writes and its ancestors at bit `node & 31` of word `node >> 5`.

If the first pass writes any transform and the render model has nodes, a second pass starts
at node 0. It leaves the root unchanged. Below the root it restores missing ancestors from
the render model's default pose and marks them in `updated`. When the object stores poses,
the pass saves the pose relative to the parent for both updated and restored nodes.

`object_nodes_build_from_pose` leaves a biped's matrices alone if its ragdoll is frozen.
Otherwise, if the object has a physics component and physics is active, it calls
`physlib_component_update_node_matrices` with a cleared mask. Bipeds use the ragdoll height
offset. Other objects use zero. Without a render model the builder rebuilds only the root.
With a render model it starts from the default pose unless the object keeps its poses
or is a biped in ragdoll mode. It samples animation over the default pose only with
a graph and after the object settles. It builds the root if it is unmarked and each
unmarked descendant from its parent's matrix and its own local pose.

The machine branch of `object_update_after_physics` skips the pose builder. It calls
`physlib_component_update_node_matrices` directly with a cleared mask and zero offset only
if the machine has a physics component, physics is active and the component has a movable
body.

[physlib_components.cpp](../../src/physics/physlib_components.cpp) · [object_memory_and_update.cpp](../../src/objects/object_memory_and_update.cpp) · [object_transforms.cpp](../../src/objects/object_transforms.cpp)
