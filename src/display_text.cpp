// @flags /O2 /arch:SSE /Gr
/* The fade of the subtitle that cutscene_draw_subtitle shows. */

#include "base_definitions.h"
#include "display_text.h"
#include <math.h>

#define k_display_text_fade_seconds 1.5f
#define k_display_text_fade_reciprocal 0.6666667f
#define k_display_text_fade_exponent 1.9f

/* Opacity stays at 1 until the final 1.5 seconds. During the fade it equals the fraction of that
   interval remaining raised to the power of 1.9. */
// @retail 0x13cbb0
real display_text_get_alpha(s_display_text const *text)
{
	real alpha = 1.0f;
	if (k_display_text_fade_seconds >= text->age)
	{
		alpha = (real)pow(text->age * k_display_text_fade_reciprocal, k_display_text_fade_exponent);
	}
	return alpha;
}
