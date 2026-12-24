/* The type of the arguments of font_cache_predict_character. It is a structure around a long to match the
   original's code. */
#ifndef FONT_PREDICTION_ARGUMENT_H
#define FONT_PREDICTION_ARGUMENT_H

struct s_font_prediction_argument
{
	long key_component;
	__forceinline operator long() const { return key_component; }
};

typedef char assert_prediction_size[(sizeof(s_font_prediction_argument) == sizeof(long)) ? 1 : -1];

#endif
