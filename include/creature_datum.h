#ifndef CREATURE_DATUM_H
#define CREATURE_DATUM_H

#include "object_datum.h"
#include "layout_checks.h"

/* Bit 0 at +0x12c tells the creature to follow its control request. */
struct s_creature_flags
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
	s_creature_flags flags;
	short team;
	byte airborne_ticks;
	byte ground_ticks;
	byte unknown132[2];
	long controller_type;
	short ai_size;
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

CHECK_SIZE(s_creature_flags, 0x2);
CHECK_OFFSET(s_creature_flags, low, 0x0);
CHECK_OFFSET(s_creature_flags, value, 0x0);
CHECK_SIZE(s_creature_control_request, 0x30);
CHECK_OFFSET(s_creature_control_request, animation_mode, 0x0);
CHECK_OFFSET(s_creature_control_request, animation_name, 0x4);
CHECK_OFFSET(s_creature_control_request, enabled, 0x8);
CHECK_OFFSET(s_creature_control_request, flags, 0x8);
CHECK_OFFSET(s_creature_control_request, flags_low, 0x8);
CHECK_OFFSET(s_creature_control_request, speed_mode, 0xa);
CHECK_OFFSET(s_creature_control_request, force, 0xb);
CHECK_OFFSET(s_creature_control_request, throttle, 0xc);
CHECK_OFFSET(s_creature_control_request, forward, 0x18);
CHECK_OFFSET(s_creature_control_request, up, 0x24);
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
CHECK_OFFSET(s_creature_datum, turn, 0x178);
CHECK_OFFSET(s_creature_datum, physics, 0x17c);
CHECK_OFFSET(s_creature_datum, mode, 0x17c);
CHECK_OFFSET(s_creature_datum, support_component_index, 0x1a8);
CHECK_OFFSET(s_creature_datum, damage_ticks, 0x204);
CHECK_OFFSET(s_creature_datum, signed_damage_ticks, 0x204);
CHECK_OFFSET(s_creature_datum, destruction_ticks, 0x206);

#define CREATURE_GET(index) ((s_creature_datum *)OBJECT_DATUM_AT(index))

#endif
