// @flags /O2 /Ob1 /arch:SSE /Gr
/* The two layers of a unit's animation control from tick to tick: the one that a playing sound drives with
   its curves, and the blend of 13 named channels. Also the reset of the control's overlay channels and a few
   questions about the unit's current animations. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "animation_graph_lookups.h"
#include <math.h>
#include <string.h>

extern real const g_unit_animation_weight_scale;

// The weights of both layers are stored as bytes in which 128 stands for 1. These scales, 1/128, are set when
// the game starts.
real g_unit_animation_periodic_weight_scale = g_unit_animation_weight_scale;
real g_unit_animation_channel_weight_scale = g_unit_animation_weight_scale;

/* the unit definition: the part of its weights that the sound layer keeps each tick, 0 for the default of
   0.9 */
struct s_unit_sound_layer_decay
{
	byte unknown00[0x1e8];
	real value;
};

struct s_datum
{
	short index;
	short salt;
};

static inline bool datum_is_valid(s_datum datum)
{
	return datum.salt != NONE;
}

static inline byte real_to_byte(real x)
{
	dword v = real_truncate(x);
	if (v > 0xFF)
	{
		return 0xFF;
	}
	return (byte)v;
}

/* The magnitude of a real, by clearing its sign bit. Written this way to match the original's code. */
static inline real real_sign_cleared(real x)
{
	*(dword *)&x &= 0x7fffffff;
	return x;
}

static inline signed char real_to_signed_byte(real x)
{
	long v = real_truncate(x);
	if (v < -128)
	{
		v = -128;
	}
	else if (v > 127)
	{
		v = 127;
	}
	return (signed char)v;
}

/* The animation control with the fields of its two layers (unit_animation_access.h describes them). The
   sound layer reaches from periodic_animation_index to blend_weights, the channel blend from animation to
   weights. */
struct s_vibration_state
{
	byte flags;
	byte unknown01;
	byte countdown;
	byte unknown03;
	byte unknown04[0x32];
	short periodic_animation_index;
	long trigger;
	byte unknown3c[4];
	real weight;
	byte unknown44[0xc];
	signed char blend_weights[12];
	s_datum animation;
	real rate;
	real progress;
	real target_weight;
	short channel;
	byte weights[13];
};

/* an object, with the offsets of its animation state and its animation control */
struct s_object
{
	dword tag_index;
	byte unknown04[0x126];
	short animation_state_offset;
	byte unknown12c[0x212];
	short animation_control_offset;
};

struct s_object_header
{
	byte unknown00[8];
	s_object *object;
};

#define OBJECT_FROM_INDEX(index) (((s_object_header *)g_object_headers->data)[(index) & 0xFFFF].object)
#define VIBRATION_STATE(object) ((s_vibration_state *)((byte *)(object) + (object)->animation_control_offset))

static inline s_vibration_state *vibration_state(long object_index)
{
	return VIBRATION_STATE(OBJECT_FROM_INDEX(object_index));
}

