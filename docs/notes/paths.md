# Path search and obstacle markers

The heap and the hash table in `path_search_run` serve different purposes. The heap chooses the
cheapest open node. The table finds a node again when another route reaches its sector.

- The first heap entry is at index 1. An empty heap has a count of 1. Removing a node sets its
  `heap_index` to `NONE`. The last entry moves to the root and sifts down if anything remains.
- The first hash slot for a sector is `(node_index & 511) * 8`. On a collision the search
  tries `(hash + 1) & 4095`. Starting slots are eight entries apart, but the search can
  continue past the next starting slot.
- The heap stores estimated costs in tenths of a unit, rounded towards zero. A cheaper
  route can replace an existing one only if this stored cost decreases and the node is
  still in the heap. The search stops early if the cheapest open node exceeds the cost
  cutoff.

## Crossing an obstacle

`path_choose_vault_marker` considers up to 32 markers. It projects the actor onto each eligible
upright span and leaves a margin at the ends when possible. Distance perpendicular to the
marker's left axis weighs three times as much as distance along it.

`path_align_animation_starts` places the second animation so the unit starts both
animations at the same world position and facing. Both animations must exist. If the
ground probe misses, the function still supplies the position and sets the node index to `NONE`.

## Cost near an attractor

`path_attractor_sample_segment` uses the vector from the attractor to the start when
projecting onto the segment. This reverses the sign of the usual nearest-point projection.
A fraction below 0 or above 1 selects the end point in both cases. A segment of zero
length gives the start.
`path_segment_cost_modifier` uses the same sign. Its contribution falls from the weight at
the centre to zero at the radius.

[path.cpp](../../src/path.cpp) · [path_search_heap.cpp](../../src/path_search_heap.cpp) · [path_transitions.cpp](../../src/path_transitions.cpp)
