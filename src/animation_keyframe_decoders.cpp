// @flags /O2 /arch:SSE /Gr
/* The decoders of the keyframe animation codecs (byte_keyframe_lightly_quantized,
   word_keyframe_lightly_quantized and their reverse forms). Each channel of a node keeps a sorted run of
   frame numbers, bytes or words, with a key for each; a decoder finds the last key at or before the frame by
   binary search and blends it toward the next key. The byte decoders for a position between two frames are in
   src/animation_channel_decoders.cpp. */

#include "base_definitions.h"
#include <xmmintrin.h>
#include "globals.h"
#include "animation_node_decoders.h"
#include "animation_channel_decoders.h"

// Does nothing and returns 0. All codecs of g_animation_codec_table have it in their last slot.
// @retail 0x28d170
char __stdcall animation_codec_noop(
	long a,
	long b,
	long c,
	long d)
{
	return 0;
}

typedef char (__stdcall *t_animation_codec_callback)(long, long, long, long);
t_animation_codec_callback g_codec_noop = animation_codec_noop;

/* Byte keyframe codecs: the rotation of the node at a whole frame, blended between the keys around it. Past
   the last key it would read on without a check, so the run must have a key at or after the frame. */
// @retail 0x28cdb0
void animation_codec_byte_keyframe_rotation_sample()
{
	s_animation_keyframe_table *data = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = data->rotation_runs[g_animation_rotation_channel_index];
	dword start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	byte *frames = (byte *)data + (data->rotation_frames_offset + start);
	s_quantized_quaternion *keys = (s_quantized_quaternion *)((byte *)data + data->rotation_keys_offset) + start;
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
	dword frame = *frames;
	_mm_prefetch((char const *)(keys + low), _MM_HINT_T0);
	if (g_sampling_settings.frame_index != frame)
	{
		quaternionf *result = &g_animation_decode_output->rotation;
		real weight_a = (real)(long)(frames[1] - g_sampling_settings.frame_index);
		real weight_b = (real)(long)(g_sampling_settings.frame_index - frame);
		s_quantized_quaternion *b = keys + low + 1;
		s_quantized_quaternion *a = keys + low;
		QUANTIZED_ROTATION_BLEND(a, b, weight_a, weight_b, result);
	}
	else
	{
		quaternionf *result = &g_animation_decode_output->rotation;
		s_quantized_quaternion *a = keys + low;
		QUANTIZED_ROTATION_LOAD(a, result);
	}
}

/* Byte keyframe codecs: the translation of the node at a whole frame, blended between the keys around it. The
   last key holds for all frames after it. */
// @retail 0x28cf40
void animation_codec_byte_keyframe_translation_sample()
{
	long node_index = g_animation_translation_channel_index;
	s_animation_keyframe_table *data = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = *(dword *)((byte *)data + data->translation_runs_offset + node_index * 4);
	long start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	byte *frames = (byte *)data + data->translation_frames_offset + start;
	vector3f *keys = (vector3f *)((byte *)data + data->translation_keys_offset) + start;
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
	vector3f *translation = &g_animation_decode_output->vector;
	*translation = *key;
	if (low + 1 < count)
	{
		dword frame = *frames;
		if (g_sampling_settings.frame_index != frame)
		{
			real offset = (real)(long)g_sampling_settings.frame_index - (real)(long)frame;
			real denominator = (real)(long)(frames[1] - frame);
			real reciprocal;
			RECIPROCAL(reciprocal, denominator);
			real t = reciprocal * offset;
			vector3f next = key[1];
			translation->i += (next.i - translation->i) * t;
			translation->j += (next.j - translation->j) * t;
			translation->k += (next.k - translation->k) * t;
		}
	}
}

/* Byte keyframe codecs: the scale of the node at a whole frame, blended between the keys around it. The
   pragma and the keys copied as whole dwords are there to match the original's code. */
