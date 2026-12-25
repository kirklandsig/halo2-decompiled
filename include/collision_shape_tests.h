/* Tests points and lines against a collection of collision shapes: spheres, cylinders and prisms. */

#ifndef COLLISION_SHAPE_TESTS_H
#define COLLISION_SHAPE_TESTS_H

#include "base_definitions.h"

#include "real_math_types.h"
#include "layout_checks.h"

/* What a shape comes from, copied into the result of a test: the object, the packed key of the BSP in its
   collision model, the surface, the surface's flags, its breakable surface number and its material. */
struct s_shape_header
{
	long object_index;
	long bsp_key;
	long surface_index;
	byte surface_flags;
	byte breakable_index;
	short material_index;
};

/* A segment (origin and vector) with a radius. The tests treat it as a cylinder with flat ends; where round
   ends are needed, the collection holds spheres for them. */
struct s_collision_cylinder
{
	s_shape_header header;
	point3f origin;
	vector3f vector;
	real radius;
};

struct s_collision_sphere
{
	s_shape_header header;
	point3f center;
	real radius;
};

/* A slab that rises by thickness from a plane, with a convex polygon on that plane as its outline. The
   polygon is flattened onto two axes: axis is the one left out, and side is 1 if the plane's normal points
   along it. */
struct s_collision_prism
{
	s_shape_header header;
	plane3f plane;
	real thickness;
	short axis;
	byte side;
	byte padding;
	long point_count;
	point2f points[8];
};
/* The builders use named counts and the tests index the same counts by shape type. */
struct s_collision_shape_collection
{
	union
	{
		short counts[3];
		struct { short sphere_count, cylinder_count, prism_count; };
	};
	byte unknown06[2];
	s_collision_sphere spheres[256];
	s_collision_cylinder cylinders[256];
	s_collision_prism prisms[256];
};
struct s_ray_shape_result
{
	s_shape_header header;
	real time;
	point3f position;
	plane3f plane;
};

CHECK_SIZE(s_shape_header, 0x10);
CHECK_SIZE(s_collision_sphere, 0x20);
CHECK_SIZE(s_collision_cylinder, 0x2c);
CHECK_SIZE(s_collision_prism, 0x6c);
CHECK_SIZE(s_collision_shape_collection, 0xb808);
union point3f;
struct s_shape_result;
union vector3f;
struct s_particle_emitter_offsets;
struct s_particle_system_flags_view;
struct s_particle_definition_flags_view;
struct s_particle_emitter_frame;
struct transform4x3f;

/* Finds the shape in which a point lies deepest. Returns false and leaves the result alone if the point is
   outside all of them. In the types, 0 is a sphere, 1 a cylinder and 2 a prism. */
bool __fastcall collision_find_deepest_penetration(
	s_collision_shape_collection const *shapes, point3f const *point, s_shape_result *result);

bool __fastcall collision_trace_shapes(
	s_collision_shape_collection const *shapes, point3f const *start, vector3f const *direction, s_ray_shape_result *result);

/* Returns the emitter's offset, in the space of its source. */
vector3f *__fastcall particle_emitter_local_translation(s_particle_emitter_offsets *object);

/* Returns the two angles that turn the emitter from its source: yaw, then pitch. */
real *__fastcall particle_emitter_get_angles(s_particle_emitter_offsets *object);

/* Tells whether the definition allows new particles to be spread along the way that the emitter moved. */
long __fastcall particle_definition_can_interpolate(s_particle_definition_flags_view const *definition);

/* Tells whether the system was emitting at the last update, so that its last position can be used. */
long __fastcall particle_system_has_previous_emission(s_particle_system_flags_view const *system);

/* Places the emitter by the transform of its source and the offset and angles of its definition. The scale
   of the transform is not used. Without a source the emitter stays where it is. */
void __fastcall particle_emitter_set_transform(
	s_particle_emitter_offsets *object, s_particle_emitter_frame *frame, transform4x3f const *source);

#endif
