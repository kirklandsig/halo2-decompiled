/* The spheres and capsules stored in character and physics model tags. A transform places
   a sphere on the body. Collision tests use the shapes directly in tag memory. */

#ifndef PHYSICS_PART_TABLES_H
#define PHYSICS_PART_TABLES_H

#include "havok_shape_type_names.h"
#include "base_definitions.h"
#include <xmmintrin.h>
#include "layout_checks.h"
#include "havok_shape_vertex_layout.h"

#define k_physics_model_shape_header_size 0x20

enum
{
	k_part_transform_vector_count = 4
};

struct s_extent_transform;
struct s_havok_child_ray;
struct s_havok_child_ray_hit;
struct s_havok_child_collidable;

/* The transformed child returns a nonzero value for a ray hit. */
class c_havok_child_ray_result
{
public:
	c_havok_child_ray_result() {}
	char value;
};

struct s_havok_shape_transform;
struct s_havok_shape_bounds;
struct s_havok_sphere_cast_answer;
struct s_havok_segment;
struct s_havok_sphere_ray_hit;
struct s_havok_hit_body_view;
class c_havok_ray_hit_collector;

/* The base of the shapes: a reference count, which the shapes set to 0x80, and the tag element the shape
   belongs to, or 0. */
class c_part
{
public:
	enum { k_tag_shape_reference_count = 0x80 };

	virtual ~c_part() {}
	c_part() : user_value(0) {}
	c_part(void *element) : user_value((long)element) {}
	byte size_and_flags[2]; /* The name registry uses the high bit of this word. */
	word reference_count;
	long user_value;
};

/* Havok keeps optional names for these shapes in its object registry. */
class __declspec(novtable) c_part_registry : public c_part
{
public:
	c_part_registry() {}
	c_part_registry(void *element) : c_part(element) {}

	/* Returns the full name length. A name of size bytes or more leaves no terminator.
	   An unnamed shape returns zero and leaves the buffer untouched. */
	virtual unsigned int copy_name(char *buffer, unsigned int size);
	/* Stores a copy of the shape's name in the registry. A null name removes the entry. */
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor() = 0;
	/* The base object ignores this notification. */
	virtual void add_referenced_object(dword value);
};

/* Collision tests expand a point or segment by the radius. Bounds also include the supplied
   tolerance. cast_ray reports entry along the segment and writes the fraction and outward
   normal on a hit. Starts inside miss. Only a capsule side can count a hit at fraction 1.
   collect_hit sends the body's shape key and the world-space normal to the collector. */
class __declspec(novtable) c_radius_part : public c_part_registry
{
public:
	c_radius_part() {}
	c_radius_part(void *element) : c_part_registry(element) {}

	float radius;

