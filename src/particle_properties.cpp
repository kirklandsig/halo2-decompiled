// Evaluates the properties of particle systems (rate, size, color and so on). A property is a curve over one
// of the particle inputs, with a second input to blend between two curves and a third to change the result.

#include "particle_properties.h"
#include "base_definitions.h"
#include "globals.h"

// @flags /O2 /Ob1 /arch:SSE /Gr

// Bit 0 selects two ranges. Type 1 ignores the main input and returns the blend input for two
// ranges or zero for one. When the high four bits of flags are zero, the scalar evaluator clamps
// this fraction to [0, 1] and maps it from lower to upper.
struct s_particle_property_header
{
	byte type;
	byte flags;
	byte unknown02[2];
	real lower;
	real upper;
};

real tag_function_evaluate_fraction(void const *function, real input, real range);
void tag_function_get_color(s_tag_data const *function, real input, color3f *color);

PRIVATE inline real particle_property_input(real const *values, short index)
{
	return values[index];
}

PRIVATE __forceinline void particle_property_evaluate(s_tag_data const *function, real input, real range, real &result)
{
	result = tag_function_evaluate_fraction(function, input, range);
	s_particle_property_header const *header = (s_particle_property_header const *)function->address;
	if (!(header->flags & 0xf0))
	{
		real lower = header->lower;
		real upper = header->upper;
		if (result < 0.f)
			result = 0.f;
		else if (result > 1.f)
			result = 1.f;
		result = lower + (upper - lower) * result;
	}
}

// Evaluates a property that is a number, scaled to the curve's output range. values holds the 17 particle
// inputs (particle_evaluate_inputs). Modifier 1 adds the input at modifier_index to the result, 2 multiplies
// by it.
// @retail 0x246cd0
real particle_evaluate_scalar_property(s_particle_property const *property, real const *values)
{
	real result;
	particle_property_evaluate(&property->function,
		particle_property_input(values, property->input_index), particle_property_input(values, property->range_index), result);
	short index = property->modifier_index;
	if (index != NONE && index >= 0)
	{
		switch (property->modifier)
		{
		case 1: result = values[index] + result; break;
		case 2: result = values[index] * result; break;
		}
	}
	return result;
}

// Evaluates a property that is a color: the curve's value, changed by the modifier, picks the color.
// @retail 0x246d80
void particle_evaluate_color_property(s_particle_property const *property, real const *values, color3f *color)
{
	s_particle_property_header const *header = (s_particle_property_header const *)property->function.address;
	real range;
	if (header->flags & 1)
		range = values[property->range_index];
	else
		range = 0.f;
	real input;
	if (header->type != 1)
		input = values[property->input_index];
	else
		input = 0.f;
	real result = tag_function_evaluate_fraction(&property->function, input, range);
	short index = property->modifier_index;
	if (index != NONE && index >= 0)
	{
		switch (property->modifier)
		{
		case 1: result = values[index] + result; break;
		case 2: result = values[index] * result; break;
		}
	}
	tag_function_get_color(&property->function, result, color);
}

struct s_particle_rate_definition
{
	byte unknown00[8];
	s_particle_property rate;
};

// Returns how many particles an emitter makes per second. The property gives the number per 1/30 second.
// @retail 0x247100
real particle_emitter_get_rate(s_particle_rate_definition const *definition, real const *values)
{
	return particle_evaluate_scalar_property(&definition->rate, values) * 30.f;
}
