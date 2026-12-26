// @flags /O2 /arch:SSE /Gr
// Sound transmission from source to listener, and the effect parameters sent to the sound processor.

#include "base_definitions.h"
#include "array_construction.h"
#include "globals.h"
#include "real_math_types.h"
#include "local_cameras.h"
#include "particle_properties.h"
#include <math.h>
#include "bit_vector.h"
#include <string.h>

#include "sound_transmission_and_effects.h"
#include "tag_function.h"
#include "tag_function_data.h"
#include "x87_round.h"
#include "layout_checks.h"
#include "network_voice.h"
#include "structure_geometry.h"
#include "sound_dsp_fixed_point.h"
#include "render_light_setup.h"
#include "sound_speaker_gains.h"
#include "sound_effects_image.h"
#include "sound_playback_lookup.h"
#include "sound_default_platform_playback.h"
#include "sound_source_updates.h"
#include "structure_cluster_portals.h"
#include "breakable_surface_groups.h"
#include "breakable_surface_state.h"
#include "collision_bsp_queries.h"
#include "object_transforms.h"
#include "havok_default_construction.h"
#include "object_looping_sound_lifecycle.h"
#include "sound_playback.h"
#include "sound_cluster_audibility.h"

enum
{
	_sound_description_for_component_1 = 4,
	_sound_description_for_unsupported_component = 10,
	k_effect_source_function_flag = 1,
	k_effect_source_index_shift = 1,
	k_effect_buffer_word_count = 0x100,
	k_effect_word_shift = 2,

	k_bsp_trace_entering_solid_flag = 1,
	k_breakable_surface_slot_count = 0x100,
	k_breakable_surface_mask_offset = 1,
	k_sound_mask_bits_per_word = 32,
	k_door_side_count = 2,

	_portal_distance_attenuation = 0,
	_portal_door_occlusion,
	k_portal_result_count
};

#define k_minimum_sound_path_distance 0.001f

/* The listener test reads the spatialization mode and leaf of the source location. */
struct s_sound_transmission_view
{
	byte flags;	/* the first byte of e_sound_location_flag */
	byte unknown01[2];
	byte spatialization : 4;	/* e_sound_spatialization */
	byte requested_spatialization : 4;
	byte unknown04[0x28 - 4];
	long leaf_index;
	short cluster_index;
};

CHECK_OFFSET(s_sound_transmission_view, leaf_index, 0x28);
CHECK_OFFSET(s_sound_transmission_view, cluster_index, 0x2c);

/* A missing listener is unreachable. Only sounds in the world that are not ambient require two valid clusters
   and either a shared leaf, a shared cluster or a scaled cluster distance within reach.
   sound_source_find_listener scales by the listener distance divided by the sound's maximum distance. */
// @retail 0x221da0
bool sound_listener_is_unreachable(long listener_index, s_sound_transmission_view const *sound, real scale)
{
	bool result = listener_index == NONE;
	if (!result && !(sound->flags & _sound_location_ambient_flag))
	{
		byte spatialization = sound->spatialization;
		if (spatialization == _sound_spatialization_in_world)
		{
			result = spatialization;	/* In-world is nonzero. Assume unreachable until the cluster test succeeds. */
			s_local_camera *camera = local_camera_get(listener_index);
			short cluster_index = sound->cluster_index;
			if (cluster_index != NONE)
			{
				short camera_cluster = camera->cluster_index;
				if (camera_cluster != NONE &&
					(camera->leaf_index == sound->leaf_index || camera_cluster == cluster_index ||
					sound_cluster_pair_distance((s_structure_bsp_view *)g_loaded_level_section,
						camera_cluster, cluster_index) * scale < k_sound_out_of_reach_distance))
					result = false;
			}
		}
	}
	return result;
}

/* Returns the gain of one of the five speakers for a direction, from 0 to 1, or 1 for any other number. */
// @retail 0x222250
real sound_effect_speaker_gain(vector3f const *direction, long speaker)
{
	real result = 1.0f;

	if (CLAMP_TO_RANGE(speaker, 0, k_sound_speaker_count - 1) == speaker)
	{
		vector3f normal = *direction;

		vector3f_normalize_get_length(&normal);
		result = sound_speaker_get_gain((point3f const *)&normal, speaker, true);
		result = CLAMP_TO_RANGE(result, 0.0f, 1.0f);
	}
	return result;
}

