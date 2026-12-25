// @flags /O2 /arch:SSE /Gr
// These conversions give a script expression the scalar type its caller expects.
// The boolean casts return true for zero or an empty string.

#include "base_definitions.h"
#include "hs.h"
#include "hs_scalar_casts.h"

// A real or long integer converts to true only if all 32 bits are zero. Negative zero converts to false.
// @retail 0x20a000
script_value __stdcall hs_cast_number_to_boolean(script_value v)
{
	v.b = (v.d == 0);
	return v;
}

// @retail 0x20a020
script_value __stdcall hs_cast_short_is_zero(script_value v)
{
	v.b = (v.s == 0);
	return v;
}

// @retail 0x20a040
script_value __stdcall hs_cast_string_is_empty(script_value v)
{
	const char *s = (const char *)v.d;
	const char *t = s + 1;
	char c;
	do
	{
		c = *s++;
	}
	while (c);
	v.d = (dword)(s - t);
	v.b = (v.d == 0);
	return v;
}

// @retail 0x20a070
script_value __stdcall hs_cast_float_from_int16(script_value v)
{
	v.r = (real)v.s;
	return v;
}

// The cast treats all 32 bits as a signed integer before converting to a real.
// @retail 0x20a090
script_value __stdcall hs_cast_float_from_int32(script_value v)
{
	v.r = (real)(int)v.d;
	return v;
}

// The first enum entry has index zero but converts to 1.0 in a numeric expression.
// @retail 0x20a0b0
script_value __stdcall hs_cast_one_based_enum_value(script_value v)
{
	v.r = (real)(v.s + 1);
	return v;
}

// Both conversions from real to integer truncate toward zero.
// @retail 0x20a0d0
script_value __stdcall hs_cast_truncate_float_to_int16(script_value v)
{
	v.s = (short)(int)v.r;
	return v;
}

// @retail 0x20a0f0
int __stdcall hs_cast_truncate_float_to_int32(script_value v)
{
	return (int)v.r;
}

// @retail 0x20a100
int __stdcall hs_cast_sign_extend_integer(script_value v)
{
	return v.s;
}

// The volatile store to the low 16 bits matches the original's code.
// @retail 0x20a110
script_value __stdcall hs_cast_narrow_integer(script_value v)
{
	volatile short *low_half = &v.s;
	*low_half = (short)v.w;
	return v;
}

// hs_cast_table_initialize installs these functions in the initially empty table in hs_evaluation.cpp.
// The requested type selects a row of 62 entries and the source type selects the column.
typedef script_value (__stdcall *script_cast_proc)(script_value);
typedef long (__stdcall *t_runtime_cast)(long);
extern t_runtime_cast g_hs_type_cast_table[0x3e * 0x3e];