// Moves the layer that sounds drive on by a tick. With a sound it stays close to 0 for four ticks and then
// fades in by 0.15 a tick; without one it fades out by 0.075 and its weights die down. Then a countdown runs
// to the next time that the periodic animation shows, each time a random 30 to 254 ticks. Returns true while
// a sound drives the layer or its weights are not yet 0.
// @retail 0x10dc70
bool unit_animation_periodic_layer_update(long object_index)
{
	s_object *object = OBJECT_FROM_INDEX(object_index);
	s_vibration_state *state = VIBRATION_STATE(object);
	s_unit_sound_layer_decay *tag = (s_unit_sound_layer_decay *)g_tag_instances[object->tag_index & 0xFFFF].bytes;
	bool result = false;

	if (vibration_state(object_index)->trigger != NONE)
	{
		if (state->weight < 0.0001f)
		{
			real value = state->weight + 0.000033f;
			if (!(value > 0.0f))
			{
				value = 0.0f;
			}
			state->weight = value;
		}
		else
		{
			real value = state->weight + 0.15f;
			if (value > 1.0f)
			{
				value = 1.0f;
			}
			state->weight = value;
		}
		result = true;
	}
	else
	{
		real value = state->weight - 0.075f;
		if (!(value > 0.0f))
		{
			value = 0.0f;
		}
		state->weight = value;
		for (long i = 0; i < 12; i++)
		{
			real scale = 0.9f;
			if (tag->value > 0.0f)
			{
				scale = tag->value;
			}
			signed char v = real_to_signed_byte((real)state->blend_weights[i] * g_unit_animation_periodic_weight_scale * scale * 128.0f);
			state->blend_weights[i] = v;
			if (v)
			{
				result = true;
			}
		}
		if (vibration_state(object_index)->periodic_animation_index != NONE)
		{
			if (state->weight != 0.0f)
			{
				state->countdown = 0xFF;
			}
			else if (!state->countdown)
			{
				g_random_seeds->seed = g_random_seeds->seed * 0x19660d + 0x3c6ef35f;
				state->countdown = (byte)(((g_random_seeds->seed >> 16) * 225 >> 16) + 30);
			}
			else
			{
				state->countdown--;
			}
		}
	}
	return result;
}

/* a curve: the number of its keys and the place of the first one */
struct s_vibration_channel
{
	short key_count;
	short key_offset;
};

/* a key: the time in units of the time_scale, the value in units of 0.0001 */
struct s_vibration_key
{
	short time;
	short value;
};

/* The curves of a sound, one for each frame of the periodic animation. The keys of all curves follow the last
   channel. */
struct s_vibration_curves
{
	short channel_count;
	short version;
	byte unknown04[8];
	real time_scale;
	s_vibration_channel channels[1];
};

/* the curves of a sound and their size in bytes */
struct s_vibration_curve_set
{
	dword size;
	s_vibration_curves *curves;
};

/* The sound layer as the curves write it: the time in the sound, and the twelve curves with the largest
   values and those values, 128 for 1. */
struct s_vibration_output
{
	byte unknown00[0xc];
	real time;
	byte unknown10[4];
	signed char indices[12];
	signed char values[12];
};

inline real smoothstep(real t);

/* the only version of the curve data that is read */
#define VIBRATION_VERSION 0x96c

/* Reads the time in seconds and the value of a key. Data of another version leaves both as they are. */
static inline void vibration_key_read(s_vibration_curves const *curves, s_vibration_key const *key, real *time, real *value)
{
	if (curves->version == VIBRATION_VERSION)
	{
		*time = (real)key->time * curves->time_scale;
		*value = (real)key->value * 0.0001f;
	}
}

/* Moves the output toward the values of the curves at a time in seconds, by the part that blend gives, and
   keeps the twelve largest. skip_special leaves out the curves 18 to 20. The last values are kept for 24
   curves; the original does not check that a sound has no more. */
