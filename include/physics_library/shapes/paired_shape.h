/* A paired shape joins two shapes into one. The first shape, bounding_volume, supplies the bounds for the second,
   child. The physics library tests the first for overlap before processing contacts with the second shape. Ray queries
   go straight to the second shape. The phantoms of a physics model are such pairs. Their second shape is a listener
   that is told what enters and leaves the bounds (physics_model_shapes.cpp). */

#ifndef PAIRED_SHAPE_H
#define PAIRED_SHAPE_H

#include "shape_query_base.h"
#include "physlib_reference.h"
#include "physlib_referenced_objects.h"
#include "layout_checks.h"

struct s_physlib_paired_shape_info;
class c_physlib_pair_ray_target;

/* Frees the shape's block through the physics allocator using the size stored in its header.
   In the original this is the operator delete of the shapes, which also runs if construction fails. */
void __cdecl physlib_shape_block_free(void *block);

/* The pair releases one reference to each shape on destruction. The description constructor adds
   both references. The two-pointer constructor takes over the caller's references.
   The ray methods use target to call the child shape's ray methods.
   Collision agents use s_physlib_bounding_volume_shape to read the two pointers without the interfaces. */
struct c_pair_shape : c_shape_query_base
{
	typedef c_shape_query_base c_physlib_shape_base;
	c_physlib_reference_counted *bounding_volume;
	union
	{
		c_physlib_reference_counted *child;
		c_physlib_pair_ray_target *target;
	};

	/* Restore a shape in tag storage without overwriting its two child pointers. */
	c_pair_shape() : c_shape_query_base(tag_storage()) {}
	/* Takes ownership of the bounds and the child used for contacts and ray tests. */
	c_pair_shape(c_physlib_reference_counted *bounds_shape, c_physlib_reference_counted *child_shape)
		: c_shape_query_base(tag_storage()), bounding_volume(bounds_shape), child(child_shape) {}
	c_pair_shape(s_physlib_paired_shape_info const &info);
	virtual ~c_pair_shape();

	virtual void *get_type_descriptor();
	virtual long shape_kind() const;
	virtual void get_bounds(void const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const;
	virtual c_physlib_ray_test_result cast_ray(
		s_physlib_shape_ray_input const *ray, s_physlib_collection_ray_hit *hit) const;
	/* Report ray hits on the child shape through the collector. The child query keeps
	   the parent body, its placement and its shape key. */
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const;

	PHYSLIB_REFERENCED_NEW(k_physlib_shape_memory_tag)
	static void *operator new(unsigned int, void *storage) { return storage; }
};

CHECK_OFFSET(c_pair_shape, bounding_volume, 0xc);
CHECK_OFFSET(c_pair_shape, child, 0x10);
CHECK_SIZE(c_pair_shape, 0x14);

#endif
