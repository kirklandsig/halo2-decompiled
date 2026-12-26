/* Scenery animation uses the object's animation state and can follow another object's transform. */

#ifndef SCENERY_ANIMATION_H
#define SCENERY_ANIMATION_H

#include "object_dispatch.h"
#include "layout_checks.h"

/* Each live scenery object keeps its placement results and the reference for its animation here. */
struct s_scenery_object_datum : s_object_common_datum
{
	dword flags; /* Default animation and surface registration flags in scenery.h. */
	short pathfinding_owner_index; /* Owner in the loaded BSP, or NONE. */
	short pathfinding_policy; /* Resolved from the tag and placement. */
	long lightmap_entry_index; /* NONE if the current BSP has no matching entry. */
	long attached_object_index; /* NONE means no reference object. */
};
CHECK_OFFSET(s_scenery_object_datum, flags, 0x12c);
CHECK_OFFSET(s_scenery_object_datum, pathfinding_owner_index, 0x130);
CHECK_OFFSET(s_scenery_object_datum, pathfinding_policy, 0x132);
CHECK_OFFSET(s_scenery_object_datum, lightmap_entry_index, 0x134);
CHECK_OFFSET(s_scenery_object_datum, attached_object_index, 0x138);
CHECK_SIZE(s_scenery_object_datum, 0x13c);

/* Start the named clip at frame (30 frames per second) and refresh the pose on success.
   Scripted playback selects the requested clip directly. Other playback can choose a variant.
   Follow the first node of attached_object_index, or play in place for NONE. Return false on failure. */
bool scenery_animation_begin(long scenery_index, long animation_name, short frame, long attached_object_index,
	bool scripted, bool loop, long animation_graph_index);

/* Return true if the graph exists and has as many nodes as the supplied model. */
bool __fastcall animation_graph_fits_model(long graph_tag_index, long model_tag_index);

#endif
