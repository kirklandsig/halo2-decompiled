#ifndef PARTICLE_PROPERTIES_H
#define PARTICLE_PROPERTIES_H

#include "base_definitions.h"

struct s_tag_data
{
	long size;
	byte *address;
};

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