// @retail 0x10de40
void unit_animation_sound_curves_blend(s_vibration_curve_set *set, s_vibration_output *output, real time, real blend, bool skip_special)
{
	output->time = time;
	if (set->size > 0x10)
	{
		s_vibration_curves *curves = set->curves;
		if (curves && curves->version == VIBRATION_VERSION)
		{
			long used = 0;
			real previous[24];
			memset(previous, 0, sizeof(previous));
			for (long i = 0; i < 12; i++)
			{
				long index = output->indices[i];
				if (index >= 0 && index < curves->channel_count && index < 24)
				{
					previous[index] = (real)output->values[i] * g_unit_animation_periodic_weight_scale;
				}
			}

			real out_values[12];
			long out_indices[12];
			memset(out_indices, 0, sizeof(out_indices));
			memset(out_values, 0, sizeof(out_values));
			memset(output->indices, 0, sizeof(output->indices));
			memset(output->values, 0, sizeof(output->values));

			long channel_count = curves->channel_count;
			s_vibration_channel *channels = curves->channels;
			s_vibration_key *keys_base = (s_vibration_key *)(channels + channel_count);
			real t_first, v_first, t_last, v_last, t_key, t0, v0, t1, v1;
			for (long c = 0; c < channel_count; c++)
			{
				s_vibration_channel *channel = &channels[c];
				real *prior = &previous[c];
				s_vibration_key *keys = keys_base + channel->key_offset;
				real result = 0.0f;
				bool skip = skip_special && (c == 0x12 || c == 0x13 || c == 0x14);
				short key_count = channel->key_count;
				if (key_count > 0 && !skip)
				{
					s_vibration_key *last = key_count > 1 ? keys + key_count - 1 : keys;
					vibration_key_read(curves, keys, &t_first, &v_first);
					vibration_key_read(curves, last, &t_last, &v_last);
					if (t_first >= time || key_count == 1)
					{
						result = v_first;
					}
					else if (time >= t_last)
					{
						result = v_last;
					}
					else
					{
						long prev = NONE;
						s_vibration_key *key = keys;
						for (long k = 0; k < key_count; k++)
						{
							if (curves->version == VIBRATION_VERSION)
							{
								t_key = (real)key->time * curves->time_scale;
							}
							key++;
							if (t_key > time)
							{
								prev = k - 1;
								break;
							}
						}
						if (prev >= 0)
						{
							if (curves->version == VIBRATION_VERSION)
							{
								t0 = (real)keys[prev].time * curves->time_scale;
								v0 = (real)keys[prev].value * 0.0001f;
								t1 = (real)keys[prev + 1].time * curves->time_scale;
								v1 = (real)keys[prev + 1].value * 0.0001f;
							}
							if (t1 - t0 > 0.0001f)
							{
								real fraction = (time - t0) / (t1 - t0);
								real smooth = smoothstep(fraction);
								result = (v1 - v0) * smooth + v0;
								if (fabs(result) < 0.0001f)
								{
									result = 0.0f;
								}
							}
							else
							{
								result = v0;
							}
						}
					}

					result = (result - *prior) * blend + *prior;
					real magnitude = (real)fabs(result);
					if (!(magnitude < 0.0001f))
					{
						if (used < 12)
						{
							out_values[used] = result;
							out_indices[used] = c;
							used++;
						}
						else
						{
							real smallest = 3.4028235e38f;
							long smallest_index = 0;
							for (long i = 0; i < 12; i++)
							{
								if (smallest > real_sign_cleared(out_values[i]))
								{
									smallest = (real)fabs(out_values[i]);
									smallest_index = i;
								}
							}
							if (magnitude > smallest)
							{
								out_values[smallest_index] = result;
								out_indices[smallest_index] = c;
							}
						}
					}
				}
			}

			if (used > 0)
			{
				for (long i = 0; i < used; i++)
				{
					output->indices[i] = (signed char)out_indices[i];
					output->values[i] = real_to_signed_byte(out_values[i] * 128.0f);
				}
			}
		}
	}
}

// Eases a fraction with 3t^2 - 2t^3 and keeps the result within 0 to 1.
// @retail 0x10e8e0
inline real smoothstep(real t)
{
	real result = t * t * 3.0f - t * t * t * 2.0f;

	return result < 0.0f ? 0.0f : result > 1.0f ? 1.0f : result;
}

// Starts a blend toward one of the 13 channels, or to none with NONE, over a time in seconds. Without a time
// the channel gets its weight at once. If there is no channel either, the write lands in front of the
// weights, in the channel field, which nothing reads until the next blend sets it. This odd behaviour is the
// original's.
// @retail 0x10e9f0
void unit_animation_channel_blend_set(long object_index, short channel, real value, real time)
{
	s_vibration_state *state = VIBRATION_STATE(OBJECT_FROM_INDEX(object_index));
	if (datum_is_valid(state->animation))
	{
		if (channel != NONE && channel < 13)
		{
			state->channel = channel;
			state->target_weight = value;
		}
		else
		{
			state->channel = NONE;
			state->target_weight = 0.0f;
		}

		if (time > 0.0f)
		{
			state->rate = 1.0f / ((real)g_game_time_globals->ticks_per_second * time);
			state->progress = 0.0f;
		}
		else
		{
			time = 0.0f;
			for (long i = 0; i < 13; i++)
			{
				state->weights[i] = real_to_byte(time);
			}
			time = state->target_weight * 128.0f;
			state->weights[channel] = real_to_byte(time);
			state->rate = 0.0f;
			state->progress = 0.0f;
		}
	}
}

