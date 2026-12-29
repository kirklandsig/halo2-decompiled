// @flags /O2 /Gr /arch:SSE
/* These decoders read one rotation, translation or scale channel from g_sampling_settings.codec_data
   into *g_animation_decode_output. Start at g_animation_codec_table in animation_node_sampling.cpp
   to see which functions each format uses for a single frame and for interpolation.
   A channel holds one component of a skeleton node. Quantized rotations store four signed
   16-bit components. Each channel index counts preceding nodes that store that component,
   including nodes skipped by the destination mask. The header at the start of codec_data is
   an s_animation_keyframe_table for keyframe codecs and an s_animation_frame_table for the
   others. Its array offsets count bytes from the start of the header.
   Static channels ignore the frame. Other channels use frame_index and may blend toward
   next_frame_index by frame_fraction. Byte keyframe decoders blend between surrounding keys
   instead. The other keyframe decoders are in animation_keyframe_decoders.cpp. */
#include "base_definitions.h"
#include <xmmintrin.h>
#include "globals.h"
#include "animation_node_decoders.h"
#include "animation_channel_decoders.h"
#include "estimate_instructions.h"

/* Read and normalize the node's single quantized quaternion. All frames share this rotation. */
// @retail 0x28c470
void animation_codec_static_rotation_sample()
{
	long channel_index = g_animation_rotation_channel_index;
	s_quantized_quaternion *source = (s_quantized_quaternion *)g_sampling_settings.codec_data->rotations + channel_index;
	quaternionf *result = &g_animation_decode_output->rotation;

	QUANTIZED_ROTATION_LOAD(source, result);
}

// Copies a single translation per channel from the array at the table's byte offset.
PRIVATE __forceinline void animation_static_translation_copy(long channel_index, s_animation_frame_table *table,
	s_animation_output *output)
{
	long offset = channel_index * (long)sizeof(vector3f);
	offset += table->translation_offset;
	output->position = *(vector3f *)((byte *)table + offset);
}

// Copy the one translation shared by all frames of this node.
// @retail 0x28c4e0
void animation_codec_static_translation_sample()
{
	s_animation_output *destination = g_animation_decode_output;
	animation_static_translation_copy(g_animation_translation_channel_index, g_sampling_settings.codec_data, destination);
}

// Read the one scale shared by all frames of this node.
// @retail 0x28c510
void animation_codec_static_scale_sample()
{
	s_animation_frame_table *table = g_sampling_settings.codec_data;

	g_animation_decode_output->scale = ((real *)((byte *)table + table->scale_offset))[g_animation_scale_channel_index];
}

/* Blend the node's full quaternions from the current and next frames and normalize the result.
   The _blend_screen_codec uses this operation. That codec stores a full quaternion for each frame.
   A blend screen is a grid of aiming poses (s_blend_screen).
   Shuffle 0 copies the frame fraction to all four lanes.
   After squaring, shuffle 0x4e swaps the two halves so the first addition sums opposite components.
   Shuffle 0x11 exchanges those sums so the next addition gives the squared length in every lane,
   as in QUANTIZED_ROTATION_BLEND. */
// @retail 0x28c530
void animation_codec_blend_screen_rotation_interpolate()
{
	s_animation_frame_table *table = g_sampling_settings.codec_data;
	quaternionf *rotations = (quaternionf *)(table->rotations + table->rotation_stride * g_animation_rotation_channel_index);
	quaternionf *result = &g_animation_decode_output->rotation;
	real fraction = g_sampling_settings.frame_fraction;
	quaternionf *next = rotations + g_sampling_settings.next_frame_index;
	quaternionf *current = rotations + g_sampling_settings.frame_index;

	__asm
	{
		mov eax, current
		mov ecx, next
		movss xmm3, fraction
		movaps xmm1, [eax]
		movaps xmm2, [ecx]
		shufps xmm3, xmm3, 0
		subps xmm2, xmm1
		mulps xmm2, xmm3
		addps xmm2, xmm1
		movaps xmm0, xmm2
		mulps xmm0, xmm2
		movaps xmm7, xmm0
		shufps xmm7, xmm7, 0x4e
		addps xmm0, xmm7
		movaps xmm6, xmm0
		shufps xmm6, xmm6, 0x11
		addps xmm0, xmm6
		ESTIMATE_INVERSE_ROOTS_XMM0
		mov edx, result
		mulps xmm2, xmm0
		movaps [edx], xmm2
	}
}

