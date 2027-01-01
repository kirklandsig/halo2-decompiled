# Vectors, rotations, shapes and random numbers

Everything that has a place, a direction or a color uses the arithmetic of this folder: a camera that turns, a shot that spreads, a door that slows down before it stops.
A point has the coordinates x, y and z. A direction or movement, a vector, has the components i, j and k in the same order, and z points up.
Angles are in radians.
A transform places one coordinate system in another: a scale, three axes (forward, left and up) and a position.

## How it works

- **Transforms.** [`transform4x3f_apply_point`](matrix4x3.cpp) takes a point from an object's own coordinates into the world.
  [`matrix4x3_concatenate`](matrix_products.cpp) joins two transforms. It takes the parent's transform first and the child's second,
  but applies the child's first. This is how a hand follows an arm and the arm a body.
- **Rotations.** Besides the three axes there are yaw, pitch and roll, and quaternions, four numbers for one rotation.
  [`matrix4x3_from_euler_angles`](matrix4x3.cpp) builds the axes from angles. [`quaternion_blend_linear`](quaternion_and_segment_math.cpp)
  finds a rotation between two others.
- **Smooth movement.** [`real_approach_with_acceleration`](motion_smoothing.cpp) moves a number toward its target with limits on speed and
  acceleration, for devices and weapon sway. [`vector3f_turn_with_acceleration`](motion_smoothing.cpp) turns the aim.
  [`curve_evaluate_transition`](curve_tables.cpp) and
  [`curve_evaluate_periodic`](curve_tables.cpp) read ready-made curves, such as fades and waves, from tables of 1024 samples.
- **Random numbers.** [`random_initialize`](random_numbers.cpp) sets up two seeds. In a
  [synchronous game](../../network/simulation/README.md), each client must match the host's `deterministic_seed` at every tick.
  `local_seed` is for choices that can differ between machines, such as the spectator camera's angle.
  [`random_vector_in_cone`](random_numbers.cpp) picks a random direction within a cone around a given direction.
- **Directions in 17 bits.** For network messages, [`direction_pack_unit_vector`](direction_quantization.cpp) finds which of the 20 faces
  of an icosahedron a direction crosses and stores the face with a point on a grid of 64 by 64.
  [`direction_unpack_unit_vector`](direction_dequantization.cpp) turns that back into a direction.
- **Checks.** [`motion_state_is_valid`](real_math_validity.cpp) checks a player's motion received over the network.
  It requires an entity identifier, a finite position and finite velocities. For forward and up,
  the squared lengths must differ from 1 by less than 0.001 and the dot product from 0 by less than 0.001.

The console rounds at certain steps of a calculation, and another processor can round elsewhere. Headers such as
[float_rounding.h](../../../include/base/math/float_rounding.h) mark these places, so that things move alike in the version for the PC.

## Where to start

- [real_math_types.h](../../../include/base/math/real_math_types.h) shows the types for points, vectors, colors and transforms, with the small functions on them.
- [matrix4x3.cpp](matrix4x3.cpp) shows how a transform works. The note on [axes and bounds](../../../docs/notes/axes_and_bounds.md) is about
  angles and boxes.
- [quaternion_and_segment_math.cpp](quaternion_and_segment_math.cpp) shows distances to segments and whether a segment or ray meets a
  sphere.
- [polygon2d_geometry.cpp](polygon2d_geometry.cpp) shows hulls, clipping and points inside a polygon.
- [two_bone_chain.cpp](two_bone_chain.cpp) shows how an arm bends to reach a target. If both bones and the distance from root to target
  exceed 0.01 units, the function pulls the target in to at most 98% of the combined bone length.
- Packed numbers travel in the bit streams of [base](../README.md). The shapes for collisions between bodies are in [physics_library/shapes](../../physics_library/shapes/README.md).

## The files

### Numbers, curves and smooth movement

| File | What it holds |
| --- | --- |
| [curve_tables.cpp](curve_tables.cpp) [.h](../../../include/base/math/curve_tables.h) | Interpolates between samples of repeating waves, noise and transitions |
| [motion_smoothing.cpp](motion_smoothing.cpp) [.h](../../../include/base/math/motion_smoothing.h) | Moves numbers and directions toward a target with limits on speed and acceleration |
| [clamped_inverse_lerp.cpp](clamped_inverse_lerp.cpp) [.h](../../../include/base/math/clamped_inverse_lerp.h) | Tells how far a number lies between two others, from 0 to 1 |
| [clamped_arccosine.cpp](clamped_arccosine.cpp) [.h](../../../include/base/math/clamped_arccosine.h) | Clamps a cosine to the range from -1 to 1 before finding the angle |
| [real_quantization.cpp](real_quantization.cpp) [.h](../../../include/base/math/real_quantization.h) | Turns numbers within known limits into small integers and back |
| [real_math_validity.cpp](real_math_validity.cpp) [.h](../../../include/base/math/real_math_validity.h) | Checks numbers, directions, motion and player controls and shortens overly long vectors |

