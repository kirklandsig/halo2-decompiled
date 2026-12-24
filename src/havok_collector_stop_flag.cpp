// @flags /O2 /arch:SSE /Gr
// Havok (third-party physics library): reading the flag of a collector that says that it has enough and the
// query may stop. havok_tree_overlap.cpp asks for it after each child.
#include "base_definitions.h"

struct c_havok_collector_stop_flag
{
	byte unknown00[4];
	byte value;

	byte *copy_value(byte *output) const;
};

// Copies the flag to output and returns output.
// @retail 0x1ce2e0
byte *c_havok_collector_stop_flag::copy_value(byte *output) const
{
	// Written this way to match the original's code.
	byte *const *output_reference = &output;

	**output_reference = value;
	return *output_reference;
}
