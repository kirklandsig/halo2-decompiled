/* Actors take cover at a firing position or an object marker and lean out to shoot. Drivers can reposition
   the vehicle when the target stays out of range. */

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

extern s_slot_handler_2 g_actor_behavior_peek;
extern s_slot_handler_2 g_actor_behavior_cover;
extern s_slot_handler_2 g_actor_behavior_vehicle_reposition;

/* Returns 3 with a target and zero otherwise. The area search uses this priority too. */
short __stdcall actor_behavior_target_priority(long actor_index);

/* Collects markers and types from the nearest eligible object within four units. Each array needs
   k_cover_marker_capacity entries. An upright marker facing away from target_position lets the actor
   attach to cover. Returns true on attachment even if projection fails. Otherwise releases the old cover. */
bool __stdcall actor_collect_object_cover_positions(
	long actor_index, point3f const *target_position, s_object_marker *markers, short *marker_types);

#endif
