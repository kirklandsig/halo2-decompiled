# Antennas

The pool holds 12 antennas. In `s_chain_record` the nodes start at `0x1c`. Each node has a
position, velocity, texture scale and two shorts, a stride of `0x20`. The 21 slots take the
record to `0x2bc` bytes. One node belongs to each segment and one to the tip. A chain with fewer
than two segments stays fixed.

`antenna_follow_marker` moves the whole chain when the marker jumps more than one unit on any
axis. During a normal step `antenna_simulate` anchors the first node. With a physics tag,
`physics_move_point` advances each later node using its velocity. Each later node blends a
point one segment length from its predecessor with the rotated rest position. More stiffness
gives the rest position more weight. Displacement divided by the step time gives the next
velocity.

The ordinary step lasts at most 1/15 second. Each frame with positive elapsed game time adds
one to a swinging chain's idle count. From the fifth frame onward, the count keeps rising
but the simulation skips its ordinary step. `antenna_catch_up` resets the count. If the
count exceeds five, it first runs three steps of 1/20 second each.

The draw queue accepts the antenna in group 0, but the queued
callback is empty.

[game_loop.cpp](../../src/game_loop.cpp) · [object_widgets.cpp](../../src/object_widgets.cpp) · [flexible_chain.cpp](../../src/flexible_chain.cpp)
