/* A placed shape keeps a list of bodies whose bounds overlap its search box.
   The game uses these volumes for vehicle friction points and to find room to move a body. */

#ifndef PHYSLIB_TRANSFORM_QUERY_VOLUME_H
#define PHYSLIB_TRANSFORM_QUERY_VOLUME_H

#include "contact_volume_slots.h"
#include "observed_query_volume.h"
#include "layout_checks.h"
#include "physics_allocator.h"

struct c_contact_query_transform_info;

/* The common base of the two views below. It adds only an implicit destructor to the query volume.
   The implicit destructor releases listeners. The disposer in physlib_query_shape_description.cpp
   calls it through an explicit declaration. */
class c_physlib_transform_volume_base : public c_physlib_observed_query_volume
{
};

struct s_physlib_pose;

/* This view of c_physlib_placed_query_volume in placed_query_shape.h has the listeners as its base to match the
   original's code. This view omits the pose because callers move the shape without reading it.
   query_shape_set_transform uses the world's tolerance to update bounds and overlaps, so the volume
   must belong to a world.
   The #define gives the class its real name, so callers write c_physlib_placed_query_volume.
   The second view below works the same way. */
#define c_physlib_placed_query_volume_pose_view c_physlib_placed_query_volume
class c_physlib_placed_query_volume_pose_view : public c_physlib_transform_volume_base
{
public:
	virtual ~c_physlib_placed_query_volume_pose_view();
	void query_shape_set_transform(s_physlib_pose const &transform);
};
#undef c_physlib_placed_query_volume_pose_view

/* This view of c_contact_query_transform_volume in placed_query_shape.h has the listeners as its base and
   releases the body array as words to match the original's code. The listeners decide which bodies enter
   the list. */
#define c_contact_query_transform_volume_words_view c_contact_query_transform_volume
class c_contact_query_transform_volume_words_view : public c_physlib_transform_volume_base
{
public:
	/* Retains the shape from info and copies its filter and transform.
	   The volume starts outside the world with an empty body list. */
	c_contact_query_transform_volume_words_view(c_contact_query_transform_info const *info);
	virtual ~c_contact_query_transform_volume_words_view();
	CONTACT_VOLUME_SLOTS

	PHYSLIB_REFERENCED_NEW(k_physlib_volume_allocation_tag)

	char placed_shape[0xc0 - 0x54]; // The shape_kind, bounds and transform of c_physlib_placed_query_volume.
	physlib_volume_words bodies; // Each word holds a body pointer. Queries visit the last entry first.
	char alignment_padding[0xd0 - 0xcc];
};
#undef c_contact_query_transform_volume_words_view

CHECK_SIZE(c_contact_query_transform_volume, 0xd0);
CHECK_OFFSET(c_contact_query_transform_volume, bodies, 0xc0);

#endif
