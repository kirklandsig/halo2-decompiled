# Cloth

A cloth has room for 128 vertices, four words of pin bits and six attachments.
`cloth_choose_attachments` sorts markers along z, or x with flag bit 1, and pairs them with the
first column. The six slots of the order array have only four explicit initializers. The fifth
and sixth original markers therefore use index zero and follow the first marker.

The rest shape settles for five steps. During play `cloths_update` takes one step per frame
with positive elapsed game time. A jump over 0.4 units carries the whole grid along and
cancels its motion. At object speed 1.5 or higher loose vertices also lose their own motion.
Below that speed, the difference between current and previous positions carries motion forward
with damping, gravity and wind.

`cloth_solve_links` takes 1 to 15 passes according to speed. A free endpoint takes twice the
correction when its partner is pinned. A correction over two units before doubling resets the
cloth and adds a pass.

Wind direction is shared. It can turn by up to 0.15 radians per render frame and stays at
least 20 degrees from vertical. Each vertex adds the new triangle normals to its normal from
the previous frame update. The back face draws with reversed normals. The wearer does not see
the cloth in first person.

[game_loop.cpp](../../src/game_loop.cpp) · [object_widgets.cpp](../../src/object_widgets.cpp) · [flexible_surface.cpp](../../src/flexible_surface.cpp) · [cloth_pool.cpp](../../src/cloth_pool.cpp)
