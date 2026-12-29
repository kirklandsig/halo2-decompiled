// @flags /O2 /arch:SSE /Gr
/* Animation sampling uses these decoders to read a node's rotation, translation and scale from byte
   and word keyframe codecs. The reverse forms use the same decoders. Each node channel pairs its keys
   with sorted byte or word frame numbers. A key is the value stored at one of those frames.
   A binary search finds the last key at or before the requested frame for blending toward the next key.
   Whole-frame rotation samples need a key at or beyond the requested frame. The other decoders hold
   the last key when there is no next key.
   Each run gives the first key index and key count for one channel. Frame and key offsets are in bytes
   from the start of codec_data.
   The rotation weights are distances in frames. Normalizing the quaternion removes their common scale.
   Start with animation_codec_byte_keyframe_translation_sample to follow the search and the blend.
   The byte decoders for positions between frames are in src/animation/animation_channel_decoders.cpp. */

#include "base_definitions.h"
#include <xmmintrin.h>
#include "globals.h"
#include "animation_node_decoders.h"
#include "animation_channel_decoders.h"
#include "animation_keyframe_decoders.h"

// Does nothing and returns 0. All codecs of g_animation_codec_table have it in their last slot.
// @retail 0x28d170
char __stdcall animation_codec_noop(
	long unused1,
	long unused2,
	long unused3,
	long unused4)
{
	return 0;
}

// A second pointer to animation_codec_noop. Nothing in src/ or include/ reads it.
// g_animation_codec_table names the function directly.
typedef char (__stdcall *t_animation_codec_callback)(long, long, long, long);
t_animation_codec_callback g_codec_noop = animation_codec_noop;

/* Samples the node's rotation at a whole frame using byte frame numbers.
   Blends the keys on either side unless the frame matches a key. The run must have a key
   at or after the requested frame because the decoder reads the next key without an end check. */
// @retail 0x28cdb0
void animation_codec_byte_keyframe_rotation_sample()
{
	s_animation_keyframe_table *table = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = table->rotation_runs[g_animation_rotation_channel_index];
	dword start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	byte *frames = (byte *)table + (table->rotation_frames_offset + start);
	s_quantized_quaternion *keys = (s_quantized_quaternion *)((byte *)table + table->rotation_keys_offset) + start;

	long low = 0;
	long high = count;
	while (high > low + 1)
	{
		long middle = (high + low) >> 1;
		if (frames[middle] <= (dword)g_sampling_settings.frame_index)
		{
			low = middle;
		}
		else
		{
			high = middle;
		}
	}

	frames += low;
	dword key_frame = *frames;
	_mm_prefetch((char const *)(keys + low), _MM_HINT_T0);
	if (g_sampling_settings.frame_index != key_frame)
	{
		quaternionf *result = &g_animation_decode_output->rotation;
		real current_weight = (real)(long)(frames[1] - g_sampling_settings.frame_index);
		real next_weight = (real)(long)(g_sampling_settings.frame_index - key_frame);
		s_quantized_quaternion *next = keys + low + 1;
		s_quantized_quaternion *current = keys + low;
		QUANTIZED_ROTATION_BLEND(current, next, current_weight, next_weight, result);
	}
	else
	{
		quaternionf *result = &g_animation_decode_output->rotation;
		s_quantized_quaternion *current = keys + low;
		QUANTIZED_ROTATION_LOAD(current, result);
	}
}

/* Samples the node's translation at a whole frame using byte frame numbers.
   Blends the keys on either side. The last key holds for all frames after it. */
