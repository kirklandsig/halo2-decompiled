/* Each wind source in the level varies in direction and strength over time.
   Sampling the wind at a point adds noise that moves through the level. */

#ifndef LEVEL_WIND_H
#define LEVEL_WIND_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

union vector3f;

enum
{
	k_wind_cell_limit = 32,
	k_wind_band_count = 3,
	k_wind_rows_per_band = 8,
	k_wind_samples_per_row = 8,
	k_wind_row_mask = k_wind_rows_per_band - 1,
	k_wind_sample_mask = k_wind_rows_per_band * k_wind_samples_per_row - 1
};

/* The wind field keeps one cell per weather palette entry. Each update takes a random step in
   strength and direction for active cells. */
struct s_wind_cell
{
	byte active; /* Set when the source has a wind tag. */
	byte unknown01[3];
	real strength_fraction; /* From 0 at minimum strength to 1 at maximum. */
	real yaw_variation; /* Yaw and pitch vary from -1 to 1 in units of half the angular span. */
	real pitch_variation;
	real strength; /* The strength at that fraction, between the limits in the wind tag. */
	vector3f direction; /* Includes the strength and the source's scale. */
};

/* Each band holds eight rows of eight samples. The x, y and z coordinates each select a sample from
   a different band. Each tick moves the three selections at different rates. */
struct s_wind_field
{
	vector3f noise[k_wind_band_count * k_wind_rows_per_band][k_wind_samples_per_row];
	short cell_count;
	s_wind_cell cells[k_wind_cell_limit];
	long tick;
};

CHECK_OFFSET(s_wind_field, cell_count, 0x900);
CHECK_OFFSET(s_wind_field, cells, 0x904);
CHECK_OFFSET(s_wind_field, tick, 0xd04);
CHECK_SIZE(s_wind_field, 0xd08);

/* Map startup clears the field and builds the noise table. Map end only clears initialized. */
struct s_level_wind_state
{
	bool initialized;
	s_wind_field cell_field;
};

CHECK_OFFSET(s_level_wind_state, cell_field, 4);
CHECK_SIZE(s_level_wind_state, 0xd0c);

extern s_level_wind_state g_level_wind;

/* Mix the source direction with noise at position. Bit 0 of flags keeps the direction at full strength
   under the noise. Bit 1 applies the tag's damping. An inactive source gives zero. */
void __fastcall level_wind_sample_cell(short cell_index, real const *position, byte flags, vector3f *out);

/* Gives the wind at a position from the source of its cluster. location points to an s_location, and the weather
   index of its cluster selects the source. The flags are those of level_wind_sample_cell.
   A cluster of NONE or an invalid or inactive source gives zero wind. Always returns false. */
bool __fastcall level_wind_sample_location(
	byte const *location, real const *position, byte flags, vector3f *out);

/* Advance the noise and vary each source's strength, yaw and pitch by a small random step within
   the limits of its tag. */
void __fastcall level_wind_update(void);

/* Fills the noise table that sampling adds to the wind. Each of its three bands has eight rows of eight samples.
   Sample 0 is a random direction. Samples 1 to 7 follow a cubic curve through the first samples of the previous,
   current and next two rows, wrapping within the band. */
void __fastcall level_wind_initialize_noise(void);

#endif
