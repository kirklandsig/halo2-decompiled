/* A placed shape keeps a list of bodies whose bounds overlap its search box.
   The game uses these volumes for vehicle friction points and to find room to move a body. */

#ifndef HAVOK_TRANSFORM_QUERY_VOLUME_H
#define HAVOK_TRANSFORM_QUERY_VOLUME_H

#include "contact_volume_slots.h"
#include "observed_query_volume.h"
#include "layout_checks.h"

struct c_contact_query_transform_info;

/* The implicit destructor releases listeners. The disposer in havok_query_shape_description.cpp
   calls it through an explicit declaration. */
class c_havok_transform_volume_base : public c_havok_observed_query_volume
{
};

struct hkTransform;

/* The component moves the placed shape without inspecting its pose. placed_query_shape.h
   describes the same shape over the world object used to compute bounds. */
class c_havok_placed_query_shape : public c_havok_transform_volume_base
{
public:
	virtual ~c_havok_placed_query_shape();
	void query_shape_set_transform(hkTransform const &transform);
};

/* The overlap listeners determine which bodies enter this list. Destruction uses the observed base and
   releases the body array as words. Construction uses the placed base and a pointer array in
   placed_query_shape.h. */
class c_contact_query_transform_volume : public c_havok_transform_volume_base
{
public:
	/* Retains the shape from info and copies its filter and transform.
	   The volume starts outside the world with an empty body list. */
	c_contact_query_transform_volume(c_contact_query_transform_info const *info);
	virtual ~c_contact_query_transform_volume();
	CONTACT_VOLUME_SLOTS

	REFERENCED_NEW_WITH_RELEASE(k_havok_volume_allocation_tag, s_havok_volume_allocation_header, havok_query_volume_free_block)

	char placed_shape[0xc0 - 0x54]; // The kind, bounds and transform of c_havok_placed_query_shape.
	havok_volume_words bodies; // Each word holds a body pointer. Queries visit the last entry first.
	char unknowncc[0xd0 - 0xcc];
};

CHECK_SIZE(c_contact_query_transform_volume, 0xd0);
CHECK_OFFSET(c_contact_query_transform_volume, bodies, 0xc0);

#endif
