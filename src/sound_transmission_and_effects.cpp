// @flags /O2 /arch:SSE /Gr
/* How the level and effects change a sound: whether it reaches a listener at all, how much walls, portals and
   doors between them hold it back, and the parameter blocks that its sound effects send to the sound
   processor. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "local_cameras.h"
#include "particle_properties.h"
#include <math.h>
#include "bit_vector.h"
#include <string.h>

#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : ((n) > (ceiling) ? (ceiling) : (n)))

real tag_function_evaluate_fraction(void const *function, real input, real range);
real tag_function_evaluate(s_tag_data const *function, real input, real range);

/* Rounds to the nearest whole number, as the floating-point unit does. */
static __forceinline long real_to_long(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return result;
}

struct s_structure_bsp_view;
real sound_cluster_pair_distance(s_structure_bsp_view *bsp, long cluster_a, long cluster_b);

/* the location of a sound (s_sound_source_location); type is its spatialization mode, and bsp_index holds its
   leaf */
struct s_sound_transmission_view
{
	byte flags;
	byte unknown01[2];
	byte type : 4;
	byte unknown03_4 : 4;
	byte unknown04[0x28 - 4];
	long bsp_index;
	short cluster_index;
};

/* Tells whether a sound cannot reach a listener, which is also so without a listener. A sound with a place in
   the world reaches one in the same leaf or cluster, or one whose cluster is less than 256 away. scale
   multiplies that distance; sound_source_find_listener passes the sound's distance as a fraction of its
   maximum distance. */
// @retail 0x221da0
bool sound_listener_is_unreachable(long listener_index, s_sound_transmission_view const *sound, real scale)
{
	bool result = listener_index == NONE;
	if (!result && !(sound->flags & 1))
	{
		byte type = sound->type;
		if (type == 1)
		{
			result = type;
			s_local_camera *camera = local_camera_get(listener_index);
			short cluster_index = sound->cluster_index;
			if (cluster_index != NONE)
			{
				short camera_cluster = camera->index;
				if (camera_cluster != NONE &&
					(*(long *)camera->leaf_index == sound->bsp_index || camera_cluster == cluster_index ||
					 sound_cluster_pair_distance((s_structure_bsp_view *)g_loaded_level_section, camera_cluster, cluster_index) * scale < 256.0f))
					result = false;
			}
		}
	}
	return result;
}

long sound_dsp_encode_fixed24(real value);

real vector3f_normalize_get_length(vector3f *v);
real sound_speaker_get_gain(point3f const *direction, long speaker, bool linear);

/* Returns the gain of one of the five speakers for a direction, from 0 to 1, or 1 for any other number. */
// @retail 0x222250
real sound_effect_speaker_gain(vector3f const *direction, long speaker)
{
	real result = 1.0f;

	if (PIN(speaker, 0, 4) == speaker)
	{
		vector3f normal = *direction;

		vector3f_normalize_get_length(&normal);
		result = sound_speaker_get_gain((point3f const *)&normal, speaker, true);
		result = PIN(result, 0.0f, 1.0f);
	}
	return result;
}

/* ---- the effect data blocks of a sound effect ---- */

/* The start of a block of effect parameters, which sound_driver_apply_effect_blocks reads. effect_mask has a
   bit for each effect of the sound processor that the block goes to, offset is the place in the effect's
   memory, and size is the number of bytes that follow. Flag 1 marks a block for an effect as a whole, not for
   its memory, and flag 2 a block that is not sent. */
struct s_effect_data_header
{
	dword effect_mask;
	byte flags;
	byte unknown05[3];
	word offset;
	word size;
};

struct s_effect_data_block
{
	s_effect_data_header header;
	long data[1];
};

