// @flags /O2 /Ob1 /arch:SSE /Gr
/* This file updates and samples the wind in a level. Each source varies its strength and
   direction in small random steps. A source is a weather palette entry of the level, and its
   changing state is an s_wind_cell. Sampling adds noise that moves through the level.
   Start at level_wind_sample_location and level_wind_update.
   The last function, point3d_interpolate_cubic, interpolates four points for the camera code in
   unit_cameras.cpp. Nothing here calls it. level_wind_initialize_noise writes the same cubic out inline. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "level_wind.h"
#include "vector_magnitudes.h"
#include "vector_angles.h"
#include "slot_handler.h"
#include <string.h>
#include "object_queries.h"
#include "quaternion_and_segment_math.h"
#include "vocalization_selection.h"
#include "structure_geometry.h"
#include "value_limits.h"

#define k_wind_sample_magnitude_mask 0x7fffffff /* all bits of a real but the sign */

#define k_wind_random_step 0.01f /* one update's step in the strength fraction and the yaw and pitch variations */
#define k_wind_sample_step 0.125f /* one of the eight samples of a noise row, as a part of the row */
#define k_wind_samples_per_unit 8.0f /* noise samples along one unit of distance */
#define k_wind_rounding_bias 8388608.0f /* Below this bias, adding it puts the rounded sample in the low bits. */
#define k_wind_half_span 0.5f /* a variation of 1 turns the wind by half the span in the tag */

/* The part of the wind tag that level_wind_update reads. The angles are in radians. */
struct s_wind_strength_settings
{
	real minimum_strength;
	real maximum_strength;
	real yaw_range;
	real vertical_angle_span;
};

void level_wind_sample_noise(vector3f *out, real const *position, real scale, real noise_rate);

/* These fields of the wind tag control noise and damping. */
struct s_wind_noise_settings
{
	s_wind_strength_settings strength_settings;
	real noise_scale;
	real noise_rate;
	real damping;
};

// Gets the wind of a source at a position: its direction mixed with noise. k_wind_keep_direction_flag keeps the
// direction at full strength under the noise, k_wind_apply_damping_flag applies the tag's damping.
// A source that is not active gives zero.
// @retail 0x211b70
void level_wind_sample_cell(short cell_index, real const *position, byte flags, vector3f *out)
{
	// Taking the address of the wind flags keeps them on the stack to match the original's code.
	byte const *flags_reference = &flags;
	byte mode = *flags_reference;
	if (cell_index >= 0 && cell_index < g_level_wind.cell_field.cell_count)
	{
		s_wind_cell *cell = &g_level_wind.cell_field.cells[cell_index];
		if (cell->active)
		{
			s_structure_bsp_tag *structure = g_loaded_level_section;
			s_wind_noise_settings *tag = (s_wind_noise_settings *)
				g_tag_instances[structure->weathers[cell_index].wind_tag_index & k_tag_index_mask].bytes;
			real direction_reduction = 0.0f;
			if (!(mode & k_wind_keep_direction_flag))
				direction_reduction = tag->noise_scale;
			vector3f noise;
			level_wind_sample_noise(&noise, position, tag->noise_scale * cell->strength, tag->noise_rate);
			out->i = cell->direction.i * (1.0f - direction_reduction) + noise.i;
			out->j = cell->direction.j * (1.0f - direction_reduction) + noise.j;
			out->k = cell->direction.k * (1.0f - direction_reduction) + noise.k;
			if (mode & k_wind_apply_damping_flag)
			{
				out->i *= 1.0f - tag->damping;
				out->j *= 1.0f - tag->damping;
				out->k *= 1.0f - tag->damping;
			}
		}
		else
			*out = *g_real_math_zero_vector3d;
	}
	else
		*out = *g_real_math_zero_vector3d;
}

// Writes the wind at the given position to out and always returns false.
// physics_move_point takes the false to mean that the point is not in water.
// The location's cluster selects the wind source.
// @retail 0x211b30
bool level_wind_sample_location(byte const *location, real const *position, byte flags, vector3f *out)
{
	short index = NONE;
	// The caller passes the location record as bytes. Its cluster is the region containing the point.
	short cluster = ((s_location const *)location)->cluster_index;
	if (cluster != NONE)
	{
		s_level_cluster *clusters = g_loaded_level_section->clusters;
		index = (word)clusters[cluster].weather_index;
	}
	level_wind_sample_cell((short)index, position, flags, out);
	return false;
}

