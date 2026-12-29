// @flags /O2 /arch:SSE /Gr
// Decides whether a sound can reach a listener, how much walls, portals and doors hold back, and which filter,
// oscillators, effect parameters and mix bin the sound driver uses for it.
// Start at sound_playback_build_effects for the effects of a playing sound. sound_platform_build_effect_buffer does the
// same for a standalone effect track, and sound_effect_set_request_routing chooses the mix bin.
// For what the level holds back, start at sound_listener_test_voice_obstruction, at the end. During playback it runs
// once per local listener in a frame.
// sound_listener_is_unreachable, at the start, is the simpler test for choosing a sound's listener.
// Portals are openings between regions of the level called clusters.

#include "base_definitions.h"
#include "array_construction.h"
#include "globals.h"
#include "real_math_types.h"
#include "local_cameras.h"
#include "particle_properties.h"
#include <math.h>
#include <limits.h>
#include "bit_vector.h"
#include <string.h>

#include "sound_transmission_and_effects.h"
#include "tag_links.h"
#include "tag_function.h"
#include "tag_function_data.h"
#include "x87_round.h"
#include "layout_checks.h"
#include "network_voice.h"
#include "structure_geometry.h"
#include "sound_dsp_fixed_point.h"
#include "vector_magnitudes.h"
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
#include "physlib_default_construction.h"
#include "object_looping_sound_lifecycle.h"
#include "sound_playback.h"
#include "sound_cluster_audibility.h"

enum
{
	/* The sound device's own numbers for the type of a whole effect (effectType in DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION).
	   The type is the first parameter of the block, after the header. */
	_sound_description_for_extra_voice_component = 4,
	_sound_description_for_unsupported_component = 10,
	/* a byte of s_effect_component_overrides::sources: a function or a constant, and its index */
	k_effect_source_function_flag = 1,
	k_effect_source_index_shift = 1,

	k_structure_intact_mask_bits = k_breakable_surfaces_state_size * CHAR_BIT,
	k_door_side_count = 2,

	/* the places of the two results of sound_portal_get_attenuation */
	_portal_distance_attenuation = 0,
	_portal_door_occlusion,
	k_portal_result_count
};

/* The part of a sound's location (s_sound_source_location) that the listener test reads. The mode is unsigned here and
   signed there. */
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

/* Tests whether a sound cannot reach the listener. A missing listener is unreachable. Non-ambient world
   sounds require two valid clusters and a shared leaf, a shared cluster or a scaled cluster distance within reach.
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
					sound_cluster_pair_distance(g_loaded_level_section,
						camera_cluster, cluster_index) * scale < k_sound_out_of_reach_distance))
					result = false;
			}
		}
	}
	return result;
}

/* Returns how loud one of the five speakers plays a sound from a direction, as a linear gain from 0 to 1.
   A speaker number outside the five gives 1. */
// @retail 0x222250
real sound_effect_speaker_gain(vector3f const *direction, long speaker)
{
	real result = 1.0f;

	if (CLAMP_TO_RANGE(speaker, 0, k_sound_speaker_count - 1) == speaker)
	{
		vector3f normal = *direction;

		vector3f_normalize_get_length(&normal);
		result = sound_speaker_get_gain(&normal.xyz, speaker, true);
		result = CLAMP_TO_RANGE(result, 0.0f, 1.0f);
	}
	return result;
}

// Sound processor parameter blocks

/* The header of a parameter block, which sound_driver_apply_effect_blocks reads.
   Each bit in effect_mask selects a processor effect. The skip flag disables the block.
   A block either describes a whole effect or writes a part of its memory (a partial write). Only a partial write uses
   offset, in bytes into that memory. size counts the bytes that follow the header. */
struct s_effect_data_header
{
	dword effect_mask;
	byte flags;	/* e_sound_effect_data_flag */
	byte unused_header_bytes[3];  // Copied from the component and skipped by the driver.
	word offset;
	word size;
};

CHECK_SIZE(s_effect_data_header, 0xc);

/* a header with its parameters */
struct s_effect_data_block
{
	s_effect_data_header header;
	long parameters[1];  // Variable length. A whole effect starts with a description type.
};

