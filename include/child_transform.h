// A physics shape that places another shape, its child, by a transform.
#ifndef CHILD_TRANSFORM_H
#define CHILD_TRANSFORM_H
#include "physics_part_tables.h"
#include "counted_reference_objects.h"
#include "havok_reference.h"

// a transform as four columns: the three axes and the position
struct s_havok_child_transform
{
	__m128 columns[4];

	float &element(int row, int column) { return ((float *)columns)[column * 4 + row]; }

	// makes the transform the identity
	void load_unit_columns()
	{
		columns[0] = _mm_setzero_ps();
		columns[1] = _mm_setzero_ps();
		columns[2] = _mm_setzero_ps();
		element(0, 0) = 1.0f;
		element(1, 1) = 1.0f;
		element(2, 2) = 1.0f;
		columns[3] = _mm_setzero_ps();
	}
};

class c_child_transform : public c_valued_reference
{
public:
	c_havok_reference_counted *child;
	s_havok_child_transform transform;

	c_child_transform(c_havok_reference_counted *child);
	virtual ~c_child_transform();
	// gives the memory back, although the allocator's function is named allocate
	static void operator delete(void *block)
	{
		g_havok_memory_allocator->allocate((long)block, 0x50, 0x22);
	}

	// the first three run the code of c_part_b, whose objects have the same layout
	virtual void *v3() { return ((c_part_b *)this)->c_part_b::v3(); }
	virtual long shape_kind() const { return ((c_part_b const *)this)->c_part_b::shape_kind(); }
	virtual void get_bounds(s_extent_transform const *matrix, float tolerance, __m128 *bounds)
	{
		((c_part_b *)this)->c_part_b::get_bounds(matrix, tolerance, bounds);
	}
	virtual float reach(__m128 const &direction) const { return havok_transform_shape_get_reach(direction); }
	virtual c_havok_child_ray_result cast_ray(s_havok_child_ray const *ray, s_havok_child_ray_hit *hit) const
	{
		return havok_transform_shape_cast_ray(ray, hit);
	}
	virtual void collect_hit(s_havok_child_ray const *ray, s_havok_child_collidable const *body, void *collector) const
	{
		havok_transform_shape_collect_hits(ray, body, collector);
	}

	float havok_transform_shape_get_reach(__m128 const &direction) const;
	c_havok_child_ray_result havok_transform_shape_cast_ray(s_havok_child_ray const *ray, s_havok_child_ray_hit *hit) const;
	void havok_transform_shape_collect_hits(s_havok_child_ray const *ray, s_havok_child_collidable const *description, void *collector) const;
};

typedef char assert_child_shape_offset[(offsetof(c_child_transform, child) == 0xc) ? 1 : -1];
typedef char assert_child_transform_size[(sizeof(c_child_transform) == 0x50) ? 1 : -1];

#endif
