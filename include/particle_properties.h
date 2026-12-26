#ifndef PARTICLE_PROPERTIES_H
#define PARTICLE_PROPERTIES_H
// A property of a particle that changes with one of the 17 particle inputs, such as the particle's age or a
// random number: a curve from the particle's tags and which inputs to use with it.

#include "base_definitions.h"

/* a block of data in a tag, here the curve */
struct s_tag_data
{
	long size;
	byte *address;
};

/* The numbers that a property can change with. particle_evaluate_input (src/particle_property_inputs.cpp) works them
   out. */
enum e_particle_input
{
	_particle_input_age = 0,  /* 0 at birth, 1 at the end */
	_particle_input_system_age_at_birth = 1,
	_particle_input_random_0 = 2,  /* of the particle; so are 1 to 3 */
	_particle_input_random_1 = 3,
	_particle_input_system_age = 4,
	_particle_input_system_random_0 = 5,
	_particle_input_system_random_1 = 6,
	_particle_input_distance_fade = 7,
	_particle_input_game_time = 8,  /* seconds */
	_particle_input_effect_scale_a = 9,
	_particle_input_effect_scale_b = 10,
	_particle_input_rotation = 11,  /* turns, 0 to 1 */
	_particle_input_rotation_along_view = 12,  /* less, the further the particle is from the middle of the view */
	_particle_input_rotation_across_view = 13,  /* more, the further it is to the side */
	_particle_input_random_2 = 14,
	_particle_input_random_3 = 15,
	_particle_input_location_random = 16,
	k_particle_input_count = 17,
};

/* Sets of inputs, bit n for input n. The first two make up all. A change of the system or of the location makes
   some of the others wrong, and also some of the particle's. */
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

/* The function gives the property for one input, or for two if it has two ranges: range_index blends between them.
   The modifier then changes the result by another input. A negative modifier_index switches it off. */
struct s_particle_property
{
	short input_index;  /* e_particle_input, as the other two */
	short range_index;
	word modifier;
	short modifier_index;
	s_tag_data function;
};

/* Evaluates a property that is a number. values holds all inputs that the property needs. */
real particle_evaluate_scalar_property(s_particle_property const *property, real const *values);

struct color3f;
struct s_particle_emitter_definition;

/* Evaluates a property that is a color: the curve's value, changed by the modifier, picks the color. */
void __fastcall particle_evaluate_color_property(
	s_particle_property const *property, real const *values, color3f *color);

/* Returns how many particles an emitter makes per second. The property gives the number per 1/30 second. */
real __fastcall particle_emitter_get_rate(s_particle_emitter_definition const *definition, real const *values);

#endif
