/* Testing points and segments against spheres, cylinders and prisms. Particle emitters also use
   this file to place new particles as their source moves. */

#ifndef COLLISION_SHAPE_TESTS_H
#define COLLISION_SHAPE_TESTS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum
{
	k_prism_vertex_limit = 8,
	k_prism_projection_side_count = 2,
	k_collision_shape_array_count = 3,
	k_maximum_collision_shapes = 256
};

/* The source of a shape, copied into the test result. Level geometry, including instances, uses
   NONE for object_index and bsp_key. A biped's capsule has an object but no BSP or surface.
   breakable_index selects a bit in the intact mask. The biped capsule uses 0xff. */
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
struct s_cylinder_shape
{
	s_shape_header header;
	point3f origin;
	union
	{
		vector3f vector;
		struct { real axis_x, axis_y, axis_z; }; /* The capsule builder writes each component separately. */
	};
	real radius;
};

/* A sphere in the collection can also cap a cylinder to form a capsule. */
struct s_sphere_shape
{
	s_shape_header header;
	point3f center;
	real radius;
};

/* A slab that rises by thickness from a plane, with a convex polygon on that plane as its outline. The
   polygon is flattened onto two axes: axis is the one left out, and side is 1 if the plane's normal points
   along it. */
struct s_prism_shape
{
	s_shape_header header;
	plane3f plane;
	real thickness;
	short axis;
	byte side;
	byte padding;
	long point_count;
	point2f points[k_prism_vertex_limit];
};

/* The builders use named counts and the tests index the same counts by shape type. */
struct s_collision_shape_collection
{
	union
	{
		short counts[k_collision_shape_array_count];
		struct
		{
			short sphere_count;
			short cylinder_count;
			short prism_count;
		};
	};
	byte unknown06[2];
	s_sphere_shape spheres[k_maximum_collision_shapes];
	s_cylinder_shape cylinders[k_maximum_collision_shapes];
	s_prism_shape prisms[k_maximum_collision_shapes];
};

/* The segment test copies the nearest qualifying shape's header and gives the hit position and plane.
   A cylinder gives its side plane even at an end. A prism gives its outer plane even at a side. */
struct s_ray_shape_result
{
	s_shape_header header;
	real time; /* fraction of the displacement */
	point3f position;
	plane3f plane;
};

CHECK_SIZE(s_shape_header, 0x10);
CHECK_SIZE(s_sphere_shape, 0x20);
CHECK_SIZE(s_cylinder_shape, 0x2c);
CHECK_SIZE(s_prism_shape, 0x6c);
CHECK_SIZE(s_collision_shape_collection, 0xb808);

struct s_shape_result;
struct s_particle_emitter_definition;
struct s_particle_emitter_datum;
struct s_particle_system_datum;
struct s_effect_particle_system_definition;

/* Writes the deepest shape's header, penetration depth and plane. Equal depths favor the first
   shape tested, in sphere, cylinder, then prism order. Returns false and leaves the result
   untouched if the point is outside all shapes. */
bool __fastcall collision_find_deepest_penetration(
	s_collision_shape_collection const *shapes, point3f const *point, s_shape_result *result);

/* Tests from start to start + direction. Returns the nearest hit whose normal has a dot product
   below -0.0001 with that displacement, including hits at time zero.
   A miss writes time 1 and the endpoint, leaving the header and plane untouched. */
bool __fastcall collision_trace_shapes(
	s_collision_shape_collection const *shapes, point3f const *start, vector3f const *direction,
	s_ray_shape_result *result);

/* Returns the emitter's offset, in the space of its source. */
vector3f *__fastcall particle_emitter_local_translation(s_particle_emitter_definition *definition);

enum
{
	_emitter_yaw = 0,
	_emitter_pitch = 1
};

/* Returns the two angles that turn the emitter from its source: yaw, then pitch, in radians. */
real *__fastcall particle_emitter_get_angles(s_particle_emitter_definition *definition);

/* Tells whether the definition allows new particles to be spread along the way that the emitter moved. */
long __fastcall particle_definition_can_interpolate(s_effect_particle_system_definition const *definition);

/* Tells whether the system was emitting at the last update, so that its last position can be used. */
long __fastcall particle_system_has_previous_emission(s_particle_system_datum const *system);

/* Places the emitter by the transform of its source and the offset and angles of its definition. The scale
   of the transform is not used. Without a source the emitter stays where it is. */
void __fastcall particle_emitter_set_transform(
	s_particle_emitter_definition *definition, s_particle_emitter_datum *emitter, transform4x3f const *source);

#endif