// Sound processor parameter blocks

/* The start of a block of effect parameters, which sound_driver_apply_effect_blocks reads. effect_mask has a
   bit for each effect of the sound processor that the block goes to, offset is the place in the effect's
   memory, and size is the number of bytes that follow. */
struct s_effect_data_header
{
	dword effect_mask;
	byte flags;	/* e_sound_effect_data_flag */
	byte unknown05[3];
	word offset;
	word size;
};

CHECK_SIZE(s_effect_data_header, 0xc);

struct s_effect_data_block
{
	s_effect_data_header header;
	long parameters[1];  // Variable length. A whole effect starts with a description type.
};

enum e_effect_parameter_type
{
	_effect_parameter_integer,
	_effect_parameter_real
};

/* a parameter of an effect component */
struct s_effect_parameter
{
	long type;	/* e_effect_parameter_type */
	real default_value;
	real minimum;
	real maximum;
};

/* a component of a sound effect: the name of its effect, the start of its block, and its parameters */
struct s_effect_component
{
	long name;
	s_effect_data_header header;
	long parameter_count;
	s_effect_parameter *parameters;
};

/* the components of a sound effect definition */
struct s_effect_components
{
	long count;
	s_effect_component *components;
};

/* The function maps effect inputs to a parameter. Its period is in seconds. */
struct s_effect_function
{
	short input;	/* e_effect_input */
	short range_input;
	s_tag_data curve;
	real period;
};

// Each set bit in parameter_mask consumes one source byte. The low bit selects functions
// or constants and the remaining bits give the index in that array.
struct s_effect_component_overrides
{
	long function_count;
	s_effect_function *functions;
	long constant_count;
	real *constants;
	long source_count;
	char *sources;
	dword parameter_mask;
};

/* a template's settings for the components that component_mask has a bit for */
struct s_effect_overrides
{
	long count;
	s_effect_component_overrides *components;
	byte unknown08[8];
	dword component_mask;
};

/* Builds parameters for one speaker or all speakers (NONE). Each curve converts seconds to a fraction
   of its own period. A single speaker also scales positional gain by its directional gain.
   Partial writes encode reals in 24-bit fixed point. Whole effects keep reals and start with a type. */
// @retail 0x2222c0
void sound_effect_build_component_block(s_effect_component const *component, s_effect_component_overrides const *overrides,
	s_effect_inputs const *inputs, long speaker, s_effect_data_block *block)
{
	long source_index = 0;
	long parameter_index;

	// Select the processor effects that receive this block for the requested speaker.
	block->header = component->header;
	block->header.effect_mask = sound_effect_get_dsp_mask(component->name, speaker);

	// Whole effects carry a description type before the first parameter.
	if (component->header.flags & _sound_effect_data_whole_effect_flag)
	{
		long effect_type = NONE;

		switch (component->name)
		{
		case _sound_effect_component_unsupported:
			effect_type = _sound_description_for_unsupported_component;
			break;
		case _sound_effect_component_1:
			effect_type = _sound_description_for_component_1;
			break;
		}
		block->parameters[0] = effect_type;
	}

	/* Each parameter has its default, a constant of the template or the result of a function. */
	for (parameter_index = 0; parameter_index < component->parameter_count; parameter_index++)
	{
		s_effect_parameter const *parameters = component->parameters;
		s_effect_parameter const *parameter = &parameters[parameter_index];
		real parameter_value = parameter->default_value;

		if (overrides && (overrides->parameter_mask & (1 << parameter_index)))
		{
			char const &source = overrides->sources[source_index];

			if (source & k_effect_source_function_flag)
			{
				s_effect_function const *function = &overrides->functions[source >> (long)k_effect_source_index_shift];
				short input = function->input;

				// A second input blends between the two ranges of a curve.
				real curve_input = inputs->values[input];
				real range_blend = TEST_FIELD_BIT(((s_function_header const *)function->curve.address)->flags &
					k_function_has_two_ranges_flag) ? inputs->values[function->range_input] : 0.0f;

				// Wrap time to a fraction of a cycle and adjust positional gain for this speaker.
				if (input == _effect_input_time)
				{
					curve_input = fmodf(curve_input / function->period, 1.0f);
				}
				if (speaker != NONE && input == _effect_input_position_gain)
				{
					curve_input *= sound_effect_speaker_gain(&inputs->direction, speaker);
				}

				// Apply the same conversions to the blend input when the curve uses it.
				if (TEST_FIELD_BIT(((s_function_header const *)function->curve.address)->flags &
					k_function_has_two_ranges_flag))
				{
					short range_input = function->range_input;

					if (range_input == _effect_input_time)
					{
						range_blend = fmodf(range_blend / function->period, 1.0f);
					}
					if (speaker != NONE && range_input == _effect_input_position_gain)
					{
						range_blend *= sound_effect_speaker_gain(&inputs->direction, speaker);
					}
				}
				parameter_value = tag_function_evaluate(&function->curve, curve_input, range_blend);
			}
			else
			{
				parameter_value = overrides->constants[source >> (long)k_effect_source_index_shift];
			}
			source_index++;
		}

		// Clamp before encoding. Whole effects take reals directly, partial writes take fixed point.
		parameter_value = CLAMP_TO_RANGE(parameter_value, parameter->minimum, parameter->maximum);
		if (component->header.flags & _sound_effect_data_whole_effect_flag)
		{
			switch (parameter->type)
			{
			case _effect_parameter_integer:
				block->parameters[parameter_index + 1] = real_to_long(parameter_value);
				break;
			case _effect_parameter_real:
				*(real *)&block->parameters[parameter_index + 1] = parameter_value;
				break;
			}
		}
		else
		{
			switch (parameter->type)
			{
			case _effect_parameter_integer:
				block->parameters[parameter_index] = real_to_long(parameter_value);
				break;
			case _effect_parameter_real:
				block->parameters[parameter_index] = sound_dsp_encode_fixed24(parameter_value);
				break;
			}
		}
	}
}

