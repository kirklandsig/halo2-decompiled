/* A placed shape keeps a list of bodies whose bounds overlap its search box.
   The game uses these volumes for vehicle friction points and to find room to move a body. */

#ifndef HAVOK_TRANSFORM_QUERY_VOLUME_H
#define HAVOK_TRANSFORM_QUERY_VOLUME_H

#include "contact_volume_slots.h"
#include "observed_query_volume.h"
#include "layout_checks.h"
#include "physics_allocator.h"

struct c_contact_query_transform_info;

/* The implicit destructor releases listeners. The disposer in havok_query_shape_description.cpp
   calls it through an explicit declaration. */
class c_havok_transform_volume_base : public c_havok_observed_query_volume
{
};

struct hkTransform;

/* This view of c_havok_placed_query_shape in placed_query_shape.h has the listeners as its base to match the
   original's code. The component moves the shape without reading its pose. */
#define c_havok_placed_query_shape_pose_view c_havok_placed_query_shape
class c_havok_placed_query_shape_pose_view : public c_havok_transform_volume_base
{
public:
	virtual ~c_havok_placed_query_shape_pose_view();
	void query_shape_set_transform(hkTransform const &transform);
};
#undef c_havok_placed_query_shape_pose_view

/* This view of c_contact_query_transform_volume in placed_query_shape.h has the listeners as its base and
   releases the body array as words to match the original's code. The listeners decide which bodies enter
   the list. */
#define c_contact_query_transform_volume_words_view c_contact_query_transform_volume
class c_contact_query_transform_volume_words_view : public c_havok_transform_volume_base
{
public:
	/* Retains the shape from info and copies its filter and transform.
	   The volume starts outside the world with an empty body list. */
	c_contact_query_transform_volume_words_view(c_contact_query_transform_info const *info);
	virtual ~c_contact_query_transform_volume_words_view();
	CONTACT_VOLUME_SLOTS

	REFERENCED_NEW_WITH_RELEASE(k_havok_volume_allocation_tag, s_havok_block_header, havok_query_volume_free_block)

	char placed_shape[0xc0 - 0x54]; // The kind, bounds and transform of c_havok_placed_query_shape.
	havok_volume_words bodies; // Each word holds a body pointer. Queries visit the last entry first.
	char alignment_padding[0xd0 - 0xcc];
};
#undef c_contact_query_transform_volume_words_view

CHECK_SIZE(c_contact_query_transform_volume, 0xd0);
CHECK_OFFSET(c_contact_query_transform_volume, bodies, 0xc0);

#endif
