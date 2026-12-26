/* The swarms of the ai. A swarm (g_swarms, up to 32) is a chain of small creature objects that one actor
   drives. Each creature keeps its swarm data in its object, at ai_offset. g_swarm_spawn_slots holds the five
   slots for swarms that an effect spawns at a node of an object. */

#ifndef SWARM_H
#define SWARM_H

#include "ai_object_iterators.h"
#include "layout_checks.h"

/* what kind of thing a swarm's target is (swarm_target_get_location) */
enum e_swarm_target_type
{
	_swarm_target_type_object = 1,
	_swarm_target_type_prop,
	_swarm_target_type_actor
};

// An effect can spawn a swarm at an object node. The slot is free when count is zero or negative.
struct s_swarm_spawn_slot
{
	long object_index;
	short node_index;
	byte unknown06[2];
	transform4x3f transform;
	long character_index;
	real minimum_launch_speed;
	real maximum_launch_speed;
	long swarm_handle;
	short count; // Effect delay in ticks.
	short spawn_interval_ticks;
};
CHECK_OFFSET(s_swarm_spawn_slot, transform, 0x8);
CHECK_OFFSET(s_swarm_spawn_slot, character_index, 0x3c);
CHECK_OFFSET(s_swarm_spawn_slot, minimum_launch_speed, 0x40);
CHECK_OFFSET(s_swarm_spawn_slot, maximum_launch_speed, 0x44);
CHECK_OFFSET(s_swarm_spawn_slot, spawn_interval_ticks, 0x4e);
CHECK_SIZE(s_swarm_spawn_slot, 0x50);

enum
{
	k_maximum_swarm_spawn_slots = 5
};

/* the k_maximum_swarm_spawn_slots spawn slots, which are part of the game state */
extern s_swarm_spawn_slot *g_swarm_spawn_slots;

// The character tag sets the distances for steering and the timing of changes in direction.
struct s_character_swarm_settings
{
	short scatter_killed_count;
	byte unknown02[2];
	real scatter_distance;
	real scatter_duration_seconds;
	real minimum_hold_distance;
	real maximum_hold_distance;
	real wander_strength;
	real minimum_blend_time;
	real maximum_blend_time;
	real low_alert_threshold;
	real high_alert_threshold;
};
CHECK_OFFSET(s_character_swarm_settings, scatter_distance, 0x4);
CHECK_OFFSET(s_character_swarm_settings, scatter_duration_seconds, 0x8);
CHECK_OFFSET(s_character_swarm_settings, wander_strength, 0x14);
CHECK_OFFSET(s_character_swarm_settings, high_alert_threshold, 0x24);

// Command scripts keep a separate order for each creature. A direction and a destination
// share the same storage, selected by action_flags.
struct s_swarm_script_order
{
	short ticks;
	byte wait_flags;
	byte action_flags;
	short order_result;
	byte unknown06[2];
	union
	{
		struct
		{
			short facing_mode_or_ticks;
			byte unknown0a[2];
			vector3f direction;
		};
		s_path_node_position swarm_destination;
	};
	point3f origin;
};
CHECK_SIZE(s_swarm_script_order, 0x24);

/* The swarm data of a creature. The files that steer the creatures read it through types of their own. */
struct s_object_ai_data
{
	union
	{
		word flags;
		struct { word attached : 1; word other_flags : 15; };    /* the object has a parent */
	};
	byte unknown02[2];
	long actor_index;
	long swarm_handle;
	long next_creature_index;
	long prop_ref_index;
	point3f position;
	long index20;                     /* set to NONE when the actor drops what belongs to a structure bsp */
	short steering_order;
	short movement_mode_ticks;
	s_swarm_script_order order;
	short countdown;                  /* ticks until the creature may leap again */
	byte unknown4e[2];
	long goal_prop_ref;               /* the dead body that the creature goes to take over, or NONE */
	short body_marker_side;           /* also selects the revival animation */
	bool is_gathering;                /* on its way back to the swarm's gather_position */
	bool velocity_pending;
	point3f pending_velocity;         /* of a leap that is about to start */
	short wander_duration;
	short wander_elapsed;
	byte unknown68[0x74 - 0x68];
	point3f wander_previous;
	vector3f forward;
	vector3f up;
	vector3f throttle;
	bool animation_pending;
	byte unknowna5[3];
	long pending_animation_name;
	long pending_animation_mode;
};
CHECK_OFFSET(s_object_ai_data, steering_order, 0x24);
CHECK_OFFSET(s_object_ai_data, order.action_flags, 0x2b);
CHECK_OFFSET(s_object_ai_data, order.order_result, 0x2c);
CHECK_OFFSET(s_object_ai_data, order.swarm_destination, 0x30);
CHECK_OFFSET(s_object_ai_data, order.direction, 0x34);
CHECK_OFFSET(s_object_ai_data, wander_duration, 0x64);
CHECK_OFFSET(s_object_ai_data, goal_prop_ref, 0x50);
CHECK_OFFSET(s_object_ai_data, pending_velocity, 0x58);
CHECK_OFFSET(s_object_ai_data, forward, 0x80);
CHECK_SIZE(s_object_ai_data, 0xb0);

