/* A base class of collision shapes. Each shape supplies its own kind, bounds and two ray queries.
   It stores a user value, a number for the game's own use (shape_user_value.h), after its reference count.
   The default reach calculation uses the shape's local bounding box. */

#ifndef SHAPE_QUERY_BASE_H
#define SHAPE_QUERY_BASE_H

#include "counted_shape_collection.h"

struct s_physlib_shape_description_header;

/* A child ray query inherits the parent key and placement when it follows a wrapper. */
struct s_shape_query_key_and_placement
{
	long key; /* identifies a child in its parent shape, or NONE for a standalone shape */
	long placement; /* address of the body's motion record, which holds its transform */
};

/* The ray collector sees this prefix of the body at each level of the shape hierarchy. */
struct s_shape_query_body
{
	long shape; /* address of the shape under test */
	s_shape_query_key_and_placement key_and_placement;
};

/* Shapes built in tag memory and shapes built from descriptions share these queries.
   The tag_storage constructor clears the user value and leaves the reference count untouched. */
class c_shape_query_base : public c_physlib_object_base
{
public:
	long user_value;
	c_shape_query_base() {}
	struct tag_storage {};
	explicit c_shape_query_base(tag_storage) : user_value(0) {}
	explicit c_shape_query_base(word references) : c_physlib_object_base(references) {}
	c_shape_query_base(word references, long initial_user_value)
		: c_physlib_object_base(references), user_value(initial_user_value) {}

	/* A shape allocated from a description starts with one reference and the supplied user value. */
	explicit c_shape_query_base(s_physlib_shape_description_header const &info);

	virtual void *get_type_descriptor();
	virtual long shape_kind() const = 0; /* Returns an e_physlib_shape_type from physlib_shape_type_names.h. */

	/* Write the axis-aligned box in the requested frame, with tolerance as the margin on each side. */
	virtual void get_bounds(void const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const = 0;

	/* By default, return the greatest dot product of a local box corner with direction. */
	virtual float reach(__m128 const &direction) const;

	/* Test the ray against the shape and return a nonzero byte if it hits.
	   A hit updates the hit record. The caller supplies both endpoints in the shape's frame
	   and sets the hit fraction to the cutoff along the segment.
	   The collector form can report multiple hits. */
	virtual c_physlib_ray_test_result cast_ray(s_physlib_shape_ray_input const *ray,
		s_physlib_collection_ray_hit *hit) const = 0;
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const = 0;

	static void operator delete(void *block)
	{
		g_physlib_memory_allocator->release_block((long)block, ((c_physlib_object_base *)block)->size_and_flags,
			k_physlib_shape_memory_tag);
	}
};

#endif
