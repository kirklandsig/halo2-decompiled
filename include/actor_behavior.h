/* What the actor behaviors of actor_behavior.cpp and actor_behavior_command_script.cpp keep in their slots. An actor
   runs a stack of up to four behaviors, each in a slot of 0x40 bytes (s_slot). A slot starts with
   s_slot_header; the rest belongs to the behavior type that runs in it. */

#ifndef ACTOR_BEHAVIOR_H
#define ACTOR_BEHAVIOR_H

#include "slot_handler.h"
#include "layout_checks.h"

// Indices in g_actor_behavior_handler_table used when an actor assesses danger.
enum
{
	_behavior_top = 1,
	_behavior_wait = 7,
	_behavior_flee_projectile = 12,
	_behavior_melee = 0x10,
	_behavior_leap_melee = 0x11,
	_behavior_threat_aggression = 0x19,
	_behavior_cover_group = 0x2a,
	_behavior_retreat_group = 0x38
};

enum
{
	k_flee_request_ticks = 1,
	k_flee_request_priority = 3
};

/* Handler masks allow alert states in bits 0 through 9, foot movement in bit 10,
   driving in bit 11 and riding as a passenger in bit 12. */
/* In behavior 4 the actor runs the script named by its active_command_script_index. */
struct s_command_script_behavior_state
{
	s_slot_header header;
	byte unknown0c[5];
	bool finished;          /* the script ended or lost its thread */
	bool child_active;      /* the script started the behavior one level down */
	byte unknown13[0x40 - 0x13];
};
CHECK_SIZE(s_command_script_behavior_state, 0x40);

/* behavior type 0x3a: the actor retreats to a firing position */
struct s_retreat_slot_state
{
	s_slot_header header;
	byte unknown0c[3];
	bool gave_up;           /* set when the position is dropped */
	s_reference reference;  /* g_firing_position_none when there is none */
	bool reference_flag;    /* copied to the actor's can_reuse_firing_position */
	byte unknown15[0x40 - 0x15];
};
CHECK_SIZE(s_retreat_slot_state, 0x40);
CHECK_OFFSET(s_retreat_slot_state, reference, 0x10);

/* In behavior 0x64 the actor faces the fallen ally once it is within 2 units of the destination. */
struct s_visit_ally_body_slot_state
{
	s_slot_header header;
	long prop_ref_index;
	byte unknown10[6];
	bool vocalized;         /* dialogue line 0x37 about the prop was requested */
	bool unknown17;
	bool arrived;
	byte unknown19[3];
	s_path_node_position destination;
	byte unknown2c[4];
	real radius;            /* movement stops inside it */
	byte unknown34[0x40 - 0x34];
};
CHECK_SIZE(s_visit_ally_body_slot_state, 0x40);
CHECK_OFFSET(s_visit_ally_body_slot_state, destination, 0x1c);
CHECK_OFFSET(s_visit_ally_body_slot_state, radius, 0x30);

/* behavior type 0x6c moves the actor from point to point; type 7 waits a random time. Both keep one counter:
   the index of the next point, or the ticks left. */
struct s_counter_behavior_state
{
	s_slot_header header;
	short counter;
	byte unknown0e[0x40 - 0xe];
};
CHECK_SIZE(s_counter_behavior_state, 0x40);

/* Behavior 0x50 directs the actor while boarding a vehicle. */
struct s_vehicle_board_slot_state
{
	s_slot_header header;
	byte unknown0c[0x1b - 0xc];
	bool has_aim_direction;
	point3f aim_direction;
	byte unknown28[0x40 - 0x28];
};
CHECK_SIZE(s_vehicle_board_slot_state, 0x40);
CHECK_OFFSET(s_vehicle_board_slot_state, aim_direction, 0x1c);

/* behavior type 0x15: the actor keeps its distance from its target */
struct s_keep_distance_slot_state
{
	s_slot_header header;
	long prop_ref_index;        /* the actor's target when the behavior took it */
	bool repositioned;      /* it searched for a new position */
	bool settled;           /* Stays set once a search is followed by a target distance below 1.25. */
	byte unknown12[0x40 - 0x12];
};
CHECK_SIZE(s_keep_distance_slot_state, 0x40);

/* The weapon deployed by behavior 0x82. */
struct s_deploy_weapon_slot_state
{
	s_slot_header header;
	byte unknown0c[4];
	long deployed_weapon_index;
};

/* the start of a prop's state (s_actor_object_observation, props.h) */
struct s_prop_position_state
{
	long unknown00;
	point3f position;
};

/* the range of seconds a character waits, which actor_get_character_wait_range returns */
struct s_character_wait_range
{
	real lower;
	real upper;
};

short __fastcall actor_behavior_get_insert_level(short type, s_slot_owner_entry *owner, short level);

/* Tries the new behavior's start callback before stopping anything on the stack. */
bool __fastcall actor_behavior_start_at_level(long actor_index, short type, s_slot *state, short level);

/* Offers an extra child to a behavior group for a limited time. */
bool __fastcall actor_behavior_queue_request(
	long actor_index, short type, short duration_ticks, long priority, short group_type, short reference_type, short insertion_mode);

/* Runs the callback that the current behavior has for every tick, if any. */
void __fastcall actor_behavior_current_tick(long actor_index);

/* Runs the callback with which the current behavior sets the actor's controls, if any. */
void __fastcall actor_behavior_current_update_controls(long actor_index);

void __stdcall actor_behavior_retreat_update_controls(long actor_index, s_slot *slot);
void __stdcall actor_behavior_visit_ally_body_control(long actor_index, s_slot *slot);
void __stdcall actor_behavior_vehicle_board_control(long actor_index, s_slot *slot);

/* Forgets the slot's prop when that prop goes away. Shared by the behaviors that keep a prop index right
   after the slot header, such as 0x15, 0x50 and 0x64. */
void __stdcall actor_behavior_release_prop(long actor_index, s_slot *slot, long prop_ref_index);

#endif
