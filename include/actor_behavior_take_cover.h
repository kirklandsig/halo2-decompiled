/* Actors take cover at a firing position or an object marker and lean out to shoot. Drivers seek a new
   firing position at least the vehicle's preferred range from the target. */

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

/* Returns 3 with a target and zero otherwise. Vehicle repositioning, area searches and swarm attacks
   share this priority. */
short __stdcall actor_behavior_target_priority(long actor_index);

/* Searches a four-unit radius and collects markers and pose types from the eligible object whose bounds
   center is nearest the unit's. Each array needs k_cover_marker_capacity entries. A marker qualifies if
   its forward axis points nearly straight up and its up axis points away from target_position.
   Returns true on attachment even if projection fails. Otherwise releases the old cover. */
bool __stdcall actor_collect_object_cover_positions(
	long actor_index, point3f const *target_position, s_object_marker *markers, short *marker_types);

#endif