/* How a parameter's value is written into its block. */
enum e_effect_parameter_type
{
	_effect_parameter_integer,
	_effect_parameter_real	/* 24-bit fixed point in a partial write */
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

// The components of a sound effect. Each component's name selects its processor effects, speaker handling and
// description type. Routing reads a separate name after this block (s_sound_effect_routing_entry).
struct s_effect_components
{
	long count;
	s_effect_component *components;
};

/* A curve that turns an effect input into the value of a parameter. With the input time it repeats after period
   seconds. */
struct s_effect_function
{
	short input;	/* e_effect_input */
	short range_input;	/* the input that blends between the two ranges of a curve that has them */
	// The evaluator accepts a generic tag block. A typed union changes the code of sound_effect_build_component_block.
	s_tag_data curve;
	real period;
};

// What replaces the default parameter values of one component: functions of the effect inputs, or constants.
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

/* Supplies overrides for the components of a sound effect. The first effect in the playback settings
   is the template. It names the effect tag and supplies these overrides.
   Each set bit in component_mask selects a component. The overrides follow the order of the set bits.
   Only the first function of the first override can replace the curve of the effect's impulse.
   Component parameters use separate functions in s_effect_component_overrides. An impulse is a short
   curve that the driver repeats in one of its two impulse buffers. sound_effect_impulses.cpp reads the function in
   s_sound_impulse_override, its view of this record. */
struct s_effect_overrides
{
	long count;
	s_effect_component_overrides *components;
	long function_count;
	struct s_sound_impulse_function *functions;
	dword component_mask;
};
CHECK_OFFSET(s_effect_overrides, function_count, 8);

/* Writes the block of one component: its header and a value for each parameter, for one speaker or the whole
   component (NONE). The value is the parameter's default, a constant or the result of a function, within the
   parameter's limits.
   Time inputs wrap to a fraction of the curve's nonzero period in seconds. A speaker's directional gain scales
   positional gain. Partial writes use 24-bit fixed point for reals. Whole effects keep reals and start with a type. */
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
		case _sound_effect_component_extra_voice:
			effect_type = _sound_description_for_extra_voice_component;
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

		// Both formats round integers. Only partial writes use fixed point for reals.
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

// Builds the buffer of effect parameters for the sound processor and writes its size in bytes. The first word counts
// each component once even when it produces a block per speaker. Each block starts on a word boundary, but buffer_size
// excludes the padding.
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
		// NONE to zero makes one pass for a component without separate speaker settings.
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

// An entry of a sound effect tag: the components that build the parameters and the name from which routing chooses the
// mix bin.
struct s_sound_effect_routing_entry
{
	s_effect_components components;
	long name;
};

CHECK_OFFSET(s_sound_effect_routing_entry, name, 8);

/* The entries of a sound effect tag. Only the first one is read. components is the same pointer, for the components
   at the start of that entry. */
struct s_sound_effect_tag_view
{
	byte unknown00[0x14];
	long entry_count;
	union
	{
		s_sound_effect_routing_entry *entries;
		s_effect_components *components;
	};
};

// An effect of the playback settings: its effect tag, overrides for the components, and the companions, which are extra
// sounds and loops. sound_effect_playback.cpp plays the companions and reads them as s_sound_companion_event_group.
// sound_effect_impulses.cpp reads the tag and overrides as s_sound_impulse_template.
struct s_playback_sound_effect
{
	byte unknown00[4];
	long definition_tag_index;
	long companion_count;
	struct s_sound_companion_event_entry *companions;
	byte unknown10[0x20 - 0x10];
	long override_count;
	s_effect_overrides *overrides;
};
CHECK_OFFSET(s_playback_sound_effect, companion_count, 8);
CHECK_OFFSET(s_playback_sound_effect, override_count, 0x20);

/* The filters, oscillators and effects of platform playback settings (s_sound_platform_playback_settings).
   An LFO is a low frequency oscillator, which makes a setting rise and fall. */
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

/* Returns the first effect in the playback settings, or NULL if they contain no effects. */
static inline s_playback_sound_effect *sound_effect_source_get_template(s_platform_playback_view *source)
{
	return source->effect_count > 0 ? source->effects : NULL;
}

// Requests the mix bin, and for the extra voice also the voice buffer, that a sound's effect needs. A mix bin collects
// sound for a speaker or effect. The first effect's first entry names the bin. The sound tag's defaults supply the
// effect if the selected settings have none. Missing entries leave the request unchanged. A lookup that returns
// NONE leaves its own field unchanged.
// @retail 0x2226b0
void sound_effect_set_request_routing(long tag_index, s_sound_play_state *request)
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
				(s_sound_effect_tag_view *)g_tag_instances[definition_tag_index & k_tag_index_mask].bytes;

