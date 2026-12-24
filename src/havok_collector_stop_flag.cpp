// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"

struct c_havok_collector_stop_flag
{
	byte unknown00[4];
	byte value;

	byte *copy_value(byte *output) const;
};

// @retail 0x1ce2e0
byte *c_havok_collector_stop_flag::copy_value(byte *output) const
{
	// Retail keeps the output pointer on the stack.
	byte *const *output_reference = &output;

	**output_reference = value;
	return *output_reference;
}