// @retail 0x28cf40
void animation_codec_byte_keyframe_translation_sample()
{
	long channel_index = g_animation_translation_channel_index;
	s_animation_keyframe_table *table = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = ((dword *)((byte *)table + table->translation_runs_offset))[channel_index];
	long start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	byte *frames = (byte *)table + table->translation_frames_offset + start;
	vector3f *keys = (vector3f *)((byte *)table + table->translation_keys_offset) + start;

	long low = 0;
	long high = count;
	while (high > low + 1)
	{
		long middle = (high + low) >> 1;
		if (frames[middle] <= (dword)g_sampling_settings.frame_index)
		{
			low = middle;
		}
		else
		{
			high = middle;
		}
	}

	frames += low;
	_mm_prefetch((char const *)(keys + low), _MM_HINT_T0);
	vector3f *key = keys + low;
	vector3f *translation = &g_animation_decode_output->position;
	*translation = *key;
	if (low + 1 < count)
	{
		dword key_frame = *frames;
		if (g_sampling_settings.frame_index != key_frame)
		{
			real offset = (real)(long)g_sampling_settings.frame_index - (real)(long)key_frame;
			real frame_span = (real)(long)(frames[1] - key_frame);
			real reciprocal;
			RECIPROCAL(reciprocal, frame_span);
			real fraction = reciprocal * offset;
			vector3f next = key[1];
			translation->i += (next.i - translation->i) * fraction;
			translation->j += (next.j - translation->j) * fraction;
			translation->k += (next.k - translation->k) * fraction;
		}
	}
}

// Sample scale at a whole frame using byte frame numbers. The pragma and the keys copied as whole dwords are there to
// match the original's code. An exact match or the last key needs no interpolation.
#pragma optimize("p", on)
// @retail 0x28d090
void animation_codec_byte_keyframe_scale_sample()
{
	s_animation_keyframe_table *table = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = ((dword *)((byte *)table + table->scale_runs_offset))[g_animation_scale_channel_index];
	long start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	byte *frames = (byte *)table + table->scale_frames_offset + start;
	dword *keys = (dword *)((byte *)table + table->scale_keys_offset) + start;

	long low = 0;
	long high = count;
	while (high > low + 1)
	{
		long middle = (high + low) >> 1;
		if (frames[middle] <= (dword)g_sampling_settings.frame_index)
		{
			low = middle;
		}
		else
		{
			high = middle;
		}
	}

	s_animation_output *result = g_animation_decode_output;
	frames += low;
	_mm_prefetch((char const *)(keys + low), _MM_HINT_T0);
	dword *key = keys + low;
	*(dword *)&result->scale = *key;
	if (low + 1 < count)
	{
		dword key_frame = *frames;
		long frame_index = g_sampling_settings.frame_index;
		if (frame_index != key_frame)
		{
			real offset = (real)frame_index - (real)(long)key_frame;
			real frame_span = (real)(long)(frames[1] - key_frame);
			real reciprocal;
			RECIPROCAL(reciprocal, frame_span);
			dword next_bits = key[1];
			animation_scale_interpolate(result->scale, *(real *)&next_bits, reciprocal, offset, &result->scale);
		}
	}
}
#pragma optimize("", on)

/* Interpolates the node's rotation at a fractional frame using word frame numbers.
   Blends the keys on either side. The last key holds for all frames after it. */
// @retail 0x28d180
void animation_codec_word_keyframe_rotation_interpolate()
{
	s_animation_keyframe_table *table = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = table->rotation_runs[g_animation_rotation_channel_index];
	long start = run >> k_animation_key_run_count_bits;
	word *frames = (word *)((byte *)table + table->rotation_frames_offset) + start;
	long count = run & k_animation_key_run_count_mask;
	s_quantized_quaternion *keys = (s_quantized_quaternion *)((byte *)table + table->rotation_keys_offset) + start;

	long low = 0;
	long high = count;
	while (high > low + 1)
	{
		long middle = (high + low) >> 1;
		if (frames[middle] <= (dword)g_sampling_settings.frame_index)
		{
			low = middle;
		}
		else
		{
			high = middle;
		}
	}

	_mm_prefetch((char const *)(keys + low), _MM_HINT_T0);
	quaternionf *result = &g_animation_decode_output->rotation;
	if (low + 1 < count)
	{
		real frame = (real)(long)g_sampling_settings.frame_index + g_sampling_settings.frame_fraction;
		real current_weight = (real)(long)frames[low + 1] - frame;
		real next_weight = frame - (real)(long)frames[low];
		s_quantized_quaternion *next = keys + low + 1;
		s_quantized_quaternion *current = keys + low;
		QUANTIZED_ROTATION_BLEND(current, next, current_weight, next_weight, result);
	}
	else
	{
		s_quantized_quaternion *current = keys + low;
		QUANTIZED_ROTATION_LOAD(current, result);
	}
}

