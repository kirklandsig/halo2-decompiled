// @flags /O2 /Ob1 /Gr /arch:SSE
/* Decodes version 4 recordings by applying timed changes to a unit's controls.
   Start with recorded_animation_read_initial_state and recorded_animation_apply_due_events near the end.
   The second skips the event header and delay, then calls the handler for the event's type. A handler gets
   the cursor at its payload and advances it. The turn handlers here can change facing, aim and look together.
   recorded_animation_control_fields.cpp reads the individual control fields. */

#include "base_definitions.h"
#include "unit_recording_playback.h"
#include "real_math_types.h"
#include "recorded_animation_control_fields.h"
#include "recorded_animation_version_layouts.h"

#define k_recorded_animation_angle_to_radians 0.0031415927f
#define k_recorded_animation_event_type_shift 2
#define k_recorded_animation_time_mode_mask 3
#define k_recorded_animation_event_byte_turn_base 7
#define k_recorded_animation_event_short_turn_base 15
#define k_recorded_animation_turn_facing_flag 1
#define k_recorded_animation_turn_aiming_flag 2
#define k_recorded_animation_turn_looking_flag 4
#define k_recorded_animation_byte_turn_size 2

enum e_recorded_animation_time_mode
{
	_recorded_animation_time_none = 0,
	_recorded_animation_time_one_tick,
	_recorded_animation_time_byte,
	_recorded_animation_time_word
};

enum
{
	_recorded_animation_event_end = 1,
	k_recorded_animation_event_type_count = 24
};

/* The changes of yaw and pitch in a turn event with 16 bits for each. Angles are in thousandths of half a turn. */
struct s_recorded_animation_angle_delta
{
	short yaw;
	short pitch;
};

/* The yaw and pitch of one direction, in the same measure. The byte-turn helper takes
   the pair as an array of shorts, yaw first. */
struct s_recorded_animation_angles
{
	union
	{
		struct
		{
			short yaw;
			short pitch;
		};
		short yaw_pitch[2];
	};
};
CHECK_SIZE(s_recorded_animation_angles, 4);

// Adds changes of 16 bits to a yaw and a pitch. A yaw that passes 1000 or -1000 moves back by half a turn,
// as in recorded_animation_add_byte_angles.
// @retail 0x29ed40
PRIVATE void recorded_animation_add_short_angles(s_recorded_animation_angle_delta const *delta, s_recorded_animation_angles *angles)
{
	angles->yaw += delta->yaw;
	if (angles->yaw > k_recorded_animation_half_turn_units)
		angles->yaw -= k_recorded_animation_half_turn_units;
	else if (angles->yaw < -k_recorded_animation_half_turn_units)
		angles->yaw += k_recorded_animation_half_turn_units;
	angles->pitch += delta->pitch;
}

// Converts recorded yaw and pitch into a unit direction vector.
// @retail 0x29ed80
PRIVATE void recorded_animation_decode_direction(vector3f *direction, s_recorded_animation_angles const *angles)
{
	real yaw = (real)angles->yaw * k_recorded_animation_angle_to_radians;
	real pitch = (real)angles->pitch * k_recorded_animation_angle_to_radians;
	direction->i = (real)(cos(yaw) * cos(pitch));
	direction->j = (real)(sin(yaw) * cos(pitch));
	direction->k = (real)sin(pitch);
}

/* The angles of the three directions of the unit. Turn events change them, and the vectors in the control
   state are computed from them. */
struct s_recorded_animation_directions
{
	s_recorded_animation_angles facing;
	s_recorded_animation_angles aiming;
	s_recorded_animation_angles looking;
};

/* View of s_unit_control_input. facing, aiming and looking occupy desired_heading,
   target_direction and head_direction respectively. */
struct s_playback_unit_control_view
{
	byte earlier_controls[0x28];
	vector3f facing;
	vector3f aiming;
	vector3f looking;
	byte later_controls[0x30];
};

/* The first byte of an event. The upper six bits are the type. The lower two tell how the delay is stored: 0
   no delay, 1 one tick, 2 in the next byte, 3 in the next two bytes. */
struct s_recorded_animation_event_header
{
	byte type_and_time;
};

