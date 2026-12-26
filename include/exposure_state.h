/* Each player view keeps its current and smoothed brightness and its exposure curve. */

#ifndef EXPOSURE_STATE_H
#define EXPOSURE_STATE_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_exposure_range
{
	real low, high, average;
	real smoothed_low, smoothed_high, smoothed_average;
};

struct s_exposure_curve_state
{
	s_exposure_range range;
	real *histogram;
	long index;
};

struct s_exposure_state
{
	s_exposure_curve_state curve;
	dword frame_count;
};

CHECK_SIZE(s_exposure_state, 0x24);
CHECK_OFFSET(s_exposure_state, curve.histogram, 0x18);
CHECK_OFFSET(s_exposure_state, curve.index, 0x1c);
CHECK_OFFSET(s_exposure_state, frame_count, 0x20);

#endif
