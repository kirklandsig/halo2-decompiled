// The child shape, its transform and the allocator for its 80-byte pool block.
#ifndef CHILD_TRANSFORM_H
#define CHILD_TRANSFORM_H
#include "physics_part_tables.h"
#include "unknown_0a9f20.h"
#include "havok_reference.h"

// a 3x4 transform of SSE columns
struct transform_2de890
{
	__m128 columns[4];

	// the element in a row of a column
	float &element(int row, int column) { return ((float *)columns)[column * 4 + row]; }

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
	transform_2de890 transform;

	c_child_transform(c_havok_reference_counted *child);
	virtual ~c_child_transform();
	static void operator delete(void *block)
	{
		g_480118->allocate((long)block, 0x50, 0x22);
	}

	virtual void *v3() { return ((c_part_b *)this)->c_part_b::v3(); }
	virtual long shape_kind() const { return ((c_part_b const *)this)->c_part_b::shape_kind(); }
	virtual void get_bounds(s_extent_transform const *matrix, float tolerance, __m128 *bounds)
	{
		((c_part_b *)this)->c_part_b::get_bounds(matrix, tolerance, bounds);
	}
	virtual float reach(__m128 const &direction) const { return function_2de8e0(direction); }
	virtual answer_2de9e0 cast_ray(ray_2de9e0 const *ray, hit_2de9e0 *hit) const
	{
		return function_2de9e0(ray, hit);
	}
	virtual void collect_hit(ray_2de9e0 const *ray, description_2deb20 const *body, void *collector) const
	{
		function_2deb20(ray, body, collector);
	}

	float function_2de8e0(__m128 const &direction) const;
	answer_2de9e0 function_2de9e0(ray_2de9e0 const *ray, hit_2de9e0 *hit) const;
	void function_2deb20(ray_2de9e0 const *ray, description_2deb20 const *description, void *collector) const;
};

typedef char assert_child_shape_offset[(offsetof(c_child_transform, child) == 0xc) ? 1 : -1];
typedef char assert_child_transform_size[(sizeof(c_child_transform) == 0x50) ? 1 : -1];

#endif