			if (definition->entry_count > 0)
			{
				s_sound_effect_routing_entry *entry = definition->entries;

				if (entry->name == _sound_effect_component_extra_voice)
				{
					short requested_buffer_index = g_sound_effects_image->buffer_indices[_image_effect_extra_voice];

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

// The filter, the two oscillators and the effect that the driver applies to one sound. The driver reads it as
// s_sound_channel_parameters. Each filter or oscillator setting starts with a blend of two bounds using interpolation.
// The driver adds a fixed offset and random variation from seed. The result can exceed either bound.
// The caller fills in interpolation and seed.
// The driver uses the combined oscillator for both filter cutoff and amplitude.
struct s_sound_playback_effects
{
	dword seed;
	real interpolation;
	long unused_playback_words[2];  // Both words are cleared with the defaults. The driver skips them.
	void *filter;
	void *pitch_lfo;
	void *combined_lfo;
	s_sound_effect_buffer effect;
};

CHECK_SIZE(s_sound_playback_effects, 0x420);

/* Returns the first element of a tag's block, or NULL for an empty block.
   Clamping index zero to the range of valid indices leaves it at zero only when the count is positive. */
static inline void *tag_block_get_first(long count, void *elements)
{
	if (CLAMP_TO_RANGE(0, 0, count - 1) == 0)
	{
		return elements;
	}
	return NULL;
}

/* Gives the effect back if it names an effect tag and has overrides, otherwise NULL. */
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

/* Returns the address of the component list in the first entry of a sound effect tag.
   The tag must have a first entry. */
static inline s_effect_components *sound_effect_tag_get_components(long tag_index)
{
	return ((s_sound_effect_tag_view *)g_tag_instances[tag_index & k_tag_index_mask].bytes)->components;
}

/* Collects the filter and oscillators of a playing sound and builds its effect buffer. The selected settings
   override individual defaults. Without defaults, omitted pointers keep the caller's values.
   The effect size is zero if neither first effect has both a definition tag and overrides.
   If either has both, the parameters come from the first effect of the selected settings, even if only the default
   effect was complete. The caller must make sure that this effect exists and has overrides and a definition with an
   entry. A valid default lets the build proceed even if the selected effect fails its checks. The entry count is
   never checked. */
// @retail 0x222770
void sound_playback_build_effects(long tag_index, long handle, s_effect_inputs const *inputs,
	s_sound_playback_effects *effects)
{
	s_platform_playback_view *playback_with_valid_effect;
	s_platform_playback_view *playback = (s_platform_playback_view *)sound_get_platform_playback(tag_index, handle);
	s_platform_playback_view *default_playback = (s_platform_playback_view *)sound_get_default_platform_playback(tag_index);

	playback_with_valid_effect = NULL;

	// The sound tag supplies default filters and oscillators. Its first effect can enable the buffer build.
	if (default_playback)
	{
		void *filter = tag_block_get_first(default_playback->filter_count, default_playback->filters);
		void *pitch_lfo = tag_block_get_first(default_playback->pitch_lfo_count, default_playback->pitch_lfos);
		void *combined_lfo = tag_block_get_first(default_playback->combined_lfo_count, default_playback->combined_lfos);
		s_playback_sound_effect *effect =
			(s_playback_sound_effect *)tag_block_get_first(default_playback->effect_count, default_playback->effects);

		effects->unused_playback_words[0] = 0;
		effects->unused_playback_words[1] = 0;
		effects->filter = filter;
		effects->pitch_lfo = pitch_lfo;
		effects->combined_lfo = combined_lfo;
		if (playback_sound_effect_valid(effect))
		{
			playback_with_valid_effect = default_playback;
		}
	}

	// Override individual defaults and check the selected playback's first effect.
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
			playback_with_valid_effect = playback;
		}
	}

	if (playback_with_valid_effect)
	{
		// A valid default alone triggers unchecked reads of playback and its first effect, as in the original.
		s_playback_sound_effect *effect = playback->effect_count > 0 ? playback->effects : NULL;

		sound_effect_build_dsp_buffer(effect->overrides, sound_effect_tag_get_components(effect->definition_tag_index), inputs,
			effects->effect.data, &effects->effect.size);
	}
	else
	{
		effects->effect.size = 0;
	}
}

/* Builds the effect buffer for a standalone track. The handle must not select a sound tag.
   Leaves the buffer unchanged unless the first effect has a definition tag and overrides.
   The definition must have a first entry. */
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

// Writes distance attenuation and door occlusion for a sound in another cluster, both from 0 to 1, to result
// (_portal_distance_attenuation and _portal_door_occlusion). Attenuation grows with the distance from the sound to the
// disk of the portal in the listener's cluster whose center is nearest the listener. Occlusion is that of the sound's
// cluster. Without a portal, attenuation is full and occlusion is zero.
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
		real portal_distance = structure_portal_distance_to_point(bsp, portal, sound_position);
		result[_portal_door_occlusion] = door_occlusion;
		result[_portal_distance_attenuation] = (real)(1.0 - 1.0f / (portal_distance + 1.0f));
	}
	else
	{
		result[_portal_distance_attenuation] = 1.0f;
		result[_portal_door_occlusion] = 0.0f;
	}
}

CHECK_SIZE(s_bsp_trace_result, 0x41c);
CHECK_OFFSET(s_level_cluster, environment_path_index, 0x7a);

/* Writes the hit point to result by moving the given fraction of the way along the trace vector. */
PRIVATE inline void sound_obstruction_hit_point(point3f const *point, vector3f const *vector, real fraction, point3f *result)
{
	result->x = vector->i * fraction + point->x;
	result->y = vector->j * fraction + point->y;
	result->z = vector->k * fraction + point->z;
}

