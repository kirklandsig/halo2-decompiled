#ifndef PLACED_CHILD_2DEC70_H
#define PLACED_CHILD_2DEC70_H
// Havok (third-party physics library): an object that places a child object
// by a 3x4 transform of SSE columns, holding a reference to the child.
#include "shape_2de750.h"
#include "havok_reference.h"
#if GAME_BUILD
#include "child_transform.h"
#endif

struct child_info_2dec70 : shape_info_2de750
{
	c_havok_reference_counted *child;
	long unknown8;
	long unknownc;
	__m128 transform[4];
};

void __cdecl function_1c2480(void *object);

class placed_child_2dec70 : public shape_2de750
{
public:
	// the class's own operator new: a block with the class's tag; unlike
	// REFERENCED_NEW_2D88A0 it leaves the size unrecorded
	enum allocation_category { block_category = 0x22 };
	static void *operator new(unsigned int size, allocation_category category = block_category)
	{
		return g_memory_2d88a0->allocate_block(size, category);
	}
	static void __cdecl operator delete(void *object, allocation_category)
	{
		function_1c2480(object);
	}
	static void operator delete(void *object)
	{
#if GAME_BUILD
		/* as retail's 0x1c24a0: the size is a constant, because operator new leaves it unrecorded */
		g_memory_2d88a0->release_block(object, 0x50, 0x22);
#else
		g_memory_2d88a0->release_block(object, ((referenced_2d88a0 *)object)->memory_size, 0x22);
#endif
	}

	c_havok_reference_counted *child;
	__m128 transform[4];

	placed_child_2dec70(child_info_2dec70 const &info);
#if GAME_BUILD
	/* Retail's table 0x4553f0 has ten slots: the destructor that drops the child (0x1c24a0) and the nine
	   below, the same functions as the child transform's (c_child_transform, c_part_b), which has the same
	   layout. The checker's build leaves them out, so nothing it compiles changes.
	   verified at 0x4553f0 */
	virtual ~placed_child_2dec70() { ((c_child_transform *)this)->c_child_transform::~c_child_transform(); }
	virtual unsigned int v1(char *buffer, unsigned int size) { return part()->c_part_registry::v1(buffer, size); }  /* 0x2d7210 */
	virtual void v2(char const *name) { part()->c_part_registry::v2(name); }                                        /* 0x2d7240 */
	virtual void *v3() { return part()->c_part_b::v3(); }                                                           /* 0x2df4b0 */
	virtual void v4(dword value) { part()->c_part_registry::v4(value); }                                            /* 0x72c70 */
	virtual long shape_kind() const { return part()->c_part_b::shape_kind(); }                                      /* 0x2de7a0 */
	virtual void get_bounds(s_extent_transform const *matrix, float tolerance, __m128 *bounds)                      /* 0x2de850 */
	{
		part()->c_part_b::get_bounds(matrix, tolerance, bounds);
	}
	virtual float reach(__m128 const &direction) const { return part()->c_part_b::reach(direction); }               /* 0x2de8e0 */
	virtual answer_2de9e0 cast_ray(ray_2de9e0 const *ray, hit_2de9e0 *hit) const                                    /* 0x2de9e0 */
	{
		return part()->c_part_b::cast_ray(ray, hit);
	}
	virtual void collect_hit(ray_2de9e0 const *ray, description_2deb20 const *body, void *collector) const          /* 0x2deb20 */
	{
		part()->c_part_b::collect_hit(ray, body, collector);
	}

private:
	c_part_b *part() const { return (c_part_b *)(void *)this; }
#endif
};
#if GAME_BUILD
typedef char assert_placed_child_child[offsetof(placed_child_2dec70, child) == offsetof(c_part_b, owner) ? 1 : -1];
typedef char assert_placed_child_transform[offsetof(placed_child_2dec70, transform) == offsetof(c_part_b, transform) ? 1 : -1];
#endif

typedef char assert_placed_child_allocation[sizeof(placed_child_2dec70) == 0x50 ? 1 : -1];
#endif
