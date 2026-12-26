/* The main loop uses the display's vertical blank count to time frames. */

#ifndef COUNTERS_STORAGE_H
#define COUNTERS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "link_connection.h"

/* The vertical blank callback increments current, then copies it to previous if the buffer swap
   count has changed. Both counts are 64 bits. */
struct s_counters_storage
{
	s_connection_counter current;  /* total so far */
	s_connection_counter previous; /* total when the callback last detected a swap */
};
CHECK_OFFSET(s_counters_storage, current, 0x0);
CHECK_OFFSET(s_counters_storage, previous, 0x8);
CHECK_SIZE(s_counters_storage, 0x10);

extern s_counters_storage g_counters_storage;

#endif