// Returns a step of fixed size with a random sign.
static inline real random_step(void)
{
	return random_index(&g_random_seeds->local_seed, 2) ? k_wind_random_step : -k_wind_random_step;
}

// Advances the wind by one update: moves the noise on and lets the strength, yaw and pitch of each source
// wander by a small random step within the limits of its tag.
// @retail 0x2118c0
void level_wind_update(void)
{
	s_structure_bsp_tag *structure = g_loaded_level_section;
	short i;

	g_level_wind.cell_field.tick++;

	// As in the original, a palette with more than k_wind_cell_limit entries runs past cells.
	for (i = 0; i < structure->weather_count; i++)
	{
		s_weather_palette_entry *source = &structure->weathers[i];
		s_wind_cell *cell = &g_level_wind.cell_field.cells[i];

		if (source->wind_tag_index != NONE)
		{
			s_wind_strength_settings *tag = (s_wind_strength_settings *)
				g_tag_instances[source->wind_tag_index & k_tag_index_mask].bytes;
			vector3f const &direction = source->wind_direction;
			vector2f angles;
			real scale;

			cell->strength_fraction += random_step();
			cell->strength_fraction = pin_real(cell->strength_fraction, 0.0f, 1.0f);

			cell->pitch_variation += random_step();
			cell->pitch_variation = pin_real(cell->pitch_variation, -1.0f, 1.0f);

			cell->yaw_variation += random_step();
			cell->yaw_variation = pin_real(cell->yaw_variation, -1.0f, 1.0f);

			cell->strength = (tag->maximum_strength - tag->minimum_strength) * cell->strength_fraction +
				tag->minimum_strength;

			vector3f_get_yaw_and_pitch(&angles, &direction);
			angles.j += tag->vertical_angle_span * cell->pitch_variation * k_wind_half_span;

			direction_from_angles(&cell->direction, angles.i + cell->yaw_variation * tag->yaw_range * k_wind_half_span, angles.j);

			scale = source->wind_scale * cell->strength;
			cell->direction.i *= scale;
			cell->direction.j *= scale;
			cell->direction.k *= scale;

			cell->active = true;
		}
		else
		{
			cell->active = false;
		}
	}

	g_level_wind.cell_field.cell_count = (short)structure->weather_count;
}

/* Builds the noise table that sampling adds to the wind. Each of three bands has eight rows
   of eight samples. Sample 0 of each row is a random direction. Samples 1 to 7 follow a cubic
   curve through the first samples of the previous, current and next two rows, wrapping
   within the band. */