#pragma optimize("p", on)
// @retail 0x28d090
void animation_codec_byte_keyframe_scale_sample()
{
	s_animation_keyframe_table *data = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = *(dword *)((byte *)data + data->scale_runs_offset + g_animation_scale_channel_index * 4);
	long start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	byte *frames = (byte *)data + data->scale_frames_offset + start;
	dword *keys = (dword *)((byte *)data + data->scale_keys_offset) + start;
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
		dword frame = *frames;
		long frame_index = g_sampling_settings.frame_index;
		if (frame_index != frame)
		{
			real offset = (real)frame_index - (real)(long)frame;
			real denominator = (real)(long)(frames[1] - frame);
			real reciprocal;
			RECIPROCAL(reciprocal, denominator);
			dword next_bits = key[1];
			animation_scale_interpolate(result->scale, *(real *)&next_bits, reciprocal, offset, &result->scale);
		}
	}
}
#pragma optimize("", on)

/* Word keyframe codecs: the rotation of the node at a position between two frames, blended between the keys
   around it. The last key holds for all frames after it. */
// @retail 0x28d180
void animation_codec_word_keyframe_rotation_interpolate()
{
	s_animation_keyframe_table *data = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = data->rotation_runs[g_animation_rotation_channel_index];
	long start = run >> k_animation_key_run_count_bits;
	word *frames = (word *)((byte *)data + data->rotation_frames_offset) + start;
	long count = run & k_animation_key_run_count_mask;
	s_quantized_quaternion *keys = (s_quantized_quaternion *)((byte *)data + data->rotation_keys_offset) + start;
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
		real weight_a = (real)(long)frames[low + 1] - frame;
		real weight_b = frame - (real)(long)frames[low];
		s_quantized_quaternion *b = keys + low + 1;
		s_quantized_quaternion *a = keys + low;
		QUANTIZED_ROTATION_BLEND(a, b, weight_a, weight_b, result);
	}
	else
	{
		s_quantized_quaternion *a = keys + low;
		QUANTIZED_ROTATION_LOAD(a, result);
	}
}

/* Word keyframe codecs: the translation of the node at a position between two frames, blended between the
   keys around it. */
// @retail 0x28d320
void animation_codec_word_keyframe_translation_interpolate()
{
	s_animation_keyframe_table *data = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = *(dword *)((byte *)data + data->translation_runs_offset + g_animation_translation_channel_index * 4);
	dword start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	word *frames = (word *)((byte *)data + data->translation_frames_offset) + start;
	vector3f *keys = (vector3f *)((byte *)data + data->translation_keys_offset) + start;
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
	vector3f *translation = &g_animation_decode_output->vector;
	_mm_prefetch((char const *)(keys + low), _MM_HINT_T0);
	vector3f *key = keys + low;
	*translation = *key;
	if (low + 1 < count)
	{
		dword key_frame = frames[low];
		dword next_key_frame = frames[low + 1];
		real offset = (real)(long)g_sampling_settings.frame_index + g_sampling_settings.frame_fraction;
		offset -= (real)(long)key_frame;
		real denominator = (real)(long)(next_key_frame - key_frame);
		real reciprocal;
		RECIPROCAL(reciprocal, denominator);
		real t = reciprocal * offset;
		vector3f next = key[1];
		translation->i += (next.i - translation->i) * t;
		translation->j += (next.j - translation->j) * t;
		translation->k += (next.k - translation->k) * t;
	}
}

/* Word keyframe codecs: the scale of the node at a position between two frames, blended between the keys
   around it. */
// @retail 0x28d470
void animation_codec_word_keyframe_scale_interpolate()
{
	s_animation_keyframe_table *data = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = *(dword *)((byte *)data + data->scale_runs_offset + g_animation_scale_channel_index * 4);
	dword start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	word *frames = (word *)((byte *)data + data->scale_frames_offset) + start;
	dword *keys = (dword *)((byte *)data + data->scale_keys_offset) + start;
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
		real denominator = (real)(long)(next_key_frame - key_frame);
		real reciprocal;
		RECIPROCAL(reciprocal, denominator);
		dword next_bits = key[1];
		animation_scale_interpolate(result->scale, *(real *)&next_bits, reciprocal, offset, &result->scale);
	}
}

