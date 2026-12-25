/* What the actor behaviors of actor_behavior.cpp and actor_behavior_x87.cpp keep in their slots. An actor
   runs a stack of up to four behaviors, each in a slot of 0x40 bytes (s_slot). A slot starts with
   s_slot_header; the rest belongs to the behavior type that runs in it. */

#ifndef ACTOR_BEHAVIOR_H
#define ACTOR_BEHAVIOR_H

#include "slot_handler.h"
#include <stddef.h>

/* In behavior 4 the actor runs the script named by its command_script_index. */
struct s_command_script_behavior_state
{
	s_slot_header header;
	byte unknown0c[5];
	bool finished;          /* the script ended or lost its thread */
	bool child_active;      /* the script started the behavior one level down */
	byte unknown13[0x40 - 0x13];
};
typedef char assert_command_script_behavior_state_size[(sizeof(s_command_script_behavior_state) == 0x40) ? 1 : -1];

/* behavior type 0x3a: the actor retreats to a firing position */
struct s_actor_behavior_3a_data
{
	s_slot_header header;
	byte unknown0c[3];
	bool gave_up;           /* set when the position is dropped */
	s_reference reference;  /* g_firing_position_none when there is none */
	bool reference_flag;    /* copied to the actor's can_reuse_firing_position */
	byte unknown15[0x40 - 0x15];
};
typedef char assert_behavior_3a_state_size[(sizeof(s_actor_behavior_3a_data) == 0x40) ? 1 : -1];
typedef char assert_behavior_3a_state_reference[(offsetof(s_actor_behavior_3a_data, reference) == 0x10) ? 1 : -1];

/* In behavior 0x64 the actor faces the fallen ally once it is within 2 units of the destination. */
struct s_actor_behavior_64_data
{
	s_slot_header header;
	long prop_index;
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
typedef char assert_behavior_64_state_size[(sizeof(s_actor_behavior_64_data) == 0x40) ? 1 : -1];
typedef char assert_behavior_64_state_destination[(offsetof(s_actor_behavior_64_data, destination) == 0x1c) ? 1 : -1];
typedef char assert_behavior_64_state_radius[(offsetof(s_actor_behavior_64_data, radius) == 0x30) ? 1 : -1];

/* behavior type 0x6c moves the actor from point to point; type 7 waits a random time. Both keep one counter:
   the index of the next point, or the ticks left. */
struct s_counter_behavior_state
{
	s_slot_header header;
	short counter;
	byte unknown0e[0x40 - 0xe];
};
typedef char assert_counter_behavior_state_size[(sizeof(s_counter_behavior_state) == 0x40) ? 1 : -1];

/* behavior type 0x50, boarding a vehicle: look_point holds the direction in which the actor then aims */
struct s_actor_behavior_50_data
{
	s_slot_header header;
	byte unknown0c[0x1b - 0xc];
	bool has_look_point;
	point3f look_point;
	byte unknown28[0x40 - 0x28];
};
typedef char assert_behavior_50_state_size[(sizeof(s_actor_behavior_50_data) == 0x40) ? 1 : -1];
typedef char assert_behavior_50_state_look_point[(offsetof(s_actor_behavior_50_data, look_point) == 0x1c) ? 1 : -1];

/* behavior type 0x15: the actor keeps its distance from its target */
struct s_actor_behavior_15_data
{
	s_slot_header header;
	long prop_index;        /* the actor's target when the behavior took it */
	bool repositioned;      /* it searched for a new position */
	bool settled;           /* Stays set once a search is followed by a target distance below 1.25. */
	byte unknown12[0x40 - 0x12];
};
typedef char assert_behavior_15_state_size[(sizeof(s_actor_behavior_15_data) == 0x40) ? 1 : -1];

/* behavior type 0x82 (actor_behavior_deploy_weapon.cpp): value is the object index of the deployed weapon */
struct s_actor_behavior_82_data
{
	s_slot_header header;
	byte unknown0c[4];
	long value;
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

/* These fields cover 0x40 bytes starting at goal_type in s_actor_view. The path_index field
   shares storage with goal_sector_index, and mode_changed shares storage with can_pass_through. */
struct s_actor_move_command
{
	short mode;             /* 2: move to destination */
	bool mode_changed;
	byte unknown03;
	real arrival_speed;
	real speed_scale;
	s_path_node_position destination;
	long path_index;
	real arrival_radius;
	real target_radius;
	bool uses_arrival_plane;
	bool has_arrival_facing;
	byte unknown2a[0x38 - 0x2a];
	long target_object_index;
	bool is_cover_goal;
};
typedef char assert_actor_move_command_destination[(offsetof(s_actor_move_command, destination) == 0xc) ? 1 : -1];
typedef char assert_actor_move_command_path_index[(offsetof(s_actor_move_command, path_index) == 0x1c) ? 1 : -1];
typedef char assert_actor_move_command_index38[(offsetof(s_actor_move_command, target_object_index) == 0x38) ? 1 : -1];

short __fastcall actor_behavior_get_insert_level(short type, s_slot_owner_entry *owner, short level);

/* Tries the new behavior's start callback before stopping anything on the stack. */
bool __fastcall actor_behavior_start_at_level(long actor_index, short type, s_slot *state, short level);

/* Offers an extra child to group field4 for field8 ticks. */
bool __fastcall actor_behavior_queue_request(
	long actor_index, short type, short field8, long priority, short field4, short field6, short field2);

/* Runs the callback that the current behavior has for every tick, if any. */
void __fastcall actor_behavior_current_update44(long actor_index);

/* Runs the callback with which the current behavior sets the actor's controls, if any. */
void __fastcall actor_behavior_current_update48(long actor_index);

void __stdcall actor_behavior_3a_update48(long actor_index, s_slot *slot);
void __stdcall actor_behavior_64_update48(long actor_index, s_slot *slot);
void __stdcall actor_behavior_50_update48(long actor_index, s_slot *slot);

/* Forgets the slot's prop when that prop goes away. Shared by the behaviors that keep a prop index right
   after the slot header, such as 0x15, 0x50 and 0x64. */
void __stdcall actor_behavior_release_prop(long actor_index, s_slot *slot, long prop_index);

#endif
