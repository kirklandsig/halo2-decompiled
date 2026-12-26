/* The contact manager stores geometry and material properties separately. Its ID map follows
   each point as the solver slots change. */

#ifndef HAVOK_CONTACT_STORAGE_H
#define HAVOK_CONTACT_STORAGE_H

#include <xmmintrin.h>
#include "havok_growable_array.h"
#include "havok_simple_contact_manager.h"
#include "havok_contact_constraint_sizes.h"

/* Geometry returned by the manager for one live ID. */
struct s_havok_stored_contact_point
{
	__m128 position; // World point with signed separation in the fourth lane
	__m128 normal;
};

/* The manager returns the same property record that the solver sees as s_havok_contact_property. */
struct s_havok_contact_properties
{
	unsigned char bytes[sizeof(s_havok_contact_property)];
};

/* A free ID has slot 0xff. The array index is the ID. */
struct s_havok_contact_id_map
{
	unsigned char *data;
	long size;
	long capacity_and_flags;

	/* Appends live IDs in ascending order to an array of unsigned shorts. */
	void collect(s_havok_growable_array *out) const;
};

/* The manager and its embedded constraint as seen by a point lookup. */
struct s_havok_contact_storage_view
{
	unsigned char unknown0[8];
	s_havok_contact_event_world *world;
	long remaining; // Updates until the next listener notification
	unsigned char unknown10[0x20];
	s_havok_contact_id_map ids;
	unsigned char inline_ids[k_havok_contact_id_slots];
	s_havok_stored_contact_point *points;
	unsigned char unknown48[0x58];
	s_havok_contact_properties *properties;
};

#endif