/* Word keyframe codecs: the rotation of the node at a whole frame. Like the byte form it needs a key at or
   after the frame. */
// @retail 0x28d560
void animation_codec_word_keyframe_rotation_sample()
{
	s_animation_keyframe_table *data = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = data->rotation_runs[g_animation_rotation_channel_index];
	dword start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	word *frames = (word *)((byte *)data + data->rotation_frames_offset) + start;
	s_quantized_quaternion *keys = (s_quantized_quaternion *)((byte *)data + data->rotation_keys_offset) + start;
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
	dword frame = frames[low];
	_mm_prefetch((char const *)(keys + low), _MM_HINT_T0);
	if (g_sampling_settings.frame_index != frame)
	{
		quaternionf *result = &g_animation_decode_output->rotation;
		real weight_a = (real)(long)(frames[low + 1] - g_sampling_settings.frame_index);
		real weight_b = (real)(long)(g_sampling_settings.frame_index - frame);
		s_quantized_quaternion *b = keys + low + 1;
		s_quantized_quaternion *a = keys + low;
		QUANTIZED_ROTATION_BLEND(a, b, weight_a, weight_b, result);
	}
	else
	{
		quaternionf *result = &g_animation_decode_output->rotation;
		s_quantized_quaternion *a = keys + low;
		QUANTIZED_ROTATION_LOAD(a, result);
	}
}

/* Word keyframe codecs: the translation of the node at a whole frame, blended between the keys around it. */
// @retail 0x28d6f0
void animation_codec_word_keyframe_translation_sample()
{
	s_animation_keyframe_table *data = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = *(dword *)((byte *)data + data->translation_runs_offset + g_animation_translation_channel_index * 4);
	dword start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	word *frames = (word *)((byte *)data + data->translation_frames_offset) + start;
	vector3f *keys = (vector3f *)((byte *)data + data->translation_keys_offset) + start;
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
	vector3f *translation = &g_animation_decode_output->vector;
	_mm_prefetch((char const *)(keys + low), _MM_HINT_T0);
	vector3f *key = keys + low;
	*translation = *key;
	if (low + 1 < count)
	{
		dword frame = frames[low];
		if (g_sampling_settings.frame_index != frame)
		{
			real t = (real)(long)g_sampling_settings.frame_index - (real)(long)frame;
			real denominator = (real)(long)(frames[low + 1] - frame);
			real reciprocal;
			RECIPROCAL(reciprocal, denominator);
			t = reciprocal * t;
			vector3f next = key[1];
			translation->i += (next.i - translation->i) * t;
			translation->j += (next.j - translation->j) * t;
			translation->k += (next.k - translation->k) * t;
		}
	}
}

/* Word keyframe codecs: the scale of the node at a whole frame, blended between the keys around it. The
   pragma and the keys copied as whole dwords are there to match the original's code. */
#pragma optimize("p", on)
// @retail 0x28d840
void animation_codec_word_keyframe_scale_sample()
{
	s_animation_keyframe_table *data = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = *(dword *)((byte *)data + data->scale_runs_offset + g_animation_scale_channel_index * 4);
	dword start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	word *frames = (word *)((byte *)data + data->scale_frames_offset) + start;
	dword *keys = (dword *)((byte *)data + data->scale_keys_offset) + start;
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
		dword frame = frames[low];
		long frame_index = g_sampling_settings.frame_index;
		if (frame_index != frame)
		{
			real offset = (real)frame_index - (real)(long)frame;
			real denominator = (real)(long)(frames[low + 1] - frame);
			real reciprocal;
			RECIPROCAL(reciprocal, denominator);
			dword next_bits = key[1];
			animation_scale_interpolate(*scale, *(real *)&next_bits, reciprocal, offset, scale);
		}
	}
}
#pragma optimize("", on)
