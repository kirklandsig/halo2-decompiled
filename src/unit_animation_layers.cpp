// @flags /O2 /Ob1 /arch:SSE /Gr
/* Updates the sound layer and the blend of 13 named channels on each tick. The unit also uses this
   code to reset its overlay channels and check which animations are playing. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "animation_graph_lookups.h"
#include <math.h>
#include <string.h>

// The weights of both layers are stored as bytes in which 128 stands for 1. These scales, 1/128, are set when
// the game starts.
real g_unit_animation_periodic_weight_scale = g_unit_animation_weight_scale;
real g_unit_animation_channel_weight_scale = g_unit_animation_weight_scale;

/* The unit definition sets the fraction of each curve weight kept per tick without a sound.
   Nonpositive values select 0.9. */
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

/* Clears the sign bit to get the magnitude. Written this way to match the original's code. */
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
struct s_unit_animation_layers_view
{
	byte flags;
	byte unknown01;
	byte countdown;
	byte unknown03;
	byte unknown04[0x32];
	short periodic_animation_index;
	long sound_tag_index;
	byte unknown3c[4];
	real layer_weight;
	byte unknown44[0xc];
	signed char blend_weights[12];
	s_datum animation;
	real rate;
	real progress;
	real target_weight;
	short channel;
	byte weights[13];
};

/* The object stores offsets to its animation state and animation control. */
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
#define ANIMATION_LAYERS(object) ((s_unit_animation_layers_view *)((byte *)(object) + (object)->animation_control_offset))

static inline s_unit_animation_layers_view *unit_animation_layers_get(long object_index)
{
	return ANIMATION_LAYERS(OBJECT_FROM_INDEX(object_index));
}

