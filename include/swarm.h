/* The swarms of the ai. A swarm (g_swarms, up to 32) is a chain of small creature objects that one actor
   drives. Each creature keeps its swarm data in its object, at ai_offset. g_swarm_spawn_slots holds the five
   slots for swarms that an effect spawns at a node of an object. */

#ifndef SWARM_H
#define SWARM_H

#include "ai_object_iterators.h"
#include <stddef.h>

/* the object type of a swarm's creatures */
enum
{
	k_object_type_creature = 12
};

/* what kind of thing a swarm's target is (swarm_target_get_location) */
enum e_swarm_target_type
{
	_swarm_target_type_object = 1,
	_swarm_target_type_prop,
	_swarm_target_type_actor
};

/* The swarm position is the average of its creatures' positions. The first creature to gather saves
   that position in gather_position. Any creature following a different order invalidates it. */
struct s_swarm
{
	byte unknown00[4];
	long actor_index;                 /* the actor that drives the swarm */
	point3f position;
	short creature_count;
	short initial_creature_count;
	long first_creature_index;        /* the chain runs through s_object_ai_data::next_creature_index */
	/* The death count resets when scattering ends or more than 2 seconds pass without a death. */
	short event_count;
	byte unknown1e[2];
	long last_event_time;             /* game time of the last death, in ticks */
	point3f gather_position;
	bool gather_position_valid;
	bool spawn_slot_reference;        /* a spawn slot may still name this swarm */
	byte unknown32[2];
};
typedef char assert_swarm_size[(sizeof(s_swarm) == 0x34) ? 1 : -1];
typedef char assert_swarm_first_creature[(offsetof(s_swarm, first_creature_index) == 0x18) ? 1 : -1];
typedef char assert_swarm_spawn_slot_reference[(offsetof(s_swarm, spawn_slot_reference) == 0x31) ? 1 : -1];

inline s_swarm *swarm_get(long swarm_handle)
{
	return (s_swarm *)(g_swarms->data + (swarm_handle & 0xffff) * sizeof(s_swarm));
}

/* An effect can spawn a swarm at an object node. The slot is free when count, the delay in ticks,
   is zero or negative. swarm_initialize_spawn_slot fills it through a more detailed view. */
struct s_swarm_spawn_slot
{
	long object_index;
	byte unknown04[0x48 - 4];
	long swarm_handle;
	short count;
	byte unknown4e[2];
};
typedef char assert_swarm_spawn_slot_size[(sizeof(s_swarm_spawn_slot) == 0x50) ? 1 : -1];

enum
{
	k_maximum_swarm_spawn_slots = 5
};

/* the k_maximum_swarm_spawn_slots spawn slots, which are part of the game state */
extern s_swarm_spawn_slot *g_swarm_spawn_slots;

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
	long prop_index;
	point3f position;
	long index20;                     /* set to NONE when the actor drops what belongs to a structure bsp */
	byte unknown24[0x4c - 0x24];
	short countdown;                  /* ticks until the creature may leap again */
	byte unknown4e[2];
	long goal_prop_ref;               /* the dead body that the creature goes to take over, or NONE */
	short target_state;               /* the marker of that body it heads for, 0 or 1 */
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
	long animation_name4;             /* the name of the pending animation */
	long animation_name0;             /* its mode */
};
typedef char assert_object_ai_data_target_prop[(offsetof(s_object_ai_data, goal_prop_ref) == 0x50) ? 1 : -1];
typedef char assert_object_ai_data_pending_velocity[(offsetof(s_object_ai_data, pending_velocity) == 0x58) ? 1 : -1];
typedef char assert_object_ai_data_forward[(offsetof(s_object_ai_data, forward) == 0x80) ? 1 : -1];
typedef char assert_object_ai_data_size[(sizeof(s_object_ai_data) == 0xb0) ? 1 : -1];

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
typedef char assert_object_orientation_request_size[(sizeof(s_object_orientation_request) == 0x30) ? 1 : -1];

/* the fields of an object that the swarm code reads */
struct s_swarm_object
{
	byte unknown000[0x14];
	long parent_index;
	byte unknown018[0x30 - 0x18];
	vector3f velocity;
	byte unknown03c[0x10a - 0x3c];
	word : 2;
	word convertible : 1;             /* a unit's body is depleted, so a creature on it can take it over */
	word : 2;
	word is_kill_pending : 1;
	word is_silent_kill_pending : 1;
	word : 9;
	byte unknown10c[0x12c - 0x10c];
	word orientation_pending : 1;     /* the creature follows its orientation request */
	word : 4;
	word paused : 1;                  /* in the air */
	word : 10;
	short team;
	byte unknown130[0x13c - 0x130];
	s_object_orientation_request orientation;
};
typedef char assert_swarm_object_team[(offsetof(s_swarm_object, team) == 0x12e) ? 1 : -1];
typedef char assert_swarm_object_orientation[(offsetof(s_swarm_object, orientation) == 0x13c) ? 1 : -1];

/* what is known of a prop's object (prop_node_state) */
struct s_swarm_prop_state
{
	byte unknown00[4];
	point3f position;
	byte unknown10[0x30 - 0x10];
	vector3f velocity;
};

/* an element of g_object_headers */
struct s_swarm_object_header
{
	byte unknown0[3];
	byte type;
	byte unknown4[4];
	s_swarm_object *object;
};
typedef char assert_swarm_object_header_size[(sizeof(s_swarm_object_header) == 0xc) ? 1 : -1];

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
	long swarm_handle;
	byte unknown020[0x30 - 0x20];
	dword squad_index : 16;
	dword : 16;
	byte unknown034[0x7c - 0x34];
	long clump_index;
	byte unknown080[0x22c - 0x80];
	vector3f velocity;
	point3f position;
	byte unknown244[0x338 - 0x244];
	long prop_index;
	byte unknown33c[0x888 - 0x33c];
};
typedef char assert_swarm_actor_size[(sizeof(s_swarm_leader) == 0x888) ? 1 : -1];
typedef char assert_swarm_actor_position[(offsetof(s_swarm_leader, position) == 0x238) ? 1 : -1];
typedef char assert_swarm_actor_prop_index[(offsetof(s_swarm_leader, prop_index) == 0x338) ? 1 : -1];

inline s_swarm_leader *swarm_leader_get(long actor_index)
{
	return &((s_swarm_leader *)g_actors->data)[actor_index & 0xffff];
}

/* A walk over all swarms, which actor_behavior_release_creature_evaluate takes. object_index is the index of
   the current swarm, not of an object. */
struct s_swarm_iterator
{
	long unknown00;
	s_record_pool_iterator records;
	long object_index;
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
void swarm_forget_prop(long swarm_handle, long prop_index);
void swarm_creatures_clear_index20(long swarm_handle);
void swarm_creatures_set_object_flag(long swarm_handle, bool flag6);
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
bool swarm_target_get_location(long target_index, short target_type, long *object_index, point3f *position, vector3f *velocity);

/* swarm_sse.cpp */
void __stdcall swarm_update(long actor_index);
void __stdcall swarm_creature_convert_parent_unit(long object_index);

#endif
