#ifndef CREATURE_DATUM_H
#define CREATURE_DATUM_H

#include "object_datum.h"

/* Bit 0 at +0x12c tells the creature to follow its control request. */
struct s_forward_flags
{
	union
	{
		word value;
		byte low;
		struct
		{
			word flag0 : 1;
			word is_playing_request : 1;
			word keeps_request_active : 1;
			word death_animation_finished : 1;
			word has_animation_motion : 1;
			word is_airborne : 1;
			word was_pushed : 1;
			word : 9;
		};
	};
};

struct s_creature_control_request
{
	long animation_mode;
	long animation_name;
	union { bool enabled; word flags; byte flags_low; };
	char speed_mode;
	bool force;
	vector3f throttle;
	vector3f forward;
	vector3f up;
};

struct s_creature_datum : s_object_common_datum
{
	s_forward_flags flags;
	short team;
	byte airborne_ticks;
	byte ground_ticks;
	byte unknown132[2];
	long controller_type;
	byte unknown138[2];
	short ai_offset;
	s_creature_control_request request;
	vector3f turn_velocity;
	real turn;
	union
	{
		byte physics[0x204 - 0x17c];
		struct
		{
			char mode;
			byte unknown17d[0x1a8 - 0x17d];
			long support_component_index;
		};
	};
	union { byte damage_ticks; char signed_damage_ticks; };
	byte unknown205;
	short destruction_ticks;
};

typedef char assert_forward_flags_size[(sizeof(s_forward_flags) == 0x2) ? 1 : -1];
typedef char assert_forward_flags_low[(offsetof(s_forward_flags, low) == 0x0) ? 1 : -1];
typedef char assert_forward_flags_value[(offsetof(s_forward_flags, value) == 0x0) ? 1 : -1];
typedef char assert_creature_control_request_size[(sizeof(s_creature_control_request) == 0x30) ? 1 : -1];
typedef char assert_creature_control_request_animation_mode[(offsetof(s_creature_control_request, animation_mode) == 0x0) ? 1 : -1];
typedef char assert_creature_control_request_animation_name[(offsetof(s_creature_control_request, animation_name) == 0x4) ? 1 : -1];
typedef char assert_creature_control_request_enabled[(offsetof(s_creature_control_request, enabled) == 0x8) ? 1 : -1];
typedef char assert_creature_control_request_flags[(offsetof(s_creature_control_request, flags) == 0x8) ? 1 : -1];
typedef char assert_creature_control_request_flags_low[(offsetof(s_creature_control_request, flags_low) == 0x8) ? 1 : -1];
typedef char assert_creature_control_request_speed_mode[(offsetof(s_creature_control_request, speed_mode) == 0xa) ? 1 : -1];
typedef char assert_creature_control_request_force[(offsetof(s_creature_control_request, force) == 0xb) ? 1 : -1];
typedef char assert_creature_control_request_throttle[(offsetof(s_creature_control_request, throttle) == 0xc) ? 1 : -1];
typedef char assert_creature_control_request_forward[(offsetof(s_creature_control_request, forward) == 0x18) ? 1 : -1];
typedef char assert_creature_control_request_up[(offsetof(s_creature_control_request, up) == 0x24) ? 1 : -1];
typedef char assert_creature_datum_size[(sizeof(s_creature_datum) == 0x208) ? 1 : -1];
typedef char assert_creature_datum_flags[(offsetof(s_creature_datum, flags) == 0x12c) ? 1 : -1];
typedef char assert_creature_datum_team[(offsetof(s_creature_datum, team) == 0x12e) ? 1 : -1];
typedef char assert_creature_datum_airborne_ticks[(offsetof(s_creature_datum, airborne_ticks) == 0x130) ? 1 : -1];
typedef char assert_creature_datum_ground_ticks[(offsetof(s_creature_datum, ground_ticks) == 0x131) ? 1 : -1];
typedef char assert_creature_datum_controller_type[(offsetof(s_creature_datum, controller_type) == 0x134) ? 1 : -1];
typedef char assert_creature_datum_ai_offset[(offsetof(s_creature_datum, ai_offset) == 0x13a) ? 1 : -1];
typedef char assert_creature_datum_request[(offsetof(s_creature_datum, request) == 0x13c) ? 1 : -1];
typedef char assert_creature_datum_turn_velocity[(offsetof(s_creature_datum, turn_velocity) == 0x16c) ? 1 : -1];
typedef char assert_creature_datum_turn[(offsetof(s_creature_datum, turn) == 0x178) ? 1 : -1];
typedef char assert_creature_datum_physics[(offsetof(s_creature_datum, physics) == 0x17c) ? 1 : -1];
typedef char assert_creature_datum_mode[(offsetof(s_creature_datum, mode) == 0x17c) ? 1 : -1];
typedef char assert_creature_datum_support_component_index[(offsetof(s_creature_datum, support_component_index) == 0x1a8) ? 1 : -1];
typedef char assert_creature_datum_damage_ticks[(offsetof(s_creature_datum, damage_ticks) == 0x204) ? 1 : -1];
typedef char assert_creature_datum_signed_damage_ticks[(offsetof(s_creature_datum, signed_damage_ticks) == 0x204) ? 1 : -1];
typedef char assert_creature_datum_destruction_ticks[(offsetof(s_creature_datum, destruction_ticks) == 0x206) ? 1 : -1];

#define CREATURE_GET(index) ((s_creature_datum *)OBJECT_DATUM_AT(index))

#endif
