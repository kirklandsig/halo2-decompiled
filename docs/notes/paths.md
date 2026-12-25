# Path search and obstacle markers

The heap and the hash table in `path_search_run` serve different purposes. The heap chooses the
cheapest open node. The table finds a node again when another route reaches its sector.

- The first heap entry is at index 1. An empty heap has a count of 1. Removing a node sets its
  `heap_index` to `NONE`. The last entry moves to the root and sifts down if anything remains.
- A sector starts at `(node_index & 511) * 8`. A collision advances one slot with `(hash + 1) & 4095`. The spacing of eight leaves room between starting slots. It places no limit of eight on
  the probe.
- A cheaper quantized cost can update an existing candidate while it still has a heap entry. The
  search can stop on cost before it reaches the destination.

## Crossing an obstacle

`path_choose_vault_marker` considers up to 32 markers. It projects the actor onto each eligible
upright span and leaves a margin at the ends when possible. Distance perpendicular to the
marker's left axis weighs three times as much as distance along it.

`path_align_animation_starts` finds a placement for the second animation that gives both
animations the same starting pose in the world. Both animations must exist. A missed ground
probe still leaves a position, with the node index set to `NONE`.

## Cost near an attractor

`path_attractor_sample_segment` uses the vector from the attractor to the start when
projecting onto the segment. That reverses the usual sign. A fraction outside the range
from 0 to 1 selects the end on either side. A segment of zero length gives the start.
`path_segment_cost_modifier` uses the same sign. Its contribution falls from the weight at
the centre to zero at the radius.

[path.cpp](../../src/path.cpp) · [path_search_heap.cpp](../../src/path_search_heap.cpp) · [path_transitions.cpp](../../src/path_transitions.cpp)
