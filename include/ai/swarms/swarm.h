/* A swarm is a chain of creatures that one actor drives. s_swarm in ai_object_iterators.h holds the head of the
   chain. Start at s_object_ai_data here for each creature's next link, orders and next movement, kept at
   ai_offset in its object. The functions from swarm_storage_initialize on manage swarms, leaders, spawn slots,
   targets and creature state; start at swarm_leader_attach for how an actor controls a swarm.
   The game keeps up to 32 swarms and reserves five slots for effects that launch creatures. */

#ifndef SWARM_H
#define SWARM_H

#include "ai_object_iterators.h"
#include "creature_datum.h"
#include "layout_checks.h"

/* Determines which pool holds the target and where a leaping creature aims. */
enum e_swarm_target_type
{
	_swarm_target_type_object = 1,
	_swarm_target_type_prop,
	_swarm_target_type_actor
};

/* What the actor wants its swarm to do, and what a creature does at the moment. An attached creature and one that
   goes to take over a body follow orders of their own instead of the actor's. */
enum e_swarm_order
{
	_swarm_order_gather = 0,           /* stay near one place and wander. The default when actor_run_behavior_tick
	                                     clears the orders of an actor that can update. */
	_swarm_order_attack = 1,           /* run at the target and leap at it */
	_swarm_order_alternate_attack = 2, /* steers as _swarm_order_attack does. No code here gives this order. */
	_swarm_order_hold_distance = 3,
	_swarm_order_attached = 4,         /* the creature rides on another object */
	_swarm_order_claim_body = 5,       /* go to the dead body in goal_prop_ref and attach to it */
	_swarm_order_scatter = 6,          /* run from the target and spread out */
	_swarm_order_command_script = 7    /* move as the running command script says */
};

/* The mode of a creature that walks, as _biped_physics_walking in unit_record.h. */
enum { _character_physics_walking = 1 };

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
	short event_duration_ticks;      /* length of the effect's event, zero or less for a free slot. No code counts it
	                                    down. swarm_spawn_slots_clear_object resets it. */
	short spawn_interval_ticks;      /* random interval of 0.1 to 0.5 seconds converted to ticks. Nothing reads it. */
};
CHECK_OFFSET(s_swarm_spawn_slot, transform, 0x8);
CHECK_OFFSET(s_swarm_spawn_slot, character_index, 0x3c);
CHECK_OFFSET(s_swarm_spawn_slot, minimum_launch_speed, 0x40);
CHECK_OFFSET(s_swarm_spawn_slot, maximum_launch_speed, 0x44);
CHECK_OFFSET(s_swarm_spawn_slot, spawn_interval_ticks, 0x4e);
CHECK_SIZE(s_swarm_spawn_slot, 0x50);

/* How the creatures of a character's swarm scatter, hold their distance and wander, from the character tag.
   Distances are in world units and blend times in seconds. Wandering ignores horizontal components
   smaller in magnitude than the threshold for the actor's alert state. */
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

/* The mask of s_object_ai_data::attached in its flags. */
#define k_swarm_creature_attached_flag 1

/* Each swarm creature keeps its links, orders and next movement at ai_offset in its object.
   A prop is the AI's record of an object that it knows about. */
struct s_object_ai_data
{
	union
	{
		word flags;
		struct
		{
			word attached : 1;        /* had a parent at the last position update */
			word other_flags : 15;
		};
	};
	byte unknown02[2];
	long actor_index;                /* NONE while the swarm has no leader */
	long swarm_handle;
	long next_creature_index;        /* NONE ends the chain */
	long prop_ref_index;             /* a reference to a prop. The code only sets it to NONE. Steering starts with
	                                    the actor's target. A parent or a body claim overrides it. */
	point3f position;                /* last world position taken from the object */
	/* Set to NONE when the position is taken anew and when the actor gives up its BSP locations. Nothing reads it,
	   so what it indexes is unknown. */
	long bsp_location_index;
	short steering_order;            /* e_swarm_order that the creature followed last */
	short steering_order_ticks;      /* ticks since that order changed */
	s_cs_state order;                /* command script order (actor_datum.h) */
	short leap_cooldown_ticks;       /* ticks until the creature may leap at a target again */
	byte unknown4e[2];
	long goal_prop_ref;               /* the dead body that the creature goes to take over, or NONE */
	short body_marker_side;           /* 0 or 1 for the body's first or second revival marker; also selects the revival animation */
	bool is_gathering;                /* resume gathering until within one unit of gather_position */
	bool velocity_pending;
	point3f pending_velocity;         /* launch velocity in world units per second, consumed once */
	/* The four wander fields have the layout of s_ai_wander_state (scenario_flocks.h). */
	short wander_duration;           /* blend length in ticks, NONE to start a new direction */
	short wander_elapsed;            /* ticks into the blend */
	vector3f wander_current;         /* the direction that the blend goes to */
	point3f wander_previous;         /* the direction that it comes from */
	vector3f forward;
	vector3f up;
	vector3f throttle;               /* movement along the creature's own axes, each from -1 to 1. i is forward. */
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
CHECK_OFFSET(s_object_ai_data, wander_current, 0x68);
CHECK_OFFSET(s_object_ai_data, forward, 0x80);
CHECK_OFFSET(s_object_ai_data, up, 0x8c);
CHECK_SIZE(s_object_ai_data, 0xb0);

/* The fields of an object that a swarm uses: whether it is attached or dead, and, for a creature, the
   request that tells it how to move. s_creature_datum in creature_datum.h describes the fixed part of the record.
   The controller data follows at a variable offset. */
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
	word is_controlled : 1;          /* the creature follows its request */
	word : 4;
	word is_airborne : 1;
	word : 10;
	short team;
	byte unknown130[0x13c - 0x130];  /* includes air and ground timers and the offset of the AI data */
	s_creature_control_request request;
};
CHECK_OFFSET(s_swarm_object, team, 0x12e);
CHECK_OFFSET(s_swarm_object, request, 0x13c);

