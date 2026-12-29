/* Recordings of versions 1 to 3 change a unit's controls one event at a time.
   Each reader gets event and *cursor at the start of the header and advances cursor
   past the whole event. */

#ifndef RECORDED_ANIMATION_LEGACY_FIELDS_H
#define RECORDED_ANIMATION_LEGACY_FIELDS_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_unit_control_input;

/* The start of an event with its type and its delay in ticks after the event before it. */
struct s_recorded_animation_legacy_header
{
	union
	{
		short type; /* Index 0 to 23 in the reader table. Type 1 ends playback. */
		word type_word; /* The two shared readers compare it unsigned. */
	};
	unsigned short ticks;
};

CHECK_SIZE(s_recorded_animation_legacy_header, 0x4);
CHECK_OFFSET(s_recorded_animation_legacy_header, ticks, 0x2);

/* For a six-byte event the type selects one of these fields in the final two bytes. */
struct s_recorded_animation_short_event
{
	s_recorded_animation_legacy_header header;
	union
	{
		char stance;
		char aiming_mode;
		word control_flags;
		byte weapon_slot; /* 0 to 3, or 0xff (NONE) for an empty hand. */
	};
};
CHECK_SIZE(s_recorded_animation_short_event, 0x6);
CHECK_OFFSET(s_recorded_animation_short_event, stance, 0x4);
CHECK_OFFSET(s_recorded_animation_short_event, aiming_mode, 0x4);
CHECK_OFFSET(s_recorded_animation_short_event, control_flags, 0x4);
CHECK_OFFSET(s_recorded_animation_short_event, weapon_slot, 0x4);

/* Sets the unit stance identifier from the signed byte in a six-byte legacy event. */
void __stdcall recorded_animation_on_legacy_stance(
	s_unit_control_input *control, s_recorded_animation_short_event const *event, byte **cursor);

/* Sets the aiming mode from the signed byte in a six-byte legacy event. */
void __stdcall recorded_animation_on_legacy_aiming(
	s_unit_control_input *control, s_recorded_animation_short_event const *event, byte **cursor);

/* Replaces the unit control flags with the 16 bits of the event and clears the upper 16 bits. */
void __stdcall recorded_animation_on_legacy_flags(
	s_unit_control_input *control, s_recorded_animation_short_event const *event, byte **cursor);

/* Reads the requested primary weapon slot from a six-byte legacy event. */
void __stdcall recorded_animation_on_legacy_primary(
	s_unit_control_input *control, s_recorded_animation_short_event const *event, byte **cursor);

/* Reads the requested secondary weapon slot from a six-byte legacy event. */
void __stdcall recorded_animation_on_legacy_secondary(
	s_unit_control_input *control, s_recorded_animation_short_event const *event, byte **cursor);

/* Reads horizontal movement from a 12-byte event and clears the vertical component.
   The header occupies event[0]. Forward and sideways movement follow as two reals. */
void __stdcall recorded_animation_on_legacy_movement(s_unit_control_input *control, real *event, byte **cursor);

/* The facing, aiming and look readers take 16-byte events. Each vector follows the header
   as three reals. This reader copies the facing vector into the unit controls. */
void __stdcall recorded_animation_on_facing_vector(s_unit_control_input *control, byte *event, byte **cursor);

/* Copies the three components of a legacy aiming vector into the unit controls. */
void __stdcall recorded_animation_on_aim_vector(s_unit_control_input *control, byte *event, byte **cursor);

/* Copies the three components of a legacy look vector into the unit controls. */
void __stdcall recorded_animation_on_look_vector(s_unit_control_input *control, byte *event, byte **cursor);

/* Turns a yaw and a pitch, in radians, into a vector and copies it to the facing, aim and look directions.
   Event type 0x15 leaves out facing, 0x14 aim and 0x13 look. */
void __stdcall recorded_animation_on_shared_angles(
	s_unit_control_input *control, s_recorded_animation_legacy_header const *event, byte **cursor);

/* Copies one vector to the facing, aim and look directions. Event type 0xe leaves out facing, 0xd aim and
   0xc look. */
void __stdcall recorded_animation_on_shared_vector(
	s_unit_control_input *control, s_recorded_animation_legacy_header const *event, byte **cursor);

#endif