// Count components once even when one emits four speaker blocks.
// Round each block up to the next 32-bit boundary without counting the padding in buffer_size.
// @retail 0x2225a0
void sound_effect_build_dsp_buffer(s_effect_overrides const *overrides, s_effect_components const *components,
	s_effect_inputs const *inputs, long *buffer, long *buffer_size)
{
	long word_offset = 0;
	long override_index = 0;
	long component_index;

	buffer[0] = components->count;
	*buffer_size = sizeof(buffer[0]);
	for (component_index = 0; component_index < components->count; component_index++)
	{
		s_effect_component const *component = &components->components[component_index];
		s_effect_component_overrides const *component_overrides = NULL;
		bool by_speaker;
		long speaker;
		long speaker_count;

		if (overrides->component_mask & (1 << component_index))
		{
			component_overrides = &overrides->components[override_index++];
		}
		by_speaker = false;
		if (component->name == _sound_effect_component_speakers)
		{
			by_speaker = true;
		}
		speaker_count = by_speaker ? k_sound_corner_speaker_count : 0;
		// NONE to zero makes one pass for a component shared by all speakers.
		for (speaker = by_speaker ? 0 : NONE; speaker < speaker_count; speaker++)
		{
			sound_effect_build_component_block(component, component_overrides, inputs, speaker,
				(s_effect_data_block *)&buffer[word_offset + 1]);
			*buffer_size += ((s_effect_data_block *)&buffer[word_offset + 1])->header.size +
				(long)sizeof(s_effect_data_header);
			word_offset += (((s_effect_data_block *)&buffer[word_offset + 1])->header.size +
				(long)(sizeof(s_effect_data_header) + sizeof(long) - 1)) >> k_effect_word_shift;
		}
	}
}

// Routing reads the name at offset 8 of the first entry, after its components block.
struct s_sound_effect_entry
{
	byte unknown00[8];
	long name;
};

struct s_sound_effect_tag_view
{
	byte unknown00[0x14];
	long entry_count;
	union
	{
		s_sound_effect_entry *entries;
		s_effect_components *components;
	};
};

// Playback supplies an effect tag and overrides for its components.
struct s_playback_sound_effect
{
	byte unknown00[4];
	long definition_tag_index;
	byte unknown08[0x20 - 8];
	long override_count;
	s_effect_overrides *overrides;
};

/* Platform playback settings. */
struct s_platform_playback_view
{
	byte unknown00[0x14];
	long filter_count;
	void *filters;
	long pitch_lfo_count;
	void *pitch_lfos;
	long combined_lfo_count;
	void *combined_lfos;
	long effect_count;
	s_playback_sound_effect *effects;
};
CHECK_OFFSET(s_platform_playback_view, effect_count, 0x2c);