### Random numbers

| File | What it holds |
| --- | --- |
| [random_numbers.cpp](random_numbers.cpp) [.h](../../../include/base/math/random_numbers.h) | Sets up the two random seeds and draws random directions |
| [random_fraction.cpp](random_fraction.cpp) [.h](../../../include/base/math/random_fraction.h) | Scales the new seed's upper 16 bits to a fraction from zero through one |
| [random_real_between.cpp](random_real_between.cpp) | Draws a random real between two bounds |

### Vectors and directions

| File | What it holds |
| --- | --- |
| [euler_vector_conversion.cpp](euler_vector_conversion.cpp) [.h](../../../include/base/math/euler_vector_conversion.h) | Converts yaw, pitch and roll into forward and up directions |
| [orthonormal_vectors.cpp](orthonormal_vectors.cpp) [.h](../../../include/base/math/orthonormal_vectors.h) | Checks that forward and up have unit length and meet at right angles |
| [vector_angle_and_perpendicular.cpp](vector_angle_and_perpendicular.cpp) [.h](../../../include/base/math/vector_angle_and_perpendicular.h) | Measures angles and finds perpendicular directions, including the one closest to world up |
| [vector_dominant_axis.cpp](vector_dominant_axis.cpp) [.h](../../../include/base/math/vector_dominant_axis.h) | Finds the largest absolute vector component, choosing the last on ties |
| [vector_distance.cpp](vector_distance.cpp) | Measures the distance between two points in space |
| [vector3d_compression.cpp](vector3d_compression.cpp) [.h](../../../include/base/math/vector3d_compression.h) | Packs directions into 32 bits and restores them to unit length |
| [direction_quantization.cpp](direction_quantization.cpp) [.h](../../../include/base/math/direction_quantization.h) | Encodes a unit direction as a face number and two grid coordinates |
| [direction_dequantization.cpp](direction_dequantization.cpp) | Recovers a unit direction from its 17-bit representation |
| [direction_quantized_comparison.cpp](direction_quantized_comparison.cpp) | Checks whether two packed directions agree within about thirteen degrees |
| [icosahedron_faces.cpp](icosahedron_faces.cpp) [.h](../../../include/base/math/icosahedron_faces.h) | Finds which face of an icosahedron a direction crosses |

### Transforms and rotations

| File | What it holds |
| --- | --- |
| [matrix4x3.cpp](matrix4x3.cpp) [.h](../../../include/base/math/matrix4x3.h) | Converts between coordinate frames, rotations and poses and rotates the light at a point |
| [matrix_products.cpp](matrix_products.cpp) [.h](../../../include/base/math/matrix_products.h) | Combines transforms and moves points and planes between coordinate systems |
| [vector_basis_and_quaternion.cpp](vector_basis_and_quaternion.cpp) [.h](../../../include/base/math/vector_basis_and_quaternion.h) | Builds perpendicular axes, limits and splits vectors and calculates quaternion rotations |
| [quaternion_and_segment_math.cpp](quaternion_and_segment_math.cpp) [.h](../../../include/base/math/quaternion_and_segment_math.h) | Blends rotations, combines transforms, measures distances to segments and tests spheres and triangles |
| [two_bone_chain.cpp](two_bone_chain.cpp) [.h](../../../include/base/math/two_bone_chain.h) | Bends two joined bones, such as an arm, so that the end reaches a target |

### Shapes and boxes

| File | What it holds |
| --- | --- |
| [polygon2d_geometry.cpp](polygon2d_geometry.cpp) [.h](../../../include/base/math/polygon2d_geometry.h) | Builds convex hulls, clips polygons and tests whether points lie inside them |
| [polygon_clip_and_projection.cpp](polygon_clip_and_projection.cpp) [.h](../../../include/base/math/polygon_clip_and_projection.h) | Clips a polygon against a plane and drops or restores one coordinate of its points |
| [box3f_points_and_edges.cpp](box3f_points_and_edges.cpp) [.h](../../../include/base/math/box3f_points_and_edges.h) | Expands a box to contain points and lists its twelve edges |
| [box2f_include_points.cpp](box2f_include_points.cpp) [.h](../../../include/base/math/box2f_include_points.h) | Grows a flat box until it holds every point of a list |
| [bounding_sphere.cpp](bounding_sphere.cpp) [.h](../../../include/base/math/bounding_sphere.h) | Finds a sphere that holds every point of a list, not always the smallest |

