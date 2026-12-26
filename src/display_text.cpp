// @flags /O2 /arch:SSE /Gr
/* The fade of the subtitle that cutscene_draw_subtitle shows. */

#include "base_definitions.h"
#include "display_text.h"
#include <math.h>

/* 1 / k_subtitle_fade_seconds */
#define k_subtitle_fade_reciprocal 0.6666667f
#define k_subtitle_fade_exponent 1.9f

/* Returns the subtitle's current opacity. It stays at 1 until the final 1.5 seconds.
   During the fade it equals the fraction of that interval remaining raised to the power of 1.9. */
// @retail 0x13cbb0
real display_text_get_alpha(s_display_text const *text)
{
	real alpha = 1.0f;
	if (k_subtitle_fade_seconds >= text->seconds_left)
	{
		alpha = (real)pow(text->seconds_left * k_subtitle_fade_reciprocal, k_subtitle_fade_exponent);
	}
	return alpha;
}
