// @flags /O2 /Gr /arch:SSE
/* The decoders of the animation codecs that keep a value for each frame, and the blending decoders of the
   byte keyframe codecs (animation_keyframe_decoders.cpp has the rest). Each reads the rotation, translation
   or scale of one channel (g_animation_rotation_channel_index and its like) from
   g_sampling_settings.codec_data and writes it to *g_animation_decode_output. A codec samples either one
   frame (frame_index) or blends toward next_frame_index by frame_fraction. */
#include "base_definitions.h"
#include <xmmintrin.h>
#include "globals.h"
#include "animation_node_decoders.h"
#include "animation_channel_decoders.h"

/* _uncompressed_static_data_codec: one quantized rotation for each node, whatever the frame */
// @retail 0x28c470
void animation_codec_static_rotation_sample()
{
	long node_index = g_animation_rotation_channel_index;
	s_quantized_quaternion *source = (s_quantized_quaternion *)((s_animation_frame_table *)g_sampling_settings.codec_data)->rotations + node_index;
	quaternionf *result = &g_animation_decode_output->rotation;

	QUANTIZED_ROTATION_LOAD(source, result);
}

PRIVATE __forceinline void animation_static_translation_copy(long node_index, s_animation_frame_table *data, s_animation_output *output)
{
	long offset = node_index * 12;
	offset += data->translation_offset;
	output->vector = *(vector3f *)((byte *)data + offset);
}

/* _uncompressed_static_data_codec: one translation for each node */
// @retail 0x28c4e0
void animation_codec_static_translation_sample()
{
	s_animation_output *destination = g_animation_decode_output;
	animation_static_translation_copy(g_animation_translation_channel_index, (s_animation_frame_table *)g_sampling_settings.codec_data, destination);
}

/* _uncompressed_static_data_codec: one scale for each node */
// @retail 0x28c510
void animation_codec_static_scale_sample()
{
	s_animation_frame_table *data = (s_animation_frame_table *)g_sampling_settings.codec_data;

	g_animation_decode_output->scale = *(real *)((byte *)data + data->scale_offset + g_animation_scale_channel_index * 4);
}

/* _blend_screen_codec: blends the node's rotations of the two frames, which are full quaternions, and
   normalizes the result */
// @retail 0x28c530
void animation_codec_blend_screen_rotation_interpolate()
{
	s_animation_frame_table *data = (s_animation_frame_table *)g_sampling_settings.codec_data;
	quaternionf *rotations = (quaternionf *)(data->rotations + data->rotation_stride * g_animation_rotation_channel_index);
	quaternionf *result = &g_animation_decode_output->rotation;
	real t = g_sampling_settings.frame_fraction;
	quaternionf *b = rotations + g_sampling_settings.next_frame_index;
	quaternionf *a = rotations + g_sampling_settings.frame_index;

	__asm
	{
		mov eax, a
		mov ecx, b
		movss xmm3, t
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
#if GAME_BUILD && defined(PORT_RSQRTPS_XMM0) /* the PC version's own routine for this instruction */
		PORT_RSQRTPS_XMM0
#else
		rsqrtps xmm0, xmm0
#endif
		mov edx, result
		mulps xmm2, xmm0
		movaps [edx], xmm2
	}
}

PRIVATE __forceinline void animation_vector_interpolate(vector3f const *a, vector3f const *b, real t, vector3f *result)
{
	result->i = (b->i - a->i) * t + a->i;
	result->j = (b->j - a->j) * t + a->j;
	result->k = (b->k - a->k) * t + a->k;
}

/* the translations of a node, one for each frame */
PRIVATE __forceinline vector3f *animation_frame_table_translations(long node_index, s_animation_frame_table *data)
{
	long stride = data->translation_stride;
	long offset = data->translation_offset;
	return (vector3f *)(((byte *)data + stride * node_index) + offset);
}

/* _blend_screen_codec: blends the node's translations of the two frames. The two vectors are static to match
   the original's code. */
// @retail 0x28c5d0
void animation_codec_blend_screen_translation_interpolate()
{
	static vector3f vector_a;
	static vector3f vector_b;
	s_animation_frame_table *data = (s_animation_frame_table *)g_sampling_settings.codec_data;
	vector3f *translations = animation_frame_table_translations(g_animation_translation_channel_index, data);
	real t = g_sampling_settings.frame_fraction;

	vector_a = translations[g_sampling_settings.frame_index];
	vector_b = translations[g_sampling_settings.next_frame_index];
	animation_vector_interpolate(&vector_a, &vector_b, t, &g_animation_decode_output->vector);
}

