/* Behavior slot layouts, flags and invitation settings for collecting an ally into a vehicle,
   entering a vehicle and flipping an overturned vehicle. A driver can offer a seat to an ally,
   and an actor seeking a seat can ask for a flip first. A joint is the record shared by the
   actors that take part in one behavior together. */

#ifndef ACTOR_VEHICLE_SLOTS_H
#define ACTOR_VEHICLE_SLOTS_H

#include "ai_joint_behaviors.h"

enum
{
	k_vehicle_invitation_priority = 3,
	k_vehicle_minimum_participants = 1
};

/* Scripted entry skips the far radius, speed and minimum vitality checks when joining.
   On approach, the range flag requires the vehicle to be within the near radius and meet
   the vitality minimum. The actor gives up after more than 5 consecutive failed goal
   assignments with the flag or more than 50 without it. Neither flag lets the actor
   enter a destroyed or overturned vehicle. */
enum
{
	_entry_near_seat_bit = 2,
	_entry_may_switch_bit = 3,
	_entry_scripted_bit = 6,
	k_entry_check_range_flag = 1,
	k_entry_hold_position_flag = 2, /* The actor stays where it is instead of walking to the seat. */
	k_entry_near_seat_flag = 1 << _entry_near_seat_bit, /* The actor is close enough to turn the way it will enter. */
	k_entry_may_switch_flag = 1 << _entry_may_switch_bit, /* It may look for another seat if it loses its choice. */
	k_entry_has_vehicle_flag = 0x20, /* The actor specifies a vehicle when joining. Otherwise it takes the leader's.
	                                    The flag can stay set after object_index becomes NONE. */
	k_entry_scripted_flag = 1 << _entry_scripted_bit
};

#define k_invited_vehicle_near_radius 11.0f
#define k_invited_vehicle_far_radius 14.0f

/* How far one actor has come in a flip. Has push position means that it has a place to walk to.
   In place means that it has arrived there. Was in place stays set after the arrival, so coming near
   the position again counts as arrival. Ready means that it has also faced the push direction.
   k_flip_has_push_position_flag is the bit has_push_position in s_vehicle_flip_place. */
enum
{
	k_flip_has_vehicle_flag = 1,
	k_flip_in_place_flag = 2,
	k_flip_ready_flag = 4,
	k_flip_was_in_place_flag = 8,
	k_flip_has_push_position_flag = 0x10,
	k_flip_arrival_flags = k_flip_in_place_flag | k_flip_was_in_place_flag,
	k_flip_progress_flags = k_flip_arrival_flags | k_flip_ready_flag | k_flip_has_push_position_flag
};

/* A driver keeps the ally it is fetching in the collection behavior's slot. */
struct s_vehicle_collect_slot
{
	s_slot_header header;
	real unused_pickup_value; /* The driver sets this to zero and never reads it. */
	long ally_index; /* Actor index, or NONE if the driver has no target. */
	bool is_initialized;
	bool can_change_target;
	bool unused_pickup_flag; /* The first pickup attempt sets this flag. No callback reads it. */
	bool has_started_approach;
	byte unknown18[0x40 - 0x18];
};

CHECK_SIZE(s_vehicle_collect_slot, sizeof(s_slot));
CHECK_OFFSET(s_vehicle_collect_slot, ally_index, 0x10);
CHECK_OFFSET(s_vehicle_collect_slot, has_started_approach, 0x17);

/* The seat an actor means to enter and the limits on its approach. The actor can choose
   a seat on an attached unit. The far radius applies when joining,
   the near radius while walking to the seat. Both are in world units. */
struct s_seat_selection
{
	long object_index; /* Unit that owns the seat, or NONE when the choice is lost. */
	short seat_index; /* NONE lets the actor choose a seat. */
	byte flags;
	byte path_failure_count; /* Failed goal assignments. A successful assignment or failed ground probe resets it. */
	short elapsed_ticks; /* Entry times out after ten seconds. */
	byte unknown0a[2];
	real near_radius;
	real far_radius;
	short approach_ticks; /* One second near the seat facing toward it allows entry before full alignment. */
	byte unknown16[2];
	vector3f entry_direction; /* Horizontal direction from the entry point toward the seat marker.
	                            Use the actor's forward vector if the horizontal distance is less than 0.0001 units.
	                            On foot the actor aims this way when k_entry_near_seat_flag is set. */
};
CHECK_OFFSET(s_seat_selection, approach_ticks, 0x14);
CHECK_OFFSET(s_seat_selection, entry_direction, 0x18);

/* The slot of an actor that enters a vehicle. Each participant keeps its own seat choice.
   s_vehicle_enter_slot in ai_script_commands.cpp is a second view of this slot. It names the bits
   of selection.flags one by one. The enter_vehicle order in command_scripts.cpp sets them
   in selection.flags. */
struct s_vehicle_entry_slot
{
	s_joint_behavior_state joint;
	s_seat_selection selection;
};
CHECK_SIZE(s_vehicle_entry_slot, sizeof(s_slot));
CHECK_OFFSET(s_vehicle_entry_slot, selection, 0x1c);

/* The vehicle an actor helps to flip and the place where it stands to push.
   actor_behavior_vehicle_seek_trigger chooses the vehicle for the actor that starts the flip.
   Actors that join take the vehicle from the joint. The flip behavior assigns each actor a place.
   The union keeps the original compiler's bitfield writes separate from the short flag updates. */
struct s_vehicle_flip_place
{
	union
	{
		byte flags_low;
		short flags;
		word unsigned_flags;
		struct
		{
			word : 4;
			word has_push_position : 1;
			word : 11;
		};
	};
	byte unknown02[2];
	long vehicle_index;
	union
	{
		word place_index; /* 0 at the center, 1 toward the front, 2 toward the rear. */
		short signed_place_index; /* NONE until the group assigns a push position. */
	};
	byte unknown0a[2];
	s_path_node_position approach_goal;
	long sector_index;
};
CHECK_SIZE(s_vehicle_flip_place, 0x20);
CHECK_OFFSET(s_vehicle_flip_place, vehicle_index, 4);
CHECK_OFFSET(s_vehicle_flip_place, approach_goal, 0xc);
CHECK_OFFSET(s_vehicle_flip_place, sector_index, 0x1c);

/* Each actor helping to right a vehicle keeps its own place beside it. */
struct s_vehicle_flip_slot
{
	s_joint_behavior_state joint;
	s_vehicle_flip_place place;
	byte unknown3c[4];
};
CHECK_SIZE(s_vehicle_flip_slot, sizeof(s_slot));
CHECK_OFFSET(s_vehicle_flip_slot, place, 0x1c);
CHECK_OFFSET(s_vehicle_flip_slot, place.vehicle_index, 0x20);

#endif
