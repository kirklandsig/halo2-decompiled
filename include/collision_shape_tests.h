/* Tests points and lines against a collection of collision shapes: spheres, cylinders and prisms. */

#ifndef COLLISION_SHAPE_TESTS_H
#define COLLISION_SHAPE_TESTS_H

#include "base_definitions.h"

struct s_shapes;
union point3f;
struct s_shape_result;
union vector3f;
struct s_ray_shape_result;
struct s_particle_emitter_offsets;
struct s_particle_emission_flags;
struct s_particle_emitter_frame;
struct transform4x3f;

/* Finds the shape in which a point lies deepest. Returns false and leaves the result alone if the point is
   outside all of them. In the types, 0 is a sphere, 1 a cylinder and 2 a prism. */
bool __fastcall collision_find_deepest_penetration(
	s_shapes const *shapes, point3f const *point, s_shape_result *result);

bool __fastcall collision_trace_shapes(
	s_shapes const *shapes, point3f const *start, vector3f const *direction, s_ray_shape_result *result);

/* Returns the emitter's offset, in the space of its source. */
vector3f *__fastcall particle_emitter_local_translation(s_particle_emitter_offsets *object);

/* Returns the two angles that turn the emitter from its source: yaw, then pitch. */
real *__fastcall particle_emitter_get_angles(s_particle_emitter_offsets *object);

/* Tells whether the definition allows new particles to be spread along the way that the emitter moved. */
long __fastcall particle_definition_can_interpolate(s_particle_emission_flags const *object);

/* Tells whether the system was emitting at the last update, so that its last position can be used. */
long __fastcall particle_system_has_previous_emission(s_particle_emission_flags const *object);

/* Places the emitter by the transform of its source and the offset and angles of its definition. The scale
   of the transform is not used. Without a source the emitter stays where it is. */
void __fastcall particle_emitter_set_transform(
	s_particle_emitter_offsets *object, s_particle_emitter_frame *frame, transform4x3f const *source);

#endif
