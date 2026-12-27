/* A transform shape holds a reference to a child shape and places it with a 3 by 4 matrix. The first
   three columns give the axes and the fourth gives the position. */

#ifndef HAVOK_TRANSFORM_SHAPE_H
#define HAVOK_TRANSFORM_SHAPE_H

#include "havok_shape_base.h"
#include "havok_shape_extents.h"
#include "child_transform_sizes.h"
#include "havok_reference.h"
#include "layout_checks.h"
#if GAME_BUILD // The PC build uses the child transform for virtual calls.
#include "child_transform.h"
#endif

/* The factory builds a transform shape from the child pointer and four placement columns.
   s_havok_transform_shape_description starts with a null child and the identity transform.
   The caller must set child before construction because the constructor takes a reference to it.
   The export view in havok_transform_type_get_description.h names each column separately. */
struct s_havok_transform_shape_input : s_havok_shape_description_header
{
	c_havok_reference_counted *child;
	long alignment_padding[2];
	__m128 transform[k_havok_transform_column_count];
};

/* Releases the fixed-size block if construction fails. */
void __cdecl havok_child_transform_free(void *block);

/* The wrapper retains the child and copies the four placement columns from its description. */
class c_havok_transform_shape : public c_havok_shape_base
{
public:
	/* This allocator tags the block but leaves the size unrecorded. */
	enum allocation_category { block_category = k_child_transform_allocation_tag };
	enum { k_transform_shape_size = k_child_transform_block_size };

	static void *operator new(unsigned int size, allocation_category category = block_category)
	{
		return g_havok_block_allocator->allocate_block(size, category);
	}
	static void __cdecl operator delete(void *object, allocation_category)
	{
		havok_child_transform_free(object);
	}
	static void operator delete(void *object)
	{
#if GAME_BUILD
		/* The PC build frees the fixed size used by the child transform because no size was stored. */
		g_havok_block_allocator->release_block(object, k_transform_shape_size, block_category);
#else
		// This path reads size_and_flags without setting it during allocation or construction, as in the original.
		g_havok_block_allocator->release_block(object,
			((c_havok_referenced_object *)object)->size_and_flags, block_category);
#endif
	}

	c_havok_reference_counted *child;
	__m128 transform[k_havok_transform_column_count];

	c_havok_transform_shape(s_havok_transform_shape_input const &info);
#if GAME_BUILD
	/* Releases the child when the wrapper is destroyed.
	   The port uses the matching layouts of c_child_transform and c_physics_transform_shape. */
	virtual ~c_havok_transform_shape() { ((c_child_transform *)this)->c_child_transform::~c_child_transform(); }

	/* Returns the full name length. A missing name returns zero and leaves buffer alone.
	   A name of size bytes or more leaves no terminator. */
	virtual unsigned int copy_name(char *buffer, unsigned int size)
	{
		return part()->c_part_registry::copy_name(buffer, size);
	}

	/* Registers the shape's name. A null name removes the registry entry. */
	virtual void set_name(char const *name) { part()->c_part_registry::set_name(name); }
	virtual void *get_type_descriptor() { return part()->c_physics_transform_shape::get_type_descriptor(); }
	/* The base implementation ignores this call. */
	virtual void add_referenced_object(dword value) { part()->c_part_registry::add_referenced_object(value); }
	virtual long shape_kind() const { return part()->c_physics_transform_shape::shape_kind(); }

	/* Composes matrix with the local placement before asking the child for its bounds. */
	virtual void get_bounds(s_extent_transform const *matrix, float tolerance, __m128 *bounds)
	{
		part()->c_physics_transform_shape::get_bounds(matrix, tolerance, bounds);
	}

	/* Returns the extent along a unit direction, including the child offset. */
	virtual float reach(__m128 const &direction) const
	{
		return part()->c_physics_transform_shape::reach(direction);
	}

	/* Casts the ray in child coordinates and returns a nonzero value on a hit.
	   On a hit, it rotates the normal back to the caller's frame. */
	virtual c_havok_child_ray_result cast_ray(s_havok_child_ray const *ray, s_havok_child_ray_hit *hit) const
	{
		return part()->c_physics_transform_shape::cast_ray(ray, hit);
	}

	/* Reports hits on the child with the parent key and the combined placement. */
	virtual void collect_hit(s_havok_child_ray const *ray, s_havok_child_collidable const *body,
		void *collector) const
	{
		part()->c_physics_transform_shape::collect_hit(ray, body, collector);
	}

private:
	c_physics_transform_shape *part() const
	{
		CHECK_LAYOUT(offsetof(c_havok_transform_shape, child) == offsetof(c_physics_transform_shape, child) &&
			offsetof(c_havok_transform_shape, transform) == offsetof(c_physics_transform_shape, transform));
		return (c_physics_transform_shape *)(void *)this;
	}
#endif
};

CHECK_SIZE(c_havok_transform_shape, c_havok_transform_shape::k_transform_shape_size);
#endif