// @retail 0x211cc0
void level_wind_initialize_noise(void)
{
	// Seed the first sample of each row, drawing one direction per band.
	dword *seed = &g_random_seeds->deterministic_seed;
	short row_index = 0;
	short sample;
	short band;

	do
	{
		band = 0;

		do
		{
			*seed = *seed * (long)k_random_multiplier + (long)k_random_increment;
			g_level_wind.cell_field.noise[band * k_wind_rows_per_band + row_index][0] =
				g_random_unit_vector_table[(short)(((*seed >> (long)k_random_result_shift) * k_random_unit_vector_count)
					>> (long)k_random_result_shift)];
			band++;
		}
		while (band < k_wind_band_count);

		row_index++;
	}
	while (row_index < k_wind_rows_per_band);

	// Fill each row from its neighbors, wrapping within the same band.
	row_index = 0;

	do
	{
		word previous_row = (word)((row_index - 1) & k_wind_row_mask);
		word next_row = (word)((row_index + 1) & k_wind_row_mask);
		word following_row = (word)((row_index + 2) & k_wind_row_mask);

		sample = 1;

		do
		{
			real t = (real)sample * k_wind_sample_step + (real)row_index;

			band = 0;

			do
			{
				real previous = (real)(row_index - 1);
				long band_start = band * k_wind_rows_per_band;
				long knot;
				// Reuse one stack slot for the three wrapped row indices.
				long &knot_row = knot;

				knot_row = following_row;
				knot_row += band_start;
				long row3 = knot_row;
				knot_row = next_row;
				knot_row += band_start;
				long row2 = knot_row;
				knot_row = previous_row;
				knot_row += band_start;

				vector3f *p3 = g_level_wind.cell_field.noise[row3];
				vector3f *p2 = g_level_wind.cell_field.noise[row2];
				vector3f *p1 = &g_level_wind.cell_field.noise[band * k_wind_rows_per_band + row_index][0];
				vector3f *p0 = g_level_wind.cell_field.noise[knot_row];
				vector3f *out = &g_level_wind.cell_field.noise[band * k_wind_rows_per_band + row_index][sample];
				real ta = t - (previous + 2.0f);
				real tb = t - (previous + 1.0f);
				real tc = t - previous;
				long i;

				for (i = 0; i < (long)(sizeof(out->n) / sizeof(out->n[0])); i++)
				{
					real third_difference = p3->n[i];
					real second_difference = p2->n[i];
					real first_difference = p1->n[i];
					real first_value = p0->n[i];

					/* Form the forward differences. Subtract neighboring samples, then neighboring
					   differences. Repeat once more to get the third difference. */
					third_difference -= second_difference;
					second_difference -= first_difference;
					first_difference -= first_value;
					third_difference -= second_difference;
					second_difference -= first_difference;
					third_difference -= second_difference;
					out->n[i] = ((third_difference * ta * (1.0f / 3.0f) + second_difference) * tb * 0.5f + first_difference) * tc + first_value;
				}

				band++;
			}
			while (band < k_wind_band_count);

			sample++;
		}
		while (sample < k_wind_samples_per_row);

		row_index++;
	}
	while (row_index < k_wind_rows_per_band);
}

/* Adds up one vector from each band of the noise table and scales the sum by a third of scale. The tick, the
   band's speed, the noise rate and one coordinate of the position choose the vector. Adding 2 to the power of 23
   to the absolute value puts the low six bits of the rounded sample number in the index for that band. */
// @retail 0x211fd0
void level_wind_sample_noise(vector3f *out, real const *position, real scale, real noise_rate)
{
	// The sample positions advance along x, y and z at these speeds in world units per tick when noise_rate is 1.
	real distances_per_tick[k_wind_band_count] = { 0.1f, 0.2f, 0.07f };
	short i;

	*out = *g_real_math_zero_vector3d;
	scale *= 1.0f / 3.0f;

	for (i = 0; i < k_wind_band_count; i++)
	{
		real sample = ((real)g_level_wind.cell_field.tick * distances_per_tick[i] * noise_rate + position[i]) * k_wind_samples_per_unit;
		short index;

		// Clearing the sign bit takes the absolute value before rounding.
		*(dword *)&sample &= k_wind_sample_magnitude_mask;
		sample += k_wind_rounding_bias;
		index = *(dword *)&sample & k_wind_sample_mask;

		// Index all 64 samples of this band from the start of its first row.
		out->i += g_level_wind.cell_field.noise[i * k_wind_rows_per_band][index].i;
		out->j += g_level_wind.cell_field.noise[i * k_wind_rows_per_band][index].j;
		out->k += g_level_wind.cell_field.noise[i * k_wind_rows_per_band][index].k;
	}

	out->i *= scale;
	out->j *= scale;
	out->k *= scale;
}

// Writes the point at parameter on the cubic through p0, p1, p2 and p3.
// The first sample is at start. Each successive sample is step farther along.
// Repeated subtraction of neighboring values gives the three forward differences.
// @retail 0x212100
void point3d_interpolate_cubic(point3f *out, point3f const *p0, point3f const *p1, point3f const *p2, point3f const *p3, real start, real step, real parameter)
{
	long i;

	for (i = 0; i < (long)(sizeof(out->n) / sizeof(out->n[0])); i++)
	{
		real x3 = p3->n[i];
		real x2 = p2->n[i];
		real x1 = p1->n[i];
		real x0 = p0->n[i];
		x3 -= x2;
		x2 -= x1;
		x1 -= x0;
		x3 -= x2;
		x2 -= x1;
		x3 -= x2;
		out->n[i] = ((x3 * (parameter - (step * 2.0f + start)) / (step * 3.0f) + x2) * (parameter - (start + step)) / (step * 2.0f) + x1) * (1.0f / step) * (parameter - start) + x0;
	}
}