// Updates the unit's control directions by a signed byte each for yaw and pitch. The event mask selects facing,
// aiming and looking in that order. The first selected direction turns and the others selected copy it.
// Even a zero mask consumes both bytes.
// @retail 0x29edc0
PRIVATE void __stdcall recorded_animation_on_byte_turn(s_recorded_animation_directions *directions,
	s_playback_unit_control_view *control, s_recorded_animation_event_header const *header, byte const **cursor)
{
	char const *angle_deltas = (char const *)*cursor;
	short mask = (header->type_and_time >> k_recorded_animation_event_type_shift) - k_recorded_animation_event_byte_turn_base;
	short facing = mask & k_recorded_animation_turn_facing_flag;
	if (mask & k_recorded_animation_turn_facing_flag)
	{
		recorded_animation_add_byte_angles(angle_deltas, directions->facing.yaw_pitch);
		real yaw = (real)directions->facing.yaw * k_recorded_animation_angle_to_radians;
		real pitch = (real)directions->facing.pitch * k_recorded_animation_angle_to_radians;
		control->facing.i = (real)(cos(yaw) * cos(pitch));
		control->facing.j = (real)(sin(yaw) * cos(pitch));
		control->facing.k = (real)sin(pitch);
	}
	short aiming = mask & k_recorded_animation_turn_aiming_flag;
	if (mask & k_recorded_animation_turn_aiming_flag)
	{
		if (facing)
		{
			directions->aiming = directions->facing;
			control->aiming = control->facing;
		}
		else
		{
			recorded_animation_add_byte_angles(angle_deltas, directions->aiming.yaw_pitch);
			recorded_animation_decode_direction(&control->aiming, &directions->aiming);
		}
	}
	if (mask & k_recorded_animation_turn_looking_flag)
	{
		if (facing)
		{
			directions->looking = directions->facing;
			control->looking = control->facing;
		}
		else if (aiming)
		{
			directions->looking = directions->aiming;
			control->looking = control->aiming;
		}
		else
		{
			recorded_animation_add_byte_angles(angle_deltas, directions->looking.yaw_pitch);
			recorded_animation_decode_direction(&control->looking, &directions->looking);
		}
	}
	*cursor += k_recorded_animation_byte_turn_size;
}

// Updates the unit's control directions by a signed short each for yaw and pitch. The same masks as in
// recorded_animation_on_byte_turn select the directions that share the turn.
// A zero mask consumes both shorts without changing any direction.
// @retail 0x29ef20
PRIVATE void __stdcall recorded_animation_on_short_turn(s_recorded_animation_directions *directions,
	s_playback_unit_control_view *control, s_recorded_animation_event_header const *header, byte const **cursor)
{
	s_recorded_animation_angle_delta const *angle_delta = (s_recorded_animation_angle_delta const *)*cursor;
	short mask = (header->type_and_time >> k_recorded_animation_event_type_shift) - k_recorded_animation_event_short_turn_base;
	short facing = mask & k_recorded_animation_turn_facing_flag;
	if (mask & k_recorded_animation_turn_facing_flag)
	{
		recorded_animation_add_short_angles(angle_delta, &directions->facing);
		real yaw = (real)directions->facing.yaw * k_recorded_animation_angle_to_radians;
		real pitch = (real)directions->facing.pitch * k_recorded_animation_angle_to_radians;
		control->facing.i = (real)(cos(yaw) * cos(pitch));
		control->facing.j = (real)(sin(yaw) * cos(pitch));
		control->facing.k = (real)sin(pitch);
	}
	short aiming = mask & k_recorded_animation_turn_aiming_flag;
	if (mask & k_recorded_animation_turn_aiming_flag)
	{
		if (facing)
		{
			directions->aiming = directions->facing;
			control->aiming = control->facing;
		}
		else
		{
			recorded_animation_add_short_angles(angle_delta, &directions->aiming);
			recorded_animation_decode_direction(&control->aiming, &directions->aiming);
		}
	}
	if (mask & k_recorded_animation_turn_looking_flag)
	{
		if (facing)
		{
			directions->looking = directions->facing;
			control->looking = control->facing;
		}
		else if (aiming)
		{
			directions->looking = directions->aiming;
			control->looking = control->aiming;
		}
		else
		{
			recorded_animation_add_short_angles(angle_delta, &directions->looking);
			recorded_animation_decode_direction(&control->looking, &directions->looking);
		}
	}
	*cursor += (long)sizeof(s_recorded_animation_angle_delta);
}

typedef void (__stdcall *animation_event_handler)(s_recorded_animation_directions *,
	s_playback_unit_control_view *, s_recorded_animation_event_header const *, byte const **);

