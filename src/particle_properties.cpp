// Evaluates the properties of particle systems (rate, size, color and so on). A property is a curve over one
// of the particle inputs, with a second input to blend between two curves and a third to change the result.

#include "particle_properties.h"
#include "base_definitions.h"
#include "tag_function.h"
#include "tag_function_data.h"
#include "particle_records.h"

// @flags /O2 /Ob1 /arch:SSE /Gr

#define k_particle_rate_intervals_per_second 30.f

// Returns one of the input values cached for this particle.
PRIVATE inline real particle_property_input(real const *values, short input_index)
{
	return values[input_index];
}

// Evaluates the curve at input and stores the value in result. For a curve with two ranges, range blends between them.
// The value of a numeric curve is mapped to its bounds. A color curve needs the fraction itself.
// This function and particle_evaluate_color_property use s_function_data to read the curve header from a generic
// tag data block.
PRIVATE __forceinline void particle_property_evaluate(s_tag_data const *function, real input, real range, real &result)
{
	result = tag_function_evaluate_fraction(function, input, range);
	s_function_header const *header = ((s_function_data const *)function)->header;
	if (!(header->flags & k_function_output_kind_mask))
	{
		real lower = header->minimum;
		real upper = header->maximum;
		if (result < 0.f)
			result = 0.f;
		else if (result > 1.f)
			result = 1.f;
		result = lower + (upper - lower) * result;
	}
}

// Evaluates a property that is a number. values holds the inputs (e_particle_input).
// Both input_index and range_index must be valid even for constants.
// @retail 0x246cd0
real particle_evaluate_scalar_property(s_particle_property const *property, real const *values)
{
	real result;
	particle_property_evaluate(&property->function,
		particle_property_input(values, property->input_index), particle_property_input(values, property->range_index), result);
	short modifier_index = property->modifier_index;
	if (modifier_index != NONE && modifier_index >= 0)
	{
		switch (property->modifier)
		{
		case _particle_modifier_add:
			result = values[modifier_index] + result;
			break;
		case _particle_modifier_multiply:
			result = values[modifier_index] * result;
			break;
		}
	}
	return result;
}

// Evaluates a property that is a color: the curve's value, changed by the modifier, picks the color.
// @retail 0x246d80
void particle_evaluate_color_property(s_particle_property const *property, real const *values, color3f *color)
{
	s_function_header const *header = ((s_function_data const *)&property->function)->header;
	real range;
	if (header->flags & k_function_has_two_ranges_flag)
		range = values[property->range_index];
	else
		range = 0.f;
	real input;
	if (header->type != _function_constant)
		input = values[property->input_index];
	else
		input = 0.f;
	real result = tag_function_evaluate_fraction(&property->function, input, range);
	short modifier_index = property->modifier_index;
	if (modifier_index != NONE && modifier_index >= 0)
	{
		switch (property->modifier)
		{
		case _particle_modifier_add:
			result = values[modifier_index] + result;
			break;
		case _particle_modifier_multiply:
			result = values[modifier_index] * result;
			break;
		}
	}
	tag_function_get_color(&property->function, result, color);
}

// Returns how many particles an emitter makes per second. The property gives the number per 1/30 second.
// @retail 0x247100
real particle_emitter_get_rate(s_particle_emitter_definition const *definition, real const *values)
{
	return particle_evaluate_scalar_property(&definition->rate, values) * k_particle_rate_intervals_per_second;
}
