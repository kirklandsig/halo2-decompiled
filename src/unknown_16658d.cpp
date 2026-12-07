// @flags /O1 /Gr
/* UNKNOWN_16658D.CPP */

#include "unknown_11c920.h"
#include "first_person_storage.h"

struct s_16658d_entry
{
	long key;
	byte unknown04[0x1010 - 4];
};

struct s_16658d_group
{
	byte unknown00[0x10];
	s_16658d_entry entries[2];
	byte pad[0x20cc - 0x10 - 2 * 0x1010];
};

typedef char assert_first_person_group_size[(sizeof(s_16658d_group) == 0x20cc) ? 1 : -1];

void *g_4e9bc8;
/* This lookup indexes the allocation as 0x20cc-byte groups. */
#define g_4e9bc8 (static_cast<s_16658d_group *>(::g_4e9bc8))

// @retail 0x16658d
long function_16658d(long group_index, long key)
{
	long result = NONE;

	if (group_index != NONE)
	{
		s_16658d_group *group = &g_4e9bc8[group_index];
		long i = 0;

		do
		{
			if (group->entries[i].key == key)
			{
				result = i;
				break;
			}
			i++;
		}
		while (i < 2);
	}

	return result;
}