### Colors and pixels

| File | What it holds |
| --- | --- |
| [color_conversion.cpp](color_conversion.cpp) [.h](../../../include/base/math/color_conversion.h) | Converts red, green and blue to hue, saturation and value and back and unpacks pixels |
| [color_interpolation.cpp](color_interpolation.cpp) [.h](../../../include/base/math/color_interpolation.h) | Blends colors through RGB or HSV and applies an optional tint |
| [color_packing.cpp](color_packing.cpp) [.h](../../../include/base/math/color_packing.h) | Packs opacity, red, green and blue into four bytes per pixel |

### Headers with small calculations

| File | What it holds |
| --- | --- |
| [value_limits.h](../../../include/base/math/value_limits.h) | Smaller or larger of two values and a value kept between two limits |
| [angles.h](../../../include/base/math/angles.h) | Angle constants in radians and the difference between two angles, the short way around |
| [interpolate_linear.h](../../../include/base/math/interpolate_linear.h) | Inline calculation for blending two values or extending beyond them |
| [floor_to_long.h](../../../include/base/math/floor_to_long.h) | Inline calculation that rounds a real number down to an integer |
| [x87_round.h](../../../include/base/math/x87_round.h) | Rounds a real number to an integer using the current rounding mode |
| [vector_magnitudes.h](../../../include/base/math/vector_magnitudes.h) | Planar vectors and lines, and lengths, distances and scaling of vectors |
| [vector_products.h](../../../include/base/math/vector_products.h) | Calls for vector arithmetic, rotations, midpoints, offsets and plane construction |
| [vector_scale.h](../../../include/base/math/vector_scale.h) | Call for scaling a three-dimensional vector in place |
| [vector_split.h](../../../include/base/math/vector_split.h) | Call for splitting a vector into components parallel and perpendicular to a normal |
| [vector_angles.h](../../../include/base/math/vector_angles.h) | Call for converting yaw and pitch into a unit direction |
| [normalize3d.h](../../../include/base/math/normalize3d.h) | Calls to scale a vector or normalize it and return its original length |
| [reciprocal_normalize.h](../../../include/base/math/reciprocal_normalize.h) | Vector normalization using the processor's approximate reciprocal square root |
| [dot_product_jki.h](../../../include/base/math/dot_product_jki.h) | Dot product that adds component products in the order j, k, i |
| [vector2f_products.h](../../../include/base/math/vector2f_products.h) | Calls for planar dot products, cross products and rotations |
| [vector2f_normalize.h](../../../include/base/math/vector2f_normalize.h) | Calls to scale and normalize horizontal directions stored as `vector2f` |
| [point2f_normalize.h](../../../include/base/math/point2f_normalize.h) | Calls to scale and normalize directions stored as pairs of point coordinates |
| [axis_rotation.h](../../../include/base/math/axis_rotation.h) | Calls to turn a three-dimensional vector about a unit axis |
| [axis_rotation_matrix.h](../../../include/base/math/axis_rotation_matrix.h) | Call to build a rotation matrix for a turn about a unit axis |
| [matrix_transform.h](../../../include/base/math/matrix_transform.h) | Inline calls to transform directions, points and planes between coordinate systems |
| [projection_axis.h](../../../include/base/math/projection_axis.h) | Call to choose the projection axis that preserves the most area |
| [box_points.h](../../../include/base/math/box_points.h) | Calls to expand boxes around points and find a three-dimensional box's center |
| [segment_sphere.h](../../../include/base/math/segment_sphere.h) | Test for whether a line segment starts inside or enters a sphere |

### Records and declarations

| File | What it holds |
| --- | --- |
| [real_math_types.h](../../../include/base/math/real_math_types.h) | Point, vector, color and transform records with geometry and random number calls |
| [float_rounding.h](../../../include/base/math/float_rounding.h) | Marks where a result is rounded to single precision and where it keeps more digits |
| [unrounded_products.h](../../../include/base/math/unrounded_products.h) | Squared length of a vector that keeps its extra digits until the square root |
| [estimate_instructions.h](../../../include/base/math/estimate_instructions.h) | Names for the processor's quick estimates of a reciprocal and its square root |
| [square_root_estimate.h](../../../include/base/math/square_root_estimate.h) | Constant for a quick estimate of a square root |