/* Interpolates the node's translation at a fractional frame using word frame numbers.
   Blends the keys on either side. */
// @retail 0x28d320
void animation_codec_word_keyframe_translation_interpolate()
{
	s_animation_keyframe_table *table = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = ((dword *)((byte *)table + table->translation_runs_offset))[g_animation_translation_channel_index];
	dword start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	word *frames = (word *)((byte *)table + table->translation_frames_offset) + start;
	vector3f *keys = (vector3f *)((byte *)table + table->translation_keys_offset) + start;

	long low = 0;
	long high = count;
	while (high > low + 1)
	{
		long middle = (high + low) >> 1;
		if (frames[middle] <= (dword)g_sampling_settings.frame_index)
		{
			low = middle;
		}
		else
		{
			high = middle;
		}
	}

	vector3f *translation = &g_animation_decode_output->position;
	_mm_prefetch((char const *)(keys + low), _MM_HINT_T0);
	vector3f *key = keys + low;
	*translation = *key;
	if (low + 1 < count)
	{
		dword key_frame = frames[low];
		dword next_key_frame = frames[low + 1];
		real offset = (real)(long)g_sampling_settings.frame_index + g_sampling_settings.frame_fraction;
		offset -= (real)(long)key_frame;
		real frame_span = (real)(long)(next_key_frame - key_frame);
		real reciprocal;
		RECIPROCAL(reciprocal, frame_span);
		real fraction = reciprocal * offset;
		vector3f next = key[1];
		translation->i += (next.i - translation->i) * fraction;
		translation->j += (next.j - translation->j) * fraction;
		translation->k += (next.k - translation->k) * fraction;
	}
}

/* Interpolates the node's scale at a fractional frame using word frame numbers.
   Blends the keys on either side. */
// @retail 0x28d470
void animation_codec_word_keyframe_scale_interpolate()
{
	s_animation_keyframe_table *table = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = ((dword *)((byte *)table + table->scale_runs_offset))[g_animation_scale_channel_index];
	dword start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	word *frames = (word *)((byte *)table + table->scale_frames_offset) + start;
	dword *keys = (dword *)((byte *)table + table->scale_keys_offset) + start;

	long low = 0;
	long high = count;
	while (high > low + 1)
	{
		long middle = (high + low) >> 1;
		if (frames[middle] <= (dword)g_sampling_settings.frame_index)
		{
			low = middle;
		}
		else
		{
			high = middle;
		}
	}

	_mm_prefetch((char const *)(keys + low), _MM_HINT_T0);
	dword *key = keys + low;
	s_animation_output *result = g_animation_decode_output;
	*(dword *)&result->scale = *key;
	if (low + 1 < count)
	{
		dword key_frame = frames[low];
		dword next_key_frame = frames[low + 1];
		real frame = (real)(long)g_sampling_settings.frame_index + g_sampling_settings.frame_fraction;
		real offset = frame - (real)(long)key_frame;
		real frame_span = (real)(long)(next_key_frame - key_frame);
		real reciprocal;
		RECIPROCAL(reciprocal, frame_span);
		dword next_bits = key[1];
		animation_scale_interpolate(result->scale, *(real *)&next_bits, reciprocal, offset, &result->scale);
	}
}

/* Samples the node's rotation at a whole frame using word frame numbers.
   Like the byte decoder, it needs a key at or after the requested frame. */
