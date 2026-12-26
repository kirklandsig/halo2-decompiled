/* These functions read the events of a version 4 recording that change one field of the unit's controls,
   and add the small turns of such a recording to yaw and pitch. The version is that of the event format.
   The decoder skips the header and delay before it calls a reader. Each reader advances cursor
   past its payload and ignores directions and header. The caller of
   recorded_animation_add_byte_angles advances the cursor itself. */

#ifndef RECORDED_ANIMATION_CONTROL_FIELDS_H
#define RECORDED_ANIMATION_CONTROL_FIELDS_H

#include "base_definitions.h"

struct s_unit_control_input;

/* Recorded angles are in thousandths of a half turn. */
#define k_recorded_animation_half_turn_units 1000

/* Reads a signed byte into the unit stance identifier and advances the recording by one byte. */
void __stdcall recorded_animation_on_stance(long directions, s_unit_control_input *control, long header, char **cursor);

/* Reads a signed byte into the aiming mode and advances the recording by one byte. */
void __stdcall recorded_animation_on_aiming_mode(long directions, s_unit_control_input *control, long header, char **cursor);

/* Replaces the unit control flags with the next four bytes of the recording. */
void __stdcall recorded_animation_on_control_flags(long directions, s_unit_control_input *control, long header, long **cursor);

/* Reads the requested primary weapon slot from the first byte of a two-byte payload. */
void __stdcall recorded_animation_on_primary_weapon(long directions, s_unit_control_input *control, long header, byte **cursor);

/* Reads the requested secondary weapon slot from the first byte of a two-byte payload. */
void __stdcall recorded_animation_on_secondary_weapon(long directions, s_unit_control_input *control, long header, byte **cursor);

/* Reads two movement components and sets vertical movement to zero. */
void __stdcall recorded_animation_on_movement(long directions, s_unit_control_input *control, long header, real **cursor);

/* Adds signed yaw and pitch deltas in thousandths of a half turn. A yaw outside [-1000, 1000]
   moves back by one half turn, not a full one. Pitch has no such correction. */
void __fastcall recorded_animation_add_byte_angles(const char *deltas, short *angles);

#endif
