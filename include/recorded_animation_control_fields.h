/* The readers of the single fields in a recorded animation of the current format. */

#ifndef RECORDED_ANIMATION_CONTROL_FIELDS_H
#define RECORDED_ANIMATION_CONTROL_FIELDS_H

#include "base_definitions.h"

/* Reads a signed byte into the unit stance identifier and advances the recording by one byte. */
void __stdcall recorded_animation_on_stance(long a, byte *dest, long c, char **cursor);

/* Reads a signed byte into the aiming mode and advances the recording by one byte. */
void __stdcall recorded_animation_on_aiming_mode(long a, byte *dest, long c, char **cursor);

/* Replaces the unit control flags with the next four bytes of the recording. */
void __stdcall recorded_animation_on_control_flags(long a, byte *dest, long c, long **cursor);

/* Reads the requested primary weapon slot from the first byte of a two-byte payload. */
void __stdcall recorded_animation_on_primary_weapon(long a, byte *dest, long c, byte **cursor);

/* Reads the requested secondary weapon slot from the first byte of a two-byte payload. */
void __stdcall recorded_animation_on_secondary_weapon(long a, byte *dest, long c, byte **cursor);

/* Reads two movement components and sets vertical movement to zero. */
void __stdcall recorded_animation_on_movement(long a, byte *dest, long c, real **cursor);

/* Adds two signed bytes to a yaw and a pitch. The unit is a thousandth of half a turn. A yaw that passes
   1000 or -1000 is changed by 1000, which is half a turn and not a full one; the original does the
   same. */
void __fastcall recorded_animation_add_byte_angles(const char *data, short *controller);

#endif
