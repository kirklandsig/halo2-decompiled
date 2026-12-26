/* Text layout asks for characters before it draws them (font_cache_predict_character), so that the font cache
   can load them in time. A prediction names a character by font table slot and character code. */

#ifndef FONT_PREDICTION_ARGUMENT_H
#define FONT_PREDICTION_ARGUMENT_H

#include "layout_checks.h"

/* Each argument wraps one part of the prediction key to match the original's code. */
struct s_font_prediction_argument
{
	long key_component;
	__forceinline operator long() const { return key_component; }
};

CHECK_SIZE(s_font_prediction_argument, sizeof(long));

#endif
