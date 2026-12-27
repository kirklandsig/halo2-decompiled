/* Gives scripts access to the placement and physics flags of an object they move.
   A cutscene flag specifies a position and facing on the map. A script can move an object there
   or turn it to face that direction. A scripted animation relative to another object first moves
   the unit or scenery to the map origin, facing along the first axis. Both operations can put
   an object whose placement is hidden back into the map. */

#ifndef OBJECT_DEFAULT_PLACEMENT_H
#define OBJECT_DEFAULT_PLACEMENT_H

#include "base_definitions.h"
#include "globals.h"
#include "object_attachment.h"
#include "object_datum.h"
#include "object_transforms.h"
#include "object_velocity_change.h"
#include "simulation_entity_create.h"

/* Scripts that move an object or start a relative animation read placement and physics bits directly from this
   view of s_object_common_datum. Placement controls entry into clusters, the regions of the map joined by
   portals. The separate visibility bit is tested by object_or_parent_hidden. */
struct s_object_default_placement_view
{
	byte unknown000[4];
	dword : 7;
	dword is_placement_hidden : 1;
	dword is_in_clusters : 1;
	dword : 23;
	byte unknown008[0xc0 - 0x8];
	byte : 6;
	byte physics_active : 1;
	byte : 1;
};

/* The object pointer in s_object_header_datum selects the placement view above. */
struct s_object_default_placement_header
{
	byte unknown00[8];
	s_object_default_placement_view *object;
};

struct s_object_globals;

extern s_object_globals *g_object_globals;

/* Returns the short view of an object, which must be live. The pointer holds until the object moves in memory.
   After that the header slot gives the new one. */
inline s_object_default_placement_view *object_default_placement_get(long object_index)
{
	return ((s_object_default_placement_header *)g_object_headers->data)[
		object_index & k_object_pool_index_mask].object;
}

#endif
