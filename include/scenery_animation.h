/* Describes live scenery and how its animations start. The record holds its pathfinding,
   baked lighting and surface registration. An animation can follow another object's transform.
   animation_graph_fits_model checks the node counts of a graph and a model for any object type. */

#ifndef SCENERY_ANIMATION_H
#define SCENERY_ANIMATION_H

#include "object_dispatch.h"
#include "layout_checks.h"

/* What scenery adds to the record of every object: the results of its placement and the object that its
   animation follows. */
struct s_scenery_object_datum : s_object_common_datum
{
	dword flags; /* Default animation and surface registration flags in scenery.h. */
	short pathfinding_owner_index; /* Owner in the loaded BSP, or NONE. */
	short pathfinding_policy; /* Resolved from the tag and placement. */
	/* Entry in the baked lighting, or NONE without a match. object_render_batch_prepare reads only the
	   low short. */
	long lightmap_entry_index;
	long attached_object_index; /* The object whose first node the animation follows, or NONE. */
};
CHECK_OFFSET(s_scenery_object_datum, flags, 0x12c);
CHECK_OFFSET(s_scenery_object_datum, pathfinding_owner_index, 0x130);
CHECK_OFFSET(s_scenery_object_datum, pathfinding_policy, 0x132);
CHECK_OFFSET(s_scenery_object_datum, lightmap_entry_index, 0x134);
CHECK_OFFSET(s_scenery_object_datum, attached_object_index, 0x138);
CHECK_SIZE(s_scenery_object_datum, 0x13c);

/* Starts the named animation and returns true if playback begins. Returns false on failure.
   The starting frame counts from zero at 30 frames per second and is clamped to the clip.
   Scripted playback selects the requested clip directly. Other playback can choose a variant.
   attached_object_index names the object whose first node the animation follows, not a parent. The scenery itself
   is then detached and reset to the origin. NONE plays in place. Success refreshes the pose and bounds. */
bool scenery_animation_begin(long scenery_index, long animation_name, short frame, long attached_object_index,
	bool scripted, bool loop, long animation_graph_index);

/* Tells whether an animation graph and a model have the same number of nodes. A graph index of NONE gives
   false. Any other index must name a valid graph, and the model must be valid too. */
bool __fastcall animation_graph_fits_model(long graph_tag_index, long model_tag_index);

#endif
