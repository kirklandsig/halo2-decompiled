"""Sources with retail and stub markers for the scanner and builder."""
SOURCE = '''#include "base_definitions.h"
#include "crc.h"

// @retail 0x163ba0
void crc32_add_bytes(
	unsigned long *crc_reference,
	void const *buffer,
	long buffer_size)
{
}

// @retail 0x163c00
PRIVATE void crc32_build_table(unsigned long *crc_table)
{
}

// @retail 0x259d0
real random_real_between(unsigned long *seed, char const *file, long line, real lower_bound, real upper_bound)
{
	return lower_bound;
}
'''


STUBS = '''#include "base_definitions.h"

// @stub 0x2f0a40
real physlib_vector4_length(real const *v)
{
	return 0;
}
'''
