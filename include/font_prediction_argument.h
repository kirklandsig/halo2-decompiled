#ifndef FONT_PREDICTION_ARGUMENT_H
#define FONT_PREDICTION_ARGUMENT_H

struct s_font_prediction_argument
{
	long key_component;
	__forceinline operator long() const { return key_component; }
};

typedef char assert_prediction_size[(sizeof(s_font_prediction_argument) == sizeof(long)) ? 1 : -1];

#endif