/* _8byte_quantized_rotation_only_codec and _blend_screen_codec: blends the node's scales of the two frames */
// @retail 0x28c6b0
void animation_codec_scale_interpolate()
{
	s_animation_frame_table *data = (s_animation_frame_table *)g_sampling_settings.codec_data;
	dword *scales = (dword *)((byte *)data + data->scale_stride * g_animation_scale_channel_index + data->scale_offset);
	dword bits_a = scales[g_sampling_settings.frame_index];
	dword bits_b = scales[g_sampling_settings.next_frame_index];
	real a = *(real *)&bits_a;
	real b = *(real *)&bits_b;

	g_animation_decode_output->scale = (b - a) * g_sampling_settings.frame_fraction + a;
}

/* _blend_screen_codec: copies the node's rotation of the frame */
// @retail 0x28c710
void animation_codec_blend_screen_rotation_sample()
{
	s_animation_frame_table *data = (s_animation_frame_table *)g_sampling_settings.codec_data;
	quaternionf *rotations = (quaternionf *)(data->rotations + data->rotation_stride * g_animation_rotation_channel_index);
	quaternionf *source = rotations + g_sampling_settings.frame_index;
	quaternionf *destination = &g_animation_decode_output->rotation;

	*destination = *source;
}

/* _8byte_quantized_rotation_only_codec and _blend_screen_codec: copies the node's translation of the frame */
// @retail 0x28c750
void animation_codec_translation_sample()
{
	s_animation_frame_table *data = (s_animation_frame_table *)g_sampling_settings.codec_data;
	vector3f *source = (vector3f *)((byte *)data + (data->translation_stride * g_animation_translation_channel_index + g_sampling_settings.frame_index * 12 + data->translation_offset));
	vector3f *destination = &g_animation_decode_output->vector;

	*destination = *source;
}

/* _8byte_quantized_rotation_only_codec: blends the node's quantized rotations of the two frames and
   normalizes the result */
// @retail 0x28c790
void animation_codec_quantized_rotation_interpolate()
{
	s_animation_frame_table *data = (s_animation_frame_table *)g_sampling_settings.codec_data;
	s_quantized_quaternion *rotations = (s_quantized_quaternion *)(data->rotations + data->rotation_stride * g_animation_rotation_channel_index);
	real inverse_t = 1.0f - g_sampling_settings.frame_fraction;
	real t = g_sampling_settings.frame_fraction;
	quaternionf *result = &g_animation_decode_output->rotation;
	s_quantized_quaternion *b = rotations + g_sampling_settings.next_frame_index;
	s_quantized_quaternion *a = rotations + g_sampling_settings.frame_index;

	QUANTIZED_ROTATION_BLEND(a, b, inverse_t, t, result);
}

/* _8byte_quantized_rotation_only_codec: the same as animation_codec_blend_screen_translation_interpolate */
// @retail 0x28c880
void animation_codec_quantized_translation_interpolate()
{
	static vector3f vector_a;
	static vector3f vector_b;
	s_animation_frame_table *data = (s_animation_frame_table *)g_sampling_settings.codec_data;
	vector3f *translations = animation_frame_table_translations(g_animation_translation_channel_index, data);
	real t = g_sampling_settings.frame_fraction;

	vector_a = translations[g_sampling_settings.frame_index];
	vector_b = translations[g_sampling_settings.next_frame_index];
	animation_vector_interpolate(&vector_a, &vector_b, t, &g_animation_decode_output->vector);
}

/* _8byte_quantized_rotation_only_codec: the node's quantized rotation of the frame, normalized */
// @retail 0x28c960
void animation_codec_quantized_rotation_sample()
{
	s_animation_frame_table *data = (s_animation_frame_table *)g_sampling_settings.codec_data;
	long node_offset = data->rotation_stride * g_animation_rotation_channel_index;
	quaternionf *result = &g_animation_decode_output->rotation;
	s_quantized_quaternion *source = (s_quantized_quaternion *)(data->rotations + node_offset) + g_sampling_settings.frame_index;

	QUANTIZED_ROTATION_LOAD(source, result);
}