/* a play state (s_sound_play_state) */
struct s_sound_effect_request
{
	dword flags;	/* e_sound_play_state_flag */
	byte unknown04[0x8e - 4];
	short requested_buffer_index;
	char mixbin;
	byte unknown91[0x98 - 0x91];
	long platform_playback;
};

CHECK_OFFSET(s_sound_effect_request, requested_buffer_index, 0x8e);
CHECK_OFFSET(s_sound_effect_request, platform_playback, 0x98);

static inline s_playback_sound_effect *sound_effect_source_get_template(s_platform_playback_view *source)
{
	return source->effect_count > 0 ? source->effects : NULL;
}

// Sets the voice effect and the mix bin of a sound that is about to start, from the first component of its
// effect. The selected playback takes precedence over the default.
// @retail 0x2226b0
void sound_effect_set_request_routing(long tag_index, s_sound_effect_request *request)
{
	long handle = (request->flags & _sound_play_state_has_platform_playback_flag) ? request->platform_playback : NONE;
	s_platform_playback_view *playback = (s_platform_playback_view *)sound_get_platform_playback(tag_index, handle);
	s_platform_playback_view *default_playback = (s_platform_playback_view *)sound_get_default_platform_playback(tag_index);
	s_platform_playback_view *source = NULL;

	if (default_playback && default_playback->effect_count > 0)
	{
		source = default_playback;
	}
	if (playback && playback->effect_count > 0)
	{
		source = playback;
	}

	if (source)
	{
		long definition_tag_index = sound_effect_source_get_template(source)->definition_tag_index;

		if (definition_tag_index != NONE)
		{
			s_sound_effect_tag_view *definition =
				(s_sound_effect_tag_view *)g_tag_instances[definition_tag_index & 0xffff].bytes;

			if (definition->entry_count > 0)
			{
				s_sound_effect_entry *entry = definition->entries;

				if (entry->name == _sound_effect_component_1)
				{
					short requested_buffer_index = g_sound_effects_image->indices[_image_effect_1];

					if (requested_buffer_index != NONE)
					{
						request->requested_buffer_index = requested_buffer_index;
						request->flags |= _sound_play_state_has_requested_buffer_flag;
					}
				}

				short mixbin = (short)sound_effect_get_mixbin(entry->name);
				if (mixbin != NONE)
				{
					request->mixbin = (char)mixbin;
					request->flags |= _sound_play_state_has_mixbin_flag;
				}
			}
		}
	}
}

// Playback filters, oscillators and sound effects

// The buffer starts with a component count. Its size is measured in bytes.
struct s_sound_effect_buffer
{
	long data[k_effect_buffer_word_count];
	long size;
};

// The driver uses the combined oscillator for both filter cutoff and amplitude.
struct s_sound_playback_effects
{
	dword seed;
	real interpolation;
	long unknown08;  // Both words are cleared with the defaults. The driver skips them.
	long unknown0c;
	void *filter;
	void *pitch_lfo;
	void *combined_lfo;
	s_sound_effect_buffer effect;
};

CHECK_SIZE(s_sound_playback_effects, 0x420);

static inline void *tag_block_get_first(long count, void *elements)
{
	if (CLAMP_TO_RANGE(0, 0, count - 1) == 0)
	{
		return elements;
	}
	return NULL;
}

static inline s_playback_sound_effect const *playback_sound_effect_valid(s_playback_sound_effect const *effect)
{
	s_playback_sound_effect const *result = effect;
	if (effect)
	{
		if (effect->definition_tag_index == NONE || effect->override_count <= 0)
			result = NULL;
	}
	return result;
}

static inline s_effect_components *sound_effect_tag_get_components(long tag_index)
{
	return ((s_sound_effect_tag_view *)g_tag_instances[tag_index & 0xffff].bytes)->components;
}

