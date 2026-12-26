/* A placed shape keeps a list of bodies whose bounds overlap its search box.
   The game uses these volumes for vehicle friction points and to find room to move a body. */

#ifndef HAVOK_TRANSFORM_QUERY_VOLUME_H
#define HAVOK_TRANSFORM_QUERY_VOLUME_H

#include "contact_volume_slots.h"
#include "observed_query_volume.h"
#include "layout_checks.h"

struct c_contact_query_transform_info;

/* The observed base keeps the listener lists. It notifies destruction listeners after freeing the body list. */
class c_havok_transform_volume_base : public c_havok_observed_query_volume
{
};

/* This view of the placed volume owns the list of bodies accepted by its overlap listeners. */
class c_contact_query_transform_volume : public c_havok_transform_volume_base
{
public:
	enum { k_volume_tag = 0x2c };

	/* Retains the shape from info and copies its filter and transform.
	   The volume starts outside the world with an empty body list. */
	c_contact_query_transform_volume(c_contact_query_transform_info const *info);
	virtual ~c_contact_query_transform_volume();
	CONTACT_VOLUME_SLOTS

	REFERENCED_NEW_WITH_RELEASE(k_volume_tag, s_havok_volume_allocation_header, havok_query_volume_free_block)

	/* The placed shape keeps its kind, bounds and transform here. */
	char unknown54[0xc0 - 0x54];
	havok_volume_words bodies; // Each word holds a body pointer. Queries visit the last entry first.
	char unknowncc[0xd0 - 0xcc];
};

CHECK_SIZE(c_contact_query_transform_volume, 0xd0);
CHECK_OFFSET(c_contact_query_transform_volume, bodies, 0xc0);

#endif
