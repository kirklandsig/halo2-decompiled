/* The spheres and capsules that lie in the tags of characters and physics models. A transform places
   a sphere on the body. Collision tests use the shapes directly in tag memory.
   Start at s_tag_shape_table, the shapes of a biped or creature, and at the elements of its blocks,
   s_physics_transformed_sphere and s_physics_capsule_element. The names of this file and of the .cpp call a shape
   a part. */

#ifndef PHYSICS_PART_TABLES_H
#define PHYSICS_PART_TABLES_H

#include "physlib_shape_type_names.h"
#include "base_definitions.h"
#include <xmmintrin.h>
#include "layout_checks.h"
#include "physlib_shape_vertex_layout.h"

#define k_physics_model_shape_header_size 0x20

enum
{
	k_tag_shape_transform_vector_count = 4
};

struct s_extent_transform;
struct s_physlib_child_ray;
struct s_physlib_child_ray_hit;
struct s_physlib_child_collidable;

/* What a ray test of a placed shape returns: nonzero for a hit. */
class c_physlib_child_ray_result
{
public:
	c_physlib_child_ray_result() {}
	char value;
};

struct s_physlib_shape_transform;
struct s_physlib_shape_bounds;
struct s_physlib_sphere_cast_answer;
struct s_physlib_segment;
struct s_physlib_sphere_ray_hit;
struct s_physlib_hit_body_view;
class c_physlib_ray_hit_collector;

/* The base of the sphere, capsule and transform shapes in this file. It holds a reference count and the tag element
   that the shape belongs to, or 0. These shapes set the count to 0x80. The memory of a shape belongs to the tag
   and is never freed on its own. */
class c_tag_shape
{
public:
	enum { k_tag_shape_reference_count = 0x80 };

	virtual ~c_tag_shape() {}
	c_tag_shape() : user_value(0) {}
	c_tag_shape(void *element) : user_value((long)element) {}
	byte size_and_flags[2]; /* The name registry uses the high bit of this word. */
	word reference_count;
	long user_value;
};

/* A tag shape with methods for its name and type. The physics library keeps the optional names in its object
   registry. */
class __declspec(novtable) c_named_tag_shape : public c_tag_shape
{
public:
	c_named_tag_shape() {}
	c_named_tag_shape(void *element) : c_tag_shape(element) {}

	/* Returns the full name length. A name of size bytes or more leaves no terminator.
	   An unnamed shape returns zero and leaves the buffer untouched. */
	virtual unsigned int copy_name(char *buffer, unsigned int size);
	/* Stores a copy of the shape's name in the registry. A null name removes the entry. */
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor() = 0;
	/* The base object ignores this notification. */
	virtual void add_referenced_object(dword value);
};

/* The base of the sphere and the capsule: a point or a segment with a radius around it.
   Collision tests expand the point or segment by the radius. Bounds also include the supplied
   tolerance. cast_ray reports entry along the segment and writes the fraction and outward
   normal on a hit. Starts inside miss. Only a capsule side can count a hit at fraction 1.
   collect_hit sends the body's shape key and the world-space normal to the collector. */
class __declspec(novtable) c_radius_tag_shape : public c_named_tag_shape
{
public:
	c_radius_tag_shape() {}
	c_radius_tag_shape(void *element) : c_named_tag_shape(element) {}

	float radius;

	virtual long shape_kind() const = 0;
	virtual void get_bounds(
		s_physlib_shape_transform const &transform, float tolerance, s_physlib_shape_bounds &out) const = 0;
	/* Returns the farthest vertex's projection along the unit direction plus the radius. */
	virtual float reach(__m128 const *direction) const;
	virtual s_physlib_sphere_cast_answer cast_ray(
		s_physlib_segment const *segment, s_physlib_sphere_ray_hit *hit) const = 0;
	virtual void collect_hit(
		void const *query, s_physlib_hit_body_view const *body, c_physlib_ray_hit_collector *collector) const;
};

/* A sphere around its own origin. In a tag it is the first shape of a pair. The second is the transform that
   places it. */
class c_physics_sphere_shape : public c_radius_tag_shape
{
public:
	virtual ~c_physics_sphere_shape();
	c_physics_sphere_shape() { reference_count = k_tag_shape_reference_count; }
	c_physics_sphere_shape(void *element) : c_radius_tag_shape(element)
	{
		reference_count = k_tag_shape_reference_count;
	}

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _physlib_shape_type_sphere; }
	virtual void get_bounds(
		s_physlib_shape_transform const &transform, float tolerance, s_physlib_shape_bounds &out) const;
	virtual s_physlib_sphere_cast_answer cast_ray(
		s_physlib_segment const *segment, s_physlib_sphere_ray_hit *hit) const;
	virtual s_physlib_shape_vertex_layout get_descriptor() const;
	/* get_vertices returns out with the origin in the first three components of the vector
	   and the radius in the fourth. Each component is called a lane.
	   The other vertex queries write zero in all four lanes, regardless of direction or index. */
	virtual __m128 *get_vertices(__m128 *out) const;
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const;
	virtual void get_first_vertex(__m128 *out) const;
	virtual long vertex_limit() const { return 1; }
};