// Moves the 13 channel weights a tick closer to the wanted channel. Returns false when no blend is running.
// @retail 0x10eaf0
bool unit_animation_channel_blend_update(long object_index)
{
	s_vibration_state *state = VIBRATION_STATE(OBJECT_FROM_INDEX(object_index));
	bool result = false;

	if (state->rate > 0.0f)
	{
		state->progress += 1.0f;
		real blend = state->rate * state->progress;
		if (0.0f > blend)
		{
			blend = 0.0f;
		}
		else if (blend > 1.0f)
		{
			blend = 1.0f;
		}

		real inverse = 1.0f - blend;
		for (long i = 0; i < 13; i++)
		{
			real v = (real)state->weights[i] * g_unit_animation_channel_weight_scale;
			if (i == state->channel)
			{
				v = (state->target_weight - v) * blend + v;
			}
			else
			{
				v = v * inverse;
			}
			state->weights[i] = real_to_byte(v * 128.0f);
		}

		if (fabs(blend - 1.0f) < 0.0001f)
		{
			state->rate = 0.0f;
			state->progress = 0.0f;
		}
		result = true;
	}
	return result;
}

// Tells whether the channel blend has an animation and any of its 13 weights is above zero.
// @retail 0x10edd0
bool unit_animation_channel_blend_active(long object_index)
{
	s_vibration_state *state = VIBRATION_STATE(OBJECT_FROM_INDEX(object_index));
	bool result = false;

	if (datum_is_valid(state->animation))
	{
		long i = 0;
		while (!result)
		{
			if (i >= 13)
			{
				break;
			}
			if (state->weights[i])
			{
				result = true;
			}
			i++;
		}
	}
	return result;
}

/* Returns the bits of the nodes whose position the animation changes. They follow the bits for the rotations,
   which take a whole number of 32 bit words. */
// @retail 0x10ee70
byte *s_animation_data::get_animated_position_flags()
{
	s_animation_data_sizes *layout = sizes;
	return data + (((node_count + 0x1F) >> 3) & ~3) + layout->static_data_size + layout->animated_data_size + layout->static_node_flags_size;
}

// Tells whether the animation moves the position of a node.
// @retail 0x10eea0
bool s_animation_data::has_animated_position(short bit)
{
	s_animation_data_sizes *layout = sizes;
	long offset = (((node_count + 0x1F) >> 3) & ~3) + (bit >> 5) * 4 + layout->static_data_size + layout->animated_data_size + layout->static_node_flags_size;
	return (*(dword *)(data + offset) & (1 << (bit & 0x1F))) != 0;
}

/* an animation channel; c_animation_channel in animation_playback_sampling.h describes the fields */
struct s_trigger_state
{
	long graph_tag_index;
	short inherited_graph_index;
	short animation_index;
	long action_identifier;
	char item_index;
	char entry_index;
	short lookup_kind;
	byte start_delay_ticks;
	byte playback_status;
	struct
	{
		word is_advancing : 1;
	} flags;
	short triggered_events;
	short remaining_events;
	real rate;
	real frame_position;
};

/* a c_animation_in_graph: the graph and the animation in it */
struct s_short_pair
{
	short a;
	short b;
};

/* The animation control with its overlay channels: triggers 0 plays the unit's actions, 1 those of the
   weapon in its other hand, 2 flinches. weapon_class and weapon_type are kept while the unit has two
   weapons: the class that the first one had before and the type of the second one. cached_animations and
   overlays are the animations that unit_animation_find_overlays has looked up. */
struct s_weapon_state
{
	struct
	{
		byte flag0 : 1;
		byte has_overlays : 1;
	} flags;
	byte unknown01[2];
	byte stance_request_delay;
	byte unknown04[0x90];
	long weapon_class;
	long weapon_type;
	s_trigger_state triggers[3];
	s_short_pair cached_animations[7];
	s_short_pair overlays[3];
};

