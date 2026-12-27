/* Actors take cover at a firing position or an object marker and lean out to shoot. Drivers favor a new
   firing position beyond the vehicle's preferred range from the target. */

#ifndef ACTOR_BEHAVIOR_TAKE_COVER_H
#define ACTOR_BEHAVIOR_TAKE_COVER_H

#include "slot_handler.h"
#include "dynamic_firing_points.h"

enum
{
	k_invalid_sector_index = 0xffff
};

// Cover and peek share this state. Starting a peek replaces the remaining cover time.
struct s_actor_cover_state
{
	bool is_initialized;
	bool needs_position;
	short remaining_ticks;
	bool is_in_cover;
	byte unknown05;
	bool is_ready_to_leave;
	bool has_facing;
	vector3f facing;
	short dialogue_delay_ticks;
	short exposure_grace_ticks;
	bool waits_indefinitely;
	bool has_pose;
	byte unknown1a[2];
	s_path_node_position point;
	union { char pose_type; signed char signed_pose_type; };
	bool should_keep_pose;
	bool was_pose_accepted;
	bool has_requested_reload;
	byte unknown30[0x34 - 0x30];
};
CHECK_SIZE(s_actor_cover_state, 0x34);
CHECK_OFFSET(s_actor_cover_state, is_in_cover, 4);
CHECK_OFFSET(s_actor_cover_state, point, 0x1c);
CHECK_OFFSET(s_actor_cover_state, pose_type, 0x2c);

struct s_cover_slot
{
	s_slot_header header;
	s_actor_cover_state cover;
};
CHECK_SIZE(s_cover_slot, 0x40);
CHECK_OFFSET(s_cover_slot, cover, 0xc);
CHECK_OFFSET(s_cover_slot, cover.remaining_ticks, 0xe);

union point3f;
struct s_object_marker;
struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_peek;
extern s_slot_action_handler g_actor_behavior_cover;
extern s_slot_action_handler g_actor_behavior_vehicle_reposition;

/* Returns 3 with a target and zero otherwise. Vehicle repositioning, area searches and swarm attacks
   share this priority. */
short __stdcall actor_behavior_target_priority(long actor_index);

/* Collects object cover markers and returns true if the actor attaches to the cover record.
   Searches within four units and takes the markers and pose types from the eligible object
   whose bounds center is nearest the unit's. Each array needs k_dynamic_firing_point_limit entries.
   A marker qualifies if its forward axis points nearly straight up and its up axis points away
   from target_position. Attachment counts as success even if projection fails.
   Failure releases the old cover. */
bool __stdcall actor_collect_object_cover_positions(
	long actor_index, point3f const *target_position, s_object_marker *markers, short *marker_types);

#endif