/* A tag shape that holds another one: the base of the transform, which keeps a pointer to the shape it places. */
class c_linked_tag_shape : public c_named_tag_shape
{
public:
	c_linked_tag_shape() {}
	c_linked_tag_shape(c_tag_shape *child) : child(child) {}
	c_tag_shape *child;
};

/* Places a sphere or box in the body. The tag stores the child and four columns at the same offsets
   as c_child_transform and c_physlib_transform_shape. When restoring a tag, the default constructor leaves
   the existing child pointer and transform in place. */
class c_physics_transform_shape : public c_linked_tag_shape
{
public:
	virtual ~c_physics_transform_shape();
	c_physics_transform_shape() { reference_count = k_tag_shape_reference_count; }
	c_physics_transform_shape(c_tag_shape *child) : c_linked_tag_shape(child)
	{
		reference_count = k_tag_shape_reference_count;
	}

	__m128 transform[k_tag_shape_transform_vector_count]; /* Three rotation columns followed by translation. */

	virtual void *get_type_descriptor();
	virtual long shape_kind() const;
	virtual void get_bounds(s_extent_transform const *transform, float tolerance, __m128 *bounds);
	virtual float reach(__m128 const &direction) const;
	virtual c_physlib_child_ray_result cast_ray(s_physlib_child_ray const *ray, s_physlib_child_ray_hit *hit) const;
	virtual void collect_hit(
		s_physlib_child_ray const *ray, s_physlib_child_collidable const *body, void *collector) const;
};

/* A capsule: a segment with a radius. Its two endpoints are the last 32 bytes of the tag element. */
class c_physics_capsule_shape : public c_radius_tag_shape
{
public:
	virtual ~c_physics_capsule_shape();
	c_physics_capsule_shape() { reference_count = k_tag_shape_reference_count; }
	c_physics_capsule_shape(void *element) : c_radius_tag_shape(element)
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
	virtual long shape_kind() const { return _physlib_shape_type_capsule; }
	virtual void get_bounds(
		s_physlib_shape_transform const &transform, float tolerance, s_physlib_shape_bounds &out) const;
	virtual s_physlib_sphere_cast_answer cast_ray(
		s_physlib_segment const *segment, s_physlib_sphere_ray_hit *hit) const;
	virtual s_physlib_shape_vertex_layout get_descriptor() const;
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

/* A tag element that holds a sphere and the transform that places it. The first and third blocks in biped and
   creature physics tables hold such elements, and so does the sphere block of a physics model. */
struct s_physics_transformed_sphere
{
	byte shape_header_bytes[k_physics_model_shape_header_size];
	c_physics_sphere_shape sphere;
	c_physics_transform_shape placement;
};

/* A tag element that holds a capsule. The second block in the biped and creature tables holds such elements, and
   so does the capsule block of a physics model. */
struct s_physics_capsule_element
{
	byte shape_header_bytes[k_physics_model_shape_header_size];
	c_physics_capsule_shape capsule;
};

CHECK_OFFSET(c_physics_transform_shape, child, 0xc);
CHECK_OFFSET(c_physics_transform_shape, transform, 0x10);
CHECK_SIZE(c_physics_transform_shape, 0x50);
CHECK_OFFSET(s_physics_transformed_sphere, placement, 0x30);
CHECK_SIZE(s_physics_transformed_sphere, 0x80);
CHECK_SIZE(s_physics_capsule_element, 0x50);

// The collision shapes in the physics settings of a biped or creature tag, in three blocks.
// The first block holds the spheres of a fallen character. The biped tag calls it
// dead_sphere_shapes. Each sphere element holds the sphere and its placement.
// A capsule element holds just the capsule.
struct s_tag_shape_table
{
	byte unknown00[0x20];
	long dead_sphere_count;
	s_physics_transformed_sphere *dead_spheres;
	long capsule_count;
	s_physics_capsule_element *capsules;
	long sphere_count;
	s_physics_transformed_sphere *spheres;

	/* Makes the shapes usable where they lie by installing their virtual functions. Runs when a map loads. */
	void construct_shapes();
	/* Returns the shape with this index for contact tests: a capsule if there are any, otherwise the placement
	   of a sphere from the last block. It never selects a sphere from the first block. */
	c_tag_shape *get_shape(long index);
};

CHECK_OFFSET(s_tag_shape_table, dead_spheres, 0x24);
CHECK_OFFSET(s_tag_shape_table, capsules, 0x2c);
CHECK_OFFSET(s_tag_shape_table, spheres, 0x34);
CHECK_SIZE(s_tag_shape_table, 0x38);

#endif
