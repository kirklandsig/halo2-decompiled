// @flags /O2 /arch:SSE /Gr
/* SOUND_TRANSMISSION_AND_EFFECTS.CPP: sound transmission helpers: whether a listener hears
   a sound through the structure's clusters, the effect parameters of a
   sound's environment, and the conversions of its DSP parameters */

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

/* rounds as the x87 does (random_real_between's fld/fistp idiom) */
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

/* a sound as the transmission test reads it */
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

/* whether a listener may hear a sound: always without a listener, never
   when the sound is in another structure or cluster too far away */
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

/* the gain of a speaker for a direction */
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

/* a DSP effect data block (src/sound_driver_channels.cpp reads them) */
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

/* a parameter of an effect component (16 bytes) */
struct s_effect_parameter
{
	long type;
	real default_value;
	real minimum;
	real maximum;
};

/* an effect component (0x18 bytes): the effect it drives and the data
   written to it, then its parameters */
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

/* a function driving a parameter from the effect's inputs (16 bytes) */
struct s_effect_function
{
	short input;
	short range_input;
	s_tag_data function;
	real period;
};

/* how a template sets the parameters of one component (0x1c bytes) */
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

/* a sound effect template's settings of the components */
struct s_effect_overrides
{
	long count;
	s_effect_component_overrides *components;
	byte unknown08[8];
	dword component_mask;
};

/* the inputs of the effect functions: four values, then the direction of
   the sound */
struct s_effect_inputs
{
	real values[4];
	vector3f direction;
};

dword sound_effect_get_dsp_mask(long string_handle, long index);

/* fills the data block of one component of a sound effect */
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

/* writes the data blocks of a sound effect's components to a buffer: their
   count, then each block; the size in bytes goes to buffer_size */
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

/* the environment effects of a sound */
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

/* the voice effect settings (include/network_voice.h) */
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

// Sets the voice effect and mix bin on a play request when its effect template supplies them.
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

/* a sound effect of a playback (its template): the effect definition's tag
   and the template's settings */
struct s_playback_sound_effect
{
	byte unknown00[4];
	long definition_tag_index;
	byte unknown08[0x20 - 8];
	long override_count;
	s_effect_overrides *overrides;
};

/* a platform playback, or a sound class's (0x34 bytes) */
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

/* the effect data of a sound: data blocks and their size in bytes */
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

/* the effects of a sound played through its class and its playback */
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
		/* retail reads the playback's effect here, whichever was chosen */
		s_playback_sound_effect *effect = playback->effect_count > 0 ? playback->effects : NULL;

		sound_effect_build_dsp_buffer(effect->overrides, sound_effect_tag_get_components(effect->definition_tag_index), inputs,
			effects->effect.data, &effects->effect.size);
	}
	else
	{
		effects->effect.size = 0;
	}
}

/* the effect data of a platform playback */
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

/* ---- the sound environment a point hears ---- */

struct s_structure_bsp_planes_view;
struct s_bsp3d_disk;
long sound_cluster_find_nearest_portal(long cluster_index, point3f const *point, real *distance);
real structure_portal_distance_to_point(s_structure_bsp_planes_view const *owner, s_bsp3d_disk const *disk, point3f const *point);

/* the structure's sound environments, as their disks (0x24 bytes) */
struct s_sound_environment_disk_view
{
	byte unknown00[0x24];
};

struct s_sound_environment_bsp_view
{
	byte unknown00[0x60];
	s_sound_environment_disk_view *environments;
};

/* how much a point is inside the sound environment nearest to a source in
   a cluster: 0 at its disk, approaching 1 far away; and a value of the
   source */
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
		real local_1 = structure_portal_distance_to_point((s_structure_bsp_planes_view const *)bsp, (s_bsp3d_disk const *)disk, listener);
		result[1] = value;
		result[0] = (real)(1.0 - 1.0f / (local_1 + 1.0f));
	}
	else
	{
		result[0] = 1.0f;
		result[1] = 0.0f;
	}
}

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
bool collision_bsp_trace_segment(dword arg_0, s_slot_entry_list *arg_1, s_collision_bsp_test_vector_result *arg_2,
	real arg_3, long arg_4, byte const *arg_5, point3f const *arg_6, vector3f const *arg_7);
void sound_portal_get_attenuation(long arg_0, real const *arg_2, point3f const *arg_1,
	point3f const *arg_3, long arg_4, real *arg_5);

void vector3f_negate(vector3f const *vector, vector3f *result); /* forced inline in src/object_transforms.cpp */

PRIVATE inline void sound_obstruction_hit_point(point3f const *point, vector3f const *vector, real t, point3f *result)
{
	result->x = vector->i * t + point->x;
	result->y = vector->j * t + point->y;
	result->z = vector->k * t + point->z;
}

