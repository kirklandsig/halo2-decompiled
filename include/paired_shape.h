#ifndef PAIRED_SHAPE_H
#define PAIRED_SHAPE_H

#include "shape_query_base.h"
#include "havok_reference.h"
#include "reference_counted_2d88a0.h"
#include <stddef.h>

void __cdecl function_1c2560(void *block);

struct info_2fe200;
class class_2fe1a0_target;

// Bounds come from the first shape. Ray and collector queries use the second.
struct c_pair_shape : c_shape_query_base
{
	typedef c_shape_query_base shape_2de750;
	c_havok_reference_counted *first;
	union { c_havok_reference_counted *second; class_2fe1a0_target *target; };

	c_pair_shape() : c_shape_query_base(tag_storage()) {}
	c_pair_shape(c_havok_reference_counted *a, c_havok_reference_counted *b)
		: c_shape_query_base(tag_storage()), first(a), second(b) {}
	c_pair_shape(info_2fe200 const &info);
	virtual ~c_pair_shape();

	virtual void *v3();
	virtual long shape_kind() const;
	virtual void get_bounds(void const *transform, float tolerance, bounds_2fbcc0 *out) const;
	virtual answer_2fbb70 cast_ray(ray_2fbb70 const *ray, hit_2fbb70 *hit) const;
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const;

	REFERENCED_NEW_WITH_RELEASE(0x22, void, function_1c2560)
	static void *operator new(unsigned int, void *storage) { return storage; }
};

typedef char assert_shape_pair_first[(offsetof(c_pair_shape, first) == 0xc) ? 1 : -1];
typedef char assert_shape_pair_second[(offsetof(c_pair_shape, second) == 0x10) ? 1 : -1];
typedef char assert_shape_pair_size[(sizeof(c_pair_shape) == 0x14) ? 1 : -1];

#endif
