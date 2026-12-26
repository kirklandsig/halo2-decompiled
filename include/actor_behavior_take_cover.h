/* Actors take cover (type 0x2b) at a level firing position or an object marker and lean out to shoot
   (0x2c). */

#ifndef ACTOR_BEHAVIOR_TAKE_COVER_H
#define ACTOR_BEHAVIOR_TAKE_COVER_H

enum
{
	k_cover_marker_capacity = 32,
	k_invalid_sector_index = 0xffff
};

union point3f;
struct s_object_marker;
struct s_slot_handler_2;

/* Priority 3 while the actor has a target. The search of areas (type 0x26) uses it too. */
short __stdcall actor_behavior_target_priority(long actor_index);

/* Collects up to 32 markers and their types from the nearest eligible object in a four-unit search. */
bool __stdcall actor_collect_object_cover_positions(
	long actor_index, point3f const *target_position, s_object_marker *markers, short *marker_types);

extern s_slot_handler_2 g_actor_behavior_peek;
extern s_slot_handler_2 g_actor_behavior_cover;
extern s_slot_handler_2 g_actor_behavior_vehicle_reposition;

#endif
