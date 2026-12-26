/* In version 4 recordings these readers change one field of the unit's controls.
   The decoder has already skipped the header and delay. Each reader advances cursor
   past its payload and ignores controller and header. */

#ifndef RECORDED_ANIMATION_CONTROL_FIELDS_H
#define RECORDED_ANIMATION_CONTROL_FIELDS_H

#include "base_definitions.h"

/* Reads a signed byte into the unit stance identifier and advances the recording by one byte. */
void __stdcall recorded_animation_on_stance(long controller, byte *control, long header, char **cursor);

/* Reads a signed byte into the aiming mode and advances the recording by one byte. */
void __stdcall recorded_animation_on_aiming_mode(long controller, byte *control, long header, char **cursor);

/* Replaces the unit control flags with the next four bytes of the recording. */
void __stdcall recorded_animation_on_control_flags(long controller, byte *control, long header, long **cursor);

/* Reads the requested primary weapon slot from the first byte of a two-byte payload. */
void __stdcall recorded_animation_on_primary_weapon(long controller, byte *control, long header, byte **cursor);

/* Reads the requested secondary weapon slot from the first byte of a two-byte payload. */
void __stdcall recorded_animation_on_secondary_weapon(long controller, byte *control, long header, byte **cursor);

/* Reads two movement components and sets vertical movement to zero. */
void __stdcall recorded_animation_on_movement(long controller, byte *control, long header, real **cursor);

/* Adds signed yaw and pitch deltas in units of 1/1000 of a half turn. If yaw leaves [-1000, 1000],
   shift it back by one half turn. Pitch has no such correction. */
void __fastcall recorded_animation_add_byte_angles(const char *deltas, short *angles);

#endif
