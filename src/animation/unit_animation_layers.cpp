// @flags /O2 /Ob1 /arch:SSE /Gr
/* Updates two layers of a unit's pose on each tick: the sound layer (periodic_layer), which moves the lips with
   the curves of a sound, and the channel blend (channel_blend), which fades between 13 named poses.
   unit_animation_advance_channels in unit_animation_control.cpp calls both updates. Start here at
   unit_animation_periodic_layer_update, which fades the sound layer in and out. While a sound plays,
   unit_animation_sound_curves_blend sets the weights of its curves.
   This file also resets overlays, tells which animations are playing and reads the node flags for
   animated positions. unit_animation_layer_sampling.cpp adds both layers to the pose. */

#include "unit_animation_layers.h"
#include "unit_animation_access.h"
#include "animation_state.h"
#include "object_tag_definitions.h"
#include "object_function_lookup.h"
#include "object_script_values.h"
#include "bitstream_vectors.h"
#include "bit_vector.h"
#include "globals.h"
#include "real_math_types.h"
#include "animation_graph_lookups.h"
#include <math.h>
#include <string.h>

enum
{
	k_lipsync_curve_limit = 24,
	_lipsync_script_filter_first = 18,
	_lipsync_script_filter_middle = 19,
	_lipsync_script_filter_last = 20,
	k_periodic_hold_ticks = 0xFF,
	k_periodic_minimum_ticks = 30,
	k_periodic_delay_choices = 225,
	k_cached_pose_count = 7
};

#define k_lipsync_preload_step 0.000033f
#define k_lipsync_fade_in_step 0.15f
#define k_lipsync_fade_out_step 0.075f
#define k_lipsync_default_decay 0.9f
#define k_lipsync_key_scale 0.0001f
#define k_layer_weight_units 128.0f

// Sound curve weights are signed bytes and channel weights are unsigned bytes.
// Both use units of 1/128. The sound layer's own weight is a real.
real g_unit_animation_periodic_weight_scale = g_unit_animation_weight_scale;
real g_unit_animation_channel_weight_scale = g_unit_animation_weight_scale;

/* Cuts off the fraction. A whole number outside 0 to 255 then gives 255. */
static inline byte real_to_byte(real value)
{
	dword whole = real_truncate(value);
	if (whole > 0xFF)
	{
		return 0xFF;
	}
	return (byte)whole;
}

/* Clears the sign bit to get the magnitude. Written this way to match the original's code. */
static inline real real_sign_cleared(real weight)
{
	*(dword *)&weight &= 0x7fffffff;
	return weight;
}

/* Cuts off the fraction and holds the result within -128 to 127. */
static inline signed char real_to_signed_byte(real value)
{
	long whole = real_truncate(value);
	if (whole < -128)
	{
		whole = -128;
	}
	else if (whole > 127)
	{
		whole = 127;
	}
	return (signed char)whole;
}

/* Returns the animation control of a unit, which holds both layers. */
static inline s_unit_animation_control *unit_animation_layers_get(long object_index)
{
	return UNIT_ANIMATION_CONTROL(ANIMATED_UNIT_GET(object_index));
}

