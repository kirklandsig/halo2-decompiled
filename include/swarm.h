/* One actor drives a chain of creatures. Each keeps its swarm data at ai_offset in its object.
   The game keeps up to 32 swarms and reserves five slots for effects that launch creatures. */

#ifndef SWARM_H
#define SWARM_H

#include "ai_object_iterators.h"
#include "layout_checks.h"

/* Determines which pool holds the target and where a leaping creature aims. */
enum e_swarm_target_type
{
	_swarm_target_type_object = 1,
	_swarm_target_type_prop,
	_swarm_target_type_actor
};

enum
{
	k_maximum_swarm_spawn_slots = 5
};

/* An effect reserves a slot in g_swarm_spawn_slots to launch creatures from an object node or a world point. */
struct s_swarm_spawn_slot
{
	long object_index;               /* NONE for a world transform */
	short node_index;
	byte unknown06[2];
	transform4x3f transform;         /* relative to node_index when there is a source object */
	long character_index;
	real minimum_launch_speed;       /* both speeds in world units per second */
	real maximum_launch_speed;
	long swarm_handle;               /* NONE once the swarm is deleted */
	short event_delay_ticks;         /* active duration of the effect event, zero or less for a free slot */
	short spawn_interval_ticks;      /* random interval of 0.1 to 0.5 seconds converted to ticks */
};
CHECK_OFFSET(s_swarm_spawn_slot, transform, 0x8);
CHECK_OFFSET(s_swarm_spawn_slot, character_index, 0x3c);
CHECK_OFFSET(s_swarm_spawn_slot, minimum_launch_speed, 0x40);
CHECK_OFFSET(s_swarm_spawn_slot, maximum_launch_speed, 0x44);
CHECK_OFFSET(s_swarm_spawn_slot, spawn_interval_ticks, 0x4e);
CHECK_SIZE(s_swarm_spawn_slot, 0x50);

/* The character tag sets distances in world units and blend times in seconds. Wandering ignores horizontal
   components smaller in magnitude than the threshold for the actor's alert state. */
struct s_character_swarm_settings
{
	short scatter_killed_count;      /* scatter when recent losses exceed this count */
	byte unknown02[2];
	real scatter_distance;
	real scatter_duration_seconds;
	real minimum_hold_distance;
	real maximum_hold_distance;
	real wander_strength;            /* scales the change in throttle */
	real minimum_blend_time;
	real maximum_blend_time;
	real low_alert_threshold;        /* for alert states 0 and 1 */
	real high_alert_threshold;
};
CHECK_OFFSET(s_character_swarm_settings, scatter_distance, 0x4);
CHECK_OFFSET(s_character_swarm_settings, scatter_duration_seconds, 0x8);
CHECK_OFFSET(s_character_swarm_settings, wander_strength, 0x14);
CHECK_OFFSET(s_character_swarm_settings, high_alert_threshold, 0x24);

/* A command script keeps one order per creature. Bit 0 of action_flags selects direction and takes
   precedence over bit 6, which selects swarm_destination. */
