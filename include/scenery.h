/* Scenery objects use scenario placements to choose pathfinding and baked lighting for the current BSP. */

#ifndef SCENERY_H
#define SCENERY_H

struct s_scenery_placement;
struct s_scenery_type_definition;

/* Placement policy 0 inherits the definition's policy. The other placement values override it. */
short __fastcall scenery_get_pathfinding_policy(long definition_index, s_scenery_placement *placement);

/* The definition of scenery, a tag */
struct s_scenery_definition
{
	byte unknown000[0x38];
	long model_index;
	byte unknown03c[0xbc - 0x3c];
	short pathfinding_policy;
	byte unknown0be[2];
	short lightmap_policy;
};

/* The lightmap policy of scenery that gets no entry of its own in the lightmap. Only its surface can give light to other
   things (lightmap_triangle_from_collision). */
enum { _scenery_lightmap_policy_without_entry = 2 };

/* The flags of a piece of scenery, after those of every object. They are macros to match the original's code. */
#define k_scenery_default_animation_playing_flag 1
#define k_scenery_unregistered_flag 2

/* The lightmap policy in the definition of a placed piece of scenery */
short __fastcall scenery_get_lightmap_policy(long scenery_index);

/* Subtract two frames from the remaining animation time at 30 frames per second and clamp the result to
   zero. */
long __fastcall scenery_get_animation_frames_left(long object_index);

/* k_scenery_default_animation_playing_flag records whether the default loop started successfully. */
void __fastcall scenery_play_default_animation(long scenery_index);

/* k_scenery_unregistered_flag prevents repeated removal from the surface lookup table and repeated wakeups of nearby bodies. */
void __stdcall scenery_unregister(long scenery_index);

/* Scenery in a cluster qualifies immediately if it has a physics model. Otherwise at least one indexed
   model region must have parts, and every part in each such region must map to exactly one collision
   BSP. */
bool __fastcall scenery_has_collision_surfaces(long object_index);

extern s_scenery_type_definition g_object_type_scenery;

#endif
