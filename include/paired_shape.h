#ifndef PAIRED_SHAPE_H
#define PAIRED_SHAPE_H
// Havok (third-party physics library): a shape made of two others, one that gives the bounds and one that
// answers the ray queries.

#include "shape_query_base.h"
#include "havok_reference.h"
#include "havok_referenced_objects.h"
#include <stddef.h>

void __cdecl havok_shape_block_free(void *block);

struct s_havok_paired_shape_info;
class c_havok_pair_ray_target;

// Bounds come from the first shape. Ray and collector queries go to the second. The destructor gives up a
// reference to each shape; the constructor from a description takes one of each, the one from two pointers
// does not.
struct c_pair_shape : c_shape_query_base
{
	typedef c_shape_query_base c_havok_shape_base;
	c_havok_reference_counted *first;
	union { c_havok_reference_counted *second; c_havok_pair_ray_target *target; };

	c_pair_shape() : c_shape_query_base(tag_storage()) {}
	c_pair_shape(c_havok_reference_counted *a, c_havok_reference_counted *b)
		: c_shape_query_base(tag_storage()), first(a), second(b) {}
	c_pair_shape(s_havok_paired_shape_info const &info);
	virtual ~c_pair_shape();

	virtual void *v3();
	virtual long shape_kind() const;
	virtual void get_bounds(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const;
	virtual c_havok_ray_test_result cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) const;
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const;

	REFERENCED_NEW_WITH_RELEASE(0x22, void, havok_shape_block_free)
	static void *operator new(unsigned int, void *storage) { return storage; }
};

typedef char assert_shape_pair_first[(offsetof(c_pair_shape, first) == 0xc) ? 1 : -1];
typedef char assert_shape_pair_second[(offsetof(c_pair_shape, second) == 0x10) ? 1 : -1];
typedef char assert_shape_pair_size[(sizeof(c_pair_shape) == 0x14) ? 1 : -1];

#endif
