#pragma once

struct s_font_prediction_argument
{
	long field_0;
	__forceinline operator long() const { return field_0; }
};

typedef char s_13eeb2[(sizeof(s_font_prediction_argument) == sizeof(long)) ? 1 : -1];
