/* Scenery animation uses the object's animation state and can follow another object's transform. */

#ifndef SCENERY_ANIMATION_H
#define SCENERY_ANIMATION_H

#include "object_dispatch.h"
#include "layout_checks.h"

/* The scenery fields follow the common object data in the 0x13c-byte record. */
struct s_scenery_object_datum : s_object_common_datum
{
	dword flags; /* Starting a clip clears bit 0. */
	short pathfinding_owner_index;
	short pathfinding_policy;
	long lightmap_entry_index;
	long attached_object_index; /* NONE means no reference object. */
};
CHECK_OFFSET(s_scenery_object_datum, flags, 0x12c);
CHECK_OFFSET(s_scenery_object_datum, pathfinding_owner_index, 0x130);
CHECK_OFFSET(s_scenery_object_datum, pathfinding_policy, 0x132);
CHECK_OFFSET(s_scenery_object_datum, lightmap_entry_index, 0x134);
CHECK_OFFSET(s_scenery_object_datum, attached_object_index, 0x138);
CHECK_SIZE(s_scenery_object_datum, 0x13c);

bool scenery_animation_begin(long scenery_index, long animation_name, short frame, long attached_object_index,
	bool scripted, bool loop, long animation_graph_index);

bool __fastcall animation_graph_fits_model(long graph_tag_index, long model_tag_index);

#endif
