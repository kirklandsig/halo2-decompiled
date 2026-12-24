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

/* The curve is evaluated at the input input_index, and the input range_index blends the curve's two ranges.
   With a modifier of 1 the input modifier_index is added to the result, with 2 the result is multiplied by
   it. */
struct s_particle_property
{
	short input_index;
	short range_index;
	word modifier;
	short modifier_index;
	s_tag_data function;
};

real particle_evaluate_scalar_property(s_particle_property const *property, real const *values);

#endif
