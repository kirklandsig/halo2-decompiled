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

/* Return the pathfinding policy the live scenery object uses after applying the placement override.
   Placement policy zero inherits the tag policy. Overrides 1, 2 and 3 respectively keep the obstacle,
   skip it or use the pathfinding data that the current level section (BSP) keeps for the object.
   The pathfinding owner index selects the object's entry in that BSP's owner table.
   The entry lists the object's sector ranges and can link them to moving parts of the object.
   The corresponding tag policies are 2, 0 and 1.
   A definition index of NONE or an unrecognized override gives the default policy (3). */
short __fastcall scenery_get_pathfinding_policy(long definition_index, s_scenery_placement *placement);

/* Read the lightmap policy from the scenery tag. */
short __fastcall scenery_get_lightmap_policy(long scenery_index);

/* Return the number of frames left in the base clip minus two, at 30 frames per second.
   This reports the end two frames early. Return zero for NONE, other object types, no clip
   or two frames or fewer left. */
long __fastcall scenery_get_animation_frames_left(long object_index);

/* Try to start the scenery's idle loop on the current animation graph.
   Clear the default animation flag and set it again only if the loop starts.
   Scenery creation clears the flag again even if the loop started. */
void __fastcall scenery_play_default_animation(long scenery_index);

/* Remove the surface mapping once, waking nearby bodies first if the BSP shape collection is present.
   Havok tree agents search a collision tree for child shapes that overlap another shape's search box.
   Every call stops all tree agents from reusing their last search results, even if the mapping
   is already gone. */
void __stdcall scenery_unregister(long scenery_index);

/* Return true if the scenery qualifies to supply surfaces to the level's collision shape.
   The scenery must be in a cluster, a section of the level. If its model has a physics model,
   the game can bind that model to the object's current pose and the test succeeds.
   The caller still checks which physics bodies qualify, and there may be none.
   Without a physics model, the test checks model parts (regions) and their versions (permutations).
   At least one region mapped to the collision model must have permutations.
   Every permutation in every mapped region must map to a collision permutation
   with exactly one collision tree (BSP). */
bool __fastcall scenery_has_collision_surfaces(long object_index);

#endif
