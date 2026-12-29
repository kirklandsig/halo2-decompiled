// @flags /O2 /arch:SSE /Gr
// These conversions give a script expression the scalar type its caller expects.
// The boolean casts return true for an integer zero, a positive real zero or an empty string.
// A negative real zero gives false because its sign bit is set.

#include "hs.h"
#include "hs_scalar_casts.h"

// A real or long integer converts to true only if all 32 bits are zero. Negative zero converts to false.
// @retail 0x20a000
script_value __stdcall hs_cast_dword_is_zero(script_value bits)
{
	bits.byte_value = (bits.bits == 0);
	return bits;
}

// @retail 0x20a020
script_value __stdcall hs_cast_short_is_zero(script_value integer)
{
	integer.byte_value = (integer.short_integer == 0);
	return integer;
}

// Returns true in the low byte if the string is empty. The other bytes retain the high bits of its length.
// @retail 0x20a040
script_value __stdcall hs_cast_string_is_empty(script_value string_value)
{
	const char *cursor = string_value.string;
	const char *after_first = cursor + 1;
	char character;
	do
	{
		character = *cursor++;
	} while (character);

	// The cursor has passed the terminator. Store the length before replacing its low byte.
	string_value.bits = (dword)(cursor - after_first);
	string_value.byte_value = (string_value.bits == 0);
	return string_value;
}

// @retail 0x20a070
script_value __stdcall hs_cast_float_from_int16(script_value integer)
{
	integer.real_value = (real)integer.short_integer;
	return integer;
}

// The cast treats all 32 bits as a signed integer before converting to a real.
// @retail 0x20a090
script_value __stdcall hs_cast_float_from_int32(script_value integer)
{
	integer.real_value = (real)(int)integer.bits;
	return integer;
}

// Converts an enum index to a real by adding one. The first entry has index zero and gives 1.0.
// @retail 0x20a0b0
script_value __stdcall hs_cast_one_based_enum_value(script_value enum_value)
{
	enum_value.real_value = (real)(enum_value.short_integer + 1);
	return enum_value;
}

// Both conversions from real to integer truncate toward zero.
// @retail 0x20a0d0
script_value __stdcall hs_cast_truncate_float_to_int16(script_value number)
{
	number.short_integer = (short)(int)number.real_value;
	return number;
}

// @retail 0x20a0f0
int __stdcall hs_cast_truncate_float_to_int32(script_value number)
{
	return (int)number.real_value;
}

// @retail 0x20a100
int __stdcall hs_cast_sign_extend_integer(script_value integer)
{
	return integer.short_integer;
}

// Converts a long integer to a short, which is its low 16 bits. The script value comes back unchanged,
// upper half included, so the caller must read only the low half.
// The volatile store to the low 16 bits matches the original's code.
// @retail 0x20a110
script_value __stdcall hs_cast_narrow_integer(script_value integer)
{
	volatile short *low_half = &integer.short_integer;
	*low_half = (short)integer.word_value;
	return integer;
}
