/* The count of the display's vertical blanks: now, and at the last swap of the buffers. Each is a 64 bit
   number in two halves. render_device_count_vblanks counts, and the main loop waits on it. */
#ifndef COUNTERS_STORAGE_H
#define COUNTERS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "link_connection.h"

struct s_counters_storage
{
    s_connection_counter current;
    s_connection_counter previous;
};

extern s_counters_storage g_counters_storage;
CHECK_OFFSET(s_counters_storage, current, 0x0);
CHECK_OFFSET(s_counters_storage, previous, 0x8);

CHECK_SIZE(s_counters_storage, 0x10);

#endif
