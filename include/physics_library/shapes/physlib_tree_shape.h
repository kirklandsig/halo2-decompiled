/* A tree shape holds references to its child collection and the tree that indexes it.
   The collection supplies the bounds. Overlap queries return candidate keys.
   In the breakable surface tree, these keys index the surface bounds.
   Ray casts use the keys to look up and test children.
   c_physlib_tree_ray_cast holds the state of one ray's search. */

#ifndef PHYSLIB_TREE_SHAPE_H
#define PHYSLIB_TREE_SHAPE_H

#include "physlib_shape_type_names.h"
#include "base_definitions.h"
#include "physlib_object_base.h"
#include "physlib_shape_base.h"
#include "physlib_reference.h"
#include "globals.h"
#include "layout_checks.h"
#include <xmmintrin.h>

enum
{
	k_physlib_tree_user_bytes = 4
};

struct s_physlib_shape_ray;
struct s_physlib_ray_body;
class c_query_callback;
struct s_physlib_bounds_transform;
struct s_physlib_bounds;
struct s_surface_key_array;
struct c_query_transform;
struct s_query_bounds;
struct s_physlib_tree_shape_type;
struct s_physlib_tree_shape_description;
class c_physlib_counted_tree;

/* Tells whether any child reported a hit to a ray cast.
   True means the output holds the last hit and its key. This is guaranteed to be the closest hit
   only if each leaf rejects hits beyond the current limit.
   The cast returns the flag separately by value to match the original's code. */
struct s_physlib_tree_cast_answer
{
	s_physlib_tree_cast_answer() {}

	bool hit;
};

class c_physlib_ray_leaf_filter;
class c_physlib_raycast_collection;
struct s_physlib_raycast_tree;
struct s_physlib_single_ray_hit;
struct s_physlib_ray_walk_state;
struct s_physlib_grid_ray;

/* The tree reads the ray ends as SIMD vectors. An optional filter screens keys before lookup. */
struct s_physlib_filtered_ray
{
	__m128 from;
	__m128 to;
	long filter_key;
	union
	{
		c_physlib_ray_leaf_filter *filter;
		long ray_filter; // The cast constructor clears the filter as a long.
	};

	void copy_from(s_physlib_filtered_ray const *other)
	{
		from = other->from;
		to = other->to;
		filter_key = other->filter_key;
		filter = other->filter;
	}
};

/* The state of one ray's search through a tree. Each cast copies the ray and its filter.
   The field fraction gives the cutoff along the original ray for the remaining branches.
   The leaves still receive the original ray.
   inverse_scale is one over the tree's scale. It turns the tree's 24-bit coordinates into distances
   from the tree origin. hit_output receives a single hit. It is null when callback receives the hits,
   and only that kind of cast sets body and callback. */
struct c_physlib_tree_ray_cast
{
	char bytes_before_tree[0x10];
	s_physlib_raycast_tree const *tree;
	float inverse_scale;
	char bytes_before_ray[8];
	s_physlib_filtered_ray ray;
	bool hit;
	// The union copies the cutoff bits without converting the fraction, as in the original.
	union
	{
		long fraction_bits;
		float fraction;
	};
	s_physlib_single_ray_hit *hit_output;
	c_query_callback *callback;
	s_physlib_ray_body *body;
	c_physlib_raycast_collection const *collection;

	c_physlib_tree_ray_cast();
	/* Casts the ray and returns a true flag if any leaf reports a hit. A leaf is a child shape.
	   The cast reads ray as an s_physlib_filtered_ray and output as an s_physlib_collection_ray_hit
	   (physlib_shape_collection.h).
	   The walk starts with the full ray. The caller sets the first leaf's limit in output.
	   Each hit replaces the output and sets the next cutoff. */
	s_physlib_tree_cast_answer physlib_tree_cast_ray(void const *collection, void const *tree, void const *ray, void *output);
	/* Reports hits as the walk finds them. The walk reads the callback's cutoff
	   at the start and after each leaf test, even on a miss. */
	void physlib_tree_collect_ray_hits(void const *collection, void const *tree, s_physlib_shape_ray const *ray,
		s_physlib_ray_body *body, c_query_callback *callback);
	/* Follows the commands of one branch and passes the original ray to each leaf that passes the filter.
	   state holds the branch's cell and key base. segment is the part of the ray still to follow, in the
	   coordinates of that cell. The walk clips it in place. */
	void physlib_tree_walk_ray_cells(s_physlib_ray_walk_state *state, void const *branch_commands, s_physlib_grid_ray *const segment);
};

CHECK_OFFSET(c_physlib_tree_ray_cast, ray, 0x20);
CHECK_OFFSET(c_physlib_tree_ray_cast, ray.filter, 0x44);
CHECK_OFFSET(c_physlib_tree_ray_cast, hit, 0x50);
CHECK_SIZE(c_physlib_tree_ray_cast, 0x70);

/* The start of every tree shape: the reference count and the user value. get_bounds in
   physlib_tree_shape_bounds.cpp reads the collection pointer from just past the four bytes of user data. */
struct c_shape_reference_base : c_physlib_object_base
{
	c_shape_reference_base() : c_physlib_object_base(1)
	{
		user_value = 0;
	}
	__forceinline c_shape_reference_base(s_physlib_shape_description_header const &info) : c_physlib_object_base(1)
	{
		user_value = info.user_value;
	}

	/* The shape description stores these four bytes as a single user value. */
	union
	{
		long user_value;
		byte user_data[k_physlib_tree_user_bytes];
	};
};