/* The selected playback can override each default filter or oscillator independently. */
// @retail 0x222770
void sound_playback_build_effects(long tag_index, long handle, s_effect_inputs const *inputs,
	s_sound_playback_effects *effects)
{
	s_platform_playback_view *source;
	s_platform_playback_view *playback = (s_platform_playback_view *)sound_get_platform_playback(tag_index, handle);
	s_platform_playback_view *default_playback = (s_platform_playback_view *)sound_get_default_platform_playback(tag_index);

	source = NULL;

	// Start with the first entry in each block of the sound's default playback.
	if (default_playback)
	{
		void *filter = tag_block_get_first(default_playback->filter_count, default_playback->filters);
		void *pitch_lfo = tag_block_get_first(default_playback->pitch_lfo_count, default_playback->pitch_lfos);
		void *combined_lfo = tag_block_get_first(default_playback->combined_lfo_count, default_playback->combined_lfos);
		s_playback_sound_effect *effect =
			(s_playback_sound_effect *)tag_block_get_first(default_playback->effect_count, default_playback->effects);

		effects->unknown08 = 0;
		effects->unknown0c = 0;
		effects->filter = filter;
		effects->pitch_lfo = pitch_lfo;
		effects->combined_lfo = combined_lfo;
		if (playback_sound_effect_valid(effect))
		{
			source = default_playback;
		}
	}

	// The selected playback replaces only the entries it supplies.
	if (playback && playback != default_playback)
	{
		void *filter = tag_block_get_first(playback->filter_count, playback->filters);
		void *pitch_lfo = tag_block_get_first(playback->pitch_lfo_count, playback->pitch_lfos);
		void *combined_lfo = tag_block_get_first(playback->combined_lfo_count, playback->combined_lfos);
		s_playback_sound_effect *effect =
			(s_playback_sound_effect *)tag_block_get_first(playback->effect_count, playback->effects);

		if (filter)
		{
			effects->filter = filter;
		}
		if (pitch_lfo)
		{
			effects->pitch_lfo = pitch_lfo;
		}
		if (combined_lfo)
		{
			effects->combined_lfo = combined_lfo;
		}
		if (playback_sound_effect_valid(effect))
		{
			source = playback;
		}
	}

	if (source)
	{
		// Either source enables the effect, but the parameters always come from playback.
		s_playback_sound_effect *effect = playback->effect_count > 0 ? playback->effects : NULL;

		sound_effect_build_dsp_buffer(effect->overrides, sound_effect_tag_get_components(effect->definition_tag_index), inputs,
			effects->effect.data, &effects->effect.size);
	}
	else
	{
		effects->effect.size = 0;
	}
}

/* Writes the effect data of playback settings that belong to no sound. Without an effect the buffer is left
   as it is. */
// @retail 0x2228d0
void sound_platform_build_effect_buffer(long handle, s_sound_effect_buffer *buffer, s_effect_inputs const *inputs)
{
	s_platform_playback_view *playback = (s_platform_playback_view *)sound_get_platform_playback(NONE, handle);

	if (playback)
	{
		s_playback_sound_effect *effect =
			(s_playback_sound_effect *)tag_block_get_first(playback->effect_count, playback->effects);

		if (playback_sound_effect_valid(effect))
		{
			sound_effect_build_dsp_buffer(effect->overrides,
				sound_effect_tag_get_components(effect->definition_tag_index), inputs, buffer->data, &buffer->size);
		}
	}
}

// Sound through walls, portals and doors

// Choose the portal whose center is nearest the listener, then measure from the source to its disk.
// The door gain comes from the source cluster.
// Without a portal, return full distance attenuation and zero door occlusion.
// @retail 0x222150
void sound_portal_get_attenuation(long listener_cluster_index, real const *cluster_occlusions,
	point3f const *listener_position, point3f const *sound_position, long sound_cluster_index, real *result)
{
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	real listener_distance;
	long portal_index = sound_cluster_find_nearest_portal(listener_cluster_index, listener_position, &listener_distance);

	if (portal_index != NONE)
	{
		s_structure_portal *portal = &bsp->portals[portal_index];
		real door_occlusion = cluster_occlusions[sound_cluster_index];
		real portal_distance = structure_portal_distance_to_point((s_structure_bsp_planes_view const *)bsp,
			(s_bsp3d_disk const *)portal, sound_position);
		result[_portal_door_occlusion] = door_occlusion;
		result[_portal_distance_attenuation] = (real)(1.0 - 1.0f / (portal_distance + 1.0f));
	}
	else
	{
		result[_portal_distance_attenuation] = 1.0f;
		result[_portal_door_occlusion] = 0.0f;
	}
}