// @retail 0x28d560
void animation_codec_word_keyframe_rotation_sample()
{
	s_animation_keyframe_table *table = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = table->rotation_runs[g_animation_rotation_channel_index];
	dword start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	word *frames = (word *)((byte *)table + table->rotation_frames_offset) + start;
	s_quantized_quaternion *keys = (s_quantized_quaternion *)((byte *)table + table->rotation_keys_offset) + start;

	long low = 0;
	long high = count;
	while (high > low + 1)
	{
		long middle = (high + low) >> 1;
		if (frames[middle] <= (dword)g_sampling_settings.frame_index)
		{
			low = middle;
		}
		else
		{
			high = middle;
		}
	}

	dword key_frame = frames[low];
	_mm_prefetch((char const *)(keys + low), _MM_HINT_T0);
	if (g_sampling_settings.frame_index != key_frame)
	{
		quaternionf *result = &g_animation_decode_output->rotation;
		real current_weight = (real)(long)(frames[low + 1] - g_sampling_settings.frame_index);
		real next_weight = (real)(long)(g_sampling_settings.frame_index - key_frame);
		s_quantized_quaternion *next = keys + low + 1;
		s_quantized_quaternion *current = keys + low;
		QUANTIZED_ROTATION_BLEND(current, next, current_weight, next_weight, result);
	}
	else
	{
		quaternionf *result = &g_animation_decode_output->rotation;
		s_quantized_quaternion *current = keys + low;
		QUANTIZED_ROTATION_LOAD(current, result);
	}
}

/* Samples the node's translation at a whole frame using word frame numbers.
   Blends the keys on either side. */
// @retail 0x28d6f0
void animation_codec_word_keyframe_translation_sample()
{
	s_animation_keyframe_table *table = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = ((dword *)((byte *)table + table->translation_runs_offset))[g_animation_translation_channel_index];
	dword start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	word *frames = (word *)((byte *)table + table->translation_frames_offset) + start;
	vector3f *keys = (vector3f *)((byte *)table + table->translation_keys_offset) + start;

	long low = 0;
	long high = count;
	while (high > low + 1)
	{
		long middle = (high + low) >> 1;
		if (frames[middle] <= (dword)g_sampling_settings.frame_index)
		{
			low = middle;
		}
		else
		{
			high = middle;
		}
	}

	vector3f *translation = &g_animation_decode_output->position;
	_mm_prefetch((char const *)(keys + low), _MM_HINT_T0);
	vector3f *key = keys + low;
	*translation = *key;
	if (low + 1 < count)
	{
		dword key_frame = frames[low];
		if (g_sampling_settings.frame_index != key_frame)
		{
			real offset = (real)(long)g_sampling_settings.frame_index - (real)(long)key_frame;
			real frame_span = (real)(long)(frames[low + 1] - key_frame);
			real reciprocal;
			RECIPROCAL(reciprocal, frame_span);
			real fraction = reciprocal * offset;
			vector3f next = key[1];
			translation->i += (next.i - translation->i) * fraction;
			translation->j += (next.j - translation->j) * fraction;
			translation->k += (next.k - translation->k) * fraction;
		}
	}
}

// Sample scale at a whole frame using word frame numbers. The pragma and the keys copied as whole dwords are there to
// match the original's code. An exact match or the last key needs no interpolation.
#pragma optimize("p", on)
// @retail 0x28d840
void animation_codec_word_keyframe_scale_sample()
{
	s_animation_keyframe_table *table = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = ((dword *)((byte *)table + table->scale_runs_offset))[g_animation_scale_channel_index];
	dword start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	word *frames = (word *)((byte *)table + table->scale_frames_offset) + start;
	dword *keys = (dword *)((byte *)table + table->scale_keys_offset) + start;

	long low = 0;
	long high = count;
	while (high > low + 1)
	{
		long middle = (high + low) >> 1;
		if (frames[middle] <= (dword)g_sampling_settings.frame_index)
		{
			low = middle;
		}
		else
		{
			high = middle;
		}
	}

	_mm_prefetch((char const *)(keys + low), _MM_HINT_T0);
	dword *key = keys + low;
	real *scale = &g_animation_decode_output->scale;
	*(dword *)scale = *key;
	if (low + 1 < count)
	{
		dword key_frame = frames[low];
		long frame_index = g_sampling_settings.frame_index;
		if (frame_index != key_frame)
		{
			real offset = (real)frame_index - (real)(long)key_frame;
			real frame_span = (real)(long)(frames[low + 1] - key_frame);
			real reciprocal;
			RECIPROCAL(reciprocal, frame_span);
			dword next_bits = key[1];
			animation_scale_interpolate(*scale, *(real *)&next_bits, reciprocal, offset, scale);
		}
	}
}
#pragma optimize("", on)
