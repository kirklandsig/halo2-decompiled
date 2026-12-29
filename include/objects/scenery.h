/* The scenery object type. A scenery tag supplies the model and the policies for pathfinding and baked lighting that
   its placements in the level share. A placement can override the pathfinding policy.
   Scenery can supply collision surfaces and play idle loops or scripted clips.
   scenery_animation.h has the record of a live piece of scenery. */

#ifndef SCENERY_H
#define SCENERY_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "object_tag_definitions.h"

/* How scenery counts when characters look for a path. An obstacle is something that paths go around. A sector is a
   patch of navigable surface. The pathfinding data of a level section (BSP) lists the objects that own sectors. */
enum
{
	_scenery_pathfinding_skip_obstacle = 0,
	/* Paths use the object's own sectors. The object is no obstacle, even if the loaded BSP lists no sectors for it. */
	_scenery_pathfinding_bsp_owner = 1,
	_scenery_pathfinding_keep_obstacle = 2,
	_scenery_pathfinding_default = 3 /* Skips the obstacle too. */
};

/* Under this policy the scenery gets no entry of its own in the baked lighting (lightmap). Only scenery with this
   policy can supply light to a ray that samples the light at a surface. */
enum { _scenery_lightmap_policy_without_entry = 2 };

/* Bits of s_scenery_object_datum::flags. The first is set when the idle loop starts, the second by scenery_unregister.
   They are macros to match the original's code. */
#define k_scenery_default_animation_playing_flag 1
#define k_scenery_unregistered_flag 2

struct s_scenery_placement;
struct s_scenery_type_definition;

/* The scenery tag: the fields of every object tag, then the two policies. */
struct s_scenery_definition
{
	s_object_definition object;
	short pathfinding_policy; /* One of _scenery_pathfinding_... */
	byte unknown0be[2];
	short lightmap_policy; /* The game tests only for _scenery_lightmap_policy_without_entry. */
};
CHECK_OFFSET(s_scenery_definition, pathfinding_policy, 0xbc);
CHECK_OFFSET(s_scenery_definition, lightmap_policy, 0xc0);

extern s_scenery_type_definition g_object_type_scenery;

/* Return the scenery's pathfinding policy, one of _scenery_pathfinding_... above. It comes from the tag unless the
   placement overrides it. Zero inherits the tag policy. Overrides 1, 2 and 3 keep the obstacle, skip it or use
   the BSP's sectors for the object. These correspond to tag policies 2, 0 and 1. The pathfinding owner index
   selects the object's node table in the BSP.
   A definition_index of NONE or an unknown override gives the default.
   Supply a placement unless definition_index is NONE. */
short __fastcall scenery_get_pathfinding_policy(long definition_index, s_scenery_placement *placement);

/* Read the lightmap policy from the scenery tag. */
short __fastcall scenery_get_lightmap_policy(long scenery_index);

/* Return the remaining base clip frames at 30 frames per second, rounded before subtracting two.
   Return zero for NONE, other object types, no base clip or two or fewer rounded frames left. */
long __fastcall scenery_get_animation_frames_left(long object_index);

/* Try to start the scenery's idle loop on the current animation graph.
   Clear the default animation flag and set it again only if the loop starts.
   Scenery creation clears the flag again even if the loop started. */
void __fastcall scenery_play_default_animation(long scenery_index);

/* Take the scenery out of g_physlib_scenery_map, the table through which the level's collision shape finds scenery,
   and mark it as unregistered. Only the first call does this. It sets the mark even if the scenery has no entry.
   Before clearing an entry, wake nearby nonfixed bodies if the BSP shape collection is present.
   The physics library's tree agents search collision trees for overlapping shapes. Every call disables reuse of their
   previous search results. */
void __stdcall scenery_unregister(long scenery_index);

/* Return true if the scenery qualifies to supply surfaces to the level's collision shape.
   It must be in a cluster, a section of the level. Binding a physics model to the current pose
   suffices, though the caller may find no eligible bodies. Otherwise the test checks model parts
   (regions) and their versions (permutations). At least one region mapped to the collision model
   must have permutations. Every permutation in every mapped region must map to a collision
   permutation with exactly one physics tree. */
bool __fastcall scenery_has_collision_surfaces(long object_index);

#endif
