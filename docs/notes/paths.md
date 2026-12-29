# Path search and obstacle markers

The heap and the hash table in `path_search_run` serve different purposes. The heap chooses the
cheapest open node, one still waiting for the search to explore it. The table looks up
nodes by sector. If either the stored node or the incoming link sets `uses_entry_position`,
the stored entry point must also lie within 0.3 units of the start of the link.

- The first heap entry is at index 1. An empty heap has a count of 1. Removing a node sets its
  `heap_index` to `NONE`. The last entry moves to the root and sifts down if anything remains.
- The first hash slot for a sector is `(node_index & 511) * 8`. On a collision the search
  tries `(hash + 1) & 4095`. Starting slots are eight entries apart, but the search can
  continue past the next starting slot.
- The heap stores estimated costs in tenths of a unit, rounded towards zero. A cheaper
  route can replace an existing one only if this stored cost decreases and the node is
  still in the heap.
- With a destination, the search stops when it removes a node in the goal sector.
  Otherwise it checks the node's unrounded estimated cost against a cutoff. The cutoff
  is the estimated cost of the closest node plus ten times its distance to the goal,
  using at least 5 units for that distance. For a goal without a radius, such as a firing
  position, the start always counts as the closest node. The search stops if the cost
  exceeds the cutoff. Without a destination it skips both tests.

## Crossing an obstacle

`path_choose_vault_marker` considers up to 32 vault markers of the kinds allowed by the
actor's movement settings. A marker qualifies if the dot product of its forward axis and
world up exceeds 0.95.

The span starts at the marker and runs along its up axis for the length of its scale.
A nonpositive scale gives just the marker position. The function projects the actor onto
the span and keeps a margin at each end only if the span is longer than twice the margin.

The marker with the lowest weighted distance wins. The function multiplies the distance
to the projected point by `3 / (1 + 2 * abs(c))`, where `c` is the dot product of the
direction back to the actor and the marker's left axis. The multiplier is 3 perpendicular
to that axis and 1 along it.

`path_align_animation_starts` places the second animation so the unit starts both
animations at the same world position and facing. Each must exist or have `idle` to stand in
for it. The function probes the ground only if the caller requests a path location or
sector index.
On a miss it still succeeds. The location receives the second animation's placement in
world coordinates and the sector index receives `NONE`, if requested.

## Cost near a repeller

`path_repeller_sample_segment` uses the vector from the repeller to the start when
projecting onto the segment. This reverses the sign of the usual nearest-point projection.
A fraction below 0 or above 1 selects the end point in both cases. A segment of zero
length gives the start.

`path_segment_cost_modifier` uses the same sign. A repeller is a point with a radius
and a weight that makes nearby routes more expensive. The modifier varies linearly from
the weight at the center to zero at the radius. It stays zero outside. The search
multiplies the segment length by one plus the modifier.

For a segment on an object with path coordinates of its own, the modifier comes out wrong. The
function converts the end of the segment from world coordinates, although the search passes it
in the object's.

[path.cpp](../../src/ai/movement/path.cpp) · [path_search_heap.cpp](../../src/ai/movement/path_search_heap.cpp) · [path_transitions.cpp](../../src/ai/movement/path_transitions.cpp)
