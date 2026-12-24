// @flags /O2 /Ob1 /Gr
/* CRC-32 checksums, with a table that is built when it is first needed. The checksum starts at -1 and is not
   inverted at the end. Based on code by punpckhdq. */

#include "base_definitions.h"
#include "crc.h"

enum
{
	CRC_NEW = -1,
	CRC_TABLE_SIZE = 256,
	CRC32_POLYNOMIAL = 0xEDB88320
};

PRIVATE void crc32_build_table(dword *crc_table);

void crc32_begin(
	dword *crc_reference)
{
	*crc_reference = CRC_NEW;
}

// Adds a buffer to a running checksum. Builds the table on the first call.
// @retail 0x163ba0
void crc32_add_bytes(
	dword *crc_reference,
	void const *buffer,
	long buffer_size)
{
	static dword crc_table[CRC_TABLE_SIZE];
	static bool crc_table_built;

	dword crc;
	dword shifted_crc;
	dword table_value;

	if (!crc_table_built)
	{
		crc32_build_table(crc_table);
		crc_table_built = true;
	}

	crc = *crc_reference;

	while (buffer_size-- > 0)
	{
		shifted_crc = (crc >> 8) & 0x00FFFFFF;
		table_value = crc_table[(crc ^ *((byte *)buffer)) & 0xFF];
		buffer = (byte *)buffer + 1;
		crc = shifted_crc ^ table_value;
	}

	*crc_reference = crc;
}

// Each entry gives the CRC for one byte with an initial value of zero instead of CRC_NEW.
// The counters are short to match the original's code.
// @retail 0x163c00
PRIVATE void crc32_build_table(
	dword *crc_table)
{
	short table_index;

	for (table_index = 0; table_index < CRC_TABLE_SIZE; ++table_index)
	{
		dword crc = table_index;
		short round;

		for (round = 0; round < 8; ++round)
		{
			if (crc & 1)
			{
				crc = (crc >> 1) ^ CRC32_POLYNOMIAL;
			}
			else
			{
				crc = crc >> 1;
			}
		}

		crc_table[table_index] = crc;
	}
}