PRIVATE __forceinline void animation_vector_interpolate(vector3f const *current, vector3f const *next,
	real fraction, vector3f *result)
{
	result->i = (next->i - current->i) * fraction + current->i;
	result->j = (next->j - current->j) * fraction + current->j;
	result->k = (next->k - current->k) * fraction + current->k;
}

/* Return a pointer to the channel's first translation. Each frame has one vector. */
PRIVATE __forceinline vector3f *animation_frame_table_translations(long channel_index, s_animation_frame_table *table)
{
	long stride = table->translation_stride;
	long offset = table->translation_offset;
	return (vector3f *)(((byte *)table + stride * channel_index) + offset);
}

/* Blend the node's translations from the current and next frames for _blend_screen_codec.
   The two vectors are static to match the original's code. */
// @retail 0x28c5d0
void animation_codec_blend_screen_translation_interpolate()
{
	static vector3f current_translation;
	static vector3f next_translation;
	s_animation_frame_table *table = g_sampling_settings.codec_data;
	vector3f *translations = animation_frame_table_translations(g_animation_translation_channel_index, table);
	real fraction = g_sampling_settings.frame_fraction;

	current_translation = translations[g_sampling_settings.frame_index];
	next_translation = translations[g_sampling_settings.next_frame_index];
	animation_vector_interpolate(&current_translation, &next_translation, fraction, &g_animation_decode_output->position);
}

// Blends the node's scales from the current and next frames for the blend screen and quantized rotation codecs.
// Both scales are loaded as whole dwords before blending to match the original's code.
// @retail 0x28c6b0
void animation_codec_scale_interpolate()
{
	s_animation_frame_table *table = g_sampling_settings.codec_data;
	dword *scales = (dword *)((byte *)table + table->scale_stride * g_animation_scale_channel_index + table->scale_offset);
	dword current_bits = scales[g_sampling_settings.frame_index];
	dword next_bits = scales[g_sampling_settings.next_frame_index];
	real current = *(real *)&current_bits;
	real next = *(real *)&next_bits;

	g_animation_decode_output->scale = (next - current) * g_sampling_settings.frame_fraction + current;
}

/* Copy the node's rotation from the current frame for _blend_screen_codec. */
// @retail 0x28c710
void animation_codec_blend_screen_rotation_sample()
{
	s_animation_frame_table *table = g_sampling_settings.codec_data;
	quaternionf *rotations = (quaternionf *)(table->rotations + table->rotation_stride * g_animation_rotation_channel_index);
	quaternionf *source = rotations + g_sampling_settings.frame_index;
	quaternionf *destination = &g_animation_decode_output->rotation;

	*destination = *source;
}

/* Copy the node's translation from the current frame.
   Both _8byte_quantized_rotation_only_codec and _blend_screen_codec use this reader. */
// @retail 0x28c750
void animation_codec_translation_sample()
{
	s_animation_frame_table *table = g_sampling_settings.codec_data;
	vector3f *source = (vector3f *)((byte *)table + (table->translation_stride * g_animation_translation_channel_index
		+ g_sampling_settings.frame_index * (long)sizeof(vector3f) + table->translation_offset));
	vector3f *destination = &g_animation_decode_output->position;

	*destination = *source;
}

/* Blend the node's quantized rotations from the current and next frames and normalize the result.
   The _8byte_quantized_rotation_only_codec uses this operation. */