/* Byte keyframe codecs: finds the last rotation key of the node at or before the frame and blends it toward
   the next key by the exact frame, fraction included. The two weights need not add up to 1, since the result
   is normalized. After the last key the rotation stays. */
// @retail 0x28c9e0
void animation_codec_byte_keyframe_rotation_interpolate()
{
	s_animation_keyframe_table *data = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = data->rotation_runs[g_animation_rotation_channel_index];
	long start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	byte *frames = (byte *)data + data->rotation_frames_offset + start;
	s_quantized_quaternion *keys = (s_quantized_quaternion *)((byte *)data + data->rotation_keys_offset + start * 8);
	long low = 0;
	long high = count;
	quaternionf *result;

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
		real weight_a = frames[1] - frame;
		real weight_b = frame - frames[0];
		s_quantized_quaternion *b = keys + (low + 1);
		s_quantized_quaternion *a = keys + low;

		QUANTIZED_ROTATION_BLEND(a, b, weight_a, weight_b, result);
	}
	else
	{
		s_quantized_quaternion *a = keys + low;

		QUANTIZED_ROTATION_LOAD(a, result);
	}
}

PRIVATE __forceinline void animation_vector_interpolate_toward(vector3f const *next, real t, vector3f *result)
{
	vector3f target = *next;
	result->i = (target.i - result->i) * t + result->i;
	result->j = (target.j - result->j) * t + result->j;
	result->k = (target.k - result->k) * t + result->k;
}

/* Byte keyframe codecs: the same for the node's translation. */
// @retail 0x28cb70
void animation_codec_byte_keyframe_translation_interpolate()
{
	s_animation_keyframe_table *data = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = *(dword *)((byte *)data + (data->translation_runs_offset + g_animation_translation_channel_index * 4));
	long start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	byte *frames = (byte *)data + data->translation_frames_offset + start;
	vector3f *keys = (vector3f *)((byte *)data + data->translation_keys_offset + start * 12);
	long low = 0;
	long high = count;
	vector3f *key;
	vector3f *destination;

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
	destination = &g_animation_decode_output->vector;
	*destination = *key;
	frames += low;

	if (low + 1 < count)
	{
		long key_frame = frames[0];
		long next_key_frame = frames[1];
		real offset = (real)(long)g_sampling_settings.frame_index + g_sampling_settings.frame_fraction;
		offset -= (real)key_frame;
		real difference = (real)(next_key_frame - key_frame);
		real reciprocal;
		real weight;

		RECIPROCAL(reciprocal, difference);

		weight = reciprocal * offset;
		animation_vector_interpolate_toward(key + 1, weight, destination);
	}
}

/* Byte keyframe codecs: the same for the node's scale. weight is not used: animation_scale_interpolate
   computes it again. */
// @retail 0x28ccc0
void animation_codec_byte_keyframe_scale_interpolate()
{
	s_animation_keyframe_table *data = (s_animation_keyframe_table *)g_sampling_settings.codec_data;
	dword run = *(dword *)((byte *)data + (data->scale_runs_offset + g_animation_scale_channel_index * 4));
	long start = run >> k_animation_key_run_count_bits;
	long count = run & k_animation_key_run_count_mask;
	byte *frames = (byte *)data + data->scale_frames_offset + start;
	dword *keys = (dword *)((byte *)data + data->scale_keys_offset + start * 4);
	long low = 0;
	long high = count;
	dword *key;
	s_animation_output *result;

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
	result = g_animation_decode_output;
	*(dword *)&result->scale = *key;
	frames += low;

	if (low + 1 < count)
	{
		long key_frame = frames[0];
		long next_key_frame = frames[1];
		real offset = (real)(long)g_sampling_settings.frame_index + g_sampling_settings.frame_fraction;
		offset -= (real)key_frame;
		real difference = (real)(next_key_frame - key_frame);
		real reciprocal;
		real weight;

		RECIPROCAL(reciprocal, difference);

		weight = reciprocal * offset;
		dword next_bits = key[1];
		real next = *(real *)&next_bits;

		animation_scale_interpolate(result->scale, next, reciprocal, offset, &result->scale);
	}
}
