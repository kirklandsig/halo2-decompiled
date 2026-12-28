/* The current cutscene subtitle and how it fades from the screen. */

#ifndef DISPLAY_TEXT_H
#define DISPLAY_TEXT_H

#include "layout_checks.h"
#include "base_definitions.h"

/* the seconds at the end of a subtitle in which it fades out */
#define k_subtitle_fade_seconds 1.5f

/* The cutscene keeps one subtitle at a time. Its remaining time includes the fade. */
struct s_cutscene_subtitle
{
	long string_handle; /* entry in the scenario subtitle strings, or 0 for no subtitle */
	real seconds_left;
};
CHECK_SIZE(s_cutscene_subtitle, 8);
CHECK_OFFSET(s_cutscene_subtitle, seconds_left, 0x4);

/* Returns the subtitle's current opacity. It stays at 1 until the final 1.5 seconds.
   During the fade it equals the fraction of that interval remaining raised to the power of 1.9. */
real __fastcall cutscene_subtitle_get_opacity(s_cutscene_subtitle const *subtitle);

#endif
