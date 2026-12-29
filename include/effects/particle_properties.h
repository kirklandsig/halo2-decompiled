/* Particle tags describe changing colors, sizes and emission rates with curves. A curve can use
   one input for its value, another to blend two ranges and a third to modify the result. */

#ifndef PARTICLE_PROPERTIES_H
#define PARTICLE_PROPERTIES_H

#include "base_definitions.h"
#include "tag_data.h"

/* Inputs to particle properties, also used as bit positions in the cache masks. */
enum e_particle_input
{
	_particle_input_age = 0,  /* fraction of a lifetime elapsed, including any initial age from emission */
	_particle_input_system_age_at_birth = 1,
	_particle_input_random_0 = 2,  /* random_0 through random_3 use the particle's four seeds divided by 65535. */
	_particle_input_random_1 = 3,
	_particle_input_system_age = 4,
	_particle_input_system_random_0 = 5,
	_particle_input_system_random_1 = 6,
	_particle_input_distance_fade = 7,
	_particle_input_game_time = 8,  /* seconds */
	_particle_input_effect_scale_a = 9,
	_particle_input_effect_scale_b = 10,
	_particle_input_rotation = 11,  /* turns, 0 to 1 */
	_particle_input_rotation_along_view = 12,  /* Turns times the projection onto the camera's forward axis
	   of the normalized difference between the stored particle position and the camera position.
	   The particle position can be relative to the emitter. The result wraps to the range from 0 to 1.
	   Without a particle or location the result is zero. */
	_particle_input_rotation_across_view = 13,  /* The same with the camera's left axis. */
	_particle_input_random_2 = 14,
	_particle_input_random_3 = 15,
	_particle_input_location_random = 16,  /* the location's random byte divided by 255, at most 254/255 */
	k_particle_input_count = 17,
};

/* The first two masks split per-particle inputs from those shared at a location. The last
   two flag inputs to recompute when switching systems or locations. */
enum
{
	k_particle_inputs_of_particle = 0xf80f,
	k_particle_inputs_shared = 0x107f0,  /* by all particles of a location */
	k_particle_inputs_all = 0x1ffff,
	k_particle_inputs_of_system = 0x670,
	k_particle_inputs_of_location = 0x13080,
};

enum
{
	_particle_modifier_none = 0,
	_particle_modifier_add = 1,
	_particle_modifier_multiply = 2,
};

/* input_index selects the input to the curve. For a curve with two ranges, range_index selects
   the input that blends between them. A negative modifier_index disables the modifier. */
struct s_particle_property
{
	short input_index; /* All three indices select e_particle_input values. */
	short range_index;
	word modifier; /* Add or multiply after evaluating the curve. */
	short modifier_index;
	s_tag_data function;
};

struct color3f;
struct s_particle_emitter_definition;

/* Evaluates a scalar property from the e_particle_input values and returns the result. Maps the
   curve fraction to its numeric bounds before applying the modifier. Both input_index and
   range_index must index values, even for a constant or a single range. */
real particle_evaluate_scalar_property(s_particle_property const *property, real const *values);

/* Evaluates a color property from the e_particle_input values and writes the result to color.
   Applies the modifier to the curve fraction before selecting the color. */
void __fastcall particle_evaluate_color_property(
	s_particle_property const *property, real const *values, color3f *color);

/* Returns how many particles an emitter makes per second. The property gives the number per 1/30 second. */
real __fastcall particle_emitter_get_rate(s_particle_emitter_definition const *definition, real const *values);

#endif