// @retail 0x28c790
void animation_codec_quantized_rotation_interpolate()
{
	s_animation_frame_table *table = g_sampling_settings.codec_data;
	s_quantized_quaternion *rotations = (s_quantized_quaternion *)(table->rotations
		+ table->rotation_stride * g_animation_rotation_channel_index);
	real current_weight = 1.0f - g_sampling_settings.frame_fraction;
	real fraction = g_sampling_settings.frame_fraction;
	quaternionf *result = &g_animation_decode_output->rotation;
	s_quantized_quaternion *next = rotations + g_sampling_settings.next_frame_index;
	s_quantized_quaternion *current = rotations + g_sampling_settings.frame_index;

	QUANTIZED_ROTATION_BLEND(current, next, current_weight, fraction, result);
}

// Blends the node's translations from the current and next frames. The quantized rotation codec stores
// translations as full vectors, as in the blend screen.
// @retail 0x28c880
void animation_codec_quantized_translation_interpolate()
{
	static vector3f current_translation;
	static vector3f next_translation;
	s_animation_frame_table *table = g_sampling_settings.codec_data;
	vector3f *translations = animation_frame_table_translations(g_animation_translation_channel_index, table);
	real fraction = g_sampling_settings.frame_fraction;

	current_translation = translations[g_sampling_settings.frame_index];
	next_translation = translations[g_sampling_settings.next_frame_index];
	animation_vector_interpolate(&current_translation, &next_translation, fraction, &g_animation_decode_output->position);
}

/* Decode and normalize the node's quantized rotation from the current frame
   for _8byte_quantized_rotation_only_codec. */
// @retail 0x28c960
void animation_codec_quantized_rotation_sample()
{
	s_animation_frame_table *table = g_sampling_settings.codec_data;
	long channel_offset = table->rotation_stride * g_animation_rotation_channel_index;
	quaternionf *result = &g_animation_decode_output->rotation;
	s_quantized_quaternion *source = (s_quantized_quaternion *)(table->rotations + channel_offset)
		+ g_sampling_settings.frame_index;

	QUANTIZED_ROTATION_LOAD(source, result);
}

/* Blend the node's rotation keys at the requested frame, including its fractional part.
   The byte keyframe codecs store frame numbers as bytes. Find the last key at or before
   the frame and blend toward the next key. The two weights need not add up to 1 because
   the result is normalized. Hold the last rotation after the final key. */
// @retail 0x28c9e0
void animation_codec_byte_keyframe_rotation_interpolate()
{
	s_animation_keyframe_table *table = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = table->rotation_runs[g_animation_rotation_channel_index];
	long start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	byte *frames = (byte *)table + table->rotation_frames_offset + start;
	s_quantized_quaternion *keys = (s_quantized_quaternion *)((byte *)table + table->rotation_keys_offset
		+ start * (long)sizeof(s_quantized_quaternion));
	long low = 0;
	long high = count;
	quaternionf *result;

	// Search the frame numbers for the last key at or before the requested frame.
	while (high > low + 1)
	{
		long middle = (low + high) >> 1;

		if ((dword)frames[middle] <= (dword)g_sampling_settings.frame_index)
		{
			low = middle;
		}
		else
		{
			high = middle;
		}
	}

	_mm_prefetch((char *)(keys + low), _MM_HINT_T0);
	result = &g_animation_decode_output->rotation;
	frames += low;

	if (low + 1 < count)
	{
		real frame = (real)(long)g_sampling_settings.frame_index + g_sampling_settings.frame_fraction;
		real current_weight = frames[1] - frame;
		real next_weight = frame - frames[0];
		s_quantized_quaternion *next = keys + (low + 1);
		s_quantized_quaternion *current = keys + low;

		QUANTIZED_ROTATION_BLEND(current, next, current_weight, next_weight, result);
	}
	else
	{
		s_quantized_quaternion *current = keys + low;

		QUANTIZED_ROTATION_LOAD(current, result);
	}
}

// Blends the translation already in result toward the next key in place.
PRIVATE __forceinline void animation_vector_interpolate_toward(vector3f const *next, real fraction, vector3f *result)
{
	vector3f target = *next;
	result->i = (target.i - result->i) * fraction + result->i;
	result->j = (target.j - result->j) * fraction + result->j;
	result->k = (target.k - result->k) * fraction + result->k;
}

