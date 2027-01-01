# The physics library

The library moves rigid bodies and finds contacts. [The game](../physics/README.md) gives objects their bodies
and listens for contacts. Both use [names with `physlib_`](../../docs/READING_THE_SOURCE.md#what-the-names-say).

## From two bodies to a contact

1. The game's [`physlib_world_step`](../physics/physlib_world_step.cpp) calls [`physlib_world_simulate_step`](dynamics/physlib_world_step_sequence.cpp).
2. [overlaps](overlaps/README.md) finds the bodies whose bounding boxes overlap, and filters say which pairs count.
3. [dynamics](dynamics/physlib_overlap_pair_merge.cpp) chooses a test from the two shape types.
   [contacts](contacts/README.md) finds contact points, even across a small gap. For shapes
   made of parts, [compound_contacts](compound_contacts/README.md) finds the parts first.
4. [constraints](constraints/README.md) turns contacts and joints into rows of equations and solves them.
5. [dynamics](dynamics/README.md) moves the bodies by the velocities that come out.

## The folders

| Folder | What is in it |
| --- | --- |
| [dynamics](dynamics/README.md) | The world, its step, rigid bodies and their motion, the groups that sleep and wake together |
| [shapes](shapes/README.md) | Spheres, capsules, boxes, triangles, hulls, lists and trees: bounds, corners and rays |
| [overlaps](overlaps/README.md) | The broad phase: which bounding boxes overlap, and which bodies may collide |
| [contacts](contacts/README.md) | Where two simple shapes touch, and how the points are kept from step to step |
| [compound_contacts](compound_contacts/README.md) | The same for shapes made of parts, without the contacts that a neighboring part hides |
| [query_volumes](query_volumes/README.md) | Regions that list or report the bodies whose bounding boxes overlap them |
| [constraints](constraints/README.md) | Joints, contacts as limits on motion, and the solver |
| [base](base/README.md) | The library's memory, arrays, streams, error reports and vectors |
