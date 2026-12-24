// @flags /O2 /arch:SSE /Gr
/* The fade of the subtitle that cutscene_draw_subtitle shows. */

#include "base_definitions.h"
#include "display_text.h"
#include <math.h>

/* Opacity stays at 1 until the final 1.5 seconds. During the fade it equals the fraction of that
   interval remaining raised to the power of 1.9. */
// @retail 0x13cbb0
real display_text_get_alpha(s_display_text const *text)
{
	real alpha = 1.0f;
	if (1.5f >= text->age)
	{
		alpha = (real)pow(text->age * 0.6666667f, 1.9f);
	}
	return alpha;
}
