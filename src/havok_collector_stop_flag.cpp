// @flags /O2 /arch:SSE /Gr
// Copies a Havok collision collector's stop flag. After each child shape, a tree overlap query
// checks this flag to see whether the collector has enough hits.
#include "havok_query_flags.h"

// Copies the flag to output and returns output.
// @retail 0x1ce2e0
byte *c_havok_collector_stop_flag::copy_value(byte *output) const
{
	// Written this way to match the original's code.
	byte *const *output_reference = &output;

	**output_reference = value;
	return *output_reference;
}
