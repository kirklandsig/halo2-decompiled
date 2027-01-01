# Antennas

An antenna is a chain of points called nodes. It hangs from a marker, an attachment
point on an object. The pool holds 12 antennas. A swinging antenna normally moves for
just four frame updates. The game draws no antenna.

In `s_chain_record` the nodes start at `0x1c`. Each node occupies `0x20` bytes and holds
a position, velocity, texture scale and two 16-bit integers. The 21 slots take the
record to `0x2bc` bytes. One node belongs to each segment and one to the tip. A chain with fewer
than two segments stays fixed.

`antenna_simulate` first calls `antenna_follow_marker`. If the marker moves more than
one unit along any axis, all nodes move by the full displacement. The simulation then
anchors the first node to the marker. If the antenna definition supplies physics
settings, [`physics_move_point`](bouncing_points.md) advances each later node using its velocity.

Each later node blends a point one segment length from its predecessor with a rotated
rest position. Node `i` uses the length and stiffness of segment `i` but the rest offset
of segment `i - 1`. The tip uses the last segment for both. The first rest offset rotates
from vertical toward the marker's forward direction. Each later offset rotates from
vertical toward the link before it.

The product of the chain and segment stiffness gives the weight of the rest position.
Each node's displacement after the marker shift, divided by the step time, gives its
next velocity.

Each frame with positive elapsed game time, `game_loop_frame_update` calls
`object_widgets_update_frame`. The antenna handler, `antennas_chains_advance_all`,
increments each swinging chain's idle count. If the chain has an object index and the
count is below five, it runs one step of at most 1/15 second. On the fifth update the step stops
until the signed 16-bit count wraps to a negative value.

`antenna_catch_up` resets a swinging chain's count. If the count exceeds five, it first
runs three steps of 1/20 second each. At exactly five it just resets the count. The table
of widget types holds the function, but nothing calls it.

`antenna_queue_draw` submits the antenna only for the view group (0). If the transparent
queue has room, it sorts the entry by the depth of the marker's last recorded position.
For a fixed chain that position stays at the world origin. The draw callback is empty.

[game_loop.cpp](../../src/main/game_loop.cpp) · [object_widgets.cpp](../../src/effects/object_widgets.cpp) · [flexible_chain.cpp](../../src/effects/flexible_chain.cpp) · [render_device.cpp](../../src/rendering/render_device.cpp)
