#ifndef LEVEL_WIND_H
#define LEVEL_WIND_H
// The state of the wind in a level: one cell for each wind source of the level, whose direction and strength
// wander a little with each update, and the noise that is added when the wind is sampled at a position.

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* One wind source. strength_fraction goes from 0 to 1 and the two variations from -1 to 1; each takes a
   small random step at each update. interpolation is the strength between the minimum and maximum of the
   source's tag. The direction vector includes both this strength and the source's scale. */
struct s_wind_cell
{
	byte active;
	byte unknown01[3];
	real strength_fraction;
	real yaw_variation;
	real pitch_variation;
	real interpolation;
	vector3f direction;
};

enum
{
	k_wind_band_count = 3,
	k_wind_rows_per_band = 8,
	k_wind_samples_per_row = 8,
	k_wind_row_mask = k_wind_rows_per_band - 1,
	k_wind_sample_mask = k_wind_rows_per_band * k_wind_samples_per_row - 1
};

/* The noise table holds three bands of eight rows with eight samples each. tick counts the updates and moves
   the place in the table that is read. */
struct s_wind_field
{
	vector3f noise[k_wind_band_count * k_wind_rows_per_band][k_wind_samples_per_row];
	short cell_count;
	s_wind_cell cells[32];
	long tick;
};

CHECK_SIZE(s_wind_field, 0xd08);

/* level_wind_start_map clears all of it at once. */
struct s_level_wind_state
{
	bool initialized;
	s_wind_field cell_field;
};

CHECK_OFFSET(s_wind_field, cell_count, 0x900);
CHECK_OFFSET(s_wind_field, cells, 0x904);
CHECK_OFFSET(s_wind_field, tick, 0xd04);
CHECK_OFFSET(s_level_wind_state, cell_field, 4);
CHECK_SIZE(s_level_wind_state, 0xd0c);

extern s_level_wind_state g_level_wind;

#endif