/* Finds the translation key at or before the frame and blends toward the next key by the fraction
   of the interval elapsed. The last key holds its value. */
// @retail 0x28cb70
void animation_codec_byte_keyframe_translation_interpolate()
{
	s_animation_keyframe_table *table = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	// Adding the run and channel offsets first preserves the load order to match the original's code.
	dword run = *(dword *)((byte *)table +
		(table->translation_runs_offset + g_animation_translation_channel_index * (long)sizeof(dword)));
	long start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	byte *frames = (byte *)table + table->translation_frames_offset + start;
	vector3f *keys = (vector3f *)((byte *)table + table->translation_keys_offset + start * (long)sizeof(vector3f));
	long low = 0;
	long high = count;
	vector3f *key;
	vector3f *destination;

	// Find the preceding key before applying the fractional part of the frame.
	while (high > low + 1)
	{
		long middle = (low + high) >> 1;

		if ((dword)frames[middle] <= (dword)g_sampling_settings.frame_index)
		{
			low = middle;
		}
		else
		{
			high = middle;
		}
	}

	_mm_prefetch((char *)(keys + low), _MM_HINT_T0);
	key = keys + low;
	destination = &g_animation_decode_output->position;
	*destination = *key;
	frames += low;

	if (low + 1 < count)
	{
		long key_frame = frames[0];
		long next_key_frame = frames[1];
		real offset = (real)(long)g_sampling_settings.frame_index + g_sampling_settings.frame_fraction;
		offset -= (real)key_frame;
		real frame_span = (real)(next_key_frame - key_frame);
		real reciprocal;
		real weight;

		RECIPROCAL(reciprocal, frame_span);

		weight = reciprocal * offset;
		animation_vector_interpolate_toward(key + 1, weight, destination);
	}
}

/* Blends between scale keys using the elapsed fraction of their frame interval, or holds the last
   scale. The local weight is unused because animation_scale_interpolate computes it again.
   The decoder copies the selected scale key as raw bits before any interpolation. */
// @retail 0x28ccc0
void animation_codec_byte_keyframe_scale_interpolate()
{
	s_animation_keyframe_table *table = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	// Adding the run and channel offsets first preserves the load order to match the original's code.
	dword run = *(dword *)((byte *)table +
		(table->scale_runs_offset + g_animation_scale_channel_index * (long)sizeof(dword)));
	long start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	byte *frames = (byte *)table + table->scale_frames_offset + start;
	dword *keys = (dword *)((byte *)table + table->scale_keys_offset + start * (long)sizeof(dword));
	long low = 0;
	long high = count;
	dword *key;
	s_animation_output *result;

	// Find the last scale key at or before this frame.
	while (high > low + 1)
	{
		long middle = (low + high) >> 1;

		if ((dword)frames[middle] <= (dword)g_sampling_settings.frame_index)
		{
			low = middle;
		}
		else
		{
			high = middle;
		}
	}

	// Keep this scale unless another key follows.
	_mm_prefetch((char *)(keys + low), _MM_HINT_T0);
	key = keys + low;
	result = g_animation_decode_output;
	*(dword *)&result->scale = *key;
	frames += low;

	// Include the partial frame when blending toward the next scale.
	if (low + 1 < count)
	{
		long key_frame = frames[0];
		long next_key_frame = frames[1];
		real offset = (real)(long)g_sampling_settings.frame_index + g_sampling_settings.frame_fraction;
		offset -= (real)key_frame;
		real frame_span = (real)(next_key_frame - key_frame);
		real reciprocal;
		real weight;

		RECIPROCAL(reciprocal, frame_span);

		weight = reciprocal * offset;
		dword next_bits = key[1];
		real next = *(real *)&next_bits;

		animation_scale_interpolate(result->scale, next, reciprocal, offset, &result->scale);
	}
}
