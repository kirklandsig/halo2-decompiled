#pragma once

struct s_font_prediction_argument
{
	long key_component;
	__forceinline operator long() const { return key_component; }
};

typedef char s_13eeb2[(sizeof(s_font_prediction_argument) == sizeof(long)) ? 1 : -1];
