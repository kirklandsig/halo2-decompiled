/* Counts the display's vertical blanks, the gaps between screen refreshes. The main loop uses the count to time
   frames. */

#ifndef VERTICAL_BLANK_COUNTS_H
#define VERTICAL_BLANK_COUNTS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "link_connection.h"

/* The vertical blank callback (render_device_count_vblanks in render_device.cpp) increments current, then copies it to
   previous if the buffer swap count has changed. A swap shows a finished frame on the screen.
   Each count is a 64-bit number. Its type stands in link_connection.h, because the timers of the network connections
   record the last frame's target blank, which can still be ahead of the display. */
struct s_vertical_blank_counts
{
	s_vertical_blank_count current;  /* total so far */
	s_vertical_blank_count previous; /* total when the callback last detected a swap */
};
CHECK_OFFSET(s_vertical_blank_counts, current, 0x0);
CHECK_OFFSET(s_vertical_blank_counts, previous, 0x8);
CHECK_SIZE(s_vertical_blank_counts, 0x10);

extern s_vertical_blank_counts g_vertical_blank_counts;

#endif