/* a parameter of an effect component: type 0 is a whole number, 1 a real */
struct s_effect_parameter
{
	long type;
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

/* a function that sets a parameter from the inputs of the effect; period is that of the time, in seconds */
struct s_effect_function
{
	short input;
	short range_input;
	s_tag_data function;
	real period;
};

/* How a template sets the parameters of one component. parameter_mask has a bit for each parameter that it
   sets, and sources an entry for each of those: twice an index, plus 1 if it is into functions and not
   constants. */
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

/* The inputs of the functions of an effect: 0, the time that the sound has played in seconds, its scale, and
   its gain by position; then its direction. */
struct s_effect_inputs
{
	real values[4];
	vector3f direction;
};

dword sound_effect_get_dsp_mask(long string_handle, long index);

/* Fills the block of one component, for one speaker or, with NONE, for all. The time is taken within the
   period of the function, and the gain by position is multiplied by that of the speaker. A parameter in an
   effect's memory is stored as a whole number or a 24-bit fraction. A block for an effect as a whole begins
   with the number of the effect and keeps reals as they are. */
// @retail 0x2222c0
void sound_effect_build_component_block(s_effect_component const *component, s_effect_component_overrides const *overrides,
	s_effect_inputs const *inputs, long speaker, s_effect_data_block *block)
{
	long source_index = 0;
	long i;

	block->header = component->header;
	block->header.effect_mask = sound_effect_get_dsp_mask(component->name, speaker);
	if (component->header.flags & 1)
	{
		long effect = NONE;

		switch (component->name)
		{
		case 0xd00012e:
			effect = 10;
			break;
		case 0x1300012d:
			effect = 4;
			break;
		}
		block->data[0] = effect;
	}

	for (i = 0; i < component->parameter_count; i++)
	{
		s_effect_parameter const *parameters = component->parameters;
		s_effect_parameter const *parameter = &parameters[i];
		real value = parameter->default_value;

		if (overrides && (overrides->parameter_mask & (1 << i)))
		{
			char const &source = overrides->sources[source_index];

			if (source & 1)
			{
				s_effect_function const *function = &overrides->functions[source >> 1];
				short input = function->input;
				real x = inputs->values[input];
				real y = TEST_FIELD_BIT(function->function.address[1] & 1) ? inputs->values[function->range_input] : 0.0f;

				if (input == 1)
				{
					x = fmodf(x / function->period, 1.0f);
				}
				if (speaker != NONE && input == 3)
				{
					x *= sound_effect_speaker_gain(&inputs->direction, speaker);
				}
				if (TEST_FIELD_BIT(function->function.address[1] & 1))
				{
					short range_input = function->range_input;

					if (range_input == 1)
					{
						y = fmodf(y / function->period, 1.0f);
					}
					if (speaker != NONE && range_input == 3)
					{
						y *= sound_effect_speaker_gain(&inputs->direction, speaker);
					}
				}
				value = tag_function_evaluate(&function->function, x, y);
			}
			else
			{
				value = overrides->constants[source >> 1];
			}
			source_index++;
		}

		value = PIN(value, parameter->minimum, parameter->maximum);
		if (component->header.flags & 1)
		{
			switch (parameter->type)
			{
			case 0:
				block->data[i + 1] = real_to_long(value);
				break;
			case 1:
				*(real *)&block->data[i + 1] = value;
				break;
			}
		}
		else
		{
			switch (parameter->type)
			{
			case 0:
				block->data[i] = real_to_long(value);
				break;
			case 1:
				block->data[i] = sound_dsp_encode_fixed24(value);
				break;
			}
		}
	}
}

/* Writes the number of components of a sound effect to a buffer, and then their blocks. One kind of component
   gets a block for each of the four speakers. buffer_size becomes the size in bytes. */
// @retail 0x2225a0
void sound_effect_build_dsp_buffer(s_effect_overrides const *overrides, s_effect_components const *components, s_effect_inputs const *inputs,
	long *buffer, long *buffer_size)
{
	long offset = 0;
	long override_index = 0;
	long i;

	buffer[0] = components->count;
	*buffer_size = 4;
	for (i = 0; i < components->count; i++)
	{
		s_effect_component const *component = &components->components[i];
		s_effect_component_overrides const *component_overrides = NULL;
		bool by_speaker;
		long speaker;
		long speaker_count;

		if (overrides->component_mask & (1 << i))
		{
			component_overrides = &overrides->components[override_index++];
		}
		by_speaker = false;
		if (component->name == 0x11000138)
		{
			by_speaker = true;
		}
		speaker_count = by_speaker ? 4 : 0;
		for (speaker = by_speaker ? 0 : NONE; speaker < speaker_count; speaker++)
		{
			sound_effect_build_component_block(component, component_overrides, inputs, speaker, (s_effect_data_block *)&buffer[offset + 1]);
			*buffer_size += ((s_effect_data_block *)&buffer[offset + 1])->header.size + 0xc;
			offset += (((s_effect_data_block *)&buffer[offset + 1])->header.size + 0xf) >> 2;
		}
	}
}

/* a component of a sound effect, viewed for its name */
struct s_sound_effect_entry
{
	byte unknown00[8];
	long name;
};

struct s_sound_effect_definition
{
	byte unknown00[0x14];
	long entry_count;
	s_sound_effect_entry *entries;
};

struct s_sound_effect_template_view
{
	byte unknown00[4];
	long definition_tag_index;
};

struct s_sound_effect_source
{
	byte unknown00[0x2c];
	long template_count;
	s_sound_effect_template_view *templates;
};

struct s_sound_effect_request
{
	dword flags;
	byte unknown04[0x8e - 4];
	short voice_effect_index;
	char mixbin;
	byte unknown91[0x98 - 0x91];
	long handle;
};

/* the voice effect settings, declared in network_voice.h */
struct s_voice_effects;
extern s_voice_effects *g_sound_effects_image;

struct s_sound_class_definition;
void *sound_get_platform_playback(long tag_index, long handle);
s_sound_class_definition *sound_get_class(long tag_index);
long sound_effect_get_mixbin(long string_handle);

static inline s_sound_effect_template_view *sound_effect_source_get_template(s_sound_effect_source *source)
{
	return source->template_count > 0 ? source->templates : NULL;
}

// Sets the voice effect and the mix bin of a sound that is about to start, from the first component of its
// effect. The effect of its own playback settings goes before that of its class.
// @retail 0x2226b0
void sound_effect_set_request_routing(long tag_index, s_sound_effect_request *request)
{
	long handle = (request->flags & 0x100) ? request->handle : NONE;
	s_sound_effect_source *effect = (s_sound_effect_source *)sound_get_platform_playback(tag_index, handle);
	s_sound_effect_source *sound_class = (s_sound_effect_source *)sound_get_class(tag_index);
	s_sound_effect_source *source = NULL;

	if (sound_class && sound_class->template_count > 0)
	{
		source = sound_class;
	}
	if (effect && effect->template_count > 0)
	{
		source = effect;
	}

	if (source)
	{
		long definition_tag_index = sound_effect_source_get_template(source)->definition_tag_index;

		if (definition_tag_index != NONE)
		{
			s_sound_effect_definition *definition = (s_sound_effect_definition *)g_tag_instances[definition_tag_index & 0xffff].bytes;

			if (definition->entry_count > 0)
			{
				s_sound_effect_entry *entry = definition->entries;

				if (entry->name == 0x1300012d)
				{
					short voice_effect_index = ((short *)g_sound_effects_image)[3];

					if (voice_effect_index != NONE)
					{
						request->voice_effect_index = voice_effect_index;
						request->flags |= 0x40;
					}
				}

				short mixbin = (short)sound_effect_get_mixbin(entry->name);
				if (mixbin != NONE)
				{
					request->mixbin = (char)mixbin;
					request->flags |= 0x200;
				}
			}
		}
	}
}

/* ---- the effects of a sound's playback ---- */

/* a sound effect of a playback: the tag of the effect and the template's settings for it */
struct s_playback_sound_effect
{
	byte unknown00[4];
	long definition_tag_index;
	byte unknown08[0x20 - 8];
	long override_count;
	s_effect_overrides *overrides;
};

/* the playback settings of a sound, or those of its class */
struct s_platform_playback_view
{
	byte unknown00[0x14];
	long filter_count;
	void *filters;
	long pitch_lfo_count;
	void *pitch_lfos;
	long filter_lfo_count;
	void *filter_lfos;
	long effect_count;
	s_playback_sound_effect *effects;
};

/* a sound effect tag: its components */
struct s_sound_effect_tag_view
{
	byte unknown00[0x14];
	long count;
	s_effect_components *components;
};

/* the effect data of a sound: the number of components, their blocks, and the size of it all in bytes */
struct s_sound_effect_buffer
{
	long data[0x100];
	long size;
};

/* what a sound's playback applies to it */
struct s_sound_playback_effects
{
	byte unknown00[8];
	long unknown08;
	long unknown0c;
	void *filter;
	void *pitch_lfo;
	void *filter_lfo;
	s_sound_effect_buffer effect;
};

static inline void *tag_block_get_first(long count, void *elements)
{
	if (PIN(0, 0, count - 1) == 0)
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

/* Collects the effects of a sound: a filter, a pitch and a filter oscillator, and the blocks of its sound
   effect. Each one in its own playback settings goes before that of its class. */
// @retail 0x222770
void sound_playback_build_effects(long tag_index, long handle, s_effect_inputs const *inputs, s_sound_playback_effects *effects)
{
	s_platform_playback_view *source;
	s_platform_playback_view *playback = (s_platform_playback_view *)sound_get_platform_playback(tag_index, handle);
	s_platform_playback_view *class_playback = (s_platform_playback_view *)sound_get_class(tag_index);

	source = NULL;
	if (class_playback)
	{
		void *filter = tag_block_get_first(class_playback->filter_count, class_playback->filters);
		void *pitch_lfo = tag_block_get_first(class_playback->pitch_lfo_count, class_playback->pitch_lfos);
		void *filter_lfo = tag_block_get_first(class_playback->filter_lfo_count, class_playback->filter_lfos);
		s_playback_sound_effect *effect = (s_playback_sound_effect *)tag_block_get_first(class_playback->effect_count, class_playback->effects);

		effects->unknown08 = 0;
		effects->unknown0c = 0;
		effects->filter = filter;
		effects->pitch_lfo = pitch_lfo;
		effects->filter_lfo = filter_lfo;
		if (playback_sound_effect_valid(effect))
		{
			source = class_playback;
		}
	}
	if (playback && playback != class_playback)
	{
		void *filter = tag_block_get_first(playback->filter_count, playback->filters);
		void *pitch_lfo = tag_block_get_first(playback->pitch_lfo_count, playback->pitch_lfos);
		void *filter_lfo = tag_block_get_first(playback->filter_lfo_count, playback->filter_lfos);
		s_playback_sound_effect *effect = (s_playback_sound_effect *)tag_block_get_first(playback->effect_count, playback->effects);

		if (filter)
		{
			effects->filter = filter;
		}
		if (pitch_lfo)
		{
			effects->pitch_lfo = pitch_lfo;
		}
		if (filter_lfo)
		{
			effects->filter_lfo = filter_lfo;
		}
		if (playback_sound_effect_valid(effect))
		{
			source = playback;
		}
	}

	if (source)
	{
		/* The original reads the effect of the sound's own playback here, even if the class's was chosen. */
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
		s_playback_sound_effect *effect = (s_playback_sound_effect *)tag_block_get_first(playback->effect_count, playback->effects);

		if (playback_sound_effect_valid(effect))
		{
			sound_effect_build_dsp_buffer(effect->overrides, sound_effect_tag_get_components(effect->definition_tag_index), inputs,
				buffer->data, &buffer->size);
		}
	}
}

/* ---- sound through walls, portals and doors ---- */

struct s_structure_bsp_planes_view;
struct s_bsp3d_disk;
long sound_cluster_find_nearest_portal(long cluster_index, point3f const *point, real *distance);
real structure_portal_distance_to_point(s_structure_bsp_planes_view const *owner, s_bsp3d_disk const *disk, point3f const *point);

/* a cluster portal, which structure_portal_distance_to_point reads as a disk */
struct s_sound_environment_disk_view
{
	byte unknown00[0x24];
};

/* the level, viewed for its cluster portals */
struct s_sound_environment_bsp_view
{
	byte unknown00[0x60];
	s_sound_environment_disk_view *environments;
};

/* Finds the portal of a cluster that is nearest to point. The first result grows with the distance d from
   listener to that portal, as 1 - 1 / (d + 1), and the second is the entry of values at index. For a cluster
   without portals they are 1 and 0. The only caller passes the camera as point and the sound's position as
   listener. */
// @retail 0x222150
void sound_portal_get_attenuation(long cluster_index, real const *values, point3f const *point, point3f const *listener, long index, real *result)
{
	s_sound_environment_bsp_view *bsp = (s_sound_environment_bsp_view *)g_loaded_level_section;
	real distance;
	long environment_index = sound_cluster_find_nearest_portal(cluster_index, point, &distance);

	if (environment_index != NONE)
	{
		s_sound_environment_disk_view *disk = &bsp->environments[environment_index];
		real value = values[index];
		real portal_distance = structure_portal_distance_to_point((s_structure_bsp_planes_view const *)bsp, (s_bsp3d_disk const *)disk, listener);
		result[1] = value;
		result[0] = (real)(1.0 - 1.0f / (portal_distance + 1.0f));
	}
	else
	{
		result[0] = 1.0f;
		result[1] = 0.0f;
	}
}

/* A sound to be tested for one listener (s_voice_position_entry). obstruction, portal_attenuation and
   occlusion are the results, from 0 to 1. The hits are where the path meets the level from the listener's and
   the sound's end. */
struct s_sound_voice_obstruction_test
{
	long field_0;
	point3f forward_hit_point, reverse_hit_point;
	real forward_hit_fraction, reverse_hit_fraction;
	point3f position;
	real obstruction, portal_attenuation, occlusion;
	long cluster_index, leaf_index;
	bool is_non_spatial, has_hit, field_46, skip_raycast;
};

struct s_sound_obstruction_trace_result
{
	real hit_fraction;
	byte field_4[0x418];
};

/* a cluster of the level, viewed for its environment path */
struct s_sound_cluster_environment_path
{
	byte field_0[0x7a];
	short environment_path_index;
	byte field_7c[0x34];
};

struct s_collision_bsp_test_vector_result;
struct s_slot_entry_list;
extern s_slot_entry_list *g_structure_collision_bsp;
extern byte *g_breakable_surface_state;
bool collision_bsp_trace_segment(dword test_flags, s_slot_entry_list *bsp, s_collision_bsp_test_vector_result *result,
	real maximum_fraction, long breakable_count, byte const *intact_surface_mask, point3f const *segment_start, vector3f const *segment_offset);
void sound_portal_get_attenuation(long cluster_index, real const *values, point3f const *point,
	point3f const *listener, long index, real *result);

void vector3f_negate(vector3f const *vector, vector3f *result);

/* the point at a fraction t of a vector from a point */
PRIVATE inline void sound_obstruction_hit_point(point3f const *point, vector3f const *vector, real t, point3f *result)
{
	result->x = vector->i * t + point->x;
	result->y = vector->j * t + point->y;
	result->z = vector->k * t + point->z;
}

// Works out how much the level holds back a sound on its way to a listener's camera; nothing is changed if
// both are in the same leaf. obstruction grows by the part of the straight path between the first hits from
// each end or, without traces, by the share of the distance between their clusters in the sum of that and the
// straight distance. For a sound in another cluster, occlusion becomes the door gain of its cluster, and
// portal_attenuation tells how far the sound is from the nearest portal of the camera's cluster.
// @retail 0x221e30
void sound_voice_test_source_transmission(s_sound_voice_obstruction_test *test, real const *cluster_gains, s_local_camera const *camera)
{
	if (*(long const *)camera->leaf_index != test->leaf_index)
	{
		real blocked_fraction = 0.0f;
		s_structure_bsp_view *bsp = (s_structure_bsp_view *)g_loaded_level_section;
		if (!test->skip_raycast)
		{
			s_sound_obstruction_trace_result forward_result, reverse_result;
			vector3f ray, reverse_ray;
			byte const *intact_surface_mask = g_breakable_surface_state + g_scenario_loaded_structure * 0x20 + 1;
			vector3d_from_points3d(&camera->position, &test->position, &ray);
			if (collision_bsp_trace_segment(1, g_structure_collision_bsp, (s_collision_bsp_test_vector_result *)&forward_result,
				1.0f, 0x100, intact_surface_mask, &camera->position, &ray))
			{
				vector3f_negate(&ray, &reverse_ray);
				if (collision_bsp_trace_segment(1, g_structure_collision_bsp, (s_collision_bsp_test_vector_result *)&reverse_result,
					1.0f, 0x100, intact_surface_mask, &test->position, &reverse_ray))
				{
					blocked_fraction = 1.0f - reverse_result.hit_fraction - forward_result.hit_fraction;
					blocked_fraction = PIN(blocked_fraction, 0.0f, 1.0f);
					if (blocked_fraction > 0.0f)
					{
						test->has_hit = true;
						sound_obstruction_hit_point(&camera->position, &ray, forward_result.hit_fraction, &test->forward_hit_point);
						test->forward_hit_fraction = forward_result.hit_fraction;
						sound_obstruction_hit_point(&test->position, &reverse_ray, reverse_result.hit_fraction, &test->reverse_hit_point);
						test->reverse_hit_fraction = reverse_result.hit_fraction;
					}
				}
				else
					blocked_fraction = 1.0f - forward_result.hit_fraction;
			}
		}
		else if (!test->is_non_spatial && camera->index != test->cluster_index)
		{
			real cluster_distance = sound_cluster_pair_distance(bsp, camera->index, test->cluster_index);
			real direct_distance = distance3d(&camera->position, &test->position);
			blocked_fraction = 1.0f - direct_distance / ((direct_distance + cluster_distance) > 0.001f ? (direct_distance + cluster_distance) : 0.001f);
		}
		if (camera->index != NONE && test->cluster_index != NONE && camera->index != test->cluster_index)
		{
			if (test->is_non_spatial)
			{
				test->portal_attenuation = 0.0f;
				test->occlusion = cluster_gains[test->cluster_index];
			}
			else
			{
				real values[2];
				sound_portal_get_attenuation(camera->index, cluster_gains, &camera->position,
					&test->position, test->cluster_index, values);
				s_sound_cluster_environment_path const *clusters = *(s_sound_cluster_environment_path const **)((byte *)bsp + 0xa0);
				if (clusters[camera->index].environment_path_index != clusters[test->cluster_index].environment_path_index)
					test->portal_attenuation = values[0];
				else
					test->portal_attenuation = 0.0f;
				test->occlusion = values[1];
			}
		}
		test->obstruction += blocked_fraction;
	}
}

#include "sound_cluster_audibility.h"

/* the same record as s_sound_voice_obstruction_test, as the list of sounds to be tested holds it */
struct s_voice_position_entry
{
	long listener;
	byte unknown04[0x20];
	point3f position;
	vector3f result;
	long index, object;
	bool flag44, flag45, flag46, flag47;
};

struct s_voice_position_batch
{
	long count;
	s_voice_position_entry entries[0x48];
};

typedef void *(__fastcall *constructor_proc)(void *);
void __stdcall vector_constructor_iterator(void *array, unsigned size, int count, constructor_proc constructor);
void *__fastcall havok_noop_constructor(void *object);
real sound_portal_get_obstruction(long index);

/* The door gain of each cluster for one listener. It is cleared by a member function to match the original's
   code. */
struct s_cluster_gain_table
{
	real gains[0x200];

	real *clear()
	{
		memset(gains, 0, sizeof(gains));
		return gains;
	}
};

/* Tests the sounds of one listener. First each cluster on the far side of a door that matters to the camera's
   cluster gets the highest gain of all such doors, from sound_portal_get_obstruction. */
// @retail 0x221a70
void __stdcall sound_listener_test_voice_obstruction(long listener_index, s_voice_position_batch *batch)
{
	s_local_camera *camera = local_camera_get(listener_index);
	if (camera && camera->index != NONE)
	{
		s_structure_bsp_view *bsp = (s_structure_bsp_view *)g_loaded_level_section;
		s_cluster_gain_table gain_table;
		real *cluster_gains = gain_table.clear();
		if (bsp->audibility_count > 0)
		{
			s_structure_audibility *audibility = bsp->audibility;
			dword door_mask[4];
			memset(door_mask, 0, sizeof(door_mask));
			sound_cluster_get_door_mask(bsp, door_mask, camera->index);
			for (long door_index = 0; door_index < audibility->door_count; door_index++)
			{
				if (bit_vector_test(door_mask, door_index))
				{
					long machine_index = bsp->audibility->clusters[door_index];
					if (machine_index != NONE)
					{
						real door_gain = sound_portal_get_obstruction(machine_index);
						dword side_masks[2][16];
						vector_constructor_iterator(side_masks, 0x40, 2, havok_noop_constructor);
						sound_door_get_cluster_masks(bsp, side_masks[0], door_index, side_masks[1]);
						long far_side;
						if (bit_vector_test(side_masks[0], camera->index))
							far_side = 1;
						else if (bit_vector_test(side_masks[1], camera->index))
							far_side = 0;
						else
							continue;
						for (long cluster_index = 0; cluster_index < bsp->cluster_count; cluster_index++)
						{
							if (cluster_index != camera->index && (bit_vector_test(side_masks[far_side], cluster_index)))
							{
								real gain = cluster_gains[cluster_index];
								cluster_gains[cluster_index] = gain > door_gain ? gain : door_gain;
							}
						}
					}
				}
			}
		}
		long count = batch->count;
		for (long entry_index = 0; entry_index < count; entry_index++)
		{
			if (batch->entries[entry_index].listener == listener_index)
				sound_voice_test_source_transmission((s_sound_voice_obstruction_test *)&batch->entries[entry_index], cluster_gains, camera);
		}
	}
}