/* An entry of g_object_headers. It gives an object's type without following the object pointer. */
struct s_swarm_object_header
{
	byte identifier_and_flags[3];
	byte type;
	byte unknown4[4];                /* begins with the cluster index */
	s_swarm_object *object;
};
CHECK_SIZE(s_swarm_object_header, 0xc);

/* The fields of an actor in g_actors that its swarm uses, mostly for the squad, the clump and the target.
   A clump is a group of nearby actors of one team who share what they observe. */
struct s_swarm_leader
{
	byte unknown000[0xc];
	bool is_cleanup_eligible;        /* clump_cull_marked_actors may remove this actor */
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

/* A walk over all swarms in g_swarms. The behavior that releases a creature from a biped
   uses it to find the nearest swarm less than five units away. */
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
__forceinline s_object_ai_data *object_ai_data_checked(s_object_controller_view *object)
{
	s_object_ai_data *result;
	if (!object->controller_type)
		result = (s_object_ai_data *)((byte *)object + object->ai_offset);
	else
		result = NULL;
	return result;
}

/* Returns the entry of a live object in g_object_headers. Does not check the identifier in the upper half of the
   index. */
inline s_swarm_object_header *swarm_object_header_get(long object_index)
{
	return &((s_swarm_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask];
}

/* Returns the record of a live actor, as far as its swarm uses it. Does not check the identifier. */
inline s_swarm_leader *swarm_leader_get(long actor_index)
{
	return &((s_swarm_leader *)g_actors->data)[actor_index & k_record_pool_index_mask];
}

/* Reserves the swarm pool and the effect spawn slots, all of them empty. */
void swarm_storage_initialize(void);

/* Clears the swarm links on all creatures and invalidates the pool. The objects survive. */
void swarm_unlink_all_creatures(void);

/* Starts a walk over g_swarms. Leaves the iterator untouched while AI is inactive. */
void swarm_iterator_new(s_swarm_iterator *iterator);

/* Deletes a swarm. Marks its creatures for deletion and clears the links of its leader and spawn slots. */
void __stdcall swarm_delete(long swarm_handle);

/* Takes a creature out of its swarm and clears its control flag. Returns false if it is not in the chain.
   If remove_from_world is set, also requests deletion of the object.
   With delete_when_empty, removing the last member also releases the leader and the swarm. */
bool __stdcall swarm_remove_creature(long swarm_handle, long object_index, bool remove_from_world,
	bool delete_when_empty);

/* Puts the actor in charge of the swarm and of each creature in it. If either had another partner, that
   link is broken first. */
void __stdcall swarm_leader_attach(long actor_index, long swarm_handle);

/* Takes the actor off its swarm. The creatures stay together without a leader. */
void swarm_leader_detach(long actor_index);

/* Sets the team on every creature in the chain. */
void swarm_set_team(long swarm_handle, short team);

/* Clears matching target and body references on the creatures. Leaves the prop's is_body_claimed flag alone. */
void swarm_forget_prop(long swarm_handle, long prop_ref_index);

/* Clears bsp_location_index on every creature. actor_clear_bsp_locations calls it when the actor gives up its
   own locations in the level. */
void swarm_creatures_clear_bsp_locations(long swarm_handle);

/* Marks each creature for ordinary or silent death and wakes sleepers and their parents. */
void swarm_request_creature_deaths(long swarm_handle, bool silent);

/* Requests idle movement for every creature, as swarm_creature_request_idle does for one.
   A running animation can continue. */
void swarm_request_idle(long swarm_handle);

/* Applies the full impulse to each member of the swarm. */
void swarm_apply_impulse(long swarm_handle, vector3f const *impulse);

/* Frees all spawn slots that launch creatures from the object and clears the corresponding links on the swarms. */
void swarm_spawn_slots_clear_object(long object_index);

/* Starts at the origin without a leader, swarm, target or body claim. Clears the previous wander direction. */
void swarm_creature_initialize(s_object_ai_data *creature);

/* Copies the world position, checks for a parent and clears bsp_location_index. */
void swarm_creature_reset_position(long object_index, s_object_ai_data *creature);

/* Gives the creature a request to stand idle that keeps its facing and up direction.
   Clears is_controlled, so that it stops following its requests. */
void swarm_creature_request_idle(long object_index);

/* Counts the wait for the creature's next leap at a target down by one tick. The wait does not go on while the
   creature is in the air or a leap is pending. */
void swarm_creature_update_leap_cooldown(long object_index, s_object_ai_data *creature);

/* Hands out the velocity of a pending leap, once. Without one returns false and leaves velocity alone. */
bool swarm_creature_get_pending_velocity(long object_index, point3f *velocity);

/* Turns the creature's next movement (forward, up, throttle, the leap flag and a pending animation) into the request
   that its object follows. Hands the animation over only once. */
void swarm_creature_apply_request(long object_index);

/* Takes a creature that is going away out of its swarm and gives up its claim on a body.
   Removing the last member releases the swarm and its leader. */
void swarm_creature_dispose(long object_index);

/* Finds a target's object, its position and the point that a leap aims at. That is the center of an object's
   bounds, a prop's remembered sight point or an actor's head. For NONE or an unrecognized type, sets only
   object_index to NONE and returns false. target_type is an e_swarm_target_type. */
bool swarm_target_get_location(long target_index, short target_type, long *object_index, point3f *position,
	vector3f *aim_point);

#endif
