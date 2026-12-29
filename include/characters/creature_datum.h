/* The record of a creature in the object pool, s_creature_datum: its state, what its controller asks of it,
   its motion and its damage timers. */

#ifndef CREATURE_DATUM_H
#define CREATURE_DATUM_H

#include "object_datum.h"
#include "layout_checks.h"

/* The bytes of s_creature_datum::physics, the state of walking or flying physics. */
enum { k_creature_physics_size = 0x204 - 0x17c };

/* The mask of is_contact_airborne in s_creature_flags::low. */
enum { k_creature_contact_airborne_flag = 0x80 };

/* The state of a creature. Its controller, the swarm or flock that directs it, enables requests.
   The creature update tracks animation and contact with the ground. */
struct s_creature_flags
{
	union
	{
		word value;
		byte low;
		struct
		{
			word is_controlled : 1;
			word is_playing_request : 1;
			word keeps_request_active : 1; /* keep the request when the animation ends */
			word death_animation_frozen : 1;
			word has_input_motion : 1;
			word is_airborne : 1; /* changes after sustained contact or loss of contact, immediately on launch */
			word was_pushed : 1;
			word is_contact_airborne : 1; /* Walkers start with this bit set. Each contact check updates it
			                                 immediately. is_airborne can lag behind. */
			word is_slipping : 1; /* matches is_contact_airborne after a contact check, read by walking physics */
			word : 7;
		};
	};
};
CHECK_SIZE(s_creature_flags, 0x2);
CHECK_OFFSET(s_creature_flags, low, 0x0);
CHECK_OFFSET(s_creature_flags, value, 0x0);

/* What the controller asks of the creature: movement and animation together.
   creature_object_type.cpp has a short form with the same layout as the start of this record,
   s_creature_animation_request. creature_update passes it through a pointer to this record to choose
   a movement animation. */
struct s_creature_control_request
{
	long animation_mode; /* mode and name are string IDs. _string_id_current keeps the present choice. */
	long animation_name;
	union
	{
		bool uses_move_animation; /* whole byte in s_creature_animation_request only */
		struct
		{
			word animation_requested : 1; /* takes priority over a movement animation */
			/* An explicit request copies this bit to s_creature_animation_request.
			   The animation code tests forces_restart separately and never reads this copy. */
			word animation_option : 1;
			/* Lets a movement animation replace a request that still plays. Without one playing,
			   movement animations need no permission. */
			word allows_move_animation : 1;
			word can_attack : 1;
			word has_pending_velocity : 1; /* the swarm has prepared a launch */
			word : 11;
		};
		word flags;
		byte flags_low;
	};
	char speed_mode; /* 1 scales the turn limit and acceleration by the definition's speed scale */
	bool forces_restart; /* The short animation request sets this when the previous request ends.
	                       It forces a restart even if the requested animation is already playing. */
	vector3f throttle;
	vector3f forward;
	vector3f up;
};
CHECK_SIZE(s_creature_control_request, 0x30);
CHECK_OFFSET(s_creature_control_request, animation_mode, 0x0);
CHECK_OFFSET(s_creature_control_request, animation_name, 0x4);
CHECK_OFFSET(s_creature_control_request, uses_move_animation, 0x8);
CHECK_OFFSET(s_creature_control_request, flags, 0x8);
CHECK_OFFSET(s_creature_control_request, flags_low, 0x8);
CHECK_OFFSET(s_creature_control_request, speed_mode, 0xa);
CHECK_OFFSET(s_creature_control_request, forces_restart, 0xb);
CHECK_OFFSET(s_creature_control_request, throttle, 0xc);
CHECK_OFFSET(s_creature_control_request, forward, 0x18);
CHECK_OFFSET(s_creature_control_request, up, 0x24);

/* What controls a creature (s_creature_datum::controller_type). */
enum e_creature_controller_type
{
	_creature_controller_swarm = 0,
	_creature_controller_flock = 1
};

/* A creature in the object pool. Its own part follows the common object fields, and the data of its controller
   lies at ai_offset. */
struct s_creature_datum : s_object_common_datum
{
	s_creature_flags flags;
	short team;
	/* Consecutive contact samples in each state, capped at 254. Each sample clears the opposite count. */
	byte airborne_ticks;
	byte ground_ticks;
	byte unknown132[2];
	long controller_type; /* e_creature_controller_type, NONE without a controller */
	short ai_size;   /* bytes of controller data */
	short ai_offset; /* bytes from the start of this object */
	s_creature_control_request request;
	vector3f turn_velocity; /* angular velocity in radians per second when turning toward the requested facing */
	real bank_angle; /* in flight, in radians, positive to the right */
	union
	{
		byte physics[k_creature_physics_size];
		struct
		{
			char mode; /* e_biped_physics_mode (unit_record.h). creature_create sets walking or flying. */
			byte unknown17d[3];
			/* These three indices come from s_character_motion_header. */
			long object_index;
			long carrier_object_index;
			long settled_carrier_index;
			byte unknown18c[0x1a8 - 0x18c];
			long support_component_index; /* walking physics component underfoot, or NONE */
		};
	};
	/* Ticks until the next bite. Detached creatures count as NONE in the signed view. */
	union
	{
		byte damage_ticks;
		char signed_damage_ticks;
	};
	byte unknown205;
	short destruction_ticks; /* ticks until destruction, zero when no countdown is running */
};

CHECK_SIZE(s_creature_datum, 0x208);
CHECK_OFFSET(s_creature_datum, flags, 0x12c);
CHECK_OFFSET(s_creature_datum, team, 0x12e);
CHECK_OFFSET(s_creature_datum, airborne_ticks, 0x130);
CHECK_OFFSET(s_creature_datum, ground_ticks, 0x131);
CHECK_OFFSET(s_creature_datum, controller_type, 0x134);
CHECK_OFFSET(s_creature_datum, ai_size, 0x138);
CHECK_OFFSET(s_creature_datum, ai_offset, 0x13a);
CHECK_OFFSET(s_creature_datum, request, 0x13c);
CHECK_OFFSET(s_creature_datum, turn_velocity, 0x16c);
CHECK_OFFSET(s_creature_datum, bank_angle, 0x178);
CHECK_OFFSET(s_creature_datum, physics, 0x17c);
CHECK_OFFSET(s_creature_datum, mode, 0x17c);
CHECK_OFFSET(s_creature_datum, object_index, 0x180);
CHECK_OFFSET(s_creature_datum, carrier_object_index, 0x184);
CHECK_OFFSET(s_creature_datum, settled_carrier_index, 0x188);
CHECK_OFFSET(s_creature_datum, support_component_index, 0x1a8);
CHECK_OFFSET(s_creature_datum, damage_ticks, 0x204);
CHECK_OFFSET(s_creature_datum, signed_damage_ticks, 0x204);
CHECK_OFFSET(s_creature_datum, destruction_ticks, 0x206);

#define CREATURE_GET(index) ((s_creature_datum *)OBJECT_DATUM_AT(index))

#endif