// The handler for each event type, indexed by that type. Type 0 consumes a header and delay only.
// Type 1 is the end marker. It stays under the cursor and ends playback only when the elapsed ticks left
// after earlier events equal its delay.
// Types 7 to 14 are the turns with a byte for each angle, and types 15 to 22 those with a short.
// Subtract the first type in each group to get the mask of the directions that turn.
// The single-field readers use their own cursor types and ignore the direction and header arguments.
animation_event_handler const g_recorded_animation_event_handlers_table[k_recorded_animation_event_type_count] =
{
	NULL,
	NULL,
	(animation_event_handler)recorded_animation_on_stance,
	(animation_event_handler)recorded_animation_on_aiming_mode,
	(animation_event_handler)recorded_animation_on_control_flags,
	(animation_event_handler)recorded_animation_on_primary_weapon,
	(animation_event_handler)recorded_animation_on_movement,
	recorded_animation_on_byte_turn,
	recorded_animation_on_byte_turn,
	recorded_animation_on_byte_turn,
	recorded_animation_on_byte_turn,
	recorded_animation_on_byte_turn,
	recorded_animation_on_byte_turn,
	recorded_animation_on_byte_turn,
	recorded_animation_on_byte_turn,
	recorded_animation_on_short_turn,
	recorded_animation_on_short_turn,
	recorded_animation_on_short_turn,
	recorded_animation_on_short_turn,
	recorded_animation_on_short_turn,
	recorded_animation_on_short_turn,
	recorded_animation_on_short_turn,
	recorded_animation_on_short_turn,
	(animation_event_handler)recorded_animation_on_secondary_weapon
};

// Reads the initial controls using control_version, then the facing, aiming and looking angles
// that later turn events update.
// @retail 0x29f080
void __stdcall recorded_animation_read_initial_state(s_recorded_animation_directions *directions,
	s_playback_unit_control_view *control, byte const **cursor, byte control_version)
{
	recorded_animation_read_unit_control(control, cursor, control_version);
	*directions = *(s_recorded_animation_directions const *)*cursor;
	*cursor += sizeof(s_recorded_animation_directions);
}

// Applies due events and returns true if playback continues.
// unconsumed_ticks counts elapsed ticks left after earlier events. Each applied event subtracts its delay.
// The cursor stays on the end marker. Returns false only when unconsumed_ticks equals the marker's delay.
// A larger value returns true.
// @retail 0x29f0c0
bool __stdcall recorded_animation_apply_due_events(s_recorded_animation_directions *directions,
	s_playback_unit_control_view *control, long *unconsumed_ticks, byte const **cursor)
{
	s_recorded_animation_event_header const *header;
	unsigned short ticks;
	for (;;)
	{
		header = (s_recorded_animation_event_header const *)*cursor;
		unsigned short header_size;
		switch (header->type_and_time & k_recorded_animation_time_mode_mask)
		{
		case _recorded_animation_time_none:
			ticks = 0;
			header_size = sizeof(s_recorded_animation_event_header);
			break;
		case _recorded_animation_time_one_tick:
			ticks = 1;
			header_size = sizeof(s_recorded_animation_event_header);
			break;
		case _recorded_animation_time_byte:
			ticks = (*cursor)[(long)sizeof(s_recorded_animation_event_header)];
			header_size = sizeof(s_recorded_animation_event_header) + sizeof(byte);
			break;
		case _recorded_animation_time_word:
			ticks = *(unsigned short const *)(*cursor + (long)sizeof(s_recorded_animation_event_header));
			header_size = sizeof(s_recorded_animation_event_header) + sizeof(word);
			break;
		default:
			__assume(0);
		}

		if (*unconsumed_ticks < ticks ||
			(header->type_and_time >> k_recorded_animation_event_type_shift) == _recorded_animation_event_end)
			break;
		*cursor += header_size;
		animation_event_handler handler =
			g_recorded_animation_event_handlers_table[header->type_and_time >> k_recorded_animation_event_type_shift];
		if (handler)
			handler(directions, control, header, cursor);
		*unconsumed_ticks -= ticks;
	}

	if ((header->type_and_time >> k_recorded_animation_event_type_shift) == _recorded_animation_event_end &&
		*unconsumed_ticks == ticks)
		return false;
	return true;
}

// The two functions for the current format, version 4. g_recorded_animation_legacy_version has those for the
// older versions.
extern s_recorded_animation_version const g_recorded_animation_current_version =
{
	recorded_animation_read_initial_state,
	recorded_animation_apply_due_events
};
