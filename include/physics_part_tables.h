/* The basic collision shapes that lie inside tag data: a sphere, a shape that places another one by a
   transform, and a capsule. physics_part_tables.cpp constructs those of bipeds and creatures,
   physics_model_shapes.cpp those of a physics model. */

#ifndef PHYSICS_PART_TABLES_H
#define PHYSICS_PART_TABLES_H

#include "base_definitions.h"
#include <xmmintrin.h>
#include "layout_checks.h"

struct s_extent_transform;
struct s_havok_child_ray;
struct s_havok_child_ray_hit;
struct s_havok_child_collidable;

class c_havok_child_ray_result
{
public:
	c_havok_child_ray_result() {}
	char value;
};

struct s_havok_sphere_vertex_layout;
struct s_havok_capsule_vertex_layout;
struct s_havok_shape_transform;
struct s_havok_shape_bounds;
struct s_havok_sphere_cast_answer;
struct s_havok_sphere_cast_segment;
struct s_havok_sphere_ray_hit;
struct s_havok_hit_body_view;
class c_havok_ray_hit_collector;

/* The base of the shapes: a reference count, which the shapes set to 0x80, and the tag element the shape
   belongs to, or 0. */
class c_part
{
public:
	virtual ~c_part() {}
	c_part() : user_value(0) {}
	c_part(void *element) : user_value((long)element) {}
	byte unknown04[2];
	word reference_count;
	long user_value;
};

class __declspec(novtable) c_part_registry : public c_part
{
public:
	c_part_registry() {}
	c_part_registry(void *element) : c_part(element) {}

	virtual unsigned int copy_name(char *buffer, unsigned int size);
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor() = 0;
	virtual void add_referenced_object(dword value);
};

// A shape with a radius around a point or a segment. The sphere and the capsule supply bounds and ray test.
class __declspec(novtable) c_radius_part : public c_part_registry
{
public:
	c_radius_part() {}
	c_radius_part(void *element) : c_part_registry(element) {}

	float radius;

	virtual long shape_kind() const = 0;
	virtual void get_bounds(s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const = 0;
	virtual float reach(__m128 const *direction) const;
	virtual s_havok_sphere_cast_answer cast_ray(s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit) const = 0;
	virtual void collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const;
};

/* The first shape of a pair: a sphere around its own origin. */
class c_physics_sphere_shape : public c_radius_part
{
public:
	virtual ~c_physics_sphere_shape();
	c_physics_sphere_shape() { reference_count = 0x80; }
	c_physics_sphere_shape(void *element) : c_radius_part(element) { reference_count = 0x80; }

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return 4; }
	virtual void get_bounds(s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const;
	virtual s_havok_sphere_cast_answer cast_ray(s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit) const;
	virtual s_havok_sphere_vertex_layout get_descriptor() const;
	virtual __m128 *get_vertices(__m128 *out) const;
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const;
	virtual void get_first_vertex(__m128 *out) const;
	virtual long vertex_count() const { return 1; }
};

class c_part_linked : public c_part_registry
{
public:
	c_part_linked() {}
	c_part_linked(c_part *a) : owner(a) {}
	c_part *owner;
};

/* The second shape of a pair: it places the first by a transform. Constructed without a shape, it keeps the
   pointer it holds. */
class c_physics_transform_shape : public c_part_linked
{
public:
	virtual ~c_physics_transform_shape();
	c_physics_transform_shape() { reference_count = 0x80; }
	c_physics_transform_shape(c_part *a) : c_part_linked(a) { reference_count = 0x80; }

	__m128 transform[4];

	virtual void *get_type_descriptor();
	virtual long shape_kind() const;
	virtual void get_bounds(s_extent_transform const *transform, float tolerance, __m128 *bounds);
	virtual float reach(__m128 const &direction) const;
	virtual c_havok_child_ray_result cast_ray(s_havok_child_ray const *ray, s_havok_child_ray_hit *hit) const;
	virtual void collect_hit(s_havok_child_ray const *ray, s_havok_child_collidable const *body, void *collector) const;
};

/* A capsule: a segment with a radius. Its two endpoints are the last 32 bytes of the tag element. */
class c_physics_capsule_shape : public c_radius_part
{
public:
	virtual ~c_physics_capsule_shape();
	c_physics_capsule_shape() { reference_count = 0x80; }
	c_physics_capsule_shape(void *element) : c_radius_part(element) { reference_count = 0x80; }
	union
	{
		__m128 ends[2];
		struct { __m128 endpoint_a, endpoint_b; };
	};

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return 7; }
	virtual void get_bounds(s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const;
	virtual s_havok_sphere_cast_answer cast_ray(s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit) const;
	virtual s_havok_capsule_vertex_layout get_descriptor() const;
	virtual long *get_vertex_storage(long index);
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *offsets, int count, __m128 *out) const;
	virtual void get_first_vertex(__m128 *out) const;
	virtual long vertex_count() const { return 2; }
};

/* The first and third blocks in biped and creature physics tables pair each sphere with its transform. */
struct s_physics_transformed_sphere
{
	byte unknown00[0x20];
	c_physics_sphere_shape a;
	c_physics_transform_shape b;
};

/* The second block in those tables holds capsules. */
struct s_physics_capsule_element
{
	byte unknown00[0x20];
	c_physics_capsule_shape c;
};

CHECK_OFFSET(c_physics_transform_shape, owner, 0xc);
CHECK_OFFSET(c_physics_transform_shape, transform, 0x10);
CHECK_SIZE(c_physics_transform_shape, 0x50);
CHECK_OFFSET(s_physics_transformed_sphere, b, 0x30);
CHECK_SIZE(s_physics_transformed_sphere, 0x80);
CHECK_SIZE(s_physics_capsule_element, 0x50);

#endif
