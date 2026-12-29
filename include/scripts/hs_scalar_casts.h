/* These conversions give a script expression the scalar type its caller expects.
   Read only the low byte of a boolean result or the low half of a short result. */

#ifndef HS_SCALAR_CASTS_H
#define HS_SCALAR_CASTS_H

union script_value;

/* A real or long integer converts to true only if all 32 bits are zero. Negative zero converts to false. */
script_value __stdcall hs_cast_dword_is_zero(script_value bits);

script_value __stdcall hs_cast_short_is_zero(script_value integer);

/* Returns true only for an empty string. The slot must hold a pointer to a terminated string. */
script_value __stdcall hs_cast_string_is_empty(script_value string_value);

script_value __stdcall hs_cast_float_from_int16(script_value integer);

/* The cast treats all 32 bits as a signed integer before converting to a real. */
script_value __stdcall hs_cast_float_from_int32(script_value integer);

/* Converts an enum index to a real by adding one. The first entry has index zero and gives 1.0. */
script_value __stdcall hs_cast_one_based_enum_value(script_value enum_value);

/* Both conversions from real to integer truncate toward zero. */
script_value __stdcall hs_cast_truncate_float_to_int16(script_value number);
int __stdcall hs_cast_truncate_float_to_int32(script_value number);

/* Sign-extend the low 16 bits to a 32-bit integer. */
int __stdcall hs_cast_sign_extend_integer(script_value integer);

/* Take the low 16 bits without changing the upper half of the slot. */
script_value __stdcall hs_cast_narrow_integer(script_value integer);

#endif