struct s_swarm_script_order
{
	short ticks;                     /* swarm movement orders finish by distance and leave this timer unused */
	byte wait_flags;                 /* unused by swarm orders */
	byte action_flags;
	short order_result;              /* 0 running, 1 done, 2 failed */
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

/* Each swarm creature keeps its links, orders and next movement at ai_offset in its object. */
struct s_object_ai_data
{
	union
	{
		word flags;
		struct
		{
			word attached : 1;        /* the object has a parent */
			word other_flags : 15;
		};
	};
	byte unknown02[2];
	long actor_index;                /* NONE while the swarm has no leader */
	long swarm_handle;
	long next_creature_index;        /* NONE ends the chain */
	long prop_ref_index;             /* target or NONE */
	point3f position;                /* last world position taken from the object */
	long index20;                     /* cleared to NONE on a position refresh or a change of structure BSP */
	short steering_order;
	short movement_mode_ticks;       /* reset when the steering order changes */
	s_swarm_script_order order;
	short countdown;                  /* ticks until the creature may leap again */
	byte unknown4e[2];
	long goal_prop_ref;               /* the dead body that the creature goes to take over, or NONE */
	short body_marker_side;           /* also selects the revival animation */
	bool is_gathering;                /* on its way back to the swarm's gather_position */
	bool velocity_pending;
	point3f pending_velocity;         /* launch velocity in world units per second, consumed once */
	short wander_duration;           /* blend length in ticks, NONE to start a new direction */
	short wander_elapsed;            /* ticks into the blend */
	byte wander_current[0x74 - 0x68]; /* current direction in s_ai_wander_state */
	point3f wander_previous;
	vector3f forward;
	vector3f up;
	vector3f throttle;
	bool animation_pending;
	byte unknowna5[3];
	long pending_animation_name;     /* name and mode are string IDs */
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

/* The creature object keeps this control request. Steering fills in the axes and throttle after
   creature_control_set_defaults supplies the animation defaults. */
struct s_object_orientation_request
{
	long animation_mode;
	long animation_name;
	word enabled : 1;
	word : 2;
	word can_attack : 1;
	word has_pending_velocity : 1;
	word : 11;
	byte speed_mode_and_force[2];    /* speed mode and restart flag in s_creature_control_request */
	vector3f throttle;
	vector3f forward;
	vector3f up;
};
CHECK_SIZE(s_object_orientation_request, 0x30);

/* The swarm reads attachment and damage from the object and sends its movement to the creature. */
struct s_swarm_object
{
	byte unknown000[0x14];
	long parent_index;               /* NONE when unattached */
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
	byte unknown130[0x13c - 0x130];  /* includes air and ground timers and the offset of the AI data */
	s_object_orientation_request orientation;
};
CHECK_OFFSET(s_swarm_object, team, 0x12e);
CHECK_OFFSET(s_swarm_object, orientation, 0x13c);

/* The swarm reads the object's position and sight point from the actor's tracking record or the
   shared observation on the prop. */
struct s_swarm_prop_state
{
	byte observation_time[4];        /* game tick in s_prop_state_view */
	point3f position;
	byte unknown10[0x30 - 0x10];
	vector3f sight_point;
};

/* Entry in g_object_headers used to check the object type before following the object pointer. */
struct s_swarm_object_header
{
	byte identifier_and_flags[3];
	byte type;
	byte unknown4[4];                /* begins with the cluster index */
	s_swarm_object *object;
};
CHECK_SIZE(s_swarm_object_header, 0xc);

/* A swarm uses its leader in g_actors for squad membership and target selection. */
struct s_swarm_leader
{
	byte unknown000[0xc];
	bool is_cleanup_eligible;
	byte unknown00d[0x18 - 0xd];
	long unit_index;
	long swarm_index;
	byte unknown020[0x30 - 0x20];
	dword squad_index : 16;          /* read as a short, NONE without a squad */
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

/* The release behavior walks the swarm pool to choose a swarm. */
struct s_swarm_iterator
{
	long datum_address;              /* current swarm pointer written by the datum iterator */
	s_record_pool_iterator records;
	long swarm_index;
};

/* The game state reserves k_maximum_swarm_spawn_slots entries. */
extern s_swarm_spawn_slot *g_swarm_spawn_slots;

/* Returns the creature's AI data or NULL for a different controller.
   The same as object_ai_data, written another way to match the original's code. */
__forceinline s_object_ai_data *object_ai_data_checked(s_handler_object_view *object)
{
	s_object_ai_data *result;
	if (!object->controller_type)
		result = (s_object_ai_data *)((byte *)object + object->ai_offset);
	else
		result = NULL;
	return result;
}

/* Looks up a live object by the slot bits of its handle without checking the identifier. */
inline s_swarm_object_header *swarm_object_header_get(long object_index)
{
	return &((s_swarm_object_header *)g_object_headers->data)[object_index & k_swarm_datum_index_mask];
}

/* Reads a live actor by slot without checking the identifier. */
inline s_swarm_leader *swarm_leader_get(long actor_index)
{
	return &((s_swarm_leader *)g_actors->data)[actor_index & k_swarm_datum_index_mask];
}

/* Reserves the swarm pool and clears the effect spawn slots. */
void swarm_storage_initialize(void);

/* Clears the swarm links on all creatures and invalidates the pool. The objects survive. */
void swarm_unlink_all_creatures(void);

/* Starts a walk over g_swarms. Leaves the iterator untouched while AI is inactive. */
void swarm_iterator_new(s_swarm_iterator *iterator);

/* Requests deletion of all members, clears the leader and spawn slot links and releases the swarm. */
void __stdcall swarm_delete(long swarm_handle);

/* Returns false if the creature is absent from the chain. Otherwise unlinks it and clears its control flag.
   If remove_from_world is set, also requests deletion of the object.
   With delete_when_empty, removing the last member also releases the leader and the swarm. */
bool __stdcall swarm_remove_creature(long swarm_handle, long object_index, bool remove_from_world,
	bool delete_when_empty);

/* Replaces any previous pairing on either side and assigns the actor to each member. */
void __stdcall swarm_leader_attach(long actor_index, long swarm_handle);

/* Clears the leader on the swarm and its creatures, leaving the chain intact. */
void swarm_leader_detach(long actor_index);

/* Sets the team on every creature in the chain. */
void swarm_set_team(long swarm_handle, short team);

/* Clears matching target and body references on the creatures. Leaves the prop's is_body_claimed flag alone. */
void swarm_forget_prop(long swarm_handle, long prop_ref_index);

/* Sets index20 to NONE on every creature when the actor gives up its BSP references. */
void swarm_creatures_clear_index20(long swarm_handle);

/* Marks each creature for ordinary or silent death and wakes it and its parents. */
void swarm_request_creature_deaths(long swarm_handle, bool silent);

/* Returns every creature to idle control while keeping its facing. */
void swarm_reset_orientations(long swarm_handle);

/* Applies the full impulse to each member of the swarm. */
void swarm_apply_impulse(long swarm_handle, vector3f const *impulse);

/* Frees all slots that use the object as their source and clears the corresponding links on the swarms. */
void swarm_spawn_slots_clear_object(long object_index);

/* Starts at the origin with no leader, swarm, target, body claim or wander direction. */
void swarm_creature_initialize(s_object_ai_data *creature);

/* Copies the world position and attachment flag from the object and clears index20. */
void swarm_creature_reset_position(long object_index, s_object_ai_data *creature);

/* Restores idle control, keeps the object axes and clears the pending orientation flag. */
void swarm_creature_reset_orientation(long object_index);

/* Counts down to the next leap only while grounded with no launch pending. */
void swarm_creature_update_countdown(long object_index, s_object_ai_data *creature);

/* Consumes a pending leap and returns its velocity. Otherwise returns false and leaves velocity alone. */
bool swarm_creature_get_pending_velocity(long object_index, point3f *velocity);

/* Sends the axes, throttle and leap flag to the creature and consumes any pending animation once. */
void swarm_creature_apply_orientation(long object_index);

/* Releases a swarm member's claim on a body and unlinks it.
   Removing the last member releases its swarm and leader. */
void swarm_creature_dispose(long object_index);

/* Returns the target object and position. A leap aims at an object's bounds center, a prop's remembered
   sight point or an actor's head. For NONE or an unrecognized type, sets only object_index to NONE
   and returns false. */
bool swarm_target_get_location(long target_index, short target_type, long *object_index, point3f *position,
	vector3f *aim_point);

#endif
