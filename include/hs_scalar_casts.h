/* These conversions give a script expression the scalar type its caller expects. */

#ifndef HS_SCALAR_CASTS_H
#define HS_SCALAR_CASTS_H

union script_value;

/* A real or long integer converts to true only if all 32 bits are zero. Negative zero converts to false. */
script_value __stdcall hs_cast_dword_is_zero(script_value bits);

script_value __stdcall hs_cast_short_is_zero(script_value integer);
script_value __stdcall hs_cast_string_is_empty(script_value string_value);
script_value __stdcall hs_cast_float_from_int16(script_value integer);

/* The cast treats all 32 bits as a signed integer before converting to a real. */
script_value __stdcall hs_cast_float_from_int32(script_value integer);

/* The first enum entry has index zero but converts to 1.0 in a numeric expression. */
script_value __stdcall hs_cast_one_based_enum_value(script_value enum_value);

/* Both conversions from real to integer truncate toward zero. */
script_value __stdcall hs_cast_truncate_float_to_int16(script_value number);

int __stdcall hs_cast_truncate_float_to_int32(script_value number);
int __stdcall hs_cast_sign_extend_integer(script_value integer);
script_value __stdcall hs_cast_narrow_integer(script_value integer);

#endif