/* The same as object_ai_data, written another way to match the original's code. */
__forceinline s_object_ai_data *object_ai_data_checked(s_handler_object_view *object)
{
	s_object_ai_data *result;
	if (!object->unit_flags)
		result = (s_object_ai_data *)((byte *)object + object->ai_offset);
	else
		result = NULL;
	return result;
}

/* What a creature is asked to do: the animation, the direction to face and the movement.
   creature_control_set_defaults makes the default one. */
struct s_object_orientation_request
{
	long animation_mode;
	long animation_name;
	word enabled : 1;
	word : 2;
	word can_attack : 1;
	word has_pending_velocity : 1;
	word : 11;
	byte unknown0a[2];
	vector3f throttle;
	vector3f forward;
	vector3f up;
};
CHECK_SIZE(s_object_orientation_request, 0x30);

/* the fields of an object that the swarm code reads */
struct s_swarm_object
{
	byte unknown000[0x14];
	long parent_index;
	byte unknown018[0x30 - 0x18];
	vector3f bounds_center;
	byte unknown03c[0x10a - 0x3c];
	word : 2;
	word body_depleted : 1;           /* A creature can take over a dead unit. */
	word : 2;
	word is_kill_pending : 1;
	word is_silent_kill_pending : 1;
	word : 9;
	byte unknown10c[0x12c - 0x10c];
	word orientation_pending : 1;     /* the creature follows its orientation request */
	word : 4;
	word is_airborne : 1;
	word : 10;
	short team;
	byte unknown130[0x13c - 0x130];
	s_object_orientation_request orientation;
};
CHECK_OFFSET(s_swarm_object, team, 0x12e);
CHECK_OFFSET(s_swarm_object, orientation, 0x13c);

/* what is known of a prop's object (prop_node_state) */
struct s_swarm_prop_state
{
	byte unknown00[4];
	point3f position;
	byte unknown10[0x30 - 0x10];
	vector3f sight_point;
};

/* an element of g_object_headers */
struct s_swarm_object_header
{
	byte unknown0[3];
	byte type;
	byte unknown4[4];
	s_swarm_object *object;
};
CHECK_SIZE(s_swarm_object_header, 0xc);

inline s_swarm_object_header *swarm_object_header_get(long object_index)
{
	return &((s_swarm_object_header *)g_object_headers->data)[object_index & 0xffff];
}

/* the fields of an actor that the swarm code reads */
struct s_swarm_leader
{
	byte unknown000[0xc];
	bool is_cleanup_eligible;
	byte unknown00d[0x18 - 0xd];
	long unit_index;
	long swarm_index;
	byte unknown020[0x30 - 0x20];
	dword squad_index : 16;
	dword : 16;
	byte unknown034[0x7c - 0x34];
	long clump_index;
	byte unknown080[0x22c - 0x80];
	vector3f head_position;
	point3f position;
	byte unknown244[0x338 - 0x244];
	long prop_ref_index;
	byte unknown33c[0x888 - 0x33c];
};
CHECK_SIZE(s_swarm_leader, 0x888);
CHECK_OFFSET(s_swarm_leader, position, 0x238);
CHECK_OFFSET(s_swarm_leader, prop_ref_index, 0x338);

inline s_swarm_leader *swarm_leader_get(long actor_index)
{
	return &((s_swarm_leader *)g_actors->data)[actor_index & 0xffff];
}

/* The release behavior walks the swarm pool to choose a swarm. */
struct s_swarm_iterator
{
	long unknown00;
	s_record_pool_iterator records;
	long swarm_index;
};

/* swarm.cpp */
void swarm_storage_initialize(void);
void swarm_unlink_all_creatures(void);
void swarm_iterator_new(s_swarm_iterator *iterator);
void __stdcall swarm_delete(long swarm_handle);
bool __stdcall swarm_remove_creature(long swarm_handle, long object_index, bool remove_from_world, bool delete_when_empty);
void __stdcall swarm_leader_attach(long actor_index, long swarm_handle);
void swarm_leader_detach(long actor_index);
void swarm_set_team(long swarm_handle, short team);
void swarm_forget_prop(long swarm_handle, long prop_ref_index);
void swarm_creatures_clear_index20(long swarm_handle);
void swarm_request_creature_deaths(long swarm_handle, bool silent);
void swarm_reset_orientations(long swarm_handle);
void swarm_apply_impulse(long swarm_handle, vector3f const *impulse);
void swarm_spawn_slots_clear_object(long object_index);
void swarm_creature_initialize(s_object_ai_data *creature);
void swarm_creature_reset_position(long object_index, s_object_ai_data *creature);
void swarm_creature_reset_orientation(long object_index);
void swarm_creature_update_countdown(long object_index, s_object_ai_data *creature);
bool swarm_creature_get_pending_velocity(long object_index, point3f *velocity);
void swarm_creature_apply_orientation(long object_index);
void swarm_creature_dispose(long object_index);
bool swarm_target_get_location(long target_index, short target_type, long *object_index, point3f *position, vector3f *aim_point);

/* swarm_update.cpp */

#endif