/* A tree shape retains the collection that turns keys into child shapes. */
struct c_shape_reference : c_shape_reference_base
{
	c_shape_reference() {} // Leaves the collection pointer untouched.
	__forceinline c_shape_reference(c_physlib_reference_counted *child_)
		: child(child_)
	{
		child_->reference_count++;
	}
	__forceinline c_shape_reference(s_physlib_tree_shape_description const &info);

	c_physlib_reference_counted *child; // Retained child collection.

	virtual ~c_shape_reference();
	virtual void *get_type_descriptor();
	virtual long shape_kind() { return _physlib_shape_type_tree; }
	virtual void get_bounds(s_physlib_bounds_transform const &transform, float tolerance,
		s_physlib_bounds &bounds) const = 0;

	/* Returns the dot product of direction and the farthest corner of the local bounding box.
	   The direction need not have unit length. */
	virtual float reach(__m128 const &direction) const;

	/* Casts the ray against the children and returns a true hit flag if any child reports a hit.
	   The cast reads ray as an s_physlib_filtered_ray and output as an s_physlib_collection_ray_hit.
	   The caller sets the initial hit fraction in output. Each hit replaces the previous hit and key.
	   The result is guaranteed to be the closest hit only if each child rejects hits beyond the current limit.
	   The callback form reports hits as the tree visits them. */
	virtual s_physlib_tree_cast_answer cast_ray(void const *ray, void *output) = 0;
	virtual void collect_hits(s_physlib_shape_ray const *ray, s_physlib_ray_body *body, c_query_callback *callback) = 0;

	/* Appends candidate keys for a sphere with its radius in the fourth component.
	   All three queries require a growable array with a capacity word after count,
	   beyond the fields in s_surface_key_array. */
	virtual void query_sphere(const __m128 *sphere, s_surface_key_array *keys) = 0;

	/* Appends candidate keys for a transformed box. The search projects the half extents onto the
	   tree axes and expands each side by tolerance. */
	virtual void query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance,
		s_surface_key_array *keys) = 0;

	/* Appends candidate keys for the supplied axis-aligned box in tree coordinates. */
	virtual void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys) = 0;

	/* Both delete operators release the shape's memory.
	   They read the allocation size from the shape's common object header. */
	void operator delete(void *block)
	{
		g_physlib_memory_allocator->release_block((long)block,
			((c_physlib_object_base *)block)->size_and_flags, k_physlib_shape_memory_tag);
	}
};

extern s_physlib_tree_shape_type g_physlib_tree_shape_type;

/* A shape that finds the children of its collection through a MOPP, a collision tree encoded as commands.
   Level surfaces and geometry instances use it.
   Its kind is MOPP (19). The collision dispatcher can also use the handlers of the general tree (kind 3) for it.
   The destructor releases the tree before the base releases the collection.
   The factory in physlib_tree_shape_creation.cpp uses a different base with the same child and tree_code. */
struct c_physlib_tree_shape : c_shape_reference
{
	c_physlib_tree_shape() {} // Leaves both references untouched. Destruction requires both.

	/* Retains both the collection and the tree code. Starts with a zero user value. */
	c_physlib_tree_shape(c_physlib_reference_counted *collection, long code);

	/* Retains the collection and tree code from the description and restores its user value. */
	c_physlib_tree_shape(s_physlib_tree_shape_description const &info);
	virtual ~c_physlib_tree_shape();
	virtual void *get_type_descriptor() { return &g_physlib_tree_shape_type; }
	virtual void add_referenced_object(dword) {}
	virtual long shape_kind() { return _physlib_shape_type_mopp; }
	virtual void get_bounds(s_physlib_bounds_transform const &transform, float tolerance,
		s_physlib_bounds &bounds) const;
	virtual float reach(__m128 const &direction) const;
	virtual s_physlib_tree_cast_answer cast_ray(void const *ray, void *output)
	{
		return physlib_tree_shape_cast_ray(ray, output);
	}
	virtual void collect_hits(s_physlib_shape_ray const *ray, s_physlib_ray_body *body, c_query_callback *callback)
	{
		physlib_tree_shape_collect_hits(ray, body, callback);
	}
	virtual void query_sphere(const __m128 *sphere, s_surface_key_array *keys);
	virtual void query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance,
		s_surface_key_array *keys);
	virtual void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys);

	/* The address of the tree used for queries and released on destruction, as in the description. */
	union
	{
		long tree_code;
		c_physlib_counted_tree *tree_reference;
		void const *tree;
	};

	/* Casts against the children. True means output holds the last hit and its key.
	   The caller sets the initial fraction in output. The last hit is guaranteed to be closest
	   only if each child rejects hits beyond the current limit. */
	s_physlib_tree_cast_answer physlib_tree_shape_cast_ray(void const *ray, void *output);

	/* Casts the ray against the tree's children and reports each hit to the callback.
	   The callback receives hits as the walk visits leaves and may shorten the search. */
	void physlib_tree_shape_collect_hits(s_physlib_shape_ray const *ray, s_physlib_ray_body *body,
		c_query_callback *callback);

	void operator delete(void *block)
	{
		g_physlib_memory_allocator->release_block((long)block,
			((c_physlib_object_base *)block)->size_and_flags, k_physlib_shape_memory_tag);
	}
};

CHECK_OFFSET(c_physlib_tree_shape, child, 0xc);
CHECK_OFFSET(c_physlib_tree_shape, tree_code, 0x10);
CHECK_SIZE(c_physlib_tree_shape, 0x14);

#endif
