/* These conversions give a script expression the scalar type its caller expects. */

#ifndef HS_SCALAR_CASTS_H
#define HS_SCALAR_CASTS_H

union script_value;

/* A real or long integer converts to true only if all 32 bits are zero. Negative zero converts to false. */
script_value __stdcall hs_cast_number_to_boolean(script_value v);

script_value __stdcall hs_cast_short_is_zero(script_value v);
script_value __stdcall hs_cast_string_is_empty(script_value v);
script_value __stdcall hs_cast_float_from_int16(script_value v);

/* The cast treats all 32 bits as a signed integer before converting to a real. */
script_value __stdcall hs_cast_float_from_int32(script_value v);

/* The first enum entry has index zero but converts to 1.0 in a numeric expression. */
script_value __stdcall hs_cast_one_based_enum_value(script_value v);

/* Both conversions from real to integer truncate toward zero. */
script_value __stdcall hs_cast_truncate_float_to_int16(script_value v);

int __stdcall hs_cast_truncate_float_to_int32(script_value v);
int __stdcall hs_cast_sign_extend_integer(script_value v);
script_value __stdcall hs_cast_narrow_integer(script_value v);

#endif