// sound_voices_gather_obstruction_tests gives each buffer or channel a pointer to the
// three consecutive attenuation values beginning at obstruction.
struct s_sound_voice_obstruction_test
{
	long listener_index;
	point3f forward_hit_point;
	point3f reverse_hit_point;
	real forward_hit_fraction;
	real reverse_hit_fraction;
	point3f position;
	real obstruction;
	real portal_attenuation;
	real occlusion;
	long cluster_index;
	long leaf_index;
	bool is_non_spatial;
	bool has_hit;
	bool ignores_obstruction;
	bool skips_collision_traces;
};

CHECK_OFFSET(s_sound_voice_obstruction_test, obstruction, 0x30);
CHECK_OFFSET(s_sound_voice_obstruction_test, cluster_index, 0x3c);
CHECK_SIZE(s_sound_voice_obstruction_test, 0x48);
CHECK_SIZE(s_bsp_trace_result, 0x41c);
CHECK_OFFSET(s_level_cluster, environment_path_index, 0x7a);

PRIVATE inline void sound_obstruction_hit_point(point3f const *point, vector3f const *vector, real fraction, point3f *result)
{
	result->x = vector->i * fraction + point->x;
	result->y = vector->j * fraction + point->y;
	result->z = vector->k * fraction + point->z;
}

// Sounds in the camera's leaf keep their current values. Otherwise the blocked part of the path
// adds to obstruction. Sounds in a different valid cluster also get occlusion and portal attenuation.
// @retail 0x221e30
void sound_voice_test_source_transmission(s_sound_voice_obstruction_test *test, real const *cluster_occlusions,
	s_local_camera const *camera)
{
	if (camera->leaf_index != test->leaf_index)
	{
		real blocked_fraction = 0.0f;
		s_structure_bsp_tag *bsp = g_loaded_level_section;

		// Trace from both ends to estimate how much of the path lies inside walls.
		if (!test->skips_collision_traces)
		{
			s_bsp_trace_result forward_result;
			s_bsp_trace_result reverse_result;
			vector3f ray;
			vector3f reverse_ray;
			byte const *intact_surface_mask = g_breakable_surface_state +
				g_scenario_loaded_structure * k_breakable_surfaces_state_size + k_breakable_surface_mask_offset;
			vector3d_from_points3d(&camera->position, &test->position, &ray);
			if (collision_bsp_trace_segment(k_bsp_trace_entering_solid_flag, g_structure_collision_bsp, &forward_result,
				1.0f, k_breakable_surface_slot_count, intact_surface_mask, &camera->position, &ray))
			{
				vector3f_negate(&ray, &reverse_ray);
				if (collision_bsp_trace_segment(k_bsp_trace_entering_solid_flag, g_structure_collision_bsp, &reverse_result,
					1.0f, k_breakable_surface_slot_count, intact_surface_mask, &test->position, &reverse_ray))
				{
					blocked_fraction = 1.0f - reverse_result.fraction - forward_result.fraction;
					blocked_fraction = CLAMP_TO_RANGE(blocked_fraction, 0.0f, 1.0f);

					// Save the two hit points only when they bound a positive interval.
					if (blocked_fraction > 0.0f)
					{
						test->has_hit = true;
						sound_obstruction_hit_point(&camera->position, &ray, forward_result.fraction,
							&test->forward_hit_point);
						test->forward_hit_fraction = forward_result.fraction;
						sound_obstruction_hit_point(&test->position, &reverse_ray, reverse_result.fraction,
							&test->reverse_hit_point);
						test->reverse_hit_fraction = reverse_result.fraction;
					}
				}
				else
					// If the reverse trace misses, the entire path beyond the first hit counts as blocked.
					blocked_fraction = 1.0f - forward_result.fraction;
			}
		}
		else if (!test->is_non_spatial && camera->cluster_index != test->cluster_index)
		{
			// Without traces, estimate obstruction from the detour between clusters.
			real cluster_distance = sound_cluster_pair_distance((s_structure_bsp_view *)bsp,
				camera->cluster_index, test->cluster_index);
			real direct_distance = distance3d(&camera->position, &test->position);
			blocked_fraction = 1.0f - direct_distance / ((direct_distance + cluster_distance) >
				k_minimum_sound_path_distance ? (direct_distance + cluster_distance) : k_minimum_sound_path_distance);
		}

		// Only different, known clusters can have a door between them.
		if (camera->cluster_index != NONE && test->cluster_index != NONE &&
			camera->cluster_index != test->cluster_index)
		{
			// Non-spatial sounds use the cluster's door occlusion directly. Spatial sounds get zero
			// occlusion without a portal and use portal attenuation only across environment paths.
			if (test->is_non_spatial)
			{
				test->portal_attenuation = 0.0f;
				test->occlusion = cluster_occlusions[test->cluster_index];
			}
			else
			{
				real portal_result[k_portal_result_count];
				sound_portal_get_attenuation(camera->cluster_index, cluster_occlusions, &camera->position,
					&test->position, test->cluster_index, portal_result);
				s_level_cluster const *clusters = bsp->clusters;
				if (clusters[camera->cluster_index].environment_path_index !=
					clusters[test->cluster_index].environment_path_index)
					test->portal_attenuation = portal_result[_portal_distance_attenuation];
				else
					test->portal_attenuation = 0.0f;
				test->occlusion = portal_result[_portal_door_occlusion];
			}
		}
		test->obstruction += blocked_fraction;
	}
}

