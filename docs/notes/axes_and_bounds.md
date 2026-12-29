# Axes and bounds

`angles_get_forward_and_up` takes yaw, pitch and roll in radians. `yaw_pitch_get_forward_and_up`
puts the output arguments first and supplies zero roll. Both build a matrix and copy forward
before up.

`camera_tumbling_axes_update` rotates an existing basis. Each second contributes 0.5 radians
about the camera's forward axis followed by 0.3 about its up axis. Both rotations act on all
three vectors of `g_camera_tumbling_axes`. Reversing the rotations generally gives a different
result. [`game_loop_frame_update`](../../src/main/game_loop.cpp) calls the function before
drawing if game time has advanced. The camera still has the previous frame's interface
view, whose forward and up vectors are the world's forward and up vectors. Nothing else
reads `g_camera_tumbling_axes`.

`box3f_include_points` extends the supplied bounds. Existing extrema survive if the new points
lie inside. In the corner numbers, bits 0, 1 and 2 select the high x, y and z bounds. Each edge
connects corners that differ in one bit. `box3f_get_edges` writes four edges on the lower face,
four joining the faces and four on the upper face. It ignores `maximum_edge_count`. The
destination needs room for all 12.

[euler_vector_conversion.cpp](../../src/base/math/euler_vector_conversion.cpp) · [render_lights_shadows_sky.cpp](../../src/rendering/render_lights_shadows_sky.cpp) · [box3f_points_and_edges.cpp](../../src/base/math/box3f_points_and_edges.cpp)
