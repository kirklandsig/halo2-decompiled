/* The behaviors for taking cover, leaning out of it to shoot (peek) and moving a vehicle to a better place
   (vehicle reposition), with the state that cover and peek share.
   Actors take cover at a firing position or an object marker, which gives the place and direction of a
   cover pose beside an object. Drivers favor a new firing position beyond the vehicle's preferred range
   from the target. */

#ifndef ACTOR_BEHAVIOR_TAKE_COVER_H
#define ACTOR_BEHAVIOR_TAKE_COVER_H

#include "slot_handler.h"
#include "dynamic_firing_points.h"

// Cover and peek share this state. Starting a peek replaces the remaining cover time.
// remaining_ticks counts down the stay in cover or the peek. Cover ignores it if waits_indefinitely is set.
// exposure_grace_ticks starts when the unit accepts a pose or when recent damage ends a peek. Until it runs out,
// exposure does not send the actor to new cover.
// has_pose means that a pose is chosen, was_pose_accepted that the unit accepted it.
// should_keep_pose tells the stop callback to leave the unit in its pose for the other behavior.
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
	union { char pose_type; signed char signed_pose_type; }; /* e_cover_side */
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

/* Returns high priority (k_actor_priority_high) if the actor has a target and zero otherwise.
   Vehicle repositioning, area searches and swarm attacks share this priority. */
short __stdcall actor_behavior_target_priority(long actor_index);

/* Collects the cover markers of a nearby object and returns true if the actor attaches to its cover record.
   The record is the set of firing points around the object that actors share (s_dynamic_firing_set).
   Searches within four units for objects whose first AI property allows cover and which
   dynamic_firing_points_can_attach accepts. Takes the markers and pose types from the object
   whose bounds center is nearest the unit's. Each array needs k_dynamic_firing_point_limit entries.
   A marker qualifies if its forward axis points nearly straight up and its up axis points away
   from target_position. Projection tests the ground path from the object's saved ground point
   to a firing point offset from the marker. Attachment counts as success even if projection fails.
   Failure releases the old cover. */
bool __stdcall actor_collect_object_cover_positions(
	long actor_index, point3f const *target_position, s_object_marker *markers, short *marker_types);

#endif
