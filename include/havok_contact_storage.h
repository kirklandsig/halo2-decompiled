/* The contact manager stores geometry and material properties separately. Its ID map follows
   each point as the solver slots change. */

#ifndef HAVOK_CONTACT_STORAGE_H
#define HAVOK_CONTACT_STORAGE_H

#include <xmmintrin.h>
#include "havok_growable_array.h"
#include "havok_simple_contact_manager.h"
#include "havok_contact_constraint_sizes.h"

/* The manager and its embedded constraint as seen by a point lookup. */
struct s_havok_contact_storage_view
{
	unsigned char unknown0[8];
	s_havok_contact_event_world *world;
	long remaining; // Updates until the next listener notification
	unsigned char unknown10[0x20];
	s_havok_contact_id_array ids;
	unsigned char inline_ids[k_havok_contact_id_slots];
	s_havok_solver_contact_point *points;
	unsigned char unknown48[0x58];
	s_havok_contact_property *properties;
};

#endif