// Computes voice attenuation using collision traces or cluster distance, portal distance and door gain.
// @retail 0x221e30
void sound_voice_test_source_transmission(s_sound_voice_obstruction_test *arg_0, real const *arg_1, s_local_camera const *arg_2)
{
	if (*(long const *)arg_2->leaf_index != arg_0->leaf_index)
	{
		real local_0 = 0.0f;
		s_structure_bsp_view *local_13 = (s_structure_bsp_view *)g_loaded_level_section;
		if (!arg_0->skip_raycast)
		{
			s_sound_obstruction_trace_result local_1, local_2;
			vector3f ray, reverse_ray;
			byte const *local_5 = g_breakable_surface_state + g_scenario_loaded_structure * 0x20 + 1;
			vector3d_from_points3d(&arg_2->position, &arg_0->position, &ray);
			if (collision_bsp_trace_segment(1, g_structure_collision_bsp, (s_collision_bsp_test_vector_result *)&local_1,
				1.0f, 0x100, local_5, &arg_2->position, &ray))
			{
				vector3f_negate(&ray, &reverse_ray);
				if (collision_bsp_trace_segment(1, g_structure_collision_bsp, (s_collision_bsp_test_vector_result *)&local_2,
					1.0f, 0x100, local_5, &arg_0->position, &reverse_ray))
				{
					local_0 = 1.0f - local_2.hit_fraction - local_1.hit_fraction;
					local_0 = PIN(local_0, 0.0f, 1.0f);
					if (local_0 > 0.0f)
					{
						arg_0->has_hit = true;
						sound_obstruction_hit_point(&arg_2->position, &ray, local_1.hit_fraction, &arg_0->forward_hit_point);
						arg_0->forward_hit_fraction = local_1.hit_fraction;
						sound_obstruction_hit_point(&arg_0->position, &reverse_ray, local_2.hit_fraction, &arg_0->reverse_hit_point);
						arg_0->reverse_hit_fraction = local_2.hit_fraction;
					}
				}
				else
					local_0 = 1.0f - local_1.hit_fraction;
			}
		}
		else if (!arg_0->is_non_spatial && arg_2->index != arg_0->cluster_index)
		{
			real local_6 = sound_cluster_pair_distance(local_13, arg_2->index, arg_0->cluster_index);
			real local_7 = distance3d(&arg_2->position, &arg_0->position);
			local_0 = 1.0f - local_7 / ((local_7 + local_6) > 0.001f ? (local_7 + local_6) : 0.001f);
		}
		if (arg_2->index != NONE && arg_0->cluster_index != NONE && arg_2->index != arg_0->cluster_index)
		{
			if (arg_0->is_non_spatial)
			{
				arg_0->portal_attenuation = 0.0f;
				arg_0->occlusion = arg_1[arg_0->cluster_index];
			}
			else
			{
				real values[2];
				sound_portal_get_attenuation(arg_2->index, arg_1, &arg_2->position,
					&arg_0->position, arg_0->cluster_index, values);
				s_sound_cluster_environment_path const *local_9 = *(s_sound_cluster_environment_path const **)((byte *)local_13 + 0xa0);
				if (local_9[arg_2->index].environment_path_index != local_9[arg_0->cluster_index].environment_path_index)
					arg_0->portal_attenuation = values[0];
				else
					arg_0->portal_attenuation = 0.0f;
				arg_0->occlusion = values[1];
			}
		}
		arg_0->obstruction += local_0;
	}
}

#include "sound_cluster_audibility.h"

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
void __stdcall vector_constructor_iterator(void *arg_0, unsigned arg_1, int arg_2, constructor_proc arg_3);
void *__fastcall havok_noop_constructor(void *arg_0);
real sound_portal_get_obstruction(long arg_0);

/* the per-cluster gains of one listener, cleared before use (a plain memset of a local this large makes
   VC realign the frame with `and esp, -8`; retail's clear doesn't, as with sound_system_update's value tables)
   */
struct s_cluster_gain_table
{
	real gains[0x200];

	real *clear()
	{
		memset(gains, 0, sizeof(gains));
		return gains;
	}
};

/* raises each cluster's gain to the door gain of every door audible from the listener's cluster,
   then runs the voices of that listener against the gains */
// @retail 0x221a70
void __stdcall sound_listener_test_voice_obstruction(long arg_0, s_voice_position_batch *arg_1)
{
	s_local_camera *local_0 = local_camera_get(arg_0);
	if (local_0 && local_0->index != NONE)
	{
		s_structure_bsp_view *local_1 = (s_structure_bsp_view *)g_loaded_level_section;
		s_cluster_gain_table local_13;
		real *local_2 = local_13.clear();
		if (local_1->audibility_count > 0)
		{
			s_structure_audibility *audibility = local_1->audibility;
			dword local_4[4];
			memset(local_4, 0, sizeof(local_4));
			sound_cluster_get_door_mask(local_1, local_4, local_0->index);
			for (long local_5 = 0; local_5 < audibility->door_count; local_5++)
			{
				if (bit_vector_test(local_4, local_5))
				{
					long local_6 = local_1->audibility->clusters[local_5];
					if (local_6 != NONE)
					{
						real local_7 = sound_portal_get_obstruction(local_6);
						dword local_8[2][16];
						vector_constructor_iterator(local_8, 0x40, 2, havok_noop_constructor);
						sound_door_get_cluster_masks(local_1, local_8[0], local_5, local_8[1]);
						long local_9;
						if (bit_vector_test(local_8[0], local_0->index))
							local_9 = 1;
						else if (bit_vector_test(local_8[1], local_0->index))
							local_9 = 0;
						else
							continue;
						for (long local_11 = 0; local_11 < local_1->cluster_count; local_11++)
						{
							if (local_11 != local_0->index && (bit_vector_test(local_8[local_9], local_11)))
							{
								real gain = local_2[local_11];
								local_2[local_11] = gain > local_7 ? gain : local_7;
							}
						}
					}
				}
			}
		}
		long count = arg_1->count;
		for (long local_12 = 0; local_12 < count; local_12++)
		{
			if (arg_1->entries[local_12].listener == arg_0)
				sound_voice_test_source_transmission((s_sound_voice_obstruction_test *)&arg_1->entries[local_12], local_2, local_0);
		}
	}
}