#define WEAPON_STATE(object) ((s_weapon_state *)((byte *)(object) + (object)->animation_control_offset))

static inline void trigger_head_initialize(s_trigger_state *trigger)
{
	trigger->graph_tag_index = NONE;
	trigger->inherited_graph_index = NONE;
	trigger->animation_index = NONE;
}

static inline void trigger_body_initialize(s_trigger_state *trigger)
{
	trigger->frame_position = 0.0f;
	trigger->rate = 1.0f;
	trigger->action_identifier = NONE;
	trigger->item_index = NONE;
	trigger->entry_index = NONE;
	trigger->lookup_kind = NONE;
	trigger->start_delay_ticks = 0;
	trigger->playback_status = 0;
	*(word *)&trigger->flags = 0;
	trigger->triggered_events = 0;
	trigger->remaining_events = 0;
}

// Clears the unit's three overlay channels, the stored weapon names and the animations that were looked up.
// @retail 0x10f040
void unit_animation_overlay_channels_reset(long object_index)
{
	s_weapon_state *state = WEAPON_STATE(OBJECT_FROM_INDEX(object_index));

	state->weapon_type = NONE;
	state->weapon_class = NONE;
	trigger_head_initialize(&state->triggers[0]);
	trigger_body_initialize(&state->triggers[0]);
	trigger_head_initialize(&state->triggers[1]);
	trigger_body_initialize(&state->triggers[1]);
	trigger_head_initialize(&state->triggers[2]);
	trigger_body_initialize(&state->triggers[2]);
	state->stance_request_delay = 0;
	s_short_pair *pair = &state->cached_animations[0];
	for (long i = 0; i < 7; i++)
	{
		pair->a = NONE;
		pair->b = NONE;
		pair++;
	}
	pair = &state->overlays[0];
	long count = 3;
	do
	{
		pair->a = NONE;
		pair->b = NONE;
		pair++;
		count--;
	}
	while (count);
	state->flags.has_overlays = 0;
}

/* The animation state (animation_state.h): the base animation, the graph, and the mode and the set that the
   base animation was looked up by. */
struct s_weapon_handles
{
	long channel_graph_tag_index;
	short unknown04;
	short channel_animation_index;
	byte unknown08[0x60];
	long graph_tag_index;
	byte unknown6c[4];
	long stance_identifier;
	byte unknown74[8];
	long action_name;
};

#define WEAPON_HANDLES(object) ((s_weapon_handles *)((byte *)(object) + (object)->animation_state_offset))

// Gets the mode and the set of the unit's base animation. Returns false, with NONE for both, when none plays.
// @retail 0x10f630
bool unit_animation_get_current_names(long object_index, long *first, long *second)
{
	s_weapon_handles *handles = WEAPON_HANDLES(OBJECT_FROM_INDEX(object_index));
	bool result = false;

	if (handles->graph_tag_index != NONE && handles->channel_graph_tag_index != NONE && handles->channel_animation_index != NONE)
	{
		*first = handles->stance_identifier;
		*second = handles->action_name;
		result = true;
	}
	else
	{
		*first = NONE;
		*second = NONE;
	}
	return result;
}

// Tells whether an action overlay of the unit, or one of the weapon in its other hand, is still playing.
// @retail 0x10f820
bool unit_animation_overlay_is_playing(long object_index)
{
	s_weapon_state *state = WEAPON_STATE(OBJECT_FROM_INDEX(object_index));
	s_trigger_state *trigger0 = &state->triggers[0];
	s_trigger_state *trigger1 = &state->triggers[1];
	bool result = false;

	if ((trigger0->graph_tag_index != NONE && trigger0->animation_index != NONE && TEST_FIELD_BIT(trigger0->flags.is_advancing) && !(trigger0->playback_status & 9)) ||
		(trigger1->graph_tag_index != NONE && trigger1->animation_index != NONE && TEST_FIELD_BIT(trigger1->flags.is_advancing) && !(trigger1->playback_status & 9)))
	{
		result = true;
	}
	return result;
}
