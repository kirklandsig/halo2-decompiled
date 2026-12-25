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

/* input_index selects the curve input. For a curve with two ranges, range_index selects the blend.
   A negative modifier_index disables the modifier. Otherwise modifier 1 adds the selected input to
   the result and modifier 2 multiplies the result by it. */
struct s_particle_property
{
	short input_index;
	short range_index;
	word modifier;
	short modifier_index;
	s_tag_data function;
};

real particle_evaluate_scalar_property(s_particle_property const *property, real const *values);

struct color3f;
struct s_particle_rate_definition;

/* Evaluates a property that is a color: the curve's value, changed by the modifier, picks the color. */
void __fastcall particle_evaluate_color_property(
	s_particle_property const *property, real const *values, color3f *color);

/* Returns how many particles an emitter makes per second. The property gives the number per 1/30 second. */
real __fastcall particle_emitter_get_rate(s_particle_rate_definition const *definition, real const *values);

#endif
