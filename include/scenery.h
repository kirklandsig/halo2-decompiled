/* Scenery takes its pathfinding and lighting from the map. Its model supplies collision surfaces
   and can play an idle animation or a clip chosen by a script. */

#ifndef SCENERY_H
#define SCENERY_H

#include "base_definitions.h"

/* Scenery with this policy can contribute surface lighting without its own lightmap entry. */
enum { _scenery_lightmap_policy_without_entry = 2 };

/* The flags of a piece of scenery, after those of every object. They are macros to match the original's code. */
#define k_scenery_default_animation_playing_flag 1
#define k_scenery_unregistered_flag 2

struct s_scenery_placement;
struct s_scenery_type_definition;

/* The scenery tag supplies the model and the policies shared by its placements. */
struct s_scenery_definition
{
	byte unknown000[0x38];
	long model_index; /* NONE if the tag has no model. */
	byte unknown03c[0xbc - 0x3c];
	short pathfinding_policy;
	byte unknown0be[2];
	short lightmap_policy;
};

extern s_scenery_type_definition g_object_type_scenery;

/* Placement policy zero inherits the tag policy. Translate the overrides to tag policies.
   A missing definition or an unrecognized override gives the default policy. */
short __fastcall scenery_get_pathfinding_policy(long definition_index, s_scenery_placement *placement);

/* Read the lightmap policy from the scenery tag. */
short __fastcall scenery_get_lightmap_policy(long scenery_index);

/* Report the end of the base clip two frames early at 30 frames per second.
   Return zero for NONE, other object types, no clip or two frames or fewer left. */
long __fastcall scenery_get_animation_frames_left(long object_index);

/* Try to start the idle loop on the current graph. Set the default animation flag only on success. */
void __fastcall scenery_play_default_animation(long scenery_index);

/* Remove the surface mapping once, waking nearby bodies first if the BSP shape collection is present. */
void __stdcall scenery_unregister(long scenery_index);

/* Require a cluster and either bound physics transforms or at least one mapped region with permutations.
   In the latter case every permutation in every mapped region must have exactly one collision BSP. */
bool __fastcall scenery_has_collision_surfaces(long object_index);

#endif
