/* Names three flags of an object: it is kept out of the level, it is in the map's clusters, its physics is active.
   Clusters are the regions of the map, joined by portals. Scripts that move an object use the first two flags, and
   attached effects read the cluster flag. The game reads the third through other views of the object.
   A change of level section can take a live object out of the level, and so can a unit that stows it. A script that
   moves an object can put it back in two ways. One moves it to a cutscene flag, which gives a position and a facing
   on the map, or turns it to face that way. The other plays a scripted animation relative to another object, which
   first moves the unit or scenery to the map origin, facing along the first axis. */

#ifndef OBJECT_PLACEMENT_FLAGS_H
#define OBJECT_PLACEMENT_FLAGS_H

#include "base_definitions.h"
#include "globals.h"
#include "object_attachment.h"
#include "object_datum.h"
#include "object_transforms.h"
#include "object_velocity_change.h"
#include "simulation_entity_create.h"

/* A view of s_object_common_datum that names only these flags. An object that is kept out of the level enters no
   clusters. Whether it is hidden is another flag, which object_or_parent_hidden tests. */
struct s_object_placement_flags_view
{
	byte unknown000[4];
	dword : 7;
	dword is_removed_from_world : 1;
	dword is_in_clusters : 1;
	dword : 23;
	byte unknown008[0xc0 - 0x8];
	byte : 6;
	byte physics_active : 1;
	byte : 1;
};

/* An entry of the object table, the same record as s_object_header_datum. It names only the pointer to the object,
   which it gives the type of the view above. */
struct s_object_placement_flags_header
{
	byte unknown00[8];
	s_object_placement_flags_view *object;
};

struct s_object_globals;

extern s_object_globals *g_object_globals;

/* Returns the short view of an object, which must be live. The pointer holds until the object moves in memory.
   After that the header slot gives the new one. */
inline s_object_placement_flags_view *object_placement_flags_get(long object_index)
{
	return ((s_object_placement_flags_header *)g_object_headers->data)[
		object_index & k_object_pool_index_mask].object;
}

#endif
