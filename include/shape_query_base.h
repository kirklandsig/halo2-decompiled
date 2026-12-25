// Each collision shape stores a user value after its reference count and supplies its own kind,
// bounds and two ray queries. The default reach calculation uses the shape's local bounding box.

#ifndef SHAPE_QUERY_BASE_H
#define SHAPE_QUERY_BASE_H

#include "counted_shape_collection.h"

struct s_havok_shape_description_header;
struct s_shape_query_range
{
	long key;
	long placement;
};

struct s_shape_query_body
{
	long field_0;
	s_shape_query_range range;
};

class c_shape_query_base : public c_havok_object_base
{
public:
	long user_value;
	c_shape_query_base() {}
	struct tag_storage {};
	explicit c_shape_query_base(tag_storage) : user_value(0) {}
	explicit c_shape_query_base(word references) : c_havok_object_base(references) {}
	c_shape_query_base(word references, long value) : c_havok_object_base(references), user_value(value) {}

	// A shape allocated from a description starts with one reference and the supplied user value.
	explicit c_shape_query_base(s_havok_shape_description_header const &info);

	virtual void *get_type_descriptor();
	virtual long shape_kind() const = 0;
	virtual void get_bounds(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const = 0;
	virtual float reach(__m128 const &direction) const;
	virtual c_havok_ray_test_result cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) const = 0;
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const = 0;
	static void operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block, ((c_havok_object_base *)block)->size_and_flags, 0x22);
	}
};

#endif