struct s_voice_position_batch
{
	long count;
	s_sound_voice_obstruction_test entries[k_maximum_obstruction_tests];
};

/* The door occlusion of each cluster for one listener. It is cleared by a member function to match the
   original's code. */
struct s_cluster_occlusion_table
{
	real occlusions[k_maximum_clusters];

	real *clear()
	{
		memset(occlusions, 0, sizeof(occlusions));
		return occlusions;
	}
};

// Build the door occlusions once for this listener, then test the paths to individual sources.
// @retail 0x221a70
void __stdcall sound_listener_test_voice_obstruction(long listener_index, s_voice_position_batch *batch)
{
	s_local_camera *camera = local_camera_get(listener_index);
	if (camera && camera->cluster_index != NONE)
	{
		s_structure_bsp_view *bsp = (s_structure_bsp_view *)g_loaded_level_section;
		s_cluster_occlusion_table occlusion_table;
		real *cluster_occlusions = occlusion_table.clear();
		if (bsp->audibility_count > 0)
		{
			// Visit only doors that can affect this listener.
			s_structure_audibility *audibility = bsp->audibility;
			dword door_mask[k_maximum_sound_doors / k_sound_mask_bits_per_word];
			memset(door_mask, 0, sizeof(door_mask));
			sound_cluster_get_door_mask(bsp, door_mask, camera->cluster_index);
			for (long door_index = 0; door_index < audibility->door_count; door_index++)
			{
				if (bit_vector_test(door_mask, door_index))
				{
					long machine_index = bsp->audibility->door_machine_indices[door_index];
					if (machine_index != NONE)
					{
						real door_occlusion = sound_portal_get_obstruction(machine_index);
						dword side_masks[k_door_side_count][k_maximum_clusters / k_sound_mask_bits_per_word];
						// Both masks use an empty constructor to match the original's code.
						// sound_door_get_cluster_masks fills both sides.
						vector_constructor_iterator(side_masks, sizeof(side_masks[0]), k_door_side_count,
							havok_noop_constructor);
						sound_door_get_cluster_masks(bsp, side_masks[0], door_index, side_masks[1]);

						// Ignore doors with neither side in the listener's cluster.
						long far_side;
						if (bit_vector_test(side_masks[0], camera->cluster_index))
							far_side = 1;
						else if (bit_vector_test(side_masks[1], camera->cluster_index))
							far_side = 0;
						else
							continue;

						// Keep the strongest obstruction among doors leading to each cluster.
						for (long cluster_index = 0; cluster_index < bsp->cluster_count; cluster_index++)
						{
							if (cluster_index != camera->cluster_index &&
								(bit_vector_test(side_masks[far_side], cluster_index)))
							{
								real occlusion = cluster_occlusions[cluster_index];
								cluster_occlusions[cluster_index] = occlusion > door_occlusion ? occlusion : door_occlusion;
							}
						}
					}
				}
			}
		}

		// All sources for this listener use the same door occlusions.
		long count = batch->count;
		for (long entry_index = 0; entry_index < count; entry_index++)
		{
			if (batch->entries[entry_index].listener_index == listener_index)
				sound_voice_test_source_transmission(&batch->entries[entry_index], cluster_occlusions, camera);
		}
	}
}
