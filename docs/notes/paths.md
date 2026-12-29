# Path search and obstacle markers

`path_search_run` looks for a route across sectors, patches of surface an actor can travel on.
A node records a way into a sector. The heap chooses the open node with the lowest estimated
cost. Open nodes are those still waiting to be explored. The hash table finds nodes by sector,
including those already explored. If either the stored node or the incoming link sets `uses_entry_position`,
the stored entry point must also lie within 0.3 units of the start of the link.

- The first heap entry is at index 1. An empty heap has a count of 1. Removing a node sets its
  `heap_index` to `NONE`. The last entry moves to the root and sifts down if anything remains.
- The first hash slot for a sector is `(sector_index & 511) * 8`. On a collision the search
  tries `(hash + 1) & 4095`. Starting slots are eight entries apart, but the search can
  continue past the next starting slot.
- The estimated cost is the cost so far plus the straight distance to the goal, if any.
  The heap stores it in tenths of a unit, rounded towards zero. A cheaper
  route can replace an existing one only if this stored cost decreases and the node is
  still in the heap.
- With a destination, the search stops when it removes a node in the goal sector.
  Otherwise it checks the node's unrounded estimated cost against a cutoff. The cutoff
  is the estimated cost of the closest node plus ten times its distance to the goal,
  using at least 5 units for that distance. For a goal without a radius, such as a firing
  position, the start sets the cutoff for the whole search. The search stops if the cost
  exceeds the cutoff. Without a destination it skips both tests and runs until the heap is empty.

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

A repeller is a point with a radius and a weight that makes nearby routes more expensive.
`path_repeller_sample_segment` uses the vector from the repeller to the start when
projecting onto the segment. This reverses the sign of the usual nearest-point projection.
A fraction below 0 or above 1 selects the end point in both cases. A segment of zero
length gives the start.

`path_segment_cost_modifier` uses the same sign. The modifier varies linearly from
the weight at the center to zero at the radius. It stays zero outside. The search
multiplies the segment length by one plus the modifier.

For a segment on an object with path coordinates of its own, the search passes the end
point in the object's coordinates. The function treats it as a world point and converts
it to the object's coordinates a second time. This can give the wrong cost.

[path.cpp](../../src/ai/movement/path.cpp) · [path_search_heap.cpp](../../src/ai/movement/path_search_heap.cpp) · [path_transitions.cpp](../../src/ai/movement/path_transitions.cpp)