// From zero, a sound adds 0.000033 per tick for four ticks, then 0.15 per tick up to a weight of 1.
// Without a sound the weight falls by 0.075 per tick and the curve weights decay. Returns true
// for a sound or any remaining curve weight, even if the layer weight is zero.
// @retail 0x10dc70
bool unit_animation_periodic_layer_update(long object_index)
{
	s_object *object = OBJECT_FROM_INDEX(object_index);
	s_unit_animation_layers_view *state = ANIMATION_LAYERS(object);
	s_unit_sound_layer_decay *tag = (s_unit_sound_layer_decay *)g_tag_instances[object->tag_index & 0xFFFF].bytes;
	bool result = false;

	if (unit_animation_layers_get(object_index)->sound_tag_index != NONE)
	{
		if (state->layer_weight < 0.0001f)
		{
			real value = state->layer_weight + 0.000033f;
			if (!(value > 0.0f))
			{
				value = 0.0f;
			}
			state->layer_weight = value;
		}
		else
		{
			real value = state->layer_weight + 0.15f;
			if (value > 1.0f)
			{
				value = 1.0f;
			}
			state->layer_weight = value;
		}
		result = true;
	}
	else
	{
		real value = state->layer_weight - 0.075f;
		if (!(value > 0.0f))
		{
			value = 0.0f;
		}
		state->layer_weight = value;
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
		/* Fade-out holds the countdown at 255. At zero layer weight it counts down to zero,
		   then restarts at a random 30 to 254 ticks. */
		if (unit_animation_layers_get(object_index)->periodic_animation_index != NONE)
		{
			if (state->layer_weight != 0.0f)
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

/* Each curve counts its keys and gives the offset of its first key in the shared array, in keys. */
struct s_sound_animation_channel
{
	short key_count;
	short key_offset;
};

/* Multiply time by time_scale for seconds and value by 0.0001 for the curve weight. */
struct s_sound_animation_key
{
	short time;
	short value;
};

/* The curves of a sound, one for each frame of the periodic animation. The keys of all curves follow the last
   channel. */
struct s_sound_animation_curves
{
	short channel_count;
	short version;
	byte unknown04[8];
	real time_scale;
	s_sound_animation_channel channels[1];
};

/* The set gives the size of the sound curve data in bytes. */
struct s_sound_animation_curve_set
{
	dword size;
	s_sound_animation_curves *curves;
};

/* The sound layer stores the playback time and up to twelve frame indices with signed weights
   in units of 1/128. */
struct s_sound_animation_output
{
	byte unknown00[0xc];
	real time;
	byte unknown10[4];
	signed char indices[12];
	signed char values[12];
};

inline real smoothstep(real t);

/* Only this version of the curve data is read. */
#define SOUND_ANIMATION_CURVE_VERSION 0x96c

/* Reads the time in seconds and the value of a key. Data of another version leaves both as they are. */
static inline void sound_animation_key_read(s_sound_animation_curves const *curves, s_sound_animation_key const *key, real *time, real *value)
{
	if (curves->version == SOUND_ANIMATION_CURVE_VERSION)
	{
		*time = (real)key->time * curves->time_scale;
		*value = (real)key->value * 0.0001f;
	}
}

/* Samples the curves at time in seconds and blends toward them by blend. Keeps up to twelve weights
   with the largest absolute values. Setting skip_special omits curves 18 through 20.
   The original assumes at most 24 curves when reading previous weights. */
// @retail 0x10de40
void unit_animation_sound_curves_blend(s_sound_animation_curve_set *set, s_sound_animation_output *output, real time, real blend, bool skip_special)
{
	output->time = time;
	if (set->size > 0x10)
	{
		s_sound_animation_curves *curves = set->curves;
		if (curves && curves->version == SOUND_ANIMATION_CURVE_VERSION)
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
			s_sound_animation_channel *channels = curves->channels;
			s_sound_animation_key *keys_base = (s_sound_animation_key *)(channels + channel_count);
			real t_first, v_first, t_last, v_last, t_key, t0, left_value, t1, right_value;
			for (long c = 0; c < channel_count; c++)
			{
				s_sound_animation_channel *channel = &channels[c];
				real *prior = &previous[c];
				s_sound_animation_key *keys = keys_base + channel->key_offset;
				real result = 0.0f;
				bool skip = skip_special && (c == 0x12 || c == 0x13 || c == 0x14);
				short key_count = channel->key_count;
				if (key_count > 0 && !skip)
				{
					s_sound_animation_key *last = key_count > 1 ? keys + key_count - 1 : keys;
					sound_animation_key_read(curves, keys, &t_first, &v_first);
					sound_animation_key_read(curves, last, &t_last, &v_last);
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
						s_sound_animation_key *key = keys;
						for (long k = 0; k < key_count; k++)
						{
							if (curves->version == SOUND_ANIMATION_CURVE_VERSION)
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
							if (curves->version == SOUND_ANIMATION_CURVE_VERSION)
							{
								t0 = (real)keys[prev].time * curves->time_scale;
								left_value = (real)keys[prev].value * 0.0001f;
								t1 = (real)keys[prev + 1].time * curves->time_scale;
								right_value = (real)keys[prev + 1].value * 0.0001f;
							}
							if (t1 - t0 > 0.0001f)
							{
								real fraction = (time - t0) / (t1 - t0);
								real smooth = smoothstep(fraction);
								result = (right_value - left_value) * smooth + left_value;
								if (fabs(result) < 0.0001f)
								{
									result = 0.0f;
								}
							}
							else
							{
								result = left_value;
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

// Blends toward one of 13 channels over time in seconds. NONE fades all channels out.
// A nonpositive time applies the weights immediately using the original channel index unchecked.
// With NONE this writes zero into the last byte of channel, which the next blend resets before use.
// @retail 0x10e9f0
void unit_animation_channel_blend_set(long object_index, short channel, real value, real time)
{
	s_unit_animation_layers_view *state = ANIMATION_LAYERS(OBJECT_FROM_INDEX(object_index));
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
	s_unit_animation_layers_view *state = ANIMATION_LAYERS(OBJECT_FROM_INDEX(object_index));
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
	s_unit_animation_layers_view *state = ANIMATION_LAYERS(OBJECT_FROM_INDEX(object_index));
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

// @retail 0x10eea0
bool s_animation_data::has_animated_position(short bit)
{
	s_animation_data_sizes *layout = sizes;
	long offset = (((node_count + 0x1F) >> 3) & ~3) + (bit >> 5) * 4 + layout->static_data_size + layout->animated_data_size + layout->static_node_flags_size;
	return (*(dword *)(data + offset) & (1 << (bit & 0x1F))) != 0;
}

/* See c_animation_channel in animation_playback_sampling.h for the fields of this channel. */
struct s_overlay_channel_view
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

/* This pair stores the graph and animation indices of a c_animation_in_graph. */
struct s_short_pair
{
	short a;
	short b;
};

/* The three channels in overlay_channels play the unit's actions, off-hand weapon actions, and flinches or
   the default overlay, in that order. While dual wielding, weapon_class holds the first weapon's
   previous class and weapon_type holds the second weapon's type. unit_animation_find_overlays fills
   cached_animations and overlays. */
struct s_unit_animation_control_view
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
	s_overlay_channel_view overlay_channels[3];
	s_short_pair cached_animations[7];
	s_short_pair overlays[3];
};

#define OVERLAY_CONTROL(object) ((s_unit_animation_control_view *)((byte *)(object) + (object)->animation_control_offset))

static inline void overlay_channel_clear_animation(s_overlay_channel_view *channel)
{
	channel->graph_tag_index = NONE;
	channel->inherited_graph_index = NONE;
	channel->animation_index = NONE;
}

static inline void overlay_channel_reset_playback(s_overlay_channel_view *channel)
{
	channel->frame_position = 0.0f;
	channel->rate = 1.0f;
	channel->action_identifier = NONE;
	channel->item_index = NONE;
	channel->entry_index = NONE;
	channel->lookup_kind = NONE;
	channel->start_delay_ticks = 0;
	channel->playback_status = 0;
	*(word *)&channel->flags = 0;
	channel->triggered_events = 0;
	channel->remaining_events = 0;
}

// Clears the unit's three overlay channels, the stored weapon names and the animations that were looked up.
// @retail 0x10f040
void unit_animation_overlay_channels_reset(long object_index)
{
	s_unit_animation_control_view *state = OVERLAY_CONTROL(OBJECT_FROM_INDEX(object_index));

	state->weapon_type = NONE;
	state->weapon_class = NONE;
	overlay_channel_clear_animation(&state->overlay_channels[0]);
	overlay_channel_reset_playback(&state->overlay_channels[0]);
	overlay_channel_clear_animation(&state->overlay_channels[1]);
	overlay_channel_reset_playback(&state->overlay_channels[1]);
	overlay_channel_clear_animation(&state->overlay_channels[2]);
	overlay_channel_reset_playback(&state->overlay_channels[2]);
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
struct s_animation_state_view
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

#define BASE_ANIMATION_STATE(object) ((s_animation_state_view *)((byte *)(object) + (object)->animation_state_offset))

// Gets the mode and the set of the unit's base animation. Returns false, with NONE for both, when none plays.
// @retail 0x10f630
bool unit_animation_get_current_names(long object_index, long *mode_name, long *action_name)
{
	s_animation_state_view *state = BASE_ANIMATION_STATE(OBJECT_FROM_INDEX(object_index));
	bool result = false;

	if (state->graph_tag_index != NONE && state->channel_graph_tag_index != NONE && state->channel_animation_index != NONE)
	{
		*mode_name = state->stance_identifier;
		*action_name = state->action_name;
		result = true;
	}
	else
	{
		*mode_name = NONE;
		*action_name = NONE;
	}
	return result;
}

// Tells whether an action overlay of the unit, or one of the weapon in its other hand, is still playing.
// @retail 0x10f820
bool unit_animation_overlay_is_playing(long object_index)
{
	s_unit_animation_control_view *state = OVERLAY_CONTROL(OBJECT_FROM_INDEX(object_index));
	s_overlay_channel_view *action_channel = &state->overlay_channels[0];
	s_overlay_channel_view *offhand_channel = &state->overlay_channels[1];
	bool result = false;

	if ((action_channel->graph_tag_index != NONE && action_channel->animation_index != NONE && TEST_FIELD_BIT(action_channel->flags.is_advancing) && !(action_channel->playback_status & 9)) ||
		(offhand_channel->graph_tag_index != NONE && offhand_channel->animation_index != NONE && TEST_FIELD_BIT(offhand_channel->flags.is_advancing) && !(offhand_channel->playback_status & 9)))
	{
		result = true;
	}
	return result;
}
