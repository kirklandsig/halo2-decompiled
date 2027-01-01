# Cloth

A cloth has room for 128 vertices and six attachments. Four 32-bit integers hold one bit per
vertex to mark which vertices follow attachment points on the object, called markers.
`cloth_choose_attachments` sorts the markers by increasing z, or by increasing x with bit 1
of the cloth definition's `flags` set. It pairs them with vertices in the first column.
Before sorting, the six entries of `order` are `{0, 1, 2, 3, 0, 0}`.
The indices move with the markers during sorting. The vertices paired with the fifth and
sixth original markers therefore follow the first original marker.

The marker source can be the object, a parent or a carrier. Placement fails if the source
lacks the named marker. Otherwise `cloth_place_on_object`
places the rest shape at the center of the object's bounds. It calls `cloth_solve_links`
five times to settle the grid. Each link has a target distance between two vertices.
The solver moves the free vertices toward that distance.

During play `cloths_update` takes one step per frame with positive elapsed game time.
It solves the links, moves the vertices, updates their normals and checks whether to
delete the cloth. The step size does not depend on the elapsed time.

`cloth_follow_object` runs before the first pass over the links and after each pass.
If the center of the object's bounds moves more than 0.4 world units from its stored
position, the whole grid moves with it and loses its own motion. The stored position
starts at zero. On the first call this can add the center to the vertices a second time.
The function reads the linear speed of the root
object at the top of the parent chain and pins the attached vertices to their markers.

At a root speed of 1.5 world units per second or higher, `cloth_move_vertices` sets every
vertex's previous position to its current position. Below that speed, loose vertices
carry forward the damped difference between those positions and add gravity and wind.

`cloth_solve_links` adds three times the root speed to `iterations` in the cloth definition.
It drops the fractional part and limits the initial pass count to 1 through 15.
A free endpoint takes twice the correction when its partner is pinned. If the estimated
correction before doubling exceeds two world units in magnitude, the solver restores the
rest shape, reattaches the cloth and adds a pass.

All cloths share the wind direction and strength. Once per new render frame, `cloth_get_wind`
rotates the direction by up to 0.15 radians about a random axis. It then keeps the direction
at least 20 degrees from straight up or down. Each call adjusts the shared strength and
scales the wind for that cloth.

A normal is a vector perpendicular to a surface. `cloth_update_normals` adds each triangle's
unit normal to the stored normals of its three vertices without clearing them first.
It normalizes each sum and uses the forward direction if the sum is shorter than 0.0001.
The back face draws with reversed normals. In first person, the cloth is hidden if its
root object is a biped controlled by the local player viewing it.

[game_loop.cpp](../../src/main/game_loop.cpp) · [object_widgets.cpp](../../src/effects/object_widgets.cpp) · [flexible_surface.cpp](../../src/effects/flexible_surface.cpp) · [cloth_pool.cpp](../../src/effects/cloth_pool.cpp)