// Adds the blocked fraction of the path to obstruction and sets the losses through portals and doors.
// A sound in the camera's own leaf, a small convex region of the level, keeps its values.
// Obstruction includes open space between the first hits from opposite ends, or all space beyond the first hit if the
// reverse trace misses. Spatial sounds that skip traces use cluster distances and need valid indices when the clusters
// differ.
// @retail 0x221e30
void sound_voice_test_source_transmission(s_sound_voice_obstruction_test *test, real const *cluster_occlusions,
	s_local_camera const *camera)
{
	if (camera->leaf_index != test->leaf_index)
	{
		real blocked_fraction = 0.0f;
		s_structure_bsp_tag *bsp = g_loaded_level_section;

		// After a hit from the camera, trace back from the source to estimate the blocked part of the path.
		if (!test->skips_collision_traces)
		{
			s_bsp_trace_result forward_result;
			s_bsp_trace_result reverse_result;
			vector3f ray;
			vector3f reverse_ray;
			byte const *intact_surface_mask =
				g_breakable_surface_state->structure_bits[g_scenario_loaded_structure];
			vector3d_from_points3d(&camera->position, &test->position, &ray);
			if (collision_bsp_trace_segment(k_bsp_trace_entering_solid_flag, g_structure_collision_bsp, &forward_result,
				1.0f, k_structure_intact_mask_bits, intact_surface_mask, &camera->position, &ray))
			{
				vector3f_negate(&ray, &reverse_ray);
				if (collision_bsp_trace_segment(k_bsp_trace_entering_solid_flag, g_structure_collision_bsp, &reverse_result,
					1.0f, k_structure_intact_mask_bits, intact_surface_mask, &test->position, &reverse_ray))
				{
					blocked_fraction = 1.0f - reverse_result.fraction - forward_result.fraction;
					blocked_fraction = CLAMP_TO_RANGE(blocked_fraction, 0.0f, 1.0f);

					// Save the two hit points only when they bound a positive interval. Nothing reads them.
					if (blocked_fraction > 0.0f)
					{
						test->has_obstruction_hits = true;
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
			// Without traces, estimate obstruction from the cluster table's distance and the straight-line distance.
			real cluster_distance = sound_cluster_pair_distance(bsp,
				camera->cluster_index, test->cluster_index);
			real direct_distance = distance3d(&camera->position, &test->position);
			blocked_fraction = 1.0f - direct_distance / ((direct_distance + cluster_distance) >
				k_minimum_sound_path_distance ? (direct_distance + cluster_distance) : k_minimum_sound_path_distance);
		}

		// Update door and portal losses between known, distinct clusters.
		if (camera->cluster_index != NONE && test->cluster_index != NONE &&
			camera->cluster_index != test->cluster_index)
		{
			// Portal attenuation lowers the reverb of a spatial sound. It applies only if the two clusters differ in
			// environment_path_index, the list of portals that lead to clusters with another sound environment.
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

// Measures what walls, portals and doors hold back from each sound that this listener hears.
// First finds how much the doors block each cluster, then runs the listener's tests in the batch with that one table.
// Requires a valid local player index. An unknown camera cluster leaves the batch unchanged.
// @retail 0x221a70
void __stdcall sound_listener_test_voice_obstruction(long listener_index, s_voice_position_batch *batch)
{
	s_local_camera *camera = local_camera_get(listener_index);
	if (camera && camera->cluster_index != NONE)
	{
		s_structure_bsp_tag *bsp = g_loaded_level_section;
		s_cluster_occlusion_table occlusion_table;
		real *cluster_occlusions = occlusion_table.clear();
		if (bsp->audibility_count > 0)
		{
			// Visit only doors that can affect this listener.
			s_structure_audibility *audibility = bsp->audibility;
			dword door_mask[k_maximum_sound_doors / k_bit_vector_dword_bits];
			memset(door_mask, 0, sizeof(door_mask));
			sound_cluster_get_door_mask(bsp, door_mask, camera->cluster_index);
			for (long door_index = 0; door_index < audibility->door_count; door_index++)
			{
				if (bit_vector_test(door_mask, door_index))
				{
					long portal_reference = bsp->audibility->door_portal_references[door_index];
					if (portal_reference != NONE)
					{
						real door_occlusion = sound_portal_get_obstruction(portal_reference);
						dword side_masks[k_door_side_count][k_maximum_clusters / k_bit_vector_dword_bits];
						// Both masks use an empty constructor to match the original's code.
						// Each side gets only enough words for this level's clusters.
						vector_constructor_iterator(side_masks, sizeof(side_masks[0]), k_door_side_count,
							physlib_noop_constructor);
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