// Advances the sound layer one tick. Returns true while the layer has a sound or a curve still has weight,
// even if the layer weight is zero. From zero, a sound adds 0.000033 to the layer's weight per tick
// for four ticks, then 0.15 per tick up to 1. At a positive weight below 0.0001,
// unit_animation_periodic_layer_sample only requests the animations. At those weights it runs only with a
// countdown of 1 to 6 ticks or an active channel blend. The channel blend still uses the weight to select frames.
// Without a sound the weight falls by 0.075 per tick and the weights of the curves decay.
// @retail 0x10dc70
bool unit_animation_periodic_layer_update(long object_index)
{
	s_animated_unit *object = ANIMATED_UNIT_GET(object_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(object);
	s_unit_definition *definition = (s_unit_definition *)g_tag_instances[(dword)object->definition_index & k_tag_index_mask].bytes;
	bool result = false;

	// Keep the separate lookups of the control for the two tests, as in the original.
	if (unit_animation_layers_get(object_index)->periodic_layer.sound_tag_index != NONE)
	{
		if (control->periodic_layer.layer_weight < k_real_epsilon)
		{
			real weight = control->periodic_layer.layer_weight + k_lipsync_preload_step;
			if (!(weight > 0.0f))
			{
				weight = 0.0f;
			}
			control->periodic_layer.layer_weight = weight;
		}
		else
		{
			real weight = control->periodic_layer.layer_weight + k_lipsync_fade_in_step;
			if (weight > 1.0f)
			{
				weight = 1.0f;
			}
			control->periodic_layer.layer_weight = weight;
		}
		result = true;
	}
	else
	{
		real weight = control->periodic_layer.layer_weight - k_lipsync_fade_out_step;
		if (!(weight > 0.0f))
		{
			weight = 0.0f;
		}
		control->periodic_layer.layer_weight = weight;

		// Decay the individual curves even after the layer itself has faded out.
		for (long slot = 0; slot < k_lipsync_sample_count; slot++)
		{
			real scale = k_lipsync_default_decay;
			if (definition->unit.lipsync.decay_weight > 0.0f)
			{
				scale = definition->unit.lipsync.decay_weight;
			}
			signed char decayed_weight = real_to_signed_byte((real)control->periodic_layer.blend_weights[slot] *
				g_unit_animation_periodic_weight_scale * scale * k_layer_weight_units);
			control->periodic_layer.blend_weights[slot] = decayed_weight;
			if (decayed_weight)
			{
				result = true;
			}
		}

		/* Fade-out holds the countdown at 255. At zero layer weight, counts 6 through 1
		   briefly show frame 17 if it exists. At zero the countdown restarts at 30 to 254 ticks. */
		if (unit_animation_layers_get(object_index)->periodic_layer.periodic_animation.index != NONE)
		{
			if (control->periodic_layer.layer_weight != 0.0f)
			{
				control->periodic_frame_countdown = k_periodic_hold_ticks;
			}
			else if (!control->periodic_frame_countdown)
			{
				g_random_seeds->local_seed = g_random_seeds->local_seed * k_object_random_multiplier + k_object_random_increment;
				control->periodic_frame_countdown = (byte)(((g_random_seeds->local_seed >> k_object_random_shift) *
					k_periodic_delay_choices >> k_object_random_shift) + k_periodic_minimum_ticks);
			}
			else
			{
				control->periodic_frame_countdown--;
			}
		}
	}
	return result;
}

/* The header of one curve: the number of its keys and the index of its first key in the array that all curves
   share. */
struct s_sound_animation_curve_header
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
   header. */
struct s_sound_animation_curves
{
	short curve_count;
	short version;
	byte unknown04[8];
	real time_scale;
	s_sound_animation_curve_header headers[1];
};

/* The curve data of a sound: its size in bytes and the curves. Playback supplies an s_sound_animation_curve_bytes
   (sound_animation_data.h). The sampler reads the byte count as unsigned and the data as a table of curves. */
struct s_sound_animation_curve_set
{
	dword byte_count;
	s_sound_animation_curves *data;
};

// This declaration lets the compiler inline the call below to match the original's code.
inline real smoothstep(real fraction);

/* Only this version of the curve data is read. */
#define SOUND_ANIMATION_CURVE_VERSION 0x96c

/* Reads the time in seconds and the value of a key. Data of another version leaves both as they are. */
static inline void sound_animation_key_read(s_sound_animation_curves const *curves, s_sound_animation_key const *key,
	real *time, real *value)
{
	if (curves->version == SOUND_ANIMATION_CURVE_VERSION)
	{
		*time = (real)key->time * curves->time_scale;
		*value = (real)key->value * k_lipsync_key_scale;
	}
}

// Samples the sound curves at time in seconds and blends their frame weights with the previous sample.
// Keeps the largest absolute weights. Missing or unsupported data leaves the previous weights in place.
// The loop over curves assumes the sound has at most k_lipsync_curve_limit of them.
// @retail 0x10de40
void unit_animation_sound_curves_blend(s_sound_animation_curve_set *set, s_unit_animation_periodic_layer *layer,
	real time, real blend, bool filter_scripted_curves)
{
	layer->sound_time_seconds = time;
	if (set->byte_count > (long)offsetof(s_sound_animation_curves, headers))
	{
		s_sound_animation_curves *curves = set->data;
		if (curves && curves->version == SOUND_ANIMATION_CURVE_VERSION)
		{
			// Expand the last sample by frame number.
			long used = 0;
			real previous[k_lipsync_curve_limit];
			memset(previous, 0, sizeof(previous));
			// An unused slot can overwrite frame zero's previous weight with zero, as in the original.
			for (long slot = 0; slot < k_lipsync_sample_count; slot++)
			{
				long frame = layer->frames[slot];
				if (frame >= 0 && frame < curves->curve_count && frame < k_lipsync_curve_limit)
				{
					previous[frame] = (real)layer->blend_weights[slot] * g_unit_animation_periodic_weight_scale;
				}
			}

			real out_weights[k_lipsync_sample_count];
			long out_frames[k_lipsync_sample_count];
			memset(out_frames, 0, sizeof(out_frames));
			memset(out_weights, 0, sizeof(out_weights));
			memset(layer->frames, 0, sizeof(layer->frames));
			memset(layer->blend_weights, 0, sizeof(layer->blend_weights));

			// All curves share the key array that follows their headers.
			long curve_count = curves->curve_count;
			s_sound_animation_curve_header *headers = curves->headers;
			s_sound_animation_key *keys_base = (s_sound_animation_key *)(headers + curve_count);
			real first_time, first_value, last_time, last_value, key_time;
			real left_time, left_value, right_time, right_value;
			for (long curve = 0; curve < curve_count; curve++)
			{
				s_sound_animation_curve_header *header = &headers[curve];
				real *prior = &previous[curve];
				s_sound_animation_key *keys = keys_base + header->key_offset;
				real weight = 0.0f;
				bool skip = filter_scripted_curves && (curve == _lipsync_script_filter_first ||
					curve == _lipsync_script_filter_middle || curve == _lipsync_script_filter_last);
				short key_count = header->key_count;
				if (key_count > 0 && !skip)
				{
					// Hold the end values outside the keyed interval.
					s_sound_animation_key *last = key_count > 1 ? keys + key_count - 1 : keys;
					sound_animation_key_read(curves, keys, &first_time, &first_value);
					sound_animation_key_read(curves, last, &last_time, &last_value);
					if (first_time >= time || key_count == 1)
					{
						weight = first_value;
					}
					else if (time >= last_time)
					{
						weight = last_value;
					}
					else
					{
						// Find the last key at or before the sound time.
						long left_key = NONE;
						s_sound_animation_key *key = keys;
						for (long key_index = 0; key_index < key_count; key_index++)
						{
							if (curves->version == SOUND_ANIMATION_CURVE_VERSION)
							{
								key_time = (real)key->time * curves->time_scale;
							}
							key++;
							if (key_time > time)
							{
								left_key = key_index - 1;
								break;
							}
						}

						// Ease between keys unless their times nearly coincide.
						if (left_key >= 0)
						{
							if (curves->version == SOUND_ANIMATION_CURVE_VERSION)
							{
								left_time = (real)keys[left_key].time * curves->time_scale;
								left_value = (real)keys[left_key].value * k_lipsync_key_scale;
								right_time = (real)keys[left_key + 1].time * curves->time_scale;
								right_value = (real)keys[left_key + 1].value * k_lipsync_key_scale;
							}
							if (right_time - left_time > k_real_epsilon)
							{
								real fraction = (time - left_time) / (right_time - left_time);
								real smooth = smoothstep(fraction);
								weight = (right_value - left_value) * smooth + left_value;
								if (fabs(weight) < k_real_epsilon)
								{
									weight = 0.0f;
								}
							}
							else
							{
								weight = left_value;
							}
						}
					}

					// Blend with the previous sample before comparing magnitudes.
					weight = (weight - *prior) * blend + *prior;
					real magnitude = (real)fabs(weight);
					if (!(magnitude < k_real_epsilon))
					{
						if (used < k_lipsync_sample_count)
						{
							out_weights[used] = weight;
							out_frames[used] = curve;
							used++;
						}
						else
						{
							// Replace the first minimum only if the new curve is stronger.
							real smallest = k_real_max;
							long smallest_index = 0;
							for (long slot = 0; slot < k_lipsync_sample_count; slot++)
							{
								if (smallest > real_sign_cleared(out_weights[slot]))
								{
									smallest = (real)fabs(out_weights[slot]);
									smallest_index = slot;
								}
							}
							if (magnitude > smallest)
							{
								out_weights[smallest_index] = weight;
								out_frames[smallest_index] = curve;
							}
						}
					}
				}
			}

			// Pack the survivors back into signed bytes for the pose sampler.
			if (used > 0)
			{
				for (long slot = 0; slot < used; slot++)
				{
					layer->frames[slot] = (signed char)out_frames[slot];
					layer->blend_weights[slot] = real_to_signed_byte(out_weights[slot] * k_layer_weight_units);
				}
			}
		}
	}
}

// Eases a fraction with 3t^2 - 2t^3 and keeps the result within 0 to 1.
// @retail 0x10e8e0
inline real smoothstep(real fraction)
{
	real result = fraction * fraction * 3.0f - fraction * fraction * fraction * 2.0f;

	return result < 0.0f ? 0.0f : result > 1.0f ? 1.0f : result;
}

// Tells whether there is an animation, which its index alone decides. Both indices are passed by value to match
// the original's code, which loads the whole pair.
static inline bool blend_animation_valid(c_animation_in_graph animation)
{
	return animation.index != NONE;
}

// Starts a blend toward one of the 13 named poses, which channel numbers from 0 to 12, over a time in seconds.
// NONE fades all of them out. Without a blend animation nothing changes.
// A nonpositive time applies the weights immediately using the original channel index unchecked.
// With NONE this writes zero into the high byte of the stored channel index.
// @retail 0x10e9f0
void unit_animation_channel_blend_set(long object_index, short channel, real target_weight, real seconds)
{
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(ANIMATED_UNIT_GET(object_index));
	if (blend_animation_valid(control->channel_blend.animation))
	{
		if (channel != NONE && channel < k_unit_animation_blend_channel_count)
		{
			control->channel_blend.channel = channel;
			control->channel_blend.target_weight = target_weight;
		}
		else
		{
			control->channel_blend.channel = NONE;
			control->channel_blend.target_weight = 0.0f;
		}

		if (seconds > 0.0f)
		{
			control->channel_blend.rate = 1.0f / ((real)g_game_time_globals->ticks_per_second * seconds);
			control->channel_blend.progress = 0.0f;
		}
		else
		{
			// The immediate case reuses seconds for weights in units of 1/128.
			seconds = 0.0f;
			for (long slot = 0; slot < k_unit_animation_blend_channel_count; slot++)
			{
				control->channel_blend.weights[slot] = real_to_byte(seconds);
			}
			seconds = control->channel_blend.target_weight * k_layer_weight_units;
			control->channel_blend.weights[channel] = real_to_byte(seconds);
			control->channel_blend.rate = 0.0f;
			control->channel_blend.progress = 0.0f;
		}
	}
}

// Advances the blend toward the selected pose by one tick and returns true for each tick of the blend,
// including its last. Applies the elapsed fraction of the blend to the weights left by the previous
// tick. Returns false when no blend is running.
// @retail 0x10eaf0
bool unit_animation_channel_blend_update(long object_index)
{
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(ANIMATED_UNIT_GET(object_index));
	bool result = false;

	if (control->channel_blend.rate > 0.0f)
	{
		control->channel_blend.progress += 1.0f;
		real blend = control->channel_blend.rate * control->channel_blend.progress;
		if (0.0f > blend)
		{
			blend = 0.0f;
		}
		else if (blend > 1.0f)
		{
			blend = 1.0f;
		}

		real inverse = 1.0f - blend;
		for (long slot = 0; slot < k_unit_animation_blend_channel_count; slot++)
		{
			real weight = (real)control->channel_blend.weights[slot] * g_unit_animation_channel_weight_scale;
			if (slot == control->channel_blend.channel)
			{
				weight = (control->channel_blend.target_weight - weight) * blend + weight;
			}
			else
			{
				weight = weight * inverse;
			}
			control->channel_blend.weights[slot] = real_to_byte(weight * k_layer_weight_units);
		}

		if (fabs(blend - 1.0f) < k_real_epsilon)
		{
			control->channel_blend.rate = 0.0f;
			control->channel_blend.progress = 0.0f;
		}
		result = true;
	}
	return result;
}

// Tells whether the channel blend has an animation and any of its 13 weights is above zero.
// @retail 0x10edd0
bool unit_animation_channel_blend_active(long object_index)
{
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(ANIMATED_UNIT_GET(object_index));
	bool result = false;

	if (blend_animation_valid(control->channel_blend.animation))
	{
		long slot = 0;
		while (!result)
		{
			if (slot >= k_unit_animation_blend_channel_count)
			{
				break;
			}
			if (control->channel_blend.weights[slot])
			{
				result = true;
			}
			slot++;
		}
	}
	return result;
}

// Like animation_node_sampling.cpp, round each set of node bits up to whole dwords.
#define NODE_FLAGS_SIZE(node_count) ((((node_count) + 0x1F) >> 3) & ~3)

// Returns the bits that tell which nodes have animated positions. They follow the animated rotation bits.
// @retail 0x10ee70
byte *s_animation_data::get_animated_position_flags()
{
	s_animation_data_sizes *layout = sizes;
	return data + NODE_FLAGS_SIZE(node_count) + layout->static_data_size +
		layout->animated_data_size + layout->static_node_flags_size;
}

// Tells whether the clip moves a node, that is, stores animated positions for it.
// @retail 0x10eea0
bool s_animation_data::has_animated_position(short node_index)
{
	s_animation_data_sizes *layout = sizes;
	// The node's word index is folded into the clip's byte offset to match the original's code.
	long position_word_offset = NODE_FLAGS_SIZE(node_count) +
		(node_index >> k_bit_vector_dword_shift) * (long)sizeof(dword) + layout->static_data_size +
		layout->animated_data_size + layout->static_node_flags_size;
	return (*(dword *)(data + position_word_offset) & (1 << (node_index & k_bit_vector_dword_mask))) != 0;
}

// The animation control as unit_animation_overlay_channels_reset clears it. This view of s_unit_animation_control
// in unit_animation_access.h has the seven poses as an array. The ride flag in a byte and the unsigned stance
// delay match the original's code.
struct s_unit_overlay_reset
{
	byte : 1;
	byte has_ride_overlays : 1;
	byte unknown01[2];
	byte stance_request_delay;
	byte unknown04[0x90];
	long saved_primary_weapon_class;
	long offhand_weapon_type;
	c_animation_channel channels[k_unit_overlay_channel_count];
	c_animation_in_graph cached_animations[k_cached_pose_count];
	c_animation_in_graph ride_overlays[k_unit_ride_overlay_count];
};
CHECK_OFFSET(s_unit_overlay_reset, saved_primary_weapon_class, 0x94);
CHECK_OFFSET(s_unit_overlay_reset, channels, 0x9c);
CHECK_OFFSET(s_unit_overlay_reset, cached_animations, 0xfc);
CHECK_OFFSET(s_unit_overlay_reset, ride_overlays, 0x118);
CHECK_SIZE(s_unit_overlay_reset, 0x124);

/* Forgets the channel's clip. */
static inline void overlay_channel_clear_animation(c_animation_channel *channel)
{
	channel->graph_tag_index = NONE;
	channel->animation_id.graph_index = NONE;
	channel->animation_id.index = NONE;
}

/* Puts the rest of the channel back to its start values. */
static inline void overlay_channel_reset_playback(c_animation_channel *channel)
{
	channel->frame_position = 0.0f;
	channel->rate = 1.0f;
	channel->set_id = NONE;
	channel->item_index = NONE;
	channel->animation_index = NONE;
	channel->source_kind = NONE;
	channel->delay_ticks = 0;
	channel->status_flags = 0;
	channel->flags = 0;
	channel->triggered_events = 0;
	channel->remaining_events = 0;
}

// Clears the unit's three overlay channels, the stored weapon names and the animations that were looked up.
// @retail 0x10f040
void unit_animation_overlay_channels_reset(long object_index)
{
	s_unit_overlay_reset *control = (s_unit_overlay_reset *)UNIT_ANIMATION_CONTROL(ANIMATED_UNIT_GET(object_index));

	control->offhand_weapon_type = NONE;
	control->saved_primary_weapon_class = NONE;
	overlay_channel_clear_animation(&control->channels[_unit_overlay_action]);
	overlay_channel_reset_playback(&control->channels[_unit_overlay_action]);
	overlay_channel_clear_animation(&control->channels[_unit_overlay_offhand]);
	overlay_channel_reset_playback(&control->channels[_unit_overlay_offhand]);
	overlay_channel_clear_animation(&control->channels[_unit_overlay_flinch_or_default]);
	overlay_channel_reset_playback(&control->channels[_unit_overlay_flinch_or_default]);
	control->stance_request_delay = 0;
	c_animation_in_graph *animation = &control->cached_animations[0];
	for (long i = 0; i < (long)NUMBEROF(control->cached_animations); i++)
	{
		animation->graph_index = NONE;
		animation->index = NONE;
		animation++;
	}
	animation = &control->ride_overlays[0];
	long count = (long)NUMBEROF(control->ride_overlays);
	do
	{
		animation->graph_index = NONE;
		animation->index = NONE;
		animation++;
		count--;
	}
	while (count);
	control->has_ride_overlays = 0;
}

// Returns true and writes the requested mode and set names if the base channel has an animation,
// even if it is paused. The graph may have supplied a different set.
// Without an animation, returns false and writes NONE to both outputs.
// @retail 0x10f630
bool unit_animation_get_current_names(long object_index, long *mode_name, long *set_name)
{
	s_animation_state *state = UNIT_ANIMATION_STATE(ANIMATED_UNIT_GET(object_index));
	bool result = false;

	if (state->graph_tag_index != NONE && state->channels[_animation_channel_base].graph_tag_index != NONE &&
		state->channels[_animation_channel_base].animation_id.index != NONE)
	{
		*mode_name = state->current_mode;
		*set_name = state->current_set;
		result = true;
	}
	else
	{
		*mode_name = NONE;
		*set_name = NONE;
	}
	return result;
}

// Tells whether an action overlay of the unit, or one of the weapon in its other hand, is still playing.
// @retail 0x10f820
bool unit_animation_overlay_is_playing(long object_index)
{
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(ANIMATED_UNIT_GET(object_index));
	c_animation_channel *action_channel = &control->channels[_unit_overlay_action];
	c_animation_channel *offhand_channel = &control->channels[_unit_overlay_offhand];
	bool result = false;

	if ((action_channel->graph_tag_index != NONE && action_channel->animation_id.index != NONE &&
			TEST_FIELD_BIT(action_channel->is_playing) && !(action_channel->status_flags & k_channel_stands_still_mask)) ||
		(offhand_channel->graph_tag_index != NONE && offhand_channel->animation_id.index != NONE &&
			TEST_FIELD_BIT(offhand_channel->is_playing) && !(offhand_channel->status_flags & k_channel_stands_still_mask)))
	{
		result = true;
	}
	return result;
}
