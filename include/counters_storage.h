#ifndef COUNTERS_STORAGE_H
#define COUNTERS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "link_connection.h"

struct s_counters_storage
{
    s_connection_counter current;
    s_connection_counter previous;
};

extern s_counters_storage g_counters_storage;
typedef char assert_counters_offset_0[(offsetof(s_counters_storage, current) == 0x0) ? 1 : -1];
typedef char assert_counters_offset_8[(offsetof(s_counters_storage, previous) == 0x8) ? 1 : -1];

typedef char assert_counters_size[(sizeof(s_counters_storage) == 0x10) ? 1 : -1];

#endif
