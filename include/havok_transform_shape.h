#ifndef HAVOK_TRANSFORM_SHAPE_H
#define HAVOK_TRANSFORM_SHAPE_H
// Havok (third-party physics library): an object that places a child object
// by a 3x4 transform of SSE columns, holding a reference to the child.
#include "havok_shape_base.h"
#include "havok_reference.h"
#if GAME_BUILD // for the table's slots below
#include "child_transform.h"
#endif

struct s_havok_transform_shape_input : s_havok_shape_description_header
{
	c_havok_reference_counted *child;
	long unknown8;
	long unknownc;
	__m128 transform[4];
};

void __cdecl havok_child_transform_free(void *object);

class c_havok_transform_shape : public c_havok_shape_base
{
public:
	// the class's own operator new: a block with the class's tag; unlike
	// REFERENCED_NEW_2D88A0 it leaves the size unrecorded
	enum allocation_category { block_category = 0x22 };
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
		/* operator new records no size here, so the block is given back by the constant size, as retail's 0x1c24a0 does */
		g_havok_block_allocator->release_block(object, 0x50, 0x22);
#else
		g_havok_block_allocator->release_block(object, ((c_havok_referenced_object *)object)->memory_size, 0x22);
#endif
	}

	c_havok_reference_counted *child;
	__m128 transform[4];

	c_havok_transform_shape(s_havok_transform_shape_input const &info);
#if GAME_BUILD
	/* The physics calls a shape through its table, so the whole game needs retail's ten slots: the destructor that
	   drops the child (0x1c24a0) and the nine below, the functions of the child transform (c_child_transform,
	   c_part_b), which has the same layout. verified at 0x4553f0 */
	virtual ~c_havok_transform_shape() { ((c_child_transform *)this)->c_child_transform::~c_child_transform(); }
	virtual unsigned int v1(char *buffer, unsigned int size) { return part()->c_part_registry::v1(buffer, size); }  /* 0x2d7210 */
	virtual void v2(char const *name) { part()->c_part_registry::v2(name); }                                        /* 0x2d7240 */
	virtual void *v3() { return part()->c_part_b::v3(); }                                                           /* havok_transform_shape_get_type */
	virtual void v4(dword value) { part()->c_part_registry::v4(value); }                                            /* callback_ignore_argument */
	virtual long shape_kind() const { return part()->c_part_b::shape_kind(); }                                      /* havok_transform_shape_get_kind */
	virtual void get_bounds(s_extent_transform const *matrix, float tolerance, __m128 *bounds)                      /* havok_transform_shape_get_bounds */
	{
		part()->c_part_b::get_bounds(matrix, tolerance, bounds);
	}
	virtual float reach(__m128 const &direction) const { return part()->c_part_b::reach(direction); }               /* havok_transform_shape_get_reach */
	virtual c_havok_child_ray_result cast_ray(s_havok_child_ray const *ray, s_havok_child_ray_hit *hit) const                                    /* havok_transform_shape_cast_ray */
	{
		return part()->c_part_b::cast_ray(ray, hit);
	}
	virtual void collect_hit(s_havok_child_ray const *ray, s_havok_child_collidable const *body, void *collector) const          /* havok_transform_shape_collect_hits */
	{
		part()->c_part_b::collect_hit(ray, body, collector);
	}

private:
	c_part_b *part() const
	{
		typedef char assert_same_places[offsetof(c_havok_transform_shape, child) == offsetof(c_part_b, owner) &&
			offsetof(c_havok_transform_shape, transform) == offsetof(c_part_b, transform) ? 1 : -1];
		return (c_part_b *)(void *)this;
	}
#endif
};

typedef char assert_placed_child_allocation[sizeof(c_havok_transform_shape) == 0x50 ? 1 : -1];
#endif
