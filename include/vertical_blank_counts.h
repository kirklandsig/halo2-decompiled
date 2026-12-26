/* The main loop uses the display's vertical blank count to time frames. */

#ifndef VERTICAL_BLANK_COUNTS_H
#define VERTICAL_BLANK_COUNTS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "link_connection.h"

/* The vertical blank callback increments current, then copies it to previous if the buffer swap
   count has changed. Both counts are 64 bits. */
struct s_vertical_blank_counts
{
	s_connection_counter current;  /* total so far */
	s_connection_counter previous; /* total when the callback last detected a swap */
};
CHECK_OFFSET(s_vertical_blank_counts, current, 0x0);
CHECK_OFFSET(s_vertical_blank_counts, previous, 0x8);
CHECK_SIZE(s_vertical_blank_counts, 0x10);

extern s_vertical_blank_counts g_vertical_blank_counts;

#endif
