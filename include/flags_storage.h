#ifndef FLAGS_STORAGE_H
#define FLAGS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "real_math_types.h"

struct s_flag_entry
{
	long key;
	long value;
	real x;
};

struct s_flags_storage
{
    s_flag_entry entries[16];
};

extern s_flags_storage g_flags_storage;
typedef char assert_flags_offset_0[(offsetof(s_flags_storage, entries) == 0x0) ? 1 : -1];

typedef char assert_flags_size[(sizeof(s_flags_storage) == 0xc0) ? 1 : -1];

#endif
