/* The checksum of the game's memory blocks: the first functions of this project that came out as the original's bytes.

   The text is Halo CE's crc.c from the punpckhdq/halo decompilation (a CC0 revision from before its 2026-10-17 change
   to AGPL-3.0), compiled as C++. With the compiler of XDK 5849 and link-time code generation both functions match:

       python tools/matching/match.py "/O2 /Gr" tools/matching/first_match/crc.cpp \
           tools/matching/first_match/crc_callers.cpp -- \
           "?crc32_build_table@@YIXPAK@Z=163c00" "?crc32_add_bytes@@YIXPAKPBXJ@Z=163ba0"

   The loop counters are short to match the original's code: with long ones the compiler unrolls the inner loop. */

typedef unsigned char byte;

enum
{
	CRC_NEW = -1,
	CRC_TABLE_SIZE = 256,
	CRC32_POLYNOMIAL = 0xEDB88320
};

static void crc32_build_table(unsigned long *crc_table);

void crc32_begin(
	unsigned long *crc_reference)
{
	*crc_reference = CRC_NEW;
}

void crc32_add_bytes(
	unsigned long *crc_reference,
	void const *buffer,
	long buffer_size)
{
	static unsigned long crc_table[CRC_TABLE_SIZE];
	static bool crc_table_built;

	unsigned long crc;
	unsigned long temp1;
	unsigned long temp2;

	if (!crc_table_built)
	{
		crc32_build_table(crc_table);
		crc_table_built = true;
	}

	crc = *crc_reference;

	while (buffer_size-- > 0)
	{
		temp1 = (crc >> 8) & 0x00FFFFFF;
		temp2 = crc_table[(crc ^ *((byte *)buffer)) & 0xFF];
		buffer = (byte *)buffer + 1;
		crc = temp1 ^ temp2;
	}

	*crc_reference = crc;
}

static void crc32_build_table(
	unsigned long *crc_table)
{
	short table_index;

	for (table_index = 0; table_index < CRC_TABLE_SIZE; ++table_index)
	{
		unsigned long crc = table_index;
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
