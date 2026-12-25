/* The subtitle on the screen, as display_text_get_alpha reads it. cutscene_draw_subtitle passes it the part
   of g_cutscene_globals that starts at offset 0x18. */
#ifndef DISPLAY_TEXT_H
#define DISPLAY_TEXT_H

#include <stddef.h>
#include "base_definitions.h"

/* The first four bytes are the string handle of the subtitle. age is the time it has left, in seconds: it
   counts down to 0, and the subtitle fades out in the last 1.5 seconds. */
struct s_display_text
{
	byte unknown00[4];
	real age;
};
typedef char assert_display_text_age[(offsetof(s_display_text, age) == 0x4) ? 1 : -1];

/* Opacity stays at 1 until the final 1.5 seconds. During the fade it equals the fraction of that interval
   remaining raised to the power of 1.9. */
real __fastcall display_text_get_alpha(s_display_text const *text);

#endif