	virtual long shape_kind() const = 0;
	virtual void get_bounds(
		s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const = 0;
	/* Returns the farthest vertex's projection along the unit direction plus the radius. */
	virtual float reach(__m128 const *direction) const;
	virtual s_havok_sphere_cast_answer cast_ray(
		s_havok_segment const *segment, s_havok_sphere_ray_hit *hit) const = 0;
	virtual void collect_hit(
		void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const;
};

/* The first shape of a pair: a sphere around its own origin. */
class c_physics_sphere_shape : public c_radius_part
{
public:
	virtual ~c_physics_sphere_shape();
	c_physics_sphere_shape() { reference_count = k_tag_shape_reference_count; }
	c_physics_sphere_shape(void *element) : c_radius_part(element)
	{
		reference_count = k_tag_shape_reference_count;
	}

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _havok_shape_type_sphere; }
	virtual void get_bounds(
		s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const;
	virtual s_havok_sphere_cast_answer cast_ray(
		s_havok_segment const *segment, s_havok_sphere_ray_hit *hit) const;
	virtual s_havok_shape_vertex_layout get_descriptor() const;
	/* get_vertices returns out with the origin in the first three components of the vector
	   and the radius in the fourth. Each component is called a lane.
	   The other vertex queries write zero in all four lanes, regardless of direction or index. */
	virtual __m128 *get_vertices(__m128 *out) const;
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const;
	virtual void get_first_vertex(__m128 *out) const;
	virtual long vertex_limit() const { return 1; }
};

/* The transform keeps a pointer to the child shape it places. */
class c_part_linked : public c_part_registry
{
public:
	c_part_linked() {}
	c_part_linked(c_part *child) : child(child) {}
	c_part *child;
};

/* Places a sphere or box in the body. The tag stores the child and four columns at the same offsets
   as c_child_transform and c_havok_transform_shape. When restoring a tag, the default constructor leaves
   the existing child pointer and transform in place. */
class c_physics_transform_shape : public c_part_linked
{
public:
	virtual ~c_physics_transform_shape();
	c_physics_transform_shape() { reference_count = k_tag_shape_reference_count; }
	c_physics_transform_shape(c_part *child) : c_part_linked(child)
	{
		reference_count = k_tag_shape_reference_count;
	}

	__m128 transform[k_part_transform_vector_count]; /* Three rotation columns followed by translation. */

	virtual void *get_type_descriptor();
	virtual long shape_kind() const;
	virtual void get_bounds(s_extent_transform const *transform, float tolerance, __m128 *bounds);
	virtual float reach(__m128 const &direction) const;
	virtual c_havok_child_ray_result cast_ray(s_havok_child_ray const *ray, s_havok_child_ray_hit *hit) const;
	virtual void collect_hit(
		s_havok_child_ray const *ray, s_havok_child_collidable const *body, void *collector) const;
};

/* A capsule: a segment with a radius. Its two endpoints are the last 32 bytes of the tag element. */
class c_physics_capsule_shape : public c_radius_part
{
public:
	virtual ~c_physics_capsule_shape();
	c_physics_capsule_shape() { reference_count = k_tag_shape_reference_count; }
	c_physics_capsule_shape(void *element) : c_radius_part(element)
	{
		reference_count = k_tag_shape_reference_count;
	}
	union
	{
		__m128 ends[k_capsule_endpoint_count];
		struct
		{
			__m128 endpoint_a;
			__m128 endpoint_b;
		};
	};

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _havok_shape_type_capsule; }
	virtual void get_bounds(
		s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const;
	virtual s_havok_sphere_cast_answer cast_ray(
		s_havok_segment const *segment, s_havok_sphere_ray_hit *hit) const;
	virtual s_havok_shape_vertex_layout get_descriptor() const;
	/* Returns the start of the endpoint array regardless of index. */
	virtual long *get_vertex_storage(long index);

	/* Support chooses the farther endpoint along direction, the second on a tie.
	   Its fourth lane encodes the byte offset from the first endpoint for gather. */
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *offsets, int count, __m128 *out) const;
	/* The initial vertex for a capsule is endpoint_b. */
	virtual void get_first_vertex(__m128 *out) const;
	virtual long vertex_limit() const { return k_capsule_endpoint_count; }
};

/* The first and third blocks in biped and creature physics tables pair each sphere with its transform. */
struct s_physics_transformed_sphere
{
	byte tag_header[k_physics_model_shape_header_size];
	c_physics_sphere_shape sphere;
	c_physics_transform_shape placement;
};

/* The second block in those tables holds capsules. */
struct s_physics_capsule_element
{
	byte tag_header[k_physics_model_shape_header_size];
	c_physics_capsule_shape capsule;
};

CHECK_OFFSET(c_physics_transform_shape, child, 0xc);
CHECK_OFFSET(c_physics_transform_shape, transform, 0x10);
CHECK_SIZE(c_physics_transform_shape, 0x50);
CHECK_OFFSET(s_physics_transformed_sphere, placement, 0x30);
CHECK_SIZE(s_physics_transformed_sphere, 0x80);
CHECK_SIZE(s_physics_capsule_element, 0x50);

// The first block holds the spheres of a fallen character. The biped tag calls it
// dead_sphere_shapes. Each sphere element holds the sphere and its placement.
// A capsule element holds just the capsule. For contact tests, get_shape returns
// a capsule if there are any. Otherwise it returns the placement of a sphere
// from the last block. It never selects a sphere from the first block.
struct s_part_table
{
	byte unknown00[0x20];
	long dead_sphere_count;
	s_physics_transformed_sphere *dead_spheres;
	long capsule_count;
	s_physics_capsule_element *capsules;
	long sphere_count;
	s_physics_transformed_sphere *spheres;

	void construct_shapes();
	c_part *get_shape(long index);
};

CHECK_OFFSET(s_part_table, dead_spheres, 0x24);
CHECK_OFFSET(s_part_table, capsules, 0x2c);
CHECK_OFFSET(s_part_table, spheres, 0x34);
CHECK_SIZE(s_part_table, 0x38);

#endif
