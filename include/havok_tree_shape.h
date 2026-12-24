// A tree shape holds references to a collection of child shapes and the tree that indexes them.
// The collection supplies the overall bounds. Ray casts and overlap queries use the tree to
// find individual children by key.
#ifndef HAVOK_TREE_SHAPE_H
#define HAVOK_TREE_SHAPE_H

#include "base_definitions.h"
#include "havok_bsp_surface_keys.h"
#include "havok_reference.h"
#include "globals.h"
#include <xmmintrin.h>

struct s_havok_shape_ray;
struct s_havok_ray_context;
class c_collision_instance_query;
struct s_havok_bounds_transform;
struct s_havok_local_bounds;
struct s_surface_key_array;
struct c_query_transform;
struct s_query_bounds;
struct s_havok_tree_shape_type;
extern s_havok_tree_shape_type g_havok_tree_shape_type;
struct s_havok_tree_shape_description;
class c_havok_counted_tree;

struct s_havok_tree_cast_answer
{
	s_havok_tree_cast_answer() {}

	bool hit;
};

#include "havok_shape_base.h"
struct c_shape_reference_base : c_a
{
	c_shape_reference_base() : c_a(1)
	{
		field_8_long = 0;
	}
	__forceinline c_shape_reference_base(s_havok_shape_description_header const &info) : c_a(1)
	{
		field_8_long = info.user_value;
	}

	// The shape description stores these four bytes as a single user value.
	union
	{
		long field_8_long;
		byte user_data[4];
	};
};

// Shape type 3 supplies the common interface for queries against a tree of children.
struct c_shape_reference : c_shape_reference_base
{
	c_shape_reference() {}
	__forceinline c_shape_reference(c_havok_reference_counted *child_)
		: object(child_)
	{
		child_->reference_count++;
	}
	__forceinline c_shape_reference(s_havok_tree_shape_description const &info);

	c_havok_reference_counted *object;
	virtual ~c_shape_reference();
	virtual void *v3();
	virtual long v5() { return 3; }
	virtual void get_bounds(s_havok_bounds_transform const &transform, float tolerance, s_havok_local_bounds &bounds) const = 0;
	virtual float reach(__m128 const &direction) const;

	// A ray cast keeps the closest hit. The callback form reports hits as the tree visits them.
	virtual s_havok_tree_cast_answer cast_ray(void const *ray, void *output) = 0;
	virtual void collect_hits(s_havok_shape_ray const *ray, s_havok_ray_context *output, c_collision_instance_query *callback) = 0;
	virtual void query_sphere(const __m128 *sphere, s_surface_key_array *keys) = 0;
	virtual void query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance, s_surface_key_array *keys) = 0;
	virtual void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys) = 0;
	void operator delete(void *block)
	{
		g_havok_memory_allocator->allocate((long)block, ((c_a *)block)->flags, 0x22);
	}
};

// Shape type 0x13 uses a tree stored as a stream of commands.
struct c_shape_library_base_a : c_shape_reference
{
	c_shape_library_base_a() {}
	c_shape_library_base_a(c_havok_reference_counted *collection, long tree_code);
	c_shape_library_base_a(s_havok_tree_shape_description const &info);
	virtual ~c_shape_library_base_a();
	virtual void *v3() { return &g_havok_tree_shape_type; }
	virtual void v4(dword) {}
	virtual long v5() { return 0x13; }
	virtual void get_bounds(s_havok_bounds_transform const &transform, float tolerance, s_havok_local_bounds &bounds) const;
	virtual float reach(__m128 const &direction) const;
	virtual s_havok_tree_cast_answer cast_ray(void const *ray, void *output) { return havok_tree_shape_cast_ray(ray, output); }
	virtual void collect_hits(s_havok_shape_ray const *ray, s_havok_ray_context *output, c_collision_instance_query *callback) { havok_tree_shape_collect_hits(ray, output, callback); }
	virtual void query_sphere(const __m128 *sphere, s_surface_key_array *keys);
	virtual void query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance, s_surface_key_array *keys);
	virtual void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys);

	// The description holds the tree handle. Queries read the same tree that the destructor releases.
	union
	{
		long handle;
		c_havok_counted_tree *tree_reference;
		void const *tree;
	};
	s_havok_tree_cast_answer havok_tree_shape_cast_ray(void const *ray, void *output);
	void havok_tree_shape_collect_hits(s_havok_shape_ray const *ray, s_havok_ray_context *output, c_collision_instance_query *callback);

	void operator delete(void *block)
	{
		g_havok_memory_allocator->allocate((long)block, ((c_a *)block)->flags, 0x22);
	}
};

#endif
